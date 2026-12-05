#include <EnvPathUtil.h>
#include <mcpelauncher/path_helper.h>
#include <log.h>
#include "xbox_live.h"
#include "../xbox_live_helper.h"
#include "../msa_error_codes.h"
#include <fstream>
#include <sstream>

#include "../utf8_path.h"

std::shared_ptr<FakeJni::JString> XboxInterop::getLocalStoragePath(std::shared_ptr<Context> context) {
    Log::info("XboxInterop", "GetLocalStoragePath");
    return std::make_shared<FakeJni::JString>(PathHelper::getPrimaryDataDirectory());
}

std::shared_ptr<FakeJni::JString> XboxInterop::readConfigFile(std::shared_ptr<Context> context) {
    Log::info("XboxInterop", "ReadConfigFile");
    std::string str;
    std::string configPath = PathHelper::findGameFile("assets/xboxservices.config");
    std::ifstream file(Utf8Path::path(configPath));
    if (file.is_open()) {
        std::stringstream buffer;
        buffer << file.rdbuf();
        str = buffer.str();
    } else {
        str = "{}";
    }
    return std::make_shared<FakeJni::JString>(str);
}

std::shared_ptr<FakeJni::JString> XboxInterop::getLocale() {
    Log::info("XboxInterop", "GetLocale");
    // Java Locale.getDefault().toString() format is language_COUNTRY (e.g. "en_US").
    // The guest XAL parses this and indexes the region part; a bare "en" made it
    // throw an uncaught Xal::Exception right after GetLocale returned (arm 8,
    // 2026-12-02 - last Interop call before the abort).
    return std::make_shared<FakeJni::JString>("en_US");
}

void XboxInterop::invokeMSA(std::shared_ptr<Context> context, FakeJni::JInt requestCode, FakeJni::JBoolean isProd,
                            std::shared_ptr<FakeJni::JString> cid) {
    Log::info("XboxInterop", "InvokeMSA: requestCode=%i cid=%s", requestCode, cid->asStdString().c_str());
    FakeJni::Jvm const *vm = &FakeJni::JniEnv::getCurrentEnv()->getVM();

    if(requestCode == 1) {  // Silent sign in
        XboxLiveHelper::getInstance().requestXblToken(
            cid->asStdString(), true,
            [vm, requestCode](std::string const &cid, std::string const &binaryToken) {
                ticketCallback(*vm, binaryToken, requestCode, TICKET_OK, "");
            },
            [vm, requestCode](int code, std::string const &err) {
                // The codes are the ones of the upstream daemon
                // (msa::client::ErrorCodes): "no account yet" and "the token
                // has to be refreshed in the browser" both mean that the
                // guest has to show its sign-in UI.
                if(code == msa::client::rpc_error_codes::no_such_account)
                    ticketCallback(*vm, "", requestCode, TICKET_UI_INTERACTION_REQUIRED, "Must show UI to acquire an account.");
                else if(code == msa::client::rpc_error_codes::must_show_ui)
                    ticketCallback(*vm, "", requestCode, TICKET_UI_INTERACTION_REQUIRED, "Must show UI to update account information.");
                else
                    ticketCallback(*vm, "", requestCode, TICKET_UNKNOWN_ERROR, err);
            });
    } else if(requestCode == 6) {  // Sign out
        signOutCallback();
    } else {
        throw std::runtime_error("Unsupported requestCode");
    }
}

void XboxInterop::invokeAuthFlow(FakeJni::JLong userPtr, std::shared_ptr<Activity> activity, FakeJni::JBoolean isProd,
                                 std::shared_ptr<FakeJni::JString> signInText) {
    Log::info("XboxInterop", "InvokeAuthFlow");
    FakeJni::Jvm const *vm = &FakeJni::JniEnv::getCurrentEnv()->getVM();

    XboxLiveHelper::getInstance().invokeMsaAuthFlow([vm, userPtr](std::string const &cid, std::string const &binaryToken) {
        auto cb = std::make_shared<XboxLoginCallback>(*vm, userPtr, cid, binaryToken);
        invokeXBLogin(*vm, userPtr, binaryToken, cb); }, [vm, userPtr](int c, std::string const &) {
        // The user closing the sign-in window is a cancellation, not an error.
        if (c == msa::client::rpc_error_codes::operation_cancelled)
            authFlowCallback(*vm, userPtr, AUTH_FLOW_CANCEL, "");
        else
            authFlowCallback(*vm, userPtr, AUTH_FLOW_ERROR, ""); });
}

void XboxInterop::initCLL(std::shared_ptr<Context> arg0, std::shared_ptr<FakeJni::JString> arg1) {
    Log::info("XboxInterop", "InitCLL");
    try {
        XboxLiveHelper::getInstance().initCll();
    } catch(std::exception const& e) {
        Log::warn("XboxInterop", "InitCLL failed (guest continues without CLL): %s", e.what());
    }
}

void XboxInterop::logCLL(std::shared_ptr<FakeJni::JString> ticket, std::shared_ptr<FakeJni::JString> name, std::shared_ptr<FakeJni::JString> data) {
    Log::info("XboxInterop", "LogCLL name=%s", name ? name->asStdString().c_str() : "(null)");
    if(!ticket || !name || !data) {
        return;  // guest may pass nulls for optional fields; asStdString on null would fault
    }
    try {
        cll::Event event(name->asStdString(), nlohmann::json::parse(data->asStdString()),
                         cll::EventFlags::PersistenceCritical | cll::EventFlags::LatencyRealtime, {ticket->asStdString()});
        XboxLiveHelper::getInstance().logCll(event);
    } catch(std::exception const& e) {
        // nlohmann::json::parse throws on non-JSON event payloads. A telemetry
        // event must never tear down the guest: the XAL caller wraps this in
        // catch(...) and rethrows Xal::Exception, which killed the whole client
        // at startup (arm 7, 2026-12-02).
        Log::warn("XboxInterop", "LogCLL dropped event '%s': %s", name->asStdString().c_str(), e.what());
    }
}

void XboxInterop::ticketCallback(FakeJni::Jvm const &vm, std::string const &ticket, int requestCode, int errorCode,
                                 std::string const &errorStr) {
    FakeJni::LocalFrame env(vm);
    auto callback = getDescriptor()->getMethod("(Ljava/lang/String;IILjava/lang/String;)V", "ticket_callback");
    auto ticketRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(ticket));
    auto errorStrRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(errorStr));
    callback->invoke(env.getJniEnv(), getDescriptor().get(), ticketRef, requestCode, errorCode, errorStrRef);
}

void XboxInterop::authFlowCallback(FakeJni::Jvm const &vm, FakeJni::JLong userPtr, int status, std::string const &cid) {
    FakeJni::LocalFrame env(vm);
    auto callback = getDescriptor()->getMethod("(JILjava/lang/String;)V", "auth_flow_callback");
    auto cidRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(cid));
    callback->invoke(env.getJniEnv(), getDescriptor().get(), userPtr, status, cidRef);
}

void XboxInterop::signOutCallback() {
    FakeJni::LocalFrame env;
    auto callback = getDescriptor()->getMethod("()V", "sign_out_callback");
    callback->invoke(env.getJniEnv(), getDescriptor().get());
}

void XboxInterop::invokeXBLogin(FakeJni::Jvm const &vm, FakeJni::JLong userPtr, std::string const &ticket,
                                std::shared_ptr<XboxLoginCallback> callback) {
    FakeJni::LocalFrame env(vm);
    auto fn = getDescriptor()->getMethod("(JLjava/lang/String;Lcom/microsoft/xbox/idp/interop/Interop$XBLoginCallback;)V", "invoke_xb_login");
    auto ticketRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(ticket));
    auto callbackRef = env.getJniEnv().createLocalReference(callback);
    fn->invoke(env.getJniEnv(), getDescriptor().get(), userPtr, ticketRef, callbackRef);
}

void XboxInterop::invokeEventInitialization(FakeJni::Jvm const &vm, FakeJni::JLong userPtr, std::string const &ticket,
                                            std::shared_ptr<XboxLoginCallback> callback) {
    FakeJni::LocalFrame env(vm);
    auto fn = getDescriptor()->getMethod("(JLjava/lang/String;Lcom/microsoft/xbox/idp/interop/Interop$EventInitializationCallback;)V", "invoke_event_initialization");
    auto ticketRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(ticket));
    auto callbackRef = env.getJniEnv().createLocalReference(callback);
    fn->invoke(env.getJniEnv(), getDescriptor().get(), userPtr, ticketRef, callbackRef);
}

void XboxLoginCallback::onLogin(FakeJni::JLong nativePtr, FakeJni::JBoolean newAccount) {
    XboxInterop::invokeEventInitialization(jvm, userPtr, ticket,
                                           std::static_pointer_cast<XboxLoginCallback>(shared_from_this()));
}

void XboxLoginCallback::onSuccess() {
    XboxInterop::authFlowCallback(jvm, userPtr, XboxInterop::AUTH_FLOW_OK, cid);
}

void XboxLoginCallback::onError(int httpStatus, int status, std::shared_ptr<FakeJni::JString> message) {
    XboxInterop::authFlowCallback(jvm, userPtr, XboxInterop::AUTH_FLOW_ERROR, "");
}

std::shared_ptr<FakeJni::JString> XboxLocalStorage::getPath(std::shared_ptr<Context> context) {
    return XboxInterop::getLocalStoragePath(context);
}
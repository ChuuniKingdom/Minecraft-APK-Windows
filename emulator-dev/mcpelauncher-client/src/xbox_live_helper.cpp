#include <log.h>
#include <EnvPathUtil.h>
#include <mcpelauncher/path_helper.h>
#include <mcpelauncher/minecraft_version.h>
#include <curl/curl.h>
// <curl/curl.h> drags in the mingw rpc.h, which defines "interface" as a
// macro for the COM headers.  The fake-jni headers use "interface" as a
// parameter name, so the macro has to go before they are parsed.
#undef interface
#include "xbox_live_helper.h"
#include "jni/xbox_live.h"
#include "util.h"

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

// Helper to create directory recursively
static void mkdirRecursive(const std::string& path) {
    std::string current;
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/' || path[i] == '\\') {
            if (!current.empty() && i > 0) {
#ifdef _WIN32
                _mkdir(current.c_str());
#else
                mkdir(current.c_str(), 0755);
#endif
            }
        }
        if (i < path.size()) {
            current += path[i];
        }
    }
}

#ifdef MCPELAUNCHER_NO_DAEMON
#include <msa/login_manager.h>
#include <msa/simple_storage_manager.h>
#include <msa/account_manager.h>
#include <msa/legacy_token.h>
#include <msa/token.h>
#include <msa/compact_token.h>
#include <msa/network/curl.h>
#include "xal_webview_factory.h"
#else
#include <simpleipc/client/rpc_call.h>
#include <simpleipc/client/rpc_result.h>
using namespace simpleipc;
#endif

XboxLiveHelper XboxLiveHelper::instance;

std::string const XboxLiveHelper::MSA_CLIENT_ID = "android-app://com.mojang.minecraftpe.H62DKCBHJP6WXXIV7RBFOGOL4NAK4E6Y";
std::string const XboxLiveHelper::MSA_COBRAND_ID = "90023";

std::string XboxLiveHelper::findMsa() {
    std::string path;
#ifdef MSA_DAEMON_PATH
    if(EnvPathUtil::findInPath("msa-daemon", path, MSA_DAEMON_PATH, EnvPathUtil::getAppDir().c_str()))
        return path;
#endif
    if(EnvPathUtil::findInPath("msa-daemon", path))
        return path;
    return std::string();
}

XboxLiveHelper::XboxLiveHelper()
#ifdef MCPELAUNCHER_NO_DAEMON
    : triedToCreateClient(false)
#else
    : launcher(findMsa()), triedToCreateClient(false)
#endif
{
#ifdef MCPELAUNCHER_NO_DAEMON
    // The MSA library creates its own libcurl handles and hands every one of
    // them to this hook right before the request goes out.  Without a CA
    // bundle those requests fail with CURLE_SSL_CACERT_BADFILE (77), so the
    // sign-in flow dies before it can reach user.auth.xboxlive.com.
    msa::network::CURLManager::setCurlInitHook([](CURL *curl) {
        std::string caBundle = FindCaBundlePath();
        if(!caBundle.empty()) {
            curl_easy_setopt(curl, CURLOPT_CAINFO, caBundle.c_str());
        }
    });
#endif
}

msa::client::ServiceClient* XboxLiveHelper::getMsaClientOrNull() {
    std::lock_guard<std::mutex> lock(clientMutex);
    if(triedToCreateClient)
        return client.get();
    triedToCreateClient = true;
    try {
#ifdef MCPELAUNCHER_NO_DAEMON
        // Windows: create local ServiceClient with data path
        std::string dataPath = EnvPathUtil::getDataHome() + "/msa";
        client = std::unique_ptr<msa::client::ServiceClient>(new msa::client::ServiceClient(dataPath));
#else
        client = std::unique_ptr<msa::client::ServiceClient>(new msa::client::ServiceClient(launcher));
#endif
    } catch(std::exception& exception) {
        Log::error("XboxLiveHelper", "Failed to create MSA client: %s", exception.what());
    }
    return client.get();
}

msa::client::ServiceClient& XboxLiveHelper::getMsaClient() {
    auto client = getMsaClientOrNull();
    if(!client)
        throw std::runtime_error("Could not create MSA client");
    return *client;
}

void XboxLiveHelper::invokeMsaAuthFlow(
    std::function<void(std::string const& cid, std::string const& binaryToken)> success_cb,
    std::function<void(int, std::string const&)> error_cb) {
    auto client = getMsaClientOrNull();
    if(!client) {
#ifdef MCPELAUNCHER_NO_DAEMON
        error_cb(msa::client::rpc_error_codes::internal_error, "Could not create MSA client");
#else
        error_cb(simpleipc::rpc_error_codes::internal_error, "Could not create MSA client");
#endif
        return;
    }

#ifdef MCPELAUNCHER_NO_DAEMON
    client->pickAccount(MSA_CLIENT_ID, MSA_COBRAND_ID).call([this, success_cb, error_cb](msa::client::rpc_result<std::string> res) {
        if(!res.success()) {
            error_cb(res.error_code(), res.error_text());
            return;
        }
        requestXblToken(res.data(), false, success_cb, error_cb);
    });
#else
    client->pickAccount(MSA_CLIENT_ID, MSA_COBRAND_ID).call([this, success_cb, error_cb](rpc_result<std::string> res) {
        if(!res.success()) {
            error_cb(res.error_code(), res.error_text());
            return;
        }
        requestXblToken(res.data(), false, success_cb, error_cb);
    });
#endif
}

#ifdef MCPELAUNCHER_NO_DAEMON
XboxLiveHelper::TokenCall XboxLiveHelper::requestXblToken(std::string const& cid, bool silent) {
    return getMsaClient().requestToken(cid,
        msa::client::SecurityScope{"user.auth.xboxlive.com", "mbi_ssl"},
        MSA_CLIENT_ID, silent);
}
#else
simpleipc::client::rpc_call<std::shared_ptr<msa::client::Token>> XboxLiveHelper::requestXblToken(std::string const& cid,
                                                                                                 bool silent) {
    return getMsaClient().requestToken(cid, {"user.auth.xboxlive.com", "mbi_ssl"}, MSA_CLIENT_ID, silent);
}
#endif

void XboxLiveHelper::requestXblToken(std::string const& cid, bool silent,
                                     std::function<void(std::string const& cid, std::string const& binaryToken)> success_cb,
                                     std::function<void(int, std::string const&)> error_cb) {
    if(!getMsaClientOrNull()) {
        error_cb(1, "Could not create MSA client");
        return;
    }

#ifdef MCPELAUNCHER_NO_DAEMON
    requestXblToken(cid, silent).call([cid, success_cb, error_cb](msa::client::rpc_result<std::shared_ptr<msa::client::Token>> res) {
        if(res.success() && res.data() && res.data()->getType() == msa::client::TokenType::Compact) {
            auto token = msa::client::token_pointer_cast<msa::client::CompactToken>(res.data());
            success_cb(cid, token->getBinaryToken());
        } else {
            if(res.success())
                error_cb(msa::client::rpc_error_codes::internal_error, "Invalid token received from MSA service");
            else
                error_cb(res.error_code(), res.error_text());
        }
    });
#else
    requestXblToken(cid, silent).call([cid, success_cb, error_cb](rpc_result<std::shared_ptr<msa::client::Token>> res) {
        if(res.success() && res.data() && res.data()->getType() == msa::client::TokenType::Compact) {
            auto token = msa::client::token_pointer_cast<msa::client::CompactToken>(res.data());
            success_cb(cid, token->getBinaryToken());
        } else {
            if(res.success())
                error_cb(simpleipc::rpc_error_codes::internal_error, "Invalid token received from the MSA daemon");
            else
                error_cb(res.error_code(), res.error_text());
        }
    });
#endif
}

void XboxLiveHelper::initCll(std::string const& cid) {
    std::lock_guard<std::mutex> lock(cllMutex);
    if(!cid.empty())
        cllAuthStep.setAccount(cid);
    if(cll)
        return;
    std::string iKey = "P-XBL-T" + std::to_string(0);  // TODO: Get tid properly
    auto cllEvents = PathHelper::getPrimaryDataDirectory() + "cll_events";
    auto cacheDir = PathHelper::getCacheDirectory() + "cll";
    mkdirRecursive(cllEvents);
    mkdirRecursive(cacheDir);
    cll = std::unique_ptr<cll::EventManager>(new cll::EventManager(iKey, cllEvents, cacheDir));
    cll->addUploadStep(cllAuthStep);
    cll->setApp("A:com.mojang.minecraftpe", MinecraftVersion::getString());
    cll->start();
}

std::string XboxLiveHelper::getCllMsaToken(std::string const& cid) {
    auto client = getMsaClientOrNull();
    if(!client)
        return std::string();

#ifdef MCPELAUNCHER_NO_DAEMON
    auto token = client->requestToken(cid,
        msa::client::SecurityScope{"vortex.data.microsoft.com", "mbi_ssl"},
        MSA_CLIENT_ID, true).call();
    if(!token.success() || !token.data() || token.data()->getType() != msa::client::TokenType::Compact)
        return std::string();
    return msa::client::token_pointer_cast<msa::client::CompactToken>(token.data())->getBinaryToken();
#else
    auto token = client->requestToken(cid, {"vortex.data.microsoft.com", "mbi_ssl"}, MSA_CLIENT_ID, true).call();
    if(!token.success() || !token.data() || token.data()->getType() != msa::client::TokenType::Compact)
        return std::string();
    return msa::client::token_pointer_cast<msa::client::CompactToken>(token.data())->getBinaryToken();
#endif
}

void XboxLiveHelper::setJvm(FakeJni::Jvm* vm) {
    this->vm = vm;
}

std::string XboxLiveHelper::getCllXToken(bool refresh) {
    FakeJni::LocalFrame env(*vm);
    if(auto callback = XboxInterop::getDescriptor()->getMethod("(Z)Ljava/lang/String;", "get_uploader_x_token_callback")) {
        if(auto xtokenRef = callback->invoke(env.getJniEnv(), XboxInterop::getDescriptor().get(), (jboolean)refresh).l) {
            if(auto xtoken = std::dynamic_pointer_cast<FakeJni::JString>(env.getJniEnv().resolveReference(xtokenRef))) {
                return xtoken->asStdString();
            }
        }
    }
    return std::string();
}

std::string XboxLiveHelper::getCllXTicket(std::string const& xuid) {
    FakeJni::LocalFrame env(*vm);
    if(auto callback = XboxInterop::getDescriptor()->getMethod("(Ljava/lang/String;)Ljava/lang/String;", "get_supporting_x_token_callback")) {
        auto xuidRef = env.getJniEnv().createLocalReference(std::make_shared<FakeJni::JString>(xuid));
        if(auto xticketRef = callback->invoke(env.getJniEnv(), XboxInterop::getDescriptor().get(), xuidRef).l) {
            if(auto xticket = std::dynamic_pointer_cast<FakeJni::JString>(env.getJniEnv().resolveReference(xticketRef))) {
                return xticket->asStdString();
            }
        }
    }
    return std::string();
}

void XboxLiveHelper::logCll(cll::Event const& event) {
    initCll();
    cll->add(event);
}

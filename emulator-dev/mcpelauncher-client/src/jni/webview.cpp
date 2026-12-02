#include <log.h>
#include "webview.h"
#include "../xal_webview_factory.h"

namespace {

// The XAL browser callback natives of the guest.
//
// classes3.dex (Lcom/microsoft/xal/browser/BrowserLaunchActivity;) declares
//
//   urlOperationSucceeded (JLjava/lang/String;ZLjava/lang/String;)V
//   urlOperationCanceled  (JZLjava/lang/String;)V
//   urlOperationFailed    (JZLjava/lang/String;)V
//
// as "native static public", and libminecraftpe.so exports exactly
// Java_com_microsoft_xal_browser_BrowserLaunchActivity_<name> for them.
//
// The exported shims (llvm-objdump on libminecraftpe.so) forward to
// Xal::Platform::Android::NativeWebViewAndroid::CompleteRunningOperation()
// with the JNI arguments
//
//   (env, class, op, url, isError, message)   - succeeded
//   (env, class, op, isError, message)        - canceled / failed
//
// The class argument of the shim is overwritten with the operation id and is
// ignored by CompleteRunningOperation(); the boolean becomes the "isError"
// flag there (the guest compares it against 1).
//
// fake-jni reaches a registered native through MethodProxy's native entry:
// jnivm's RegisterNatives never marks a native as static, so the static
// entry of the proxy stays empty and only the class overload of
// MethodProxy::invoke() reaches the native - the class itself is the
// receiver of a static native.

// The message the upstream port passes on a successful round trip.  The guest
// only uses it for the failure case, but it must not be null.
const char *kSuccessMessage = "webkit-noDefault::0::none";

bool invokeUrlOperationSucceeded(FakeJni::LocalFrame& frame,
                                  const std::shared_ptr<FakeJni::JClass>& clazz,
                                  FakeJni::JLong op,
                                  const std::string& url) {
    auto method = clazz->getMethod("(JLjava/lang/String;ZLjava/lang/String;)V", "urlOperationSucceeded");
    if(!method) {
        Log::error("XalWebView", "urlOperationSucceeded is not registered on %s", clazz->getName().c_str());
        return false;
    }
    auto& env = frame.getJniEnv();
    try {
        method->invoke(env, clazz.get(), op,
                       env.createLocalReference(std::make_shared<FakeJni::JString>(url)),
                       false,
                       env.createLocalReference(std::make_shared<FakeJni::JString>(kSuccessMessage)));
    } catch(std::exception& e) {
        Log::error("XalWebView", "urlOperationSucceeded failed: %s", e.what());
        return false;
    }
    Log::info("XalWebView", "urlOperationSucceeded delivered (op=%lld)", (long long) op);
    return true;
}

bool invokeUrlOperationCanceled(FakeJni::LocalFrame& frame,
                                 const std::shared_ptr<FakeJni::JClass>& clazz,
                                 FakeJni::JLong op) {
    auto method = clazz->getMethod("(JZLjava/lang/String;)V", "urlOperationCanceled");
    if(!method) {
        Log::error("XalWebView", "urlOperationCanceled is not registered on %s", clazz->getName().c_str());
        return false;
    }
    auto& env = frame.getJniEnv();
    try {
        method->invoke(env, clazz.get(), op, false,
                       env.createLocalReference(std::make_shared<FakeJni::JString>("")));
    } catch(std::exception& e) {
        Log::error("XalWebView", "urlOperationCanceled failed: %s", e.what());
        return false;
    }
    Log::info("XalWebView", "urlOperationCanceled delivered (op=%lld)", (long long) op);
    return true;
}

// Hand the result of the browser round trip back to the guest.
//
// The web view returns an empty string when the flow did not produce a URL
// (the user closed the dialog without pasting the redirect URL).  Reporting
// that as a success would make the guest parse an empty URL as the OAuth
// code, so the canceled native is used for it instead.
void completeUrlOperation(FakeJni::LocalFrame& frame,
                          const std::shared_ptr<FakeJni::JClass>& clazz,
                          FakeJni::JLong op,
                          const std::string& url) {
    if(url.empty()) {
        Log::warn("XalWebView", "no URL returned, reporting the sign-in as canceled");
        invokeUrlOperationCanceled(frame, clazz, op);
        return;
    }
    invokeUrlOperationSucceeded(frame, clazz, op, url);
}

}  // namespace

void WebView::showUrl(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, FakeJni::JBoolean z, FakeJni::JLong j2) {
    auto webview = XalWebViewFactory::createXalWebView();
    auto finalendurl = webview->show(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, WebView::getDescriptor(), l, finalendurl);
}

void BrowserLaunchActivity::showUrl(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _a, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _b, FakeJni::JBoolean z, FakeJni::JLong j2) {
    auto webview = XalWebViewFactory::createXalWebView();
    auto finalendurl = webview->show(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, BrowserLaunchActivity::getDescriptor(), l, finalendurl);
}

void BrowserLaunchActivity::showUrl2(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _a, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _b, FakeJni::JBoolean z) {
    auto webview = XalWebViewFactory::createXalWebView();
    auto finalendurl = webview->show(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, BrowserLaunchActivity::getDescriptor(), l, finalendurl);
}

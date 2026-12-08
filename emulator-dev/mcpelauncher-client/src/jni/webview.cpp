#include <log.h>
#include "webview.h"
#include "../xal_webview_factory.h"

#include <cstdlib>
#include <cstring>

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

// ---------------------------------------------------------------------------
// Test hook: supply the URL the browser round trip would have returned
// ---------------------------------------------------------------------------
//
// The last leg of the sign-in chain (browser -> OAuth code -> sisu re-post)
// cannot be walked through without a real Microsoft account.  When
// MCPELAUNCHER_XBL_FAKE_AUTH_URL is set, the web view is bypassed and that URL
// is handed to the guest as if the browser had returned it.  With
// MCPELAUNCHER_XBL_FAKE_AUTH_CODE the URL is built the way the browser
// builds it: the redirect prefix the guest asked for, plus "code" and the
// "state" the guest put into the authorize URL.  Both switches are off by
// default and exist for measurement runs only.
//
// The URLs the guest passes in are logged while the hook is active so the
// shape of the real round trip (start URL, redirect prefix) is visible in the
// run log.

int hexValue(char c) {
    if(c >= '0' && c <= '9') {
        return c - '0';
    }
    if(c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if(c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::string percentDecode(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for(size_t i = 0; i < in.size(); i++) {
        if(in[i] == '%' && i + 2 < in.size()) {
            int hi = hexValue(in[i + 1]);
            int lo = hexValue(in[i + 2]);
            if(hi >= 0 && lo >= 0) {
                out.push_back((char) (hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

// Reads one query parameter out of a URL. The URL is percent-decoded first,
// because the guest's start URL carries the authorize URL inside the "msa="
// parameter, so the "state" value is nested one level deeper.
std::string queryParam(const std::string& url, const std::string& name) {
    std::string decoded = percentDecode(url);
    std::string key = name + "=";
    size_t pos = 0;
    while(true) {
        size_t found = decoded.find(key, pos);
        if(found == std::string::npos) {
            return std::string();
        }
        // The parameter has to start at a parameter boundary, otherwise
        // "code=" would also match inside "client_id=" style names.
        if(found == 0 || decoded[found - 1] == '?' || decoded[found - 1] == '&' ||
           decoded[found - 1] == '/' || decoded[found - 1] == ':') {
            size_t start = found + key.size();
            size_t end = decoded.find_first_of("&#", start);
            if(end == std::string::npos) {
                end = decoded.size();
            }
            return decoded.substr(start, end - start);
        }
        pos = found + key.size();
    }
}

std::string injectedAuthUrl(const std::string& starturl, const std::string& endurlprefix) {
    const char* raw = std::getenv("MCPELAUNCHER_XBL_FAKE_AUTH_URL");
    const char* code = std::getenv("MCPELAUNCHER_XBL_FAKE_AUTH_CODE");
    const bool rawSet = raw && *raw;
    const bool codeSet = code && *code;
    if(!rawSet && !codeSet) {
        return std::string();
    }
    Log::info("XalWebView", "auth URL injection active (raw=%d code=%d)", rawSet ? 1 : 0, codeSet ? 1 : 0);
    Log::info("XalWebView", "injection starturl=%s", starturl.c_str());
    Log::info("XalWebView", "injection endurlprefix=%s", endurlprefix.c_str());
    if(rawSet) {
        return std::string(raw);
    }
    std::string url = endurlprefix;
    url += (url.find('?') != std::string::npos ? '&' : '?');
    url += "code=";
    url += code;
    std::string state = queryParam(starturl, "state");
    if(!state.empty()) {
        url += "&state=";
        url += state;
    }
    Log::info("XalWebView", "injected auth URL built (code=%zu chars, state=%zu chars)", std::strlen(code), state.size());
    return url;
}

// Runs the browser round trip, or takes the URL from the test hook.
std::string runWebView(const std::string& starturl, const std::string& endurlprefix) {
    std::string injected = injectedAuthUrl(starturl, endurlprefix);
    if(!injected.empty()) {
        Log::info("XalWebView", "using the injected auth URL (%zu chars)", injected.size());
        return injected;
    }
    auto webview = XalWebViewFactory::createXalWebView();
    return webview->show(starturl, endurlprefix);
}

}  // namespace

void WebView::showUrl(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, FakeJni::JBoolean z, FakeJni::JLong j2) {
    auto finalendurl = runWebView(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, WebView::getDescriptor(), l, finalendurl);
}

void BrowserLaunchActivity::showUrl(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _a, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _b, FakeJni::JBoolean z, FakeJni::JLong j2) {
    auto finalendurl = runWebView(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, BrowserLaunchActivity::getDescriptor(), l, finalendurl);
}

void BrowserLaunchActivity::showUrl2(FakeJni::JLong l, std::shared_ptr<Context> ctx, std::shared_ptr<FakeJni::JString> starturl, std::shared_ptr<FakeJni::JString> endurl, FakeJni::JInt i, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _a, std::shared_ptr<FakeJni::JArray<FakeJni::JString>> _b, FakeJni::JBoolean z) {
    auto finalendurl = runWebView(starturl->asStdString(), endurl->asStdString());
    FakeJni::LocalFrame frame;
    completeUrlOperation(frame, BrowserLaunchActivity::getDescriptor(), l, finalendurl);
}

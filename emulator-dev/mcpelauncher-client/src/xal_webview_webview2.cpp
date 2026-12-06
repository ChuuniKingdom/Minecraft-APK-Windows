#include "xal_webview_webview2.h"

#ifdef _WIN32
#ifdef XAL_WEBVIEW_USE_WEBVIEW2

#include "xal_redirect.h"
#include "xal_webview_win32.h"

#include <log.h>
#include <mcpelauncher/path_helper.h>
#include "utf8_path.h"

#include <windows.h>

#include <WebView2.h>

#include <atomic>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// The WebView2 SDK ships its loader as WebView2Loader.dll (plus MSVC import
// libraries).  The static import library cannot be used here: it is built
// with the MSVC C++ runtime and its operator new/delete symbols do not exist
// in a MinGW build.  The DLL is loaded with LoadLibrary instead - no
// import-time dependency, and when the DLL is missing the sign-in falls back
// to the system-browser flow instead of failing at process start.

namespace {

// Signatures of the two loader entry points this flow needs (from WebView2.h).
using CreateEnvironmentFn = HRESULT(STDMETHODCALLTYPE*)(
        PCWSTR browserExecutableFolder, PCWSTR userDataFolder, ICoreWebView2EnvironmentOptions* environmentOptions,
        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* environmentCreatedHandler);
using BrowserVersionFn = HRESULT(STDMETHODCALLTYPE*)(PCWSTR browserExecutableFolder, LPWSTR* versionInfo);

struct WebView2Loader {
    HMODULE module = nullptr;
    CreateEnvironmentFn create = nullptr;
    BrowserVersionFn version = nullptr;

    bool valid() const {
        return module && create && version;
    }
};

// Resolves WebView2Loader.dll once.  The DLL that ships beside the exe (the
// build copies it there) is loaded by absolute path first, so a stray
// WebView2Loader.dll anywhere else on the DLL search path (System32, another
// install) can never win over the shipped one.
const WebView2Loader& webView2Loader() {
    static WebView2Loader loader = [] {
        WebView2Loader result;
        wchar_t exePath[MAX_PATH] = {};
        DWORD exePathLen = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if(exePathLen > 0 && exePathLen < MAX_PATH) {
            std::wstring exe(exePath, exePathLen);
            size_t slash = exe.find_last_of(L"\\/");
            if(slash != std::wstring::npos) {
                result.module = LoadLibraryW((exe.substr(0, slash + 1) + L"WebView2Loader.dll").c_str());
            }
        }
        if(!result.module) {
            result.module = LoadLibraryW(L"WebView2Loader.dll");
        }
        if(result.module) {
            result.create = (CreateEnvironmentFn) (void (*)()) GetProcAddress(result.module,
                                                                               "CreateCoreWebView2EnvironmentWithOptions");
            result.version = (BrowserVersionFn) (void (*)()) GetProcAddress(result.module,
                                                                            "GetAvailableCoreWebView2BrowserVersionString");
        }
        return result;
    }();
    return loader;
}

// Builds a User-Agent string that makes the embedded browser indistinguishable
// from Microsoft Edge.  The Microsoft sign-in pages answer requests from a
// webview that advertises a bare "Chrome/<version>" (the WebView2 default has
// no Edg/ token) with a block page instead of the sign-in form ("this browser
// may not be secure").  Real Edge sends "Chrome/<major>.0.0.0" followed by the
// full Edge version in the Edg/ token; the webview does the same once the
// UA is overridden.  The Chrome major version tracks the installed runtime.
std::wstring buildBrowserUserAgent() {
    std::wstring full = L"120.0.2210.91";  // fallback; the runtime reports its real version
    const WebView2Loader& loader = webView2Loader();
    if(loader.valid()) {
        LPWSTR version = nullptr;
        if(SUCCEEDED(loader.version(nullptr, &version)) && version && *version) {
            full = version;
        }
        if(version) {
            CoTaskMemFree(version);
        }
    }
    std::wstring major = full.substr(0, full.find(L'.'));
    if(major.empty()) {
        major = L"120";
    }
    std::wstring ua = L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) ";
    ua += L"Chrome/";
    ua += major;
    ua += L".0.0.0 Safari/537.36 Edg/";
    ua += full;
    return ua;
}

}  // namespace

namespace {

// ---------------------------------------------------------------------------
// URL helpers (kept local so this file does not depend on the WIN32 variant
// being compiled in as well)
// ---------------------------------------------------------------------------

std::wstring toWide(const std::string& s) {
    if(s.empty()) {
        return std::wstring();
    }
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int) s.size(), nullptr, 0);
    if(needed <= 0) {
        return std::wstring();
    }
    std::wstring out((size_t) needed, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int) s.size(), &out[0], needed);
    return out;
}

// The port names its paths in UTF-8 (see utf8_path.h): the data directory
// comes from the command line, which is read with the wide API, and the
// guest's paths are UTF-8 as well.  The ANSI conversion that was needed
// while the command line still arrived in the code page is gone - it made
// the WebView2 data folder point at a path that does not exist when the
// profile directory has a non-ASCII name (environment creation fails and
// the sign-in never starts).
std::string fromWide(const std::wstring& s) {
    if(s.empty()) {
        return std::string();
    }
    int needed = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int) s.size(), nullptr, 0, nullptr, nullptr);
    if(needed <= 0) {
        return std::string();
    }
    std::string out((size_t) needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int) s.size(), &out[0], needed, nullptr, nullptr);
    return out;
}

// Copies a WebView2-returned LPWSTR (CoTaskMemAlloc'd) into a narrow string.
std::string takeUri(LPWSTR* value) {
    std::string out;
    if(value && *value) {
        out = fromWide(std::wstring(*value));
        CoTaskMemFree(*value);
        *value = nullptr;
    }
    return out;
}

bool isAcceptableUrl(const std::string& url, const std::string& prefix) {
    if(url.empty()) {
        return false;
    }
    if(prefix.empty()) {
        return true;
    }
    // Trim leading whitespace and require the address to START with the prefix
    // (like isRedirectAddress). This avoids accepting pages that merely mention
    // the prefix in a query parameter (e.g. redirect_uri=...).
    size_t begin = 0;
    while(begin < url.size() && (unsigned char) url[begin] <= ' ') {
        begin++;
    }
    if(begin >= url.size()) {
        return false;
    }
    return url.compare(begin, prefix.size(), prefix) == 0;
}

// True when the address is the redirect address itself and not a page that
// merely mentions it.  The sign-in page puts the redirect address into the
// redirect_uri of its authorize URL, and a page like that must not be stopped:
// the sign-in would never get past that first navigation.  The redirect
// always starts with the prefix.
bool isRedirectAddress(const std::string& url, const std::string& prefix) {
    size_t begin = 0;
    while(begin < url.size() && (unsigned char) url[begin] <= ' ') {
        begin++;
    }
    if(begin >= url.size()) {
        return false;
    }
    if(prefix.empty()) {
        return true;
    }
    return url.compare(begin, prefix.size(), prefix) == 0;
}

// Cuts off anything in front of `prefix` (browsers and engines sometimes
// prepend warning text to an address) and trims surrounding whitespace.
std::string normalizeUrl(const std::string& url, const std::string& prefix) {
    size_t begin = 0;
    size_t end = url.size();
    while(begin < end && (unsigned char) url[begin] <= ' ') {
        begin++;
    }
    while(end > begin && (unsigned char) url[end - 1] <= ' ') {
        end--;
    }
    std::string trimmed = url.substr(begin, end - begin);
    size_t prefixPos = trimmed.find(prefix);
    if(prefixPos != std::string::npos && prefixPos > 0) {
        trimmed = trimmed.substr(prefixPos);
    }
    return trimmed;
}

// ---------------------------------------------------------------------------
// Session state shared between the sign-in thread and the event handlers
// ---------------------------------------------------------------------------

constexpr wchar_t kClassName[] = L"XalWebViewEmbedWindow";
constexpr wchar_t kPopupClassName[] = L"XalWebViewEmbedPopup";
constexpr wchar_t kDefaultTitle[] = L"Microsoft Sign In";

// The window is closed through a posted message instead of DestroyWindow:
// the call often comes from inside a WebView2 callback, and the webview must
// not be released while the engine is still running that callback.
constexpr UINT kCloseWindowMessage = WM_APP + 1;

// The inbox file of the Windows protocol door is checked with this timer.
constexpr UINT_PTR kInboxTimerId = 1;

struct SessionState {
    std::string startUrl;
    std::string endPrefix;

    HWND hwnd = nullptr;
    ICoreWebView2Environment* environment = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;

    // A pop-up that the host took over: the sign-in page opens a second
    // window and the result of the sign-in can arrive in it, so every pop-up
    // gets a webview of its own with the same handlers as the main window.
    struct PopupHost {
        HWND hwnd = nullptr;
        ICoreWebView2Controller* controller = nullptr;
        ICoreWebView2* webview = nullptr;
        // The session that owns this pop-up.  It is weak, so the pop-up does
        // not keep the session alive; the session owns the pop-up.
        std::weak_ptr<SessionState> session;
    };
    std::vector<std::shared_ptr<PopupHost>> popups;

    // The redirect scheme is registered with Windows as well: an address that
    // the engine hands to the system finds its way back into this process even
    // when it arrives in a window the host does not control.
    std::string scheme;
    std::string inbox;
    bool schemeRegistered = false;

    std::string result;
    bool accepted = false;   // the redirect address was captured
    bool cancelled = false;  // the user (or the page) closed the window
    bool userClosed = false; // the user closed the window (not the page)
    // The main window closed itself while hosted pop-ups were still open: the
    // window is only hidden then (not destroyed), so the pop-ups - which are
    // owned by it - stay alive and the sign-in can continue in them.
    bool mainHiddenByPage = false;
    bool failed = false;     // WebView2 could not be created
    bool finished = false;   // the message loop should exit
};

// Finds the pop-up that a webview belongs to.  The handlers use it to tell the
// main window from the pop-ups: only the main window can end the session.
std::shared_ptr<SessionState::PopupHost> findPopupByWebview(const std::shared_ptr<SessionState>& state,
                                                             ICoreWebView2* webview) {
    if(!state || !webview) {
        return nullptr;
    }
    for(auto& host : state->popups) {
        if(host->webview == webview) {
            return host;
        }
    }
    return nullptr;
}

// Finds the shared owner of a pop-up.  The window procedure only knows the
// raw pointer; the shared pointer is what keeps the object alive while the
// window is being torn down.
std::shared_ptr<SessionState::PopupHost> findPopupByHost(const std::shared_ptr<SessionState>& state,
                                                          const SessionState::PopupHost* host) {
    if(!state || !host) {
        return nullptr;
    }
    for(auto& entry : state->popups) {
        if(entry.get() == host) {
            return entry;
        }
    }
    return nullptr;
}

// True when the address carries the result of the sign-in (the code or the
// error).  The redirect prefix alone is not enough: the sign-in page itself
// mentions the prefix in the redirect_uri of the authorize URL, and a page
// that merely mentions it is not the answer.  Accepting such an address
// would end the sign-in without a code - the same reason the system-browser
// flow refuses it (see xal_webview_win32.cpp).
bool hasOAuthResult(const std::string& url) {
    static const char* keys[] = {"?code=", "&code=", "?error=", "&error=", "#code=", "#error="};
    for(const char* key : keys) {
        if(url.find(key) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// Sanitize a URL for logging: strip query and fragment, keep only scheme://host/path
static std::string sanitizeUrlForLog(const std::string& url) {
    if(url.empty()) {
        return "<empty>";
    }
    size_t schemeEnd = url.find("://");
    if(schemeEnd == std::string::npos) {
        return "<malformed>";
    }
    size_t hostStart = schemeEnd + 3;
    size_t pathStart = url.find('/', hostStart);
    size_t queryStart = url.find('?', hostStart);
    size_t fragmentStart = url.find('#', hostStart);
    size_t end = url.size();
    if(queryStart != std::string::npos) {
        end = queryStart;
    }
    if(fragmentStart != std::string::npos && fragmentStart < end) {
        end = fragmentStart;
    }
    if(pathStart == std::string::npos || pathStart > end) {
        // No path or path after query/fragment - just return origin + "/"
        return url.substr(0, hostStart) + url.substr(hostStart, end - hostStart) + "/";
    }
    return url.substr(0, end) + (end < url.size() ? "?…" : "");
}

// Takes over the redirect address and closes the sign-in window.  Every place
// that can see the address goes through here, so the sign-in result is never
// lost because it arrived through a different door (a normal navigation, a
// pop-up or an external scheme launch).
bool captureRedirect(SessionState* state, const std::string& address) {
    if(!state || state->accepted) {
        return false;
    }
    if(!isAcceptableUrl(address, state->endPrefix)) {
        Log::warn("XalWebViewEmbed", "captureRedirect ignored an address that does not match the redirect prefix: %s", sanitizeUrlForLog(address).c_str());
        return false;
    }
    // The address matches the redirect prefix.  Accept it as the final redirect
    // regardless of whether it carries code/error - the game (XAL) parses the
    // ms-xal URL itself.  Log differently for visibility but always close.
    state->result = normalizeUrl(address, state->endPrefix);
    state->accepted = true;
    state->finished = true;
    if(hasOAuthResult(address)) {
        Log::info("XalWebViewEmbed", "the sign-in returned a redirect URL with code/error (%zu chars), closing the window",
                  state->result.size());
    } else {
        Log::info("XalWebViewEmbed", "the ms-xal redirect arrived without a code/error - handing it to the game (the game parses it) (%zu chars), closing the window",
                  state->result.size());
    }
    if(state->hwnd) {
        // The window is closed by a posted message: this code runs inside a
        // WebView2 callback, and the webview may not be released while the
        // engine is still in it.
        PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
    }
    return true;
}

// The event handlers are plain COM objects (the WebView2 SDK header only
// declares interfaces, the references are managed by hand).  They all share
// one base that implements IUnknown and own a shared_ptr to the session, so
// no callback can outlive the state it touches.
template <typename Interface>
struct ComHandlerBase : Interface {
    explicit ComHandlerBase(std::shared_ptr<SessionState> state) : state_(std::move(state)) {}

    // The SDK header exports every interface IID as a
    // __declspec(selectany) constant named IID_<interface>.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** target) override {
        if(!target) {
            return E_POINTER;
        }
        *target = nullptr;
        if(riid == IID_IUnknown || riid == DerivedInterfaceId()) {
            *target = (Interface*) this;
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++refs_;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        ULONG remaining = --refs_;
        if(remaining == 0) {
            delete this;
        }
        return remaining;
    }

    // Adding a virtual destructor to the *implementation* class is safe: the
    // derived slots are appended behind the interface's own vtable entries,
    // so the COM ABI of QueryInterface/AddRef/Release/Invoke is untouched.
    virtual ~ComHandlerBase() = default;

    static const IID& DerivedInterfaceId();

    std::shared_ptr<SessionState> state_;
    std::atomic<ULONG> refs_{1};
};

#define EMBED_HANDLER_IID(InterfaceName)                             \
    template <>                                                      \
    const IID& ComHandlerBase<InterfaceName>::DerivedInterfaceId() { \
        return IID_##InterfaceName;                                  \
    }

// Defined after every handler below (the handlers are plain classes, so the
// definitions must be complete before their constructor is used).
void finishControllerSetup(std::shared_ptr<SessionState> state, ICoreWebView2Controller* controller);
void startControllerSetup(std::shared_ptr<SessionState> state, ICoreWebView2Environment* environment);
void attachWebViewHandlers(std::shared_ptr<SessionState> state, ICoreWebView2* webview);
void applyBrowserUserAgent(ICoreWebView2* webview);
void hostPopup(std::shared_ptr<SessionState> state, ICoreWebView2NewWindowRequestedEventArgs* args,
               const std::string& address);
void discardPopup(const std::shared_ptr<SessionState>& state, const std::shared_ptr<SessionState::PopupHost>& host);

// Called once when the WebView2 runtime environment is ready (or failed).
struct EnvironmentCompletedHandler : ComHandlerBase<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Environment* result) override {
        auto state = state_;
        if(!state || !state->hwnd) {
            return S_OK;
        }
        if(FAILED(errorCode) || !result) {
            Log::error("XalWebViewEmbed", "WebView2 environment creation failed: 0x%08lx", (unsigned long) errorCode);
            state->failed = true;
            state->finished = true;
            PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
            return S_OK;
        }
        result->AddRef();
        state->environment = result;
        startControllerSetup(state, result);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)

// Called once when the controller is attached to the window.
struct ControllerCompletedHandler : ComHandlerBase<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Controller* result) override {
        auto state = state_;
        if(!state || !state->hwnd) {
            return S_OK;
        }
        if(FAILED(errorCode) || !result) {
            Log::error("XalWebViewEmbed", "WebView2 controller creation failed: 0x%08lx", (unsigned long) errorCode);
            state->failed = true;
            state->finished = true;
            PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
            return S_OK;
        }
        result->AddRef();
        state->controller = result;
        if(FAILED(result->get_CoreWebView2(&state->webview)) || !state->webview) {
            state->failed = true;
            state->finished = true;
            PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
            return S_OK;
        }
        finishControllerSetup(state, result);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)

void startControllerSetup(std::shared_ptr<SessionState> state, ICoreWebView2Environment* environment) {
    if(!state || !environment || !state->hwnd) {
        return;
    }
    auto* handler = new ControllerCompletedHandler(state);
    HRESULT created = environment->CreateCoreWebView2Controller(state->hwnd, handler);
    // The engine keeps the handler until the callback has run, so the
    // reference the creation made is given back right away.
    handler->Release();
    if(FAILED(created)) {
        Log::error("XalWebViewEmbed", "WebView2 controller request failed: 0x%08lx", (unsigned long) created);
        state->failed = true;
        state->finished = true;
        PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
    }
}

// The heart of the flow: when the browser engine is about to load the guest's
// redirect address, the navigation is cancelled, the address is captured and
// the window closes by itself.
struct NavigationStartingHandler : ComHandlerBase<ICoreWebView2NavigationStartingEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NavigationStartingEventArgs* args) override {
        auto state = state_;
        if(!state || !args) {
            return S_OK;
        }
        LPWSTR uri = nullptr;
        args->get_Uri(&uri);
        std::string address = takeUri(&uri);
        // Every top-level navigation is logged: when the sign-in does not
        // finish, this line is the only way to tell which page the window was
        // on when it stopped. Query/fragment stripped for security.
        Log::info("XalWebViewEmbed", "the sign-in window is navigating to: %s", sanitizeUrlForLog(address).c_str());
        if(!isRedirectAddress(address, state->endPrefix)) {
            // Not the redirect itself: a page that merely mentions the
            // redirect address (the sign-in page puts it into the
            // redirect_uri of its authorize URL) has to load, or the sign-in
            // never gets past this navigation.
            return S_OK;
        }
        // The address uses a custom scheme, which the engine cannot load, so
        // the navigation is always stopped here.  Whether the sign-in is over
        // is decided by captureRedirect (it needs a code or an error).
        args->put_Cancel(TRUE);
        captureRedirect(state.get(), address);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2NavigationStartingEventHandler)

// The sign-in page opens a second window, and the result of the sign-in can
// arrive in it.  A request that is not handled leaves the engine to open a
// window the host cannot see, and the address that finishes the sign-in is
// lost in it.  So the pop-up is hosted here, in a window of the app, with the
// same handlers as the main one.
struct NewWindowRequestedHandler : ComHandlerBase<ICoreWebView2NewWindowRequestedEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) override {
        auto state = state_;
        if(!state || !args) {
            return S_OK;
        }
        LPWSTR uri = nullptr;
        args->get_Uri(&uri);
        std::string address = takeUri(&uri);
        if(isRedirectAddress(address, state->endPrefix)) {
            // The sign-in result came in a pop-up.  It cannot be loaded into
            // the window (the address uses a custom scheme, which the engine
            // refuses to navigate to), so it is taken right here.
            args->put_Handled(TRUE);
            captureRedirect(state.get(), address);
            return S_OK;
        }
        hostPopup(state, args, address);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2NewWindowRequestedEventHandler)

// The engine wants to hand an address with a custom scheme to the operating
// system (the sign-in result uses ms-xal-*://auth).  The address is taken
// here and the launch is cancelled, so the result never depends on the
// scheme being registered with Windows.  This event only exists in newer
// WebView2 runtimes; the handler is registered when the interface is there.
struct LaunchingExternalUriSchemeHandler
    : ComHandlerBase<ICoreWebView2LaunchingExternalUriSchemeEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender,
                                     ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) override {
        auto state = state_;
        if(!state || !args) {
            return S_OK;
        }
        LPWSTR uri = nullptr;
        args->get_Uri(&uri);
        std::string address = takeUri(&uri);
        Log::info("XalWebViewEmbed", "the sign-in window wants to open an external address: %s", sanitizeUrlForLog(address).c_str());
        if(!isRedirectAddress(address, state->endPrefix)) {
            return S_OK;
        }
        args->put_Cancel(TRUE);
        captureRedirect(state.get(), address);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2LaunchingExternalUriSchemeEventHandler)

// The page closed itself (window.close()).  Only the main window can end the
// sign-in session: a pop-up that closes itself (the account picker hands the
// result to its opener and closes) must leave the session running, or the
// sign-in dies before the redirect arrives.
struct WindowCloseRequestedHandler : ComHandlerBase<ICoreWebView2WindowCloseRequestedEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, IUnknown* args) override {
        auto state = state_;
        if(!state || !state->hwnd) {
            return S_OK;
        }
        if(sender && sender != state->webview) {
            // A pop-up is closing itself.  Its own window is closed, the
            // session keeps waiting for the redirect.
            auto host = findPopupByWebview(state, sender);
            if(host && host->hwnd) {
                PostMessageW(host->hwnd, WM_CLOSE, 0, 0);
            }
            return S_OK;
        }
        if(!state->accepted && !state->popups.empty() && state->hwnd && IsWindow(state->hwnd)) {
            // The main window closed itself while hosted pop-ups are still
            // open.  The splash page opens the real sign-in as a pop-up and
            // then closes itself, so ending the session here would destroy
            // the pop-ups with it (they are owned by this window) and lose the
            // redirect that arrives in one of them.  Hide the window instead
            // and let the session run until the redirect arrives or the last
            // pop-up goes away.
            state->mainHiddenByPage = true;
            ShowWindow(state->hwnd, SW_HIDE);
            Log::info("XalWebViewEmbed", "the sign-in window closed itself but %zu pop-up(s) are still open - the "
                      "sign-in continues in them", state->popups.size());
            return S_OK;
        }
        if(!state->accepted) {
            state->cancelled = true;
        }
        state->finished = true;
        PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2WindowCloseRequestedEventHandler)

// Show the page's title in the window caption, like a browser tab would.
// (In this SDK the event's args parameter is a plain IUnknown; the title is
// read from the sender instead.)
struct DocumentTitleChangedHandler : ComHandlerBase<ICoreWebView2DocumentTitleChangedEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, IUnknown* args) override {
        auto state = state_;
        if(!state || !sender || !state->hwnd) {
            return S_OK;
        }
        (void) args;
        LPWSTR title = nullptr;
        sender->get_DocumentTitle(&title);
        std::string narrow = takeUri(&title);
        std::wstring text = toWide(narrow);
        if(text.empty()) {
            text = kDefaultTitle;
        }
        // The caption belongs to the window the page is in: a pop-up shows
        // its own title, not the title of the sign-in window.
        HWND window = state->hwnd;
        if(sender != state->webview) {
            auto host = findPopupByWebview(state, sender);
            if(host && host->hwnd) {
                window = host->hwnd;
            }
        }
        SetWindowTextW(window, text.c_str());
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2DocumentTitleChangedEventHandler)

// Every webview of the session gets the same handlers: a navigation to the
// redirect address has to be seen no matter which window it happens in.
//
// The engine keeps a reference to every handler that is registered, so the
// reference the creation made is given back right away.  Without that, every
// handler of every pop-up would leak for as long as the webview lives - and a
// sign-in opens a pop-up per account prompt.
void attachWebViewHandlers(std::shared_ptr<SessionState> state, ICoreWebView2* webview) {
    if(!state || !webview) {
        return;
    }
    EventRegistrationToken token;
    auto* navigation = new NavigationStartingHandler(state);
    webview->add_NavigationStarting(navigation, &token);
    navigation->Release();
    auto* newWindow = new NewWindowRequestedHandler(state);
    webview->add_NewWindowRequested(newWindow, &token);
    newWindow->Release();
    auto* close = new WindowCloseRequestedHandler(state);
    webview->add_WindowCloseRequested(close, &token);
    close->Release();
    auto* title = new DocumentTitleChangedHandler(state);
    webview->add_DocumentTitleChanged(title, &token);
    title->Release();

    // Newer runtimes report an address with a custom scheme separately from
    // the navigation itself.  The handler is optional: on an older runtime
    // the query simply fails and the navigation handler above stays in charge.
    ICoreWebView2_18* webview18 = nullptr;
    if(SUCCEEDED(webview->QueryInterface(IID_ICoreWebView2_18, reinterpret_cast<void**> (&webview18))) &&
       webview18) {
        auto* external = new LaunchingExternalUriSchemeHandler(state);
        webview18->add_LaunchingExternalUriScheme(external, &token);
        external->Release();
        webview18->Release();
    }
}

// Presents the window as Microsoft Edge.  The sign-in pages can refuse to run
// on a plain embedded webview (they answer with a block page); a full Edge UA
// lets the normal sign-in form render.  Done before Navigate so the very
// first request carries it.
void applyBrowserUserAgent(ICoreWebView2* webview) {
    if(!webview) {
        return;
    }
    ICoreWebView2Settings* settings = nullptr;
    if(!SUCCEEDED(webview->get_Settings(&settings)) || !settings) {
        return;
    }
    ICoreWebView2Settings2* settings2 = nullptr;
    if(SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings2, reinterpret_cast<void**> (&settings2))) &&
       settings2) {
        std::wstring ua = buildBrowserUserAgent();
        if(SUCCEEDED(settings2->put_UserAgent(ua.c_str()))) {
            std::string narrow = fromWide(ua);
            Log::info("XalWebViewEmbed", "User-Agent override applied: %s", narrow.c_str());
        } else {
            Log::warn("XalWebViewEmbed", "the User-Agent override was rejected by the webview");
        }
        settings2->Release();
    } else {
        Log::warn("XalWebViewEmbed", "ICoreWebView2Settings2 is unavailable on this runtime; the sign-in page may refuse to render");
    }
    settings->Release();
}

// The window that holds a pop-up.  It sits on top of the sign-in window, so
// the user keeps seeing one window.
LRESULT CALLBACK embedPopupWndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    SessionState::PopupHost* host = (SessionState::PopupHost*) GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch(message) {
        case WM_CREATE: {
            CREATESTRUCTW* create = (CREATESTRUCTW*) lparam;
            host = (SessionState::PopupHost*) create->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR) host);
            return 0;
        }
        case WM_SIZE: {
            if(host && host->controller) {
                RECT bounds;
                GetClientRect(hwnd, &bounds);
                host->controller->put_Bounds(bounds);
            }
            return 0;
        }
        case WM_CLOSE: {
            // The pop-up is closed completely: the controller is closed, the
            // webview is given back, the window goes away and the pop-up is
            // taken out of the session.  The sign-in session itself keeps
            // running - only the main window can end it.
            //
            // The window procedure only knows the raw pointer, so the shared
            // owner is looked up in the session and kept alive until the
            // window is really gone.
            std::shared_ptr<SessionState> session;
            std::shared_ptr<SessionState::PopupHost> owner;
            if(host) {
                session = host->session.lock();
                owner = findPopupByHost(session, host);
            }
            if(session && owner) {
                discardPopup(session, owner);
            } else {
                if(host && host->controller) {
                    host->controller->Close();
                    host->controller->Release();
                    host->controller = nullptr;
                }
                if(host && host->webview) {
                    host->webview->Release();
                    host->webview = nullptr;
                }
                DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_DESTROY: {
            if(host) {
                host->hwnd = nullptr;
            }
            // The message loop belongs to the sign-in window: this window must
            // not end it.
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// The sign-in pages can open their pop-ups in a loop; every hosted one is a
// webview of its own, so the number is bounded - but generously: closing the
// pop-up that currently carries the sign-in flow (the oldest one) is what
// made the result get lost, so the cap only guards against a runaway page.
constexpr size_t kMaxHostedPopups = 16;

// Closes a pop-up and gives its webview back: the controller is closed before
// the webview is released, and the window goes away with it.
void discardPopup(const std::shared_ptr<SessionState>& state, const std::shared_ptr<SessionState::PopupHost>& host) {
    if(!host) {
        return;
    }
    // The controller is closed and released before the window goes away: a
    // webview that is still attached to a window nobody can see keeps the
    // engine running in the background.
    if(host->controller) {
        host->controller->Close();
        host->controller->Release();
        host->controller = nullptr;
    }
    if(host->webview) {
        host->webview->Release();
        host->webview = nullptr;
    }
    if(host->hwnd && IsWindow(host->hwnd)) {
        DestroyWindow(host->hwnd);
    }
    if(state) {
        for(auto it = state->popups.begin(); it != state->popups.end(); ++it) {
            if(*it == host) {
                state->popups.erase(it);
                break;
            }
        }
        // The main window was only hidden (the page closed it while pop-ups
        // were open) and the last pop-up is now gone: the sign-in has nowhere
        // left to run, so the session ends as cancelled.
        if(state->mainHiddenByPage && state->popups.empty() && !state->accepted && !state->finished) {
            state->cancelled = true;
            state->finished = true;
            if(state->hwnd && IsWindow(state->hwnd)) {
                PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
            }
        }
    }
}

// Finishes the hosting of a pop-up: its webview gets the same handlers as
// the main window, WebView2 is told to use it, and the deferred request is
// completed.
struct PopupControllerCompletedHandler : ComHandlerBase<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler> {
    PopupControllerCompletedHandler(std::shared_ptr<SessionState> state,
                                    ICoreWebView2NewWindowRequestedEventArgs* args, ICoreWebView2Deferral* deferral,
                                    std::shared_ptr<SessionState::PopupHost> host)
        : ComHandlerBase(std::move(state)), args_(args), deferral_(deferral), host_(std::move(host)) {
        if(args_) {
            args_->AddRef();
        }
        if(deferral_) {
            deferral_->AddRef();
        }
    }

    ~PopupControllerCompletedHandler() override {
        if(args_) {
            args_->Release();
        }
        if(deferral_) {
            deferral_->Release();
        }
    }

    HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Controller* result) override {
        auto state = state_;
        if(!state) {
            return S_OK;
        }
        if(FAILED(errorCode) || !result) {
            // Without a webview of its own the pop-up is left to the engine.
            // The redirect then arrives through the Windows protocol door.
            Log::warn("XalWebViewEmbed", "the pop-up could not be hosted (0x%08lx) - the engine opens it without the host",
                      (unsigned long) errorCode);
            // The window is closed by a posted message: this code runs inside a
            // WebView2 callback, and the controller must not be released while
            // the engine is still in it.
            if(host_->hwnd && IsWindow(host_->hwnd)) {
                PostMessageW(host_->hwnd, WM_CLOSE, 0, 0);
            }
            deferral_->Complete();
            return S_OK;
        }
        result->AddRef();
        host_->controller = result;
        if(FAILED(result->get_CoreWebView2(&host_->webview)) || !host_->webview) {
            Log::warn("XalWebViewEmbed", "the pop-up webview could not be read - the engine opens it without the host");
            // The window is closed by a posted message: this code runs inside a
            // WebView2 callback, and the controller must not be released while
            // the engine is still in it.
            if(host_->hwnd && IsWindow(host_->hwnd)) {
                PostMessageW(host_->hwnd, WM_CLOSE, 0, 0);
            }
            deferral_->Complete();
            return S_OK;
        }
        // The window was created before the controller existed, so no
        // WM_SIZE told the controller how big it is: without this the pop-up
        // would show nothing.
        RECT bounds;
        GetClientRect(host_->hwnd, &bounds);
        result->put_Bounds(bounds);
        attachWebViewHandlers(state, host_->webview);
        applyBrowserUserAgent(host_->webview);
        // Hand the webview to the engine: the pop-up now runs in a window the
        // host controls, so its navigations are seen here.
        args_->put_NewWindow(host_->webview);
        args_->put_Handled(TRUE);
        deferral_->Complete();
        Log::info("XalWebViewEmbed", "the pop-up is hosted in a window of the app");
        return S_OK;
    }

    ICoreWebView2NewWindowRequestedEventArgs* args_ = nullptr;
    ICoreWebView2Deferral* deferral_ = nullptr;
    std::shared_ptr<SessionState::PopupHost> host_;
};

// Gives the pop-up a window of its own.  WebView2 asks for a deferral first:
// while it is open the engine waits, so the pop-up can be given a webview
// that belongs to the host.
void hostPopup(std::shared_ptr<SessionState> state, ICoreWebView2NewWindowRequestedEventArgs* args,
               const std::string& address) {
    if(!state || !args) {
        return;
    }
    Log::info("XalWebViewEmbed", "the sign-in page opens a pop-up: %s", sanitizeUrlForLog(address).c_str());
    if(!state->environment || !state->hwnd) {
        Log::warn("XalWebViewEmbed", "the pop-up cannot be hosted - the engine opens it without the host");
        return;
    }
    ICoreWebView2Deferral* deferral = nullptr;
    if(FAILED(args->GetDeferral(&deferral)) || !deferral) {
        Log::warn("XalWebViewEmbed", "the pop-up request could not be deferred - the engine opens it without the host");
        return;
    }
    // The oldest pop-up is closed when there are too many: the page can open
    // them in a loop, and every one of them is a webview of its own.
    while(state->popups.size() >= kMaxHostedPopups) {
        // The copy keeps the pop-up alive while it is taken out of the list.
        std::shared_ptr<SessionState::PopupHost> oldest = state->popups.front();
        Log::info("XalWebViewEmbed", "closing the oldest of %zu hosted pop-ups to make room for a new one",
                  state->popups.size());
        discardPopup(state, oldest);
    }
    // Hosting is attempted twice: a single failed window or controller request
    // must not leave the pop-up to the engine, because the redirect can arrive
    // in exactly that pop-up.
    for(int attempt = 0; attempt < 2; attempt++) {
        auto host = std::make_shared<SessionState::PopupHost>();
        // The pop-up needs a way back to the session: the window procedure only
        // knows the raw pointer, and it takes the pop-up out of the session when
        // the window is closed.
        host->session = state;
        RECT main;
        GetWindowRect(state->hwnd, &main);
        int width = main.right - main.left;
        int height = main.bottom - main.top;
        host->hwnd = CreateWindowExW(WS_EX_TOPMOST, kPopupClassName, kDefaultTitle, WS_OVERLAPPEDWINDOW, main.left,
                                     main.top, width, height, state->hwnd, nullptr, GetModuleHandleW(nullptr),
                                     host.get());
        if(!host->hwnd) {
            Log::warn("XalWebViewEmbed", "the pop-up window could not be created (attempt %d)", attempt + 1);
            continue;
        }
        state->popups.push_back(host);
        auto* handler = new PopupControllerCompletedHandler(state, args, deferral, host);
        HRESULT created = state->environment->CreateCoreWebView2Controller(host->hwnd, handler);
        if(FAILED(created)) {
            // The engine did not take the handler: the request has to be retried
            // with a fresh window, and the pop-up this attempt made is removed.
            Log::warn("XalWebViewEmbed", "the pop-up controller could not be requested (0x%08lx, attempt %d)",
                      (unsigned long) created, attempt + 1);
            handler->Release();
            discardPopup(state, host);
            continue;
        }
        // The engine keeps the handler until the callback has run, so the
        // reference the creation made is given back right away.
        handler->Release();
        deferral->Release();
        // The window was created without WS_VISIBLE: it has to be shown, or the
        // user would never see the page the pop-up holds.
        ShowWindow(host->hwnd, SW_SHOW);
        UpdateWindow(host->hwnd);
        SetForegroundWindow(host->hwnd);
        return;
    }
    // Both attempts failed: the pop-up is left to the engine.  The redirect can
    // still arrive through the Windows protocol door (the inbox timer stays
    // armed for the whole session).
    Log::warn("XalWebViewEmbed", "the pop-up could not be hosted - the engine opens it without the host (the Windows "
                                 "protocol door stays armed)");
    deferral->Complete();
    deferral->Release();
}

// The last step of the controller callback: watch every navigation of the
// window (a page that opens a pop-up must not produce a second window the
// host cannot see - that is how the sign-in result was lost in alpha14), then
// load the sign-in page and hand focus to it.
void finishControllerSetup(std::shared_ptr<SessionState> state, ICoreWebView2Controller* controller) {
    if(!state || !controller || !state->webview || !state->hwnd) {
        return;
    }
    attachWebViewHandlers(state, state->webview);
    applyBrowserUserAgent(state->webview);

    RECT bounds;
    GetClientRect(state->hwnd, &bounds);
    controller->put_Bounds(bounds);

    state->webview->Navigate(toWide(state->startUrl).c_str());
    controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    Log::info("XalWebViewEmbed", "the sign-in page is running inside the app window");
}

// ---------------------------------------------------------------------------
// Window procedure and sign-in thread
// ---------------------------------------------------------------------------

LRESULT CALLBACK embedWndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    SessionState* state = (SessionState*) GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch(message) {
        case WM_CREATE: {
            CREATESTRUCTW* create = (CREATESTRUCTW*) lparam;
            state = (SessionState*) create->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR) state);
            if(!state) {
                return -1;
            }
            return 0;
        }
        case WM_SIZE: {
            if(state && state->controller) {
                RECT bounds;
                GetClientRect(hwnd, &bounds);
                state->controller->put_Bounds(bounds);
            }
            return 0;
        }
        case WM_ACTIVATE: {
            if(state && state->controller && LOWORD(wparam) != WA_INACTIVE) {
                state->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
            }
            return 0;
        }
        case WM_TIMER: {
            // The Windows protocol door: a browser that hands the redirect to
            // the system starts this program with the address, and that copy
            // writes it into the inbox file.
            if(state && !state->inbox.empty() && wparam == kInboxTimerId) {
                std::string address = XalRedirect::readInbox(state->inbox);
                if(!address.empty()) {
                    XalRedirect::removeInbox(state->inbox);
                    if(isAcceptableUrl(address, state->endPrefix)) {
                        captureRedirect(state, address);
                    } else {
                        Log::warn("XalWebViewEmbed", "an address from the Windows protocol door did not match the redirect prefix");
                    }
                }
            }
            return 0;
        }
        case kCloseWindowMessage: {
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO* info = (MINMAXINFO*) lparam;
            info->ptMinTrackSize.x = 480;
            info->ptMinTrackSize.y = 360;
            return 0;
        }
        case WM_CLOSE: {
            if(state) {
                state->cancelled = true;
                state->userClosed = true;
                state->finished = true;
                DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_DESTROY: {
            if(state) {
                state->finished = true;
                // The window is gone: the handlers must not try to talk to it
                // any more (they would post to a dead window).
                state->hwnd = nullptr;
            }
            // Safe here: the sign-in runs on its own thread, so WM_QUIT ends
            // only the sign-in message loop, never the game's.
            PostQuitMessage(0);
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// Directory (inside the profile's data directory) where the embedded browser
// keeps its cookies.  Persisting it is what makes the *second* sign-in silent
// for the account that signed in before.
std::wstring userDataFolder() {
    std::string directory = PathHelper::getPrimaryDataDirectory();
    if(directory.empty()) {
        wchar_t temp[MAX_PATH];
        if(GetTempPathW(MAX_PATH, temp) > 0) {
            directory = fromWide(temp);
        } else {
            directory = ".";
        }
    }
    if(!directory.empty() && directory.back() != '/' && directory.back() != '\\') {
        directory += '/';
    }
    directory += "xal/webview2";
    std::error_code error;
    // The path is UTF-8, and the narrow file API reads it in the ANSI code
    // page, so it has to be decoded before it is handed to the filesystem.
    std::filesystem::create_directories(Utf8Path::path(directory), error);
    if(error) {
        Log::warn("XalWebViewEmbed", "could not create the WebView2 data folder %s (%s), using the default",
                  directory.c_str(), error.message().c_str());
        return std::wstring();
    }
    return toWide(directory);
}

// Satisfies the promise exactly once, whatever path the session takes.  The
// game thread blocks on future.get(); if the session left through an early
// return or an exception without setting the promise, get() would throw
// broken_promise on the game thread.
struct PromiseGuard {
    std::promise<std::string>& promise;
    bool satisfied = false;

    explicit PromiseGuard(std::promise<std::string>& p) : promise(p) {}
    ~PromiseGuard() {
        if(!satisfied) {
            try {
                promise.set_value(std::string());
            } catch(...) {
            }
        }
    }
    void set(const std::string& value) {
        if(!satisfied) {
            satisfied = true;
            promise.set_value(value);
        }
    }
};

void runSignInSessionImpl(std::shared_ptr<SessionState> state, PromiseGuard& guard) {
    HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool comInitialized = SUCCEEDED(initialized);
    if(!comInitialized && initialized != RPC_E_CHANGED_MODE) {
        Log::error("XalWebViewEmbed", "CoInitializeEx failed: 0x%08lx", (unsigned long) initialized);
        state->failed = true;
        guard.set(std::string());
        return;
    }

    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = embedWndProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
    windowClass.lpszClassName = kClassName;
    bool classRegistered = RegisterClassW(&windowClass) != 0;
    if(!classRegistered && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::error("XalWebViewEmbed", "the sign-in window class could not be registered");
        state->failed = true;
        if(comInitialized) CoUninitialize();
        guard.set(std::string());
        return;
    }

    // The pop-ups are hosted in windows of the same kind.
    WNDCLASSW popupClass = {};
    popupClass.lpfnWndProc = embedPopupWndProc;
    popupClass.hInstance = instance;
    popupClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    popupClass.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
    popupClass.lpszClassName = kPopupClassName;
    bool popupClassRegistered = RegisterClassW(&popupClass) != 0;
    if(!popupClassRegistered && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        Log::warn("XalWebViewEmbed", "the pop-up window class could not be registered - pop-ups are left to the engine");
    }

    // A window about the size of the phone's sign-in view, centred on the
    // work area.
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int workWidth = workArea.right - workArea.left;
    int workHeight = workArea.bottom - workArea.top;
    if(workWidth <= 0 || workHeight <= 0) {
        workArea.left = 0;
        workArea.top = 0;
        workWidth = GetSystemMetrics(SM_CXSCREEN);
        workHeight = GetSystemMetrics(SM_CYSCREEN);
    }
    int width = workWidth * 45 / 100;
    int height = workHeight * 80 / 100;
    if(width > 1000) width = 1000;
    if(width < 700) width = (workWidth < 700) ? workWidth : 700;
    if(height > 860) height = 860;
    if(height < 560) height = (workHeight < 560) ? workHeight : 560;
    int x = workArea.left + (workWidth - width) / 2;
    int y = workArea.top + (workHeight - height) / 2;

    state->hwnd = CreateWindowExW(WS_EX_TOPMOST, kClassName, kDefaultTitle, WS_OVERLAPPEDWINDOW, x, y, width, height,
                                  nullptr, nullptr, instance, state.get());
    if(!state->hwnd) {
        Log::error("XalWebViewEmbed", "the sign-in window could not be created");
        state->failed = true;
        if(classRegistered) UnregisterClassW(kClassName, instance);
        if(comInitialized) CoUninitialize();
        guard.set(std::string());
        return;
    }

    ShowWindow(state->hwnd, SW_SHOW);
    UpdateWindow(state->hwnd);
    SetForegroundWindow(state->hwnd);
    SetFocus(state->hwnd);

    // The redirect scheme is registered with Windows as well: an address that
    // the engine hands to the system finds its way back into this process,
    // even when it arrives in a window the host does not control.  The
    // browser starts this program with the address, and that copy writes it
    // into the inbox file (see xal_redirect.cpp).
    state->scheme = XalRedirect::schemeOf(state->endPrefix);
    state->inbox = XalRedirect::createInboxPath();
    if(!state->scheme.empty() && !state->inbox.empty()) {
        std::string command = XalRedirect::buildCommand(state->scheme, state->inbox);
        state->schemeRegistered = XalRedirect::registerScheme(state->scheme, command);
        Log::info("XalWebViewEmbed", "the redirect scheme %s is %s (inbox: %s)", state->scheme.c_str(),
                  state->schemeRegistered ? "registered with Windows" : "not registered", state->inbox.c_str());
        if(state->schemeRegistered) {
            SetTimer(state->hwnd, kInboxTimerId, 500, nullptr);
        }
    }

    // The environment creation is asynchronous; the completion handler runs
    // on this thread through the message loop below.
    const WebView2Loader& loader = webView2Loader();
    if(!loader.valid()) {
        Log::error("XalWebViewEmbed", "WebView2Loader.dll could not be loaded");
        state->failed = true;
        state->finished = true;
    }
    std::wstring profileFolder = userDataFolder();
    HRESULT created = E_FAIL;
    if(loader.valid()) {
        // An empty string is not a valid user-data folder for the loader;
        // nullptr tells it to use its default location instead.
        auto* environmentHandler = new EnvironmentCompletedHandler(state);
        created = loader.create(nullptr, profileFolder.empty() ? nullptr : profileFolder.c_str(), nullptr,
                                environmentHandler);
        // The engine keeps the handler until the callback has run, so the
        // reference the creation made is given back right away.
        environmentHandler->Release();
    }
    if(FAILED(created)) {
        Log::error("XalWebViewEmbed", "CreateCoreWebView2EnvironmentWithOptions failed: 0x%08lx",
                   (unsigned long) created);
        state->failed = true;
        state->finished = true;
    }

    // The environment/controller creation is asynchronous; a wedged runtime
    // never calls back, and a plain GetMessageW would then block forever -
    // freezing the sign-in and, through the promise, the game thread.  Poll
    // while the engine is still starting (the inbox timer keeps working
    // through the same PeekMessage loop); once the webview exists, block
    // like before.  If no webview appears within 45 s the session is failed
    // and the window closed, so the flow falls back to the system browser
    // instead of hanging.
    MSG message;
    bool quit = false;
    const DWORD startTick = GetTickCount();
    const DWORD readyDeadlineMs = 45000;
    while(!state->finished && !quit) {
        DWORD waitMs = state->webview ? INFINITE : 250;
        DWORD wait = MsgWaitForMultipleObjectsEx(0, nullptr, waitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if(wait == WAIT_TIMEOUT) {
            if(!state->webview && GetTickCount() - startTick >= readyDeadlineMs) {
                Log::error("XalWebViewEmbed", "the WebView2 engine did not become ready within %lu ms - giving up",
                           (unsigned long) readyDeadlineMs);
                state->failed = true;
                state->finished = true;
                if(state->hwnd && IsWindow(state->hwnd)) {
                    DestroyWindow(state->hwnd);
                }
            }
            continue;
        }
        if(wait != WAIT_OBJECT_0) {
            break;
        }
        while(!state->finished && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if(message.message == WM_QUIT) {
                quit = true;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    // Tear down in dependency order: the controllers are closed first (they
    // stop the webviews), then the windows go away, and only then the
    // webviews are released.  Releasing a webview before its controller is
    // closed leaves the engine with a half-dead object.
    for(auto& host : state->popups) {
        if(host->controller) {
            host->controller->Close();
        }
    }
    if(state->controller) {
        state->controller->Close();
    }
    if(state->hwnd && IsWindow(state->hwnd)) {
        DestroyWindow(state->hwnd);
    }
    for(auto& host : state->popups) {
        if(host->hwnd && IsWindow(host->hwnd)) {
            DestroyWindow(host->hwnd);
        }
        if(host->controller) {
            host->controller->Release();
            host->controller = nullptr;
        }
        if(host->webview) {
            host->webview->Release();
            host->webview = nullptr;
        }
    }
    state->popups.clear();
    if(state->controller) {
        state->controller->Release();
        state->controller = nullptr;
    }
    if(state->webview) {
        state->webview->Release();
        state->webview = nullptr;
    }
    if(state->environment) {
        state->environment->Release();
        state->environment = nullptr;
    }
    if(state->schemeRegistered) {
        XalRedirect::unregisterScheme(state->scheme);
    }
    if(!state->inbox.empty()) {
        XalRedirect::removeInbox(state->inbox);
    }
    if(classRegistered) {
        UnregisterClassW(kClassName, instance);
    }
    if(popupClassRegistered) {
        UnregisterClassW(kPopupClassName, instance);
    }
    if(comInitialized) {
        CoUninitialize();
    }

    guard.set(state->accepted ? state->result : std::string());
}

void runSignInSession(std::shared_ptr<SessionState> state, std::promise<std::string> done) {
    PromiseGuard guard(done);
    try {
        runSignInSessionImpl(state, guard);
    } catch(...) {
        Log::error("XalWebViewEmbed", "the sign-in session ended with an unexpected exception");
        state->failed = true;
        guard.set(std::string());
    }
}

}  // namespace

bool XalWebViewWebview2::runtimeAvailable() {
    const WebView2Loader& loader = webView2Loader();
    if(!loader.valid()) {
        return false;
    }
    LPWSTR version = nullptr;
    HRESULT result = loader.version(nullptr, &version);
    bool available = SUCCEEDED(result) && version && *version;
    if(version) {
        CoTaskMemFree(version);
    }
    return available;
}

std::string XalWebViewWebview2::show(std::string starturl, std::string endurlprefix) {
    // The sign-in URL and the redirect prefix are kept here as well: the
    // fallback to the system browser needs them after the embedded window has
    // run (and they must not be moved away before that).
    std::string browserUrl = starturl;
    std::string browserPrefix = endurlprefix;

    if(!runtimeAvailable()) {
        Log::warn("XalWebViewEmbed", "the WebView2 runtime is not installed - using the system browser flow");
#if defined(XAL_WEBVIEW_USE_WIN32)
        XalWebViewWindows fallback;
        return fallback.show(browserUrl, browserPrefix);
#else
        return std::string();
#endif
    }

    Log::info("XalWebViewEmbed", "opening the sign-in page inside the app (redirect prefix: %s)", endurlprefix.c_str());

    auto state = std::make_shared<SessionState>();
    state->startUrl = starturl;
    state->endPrefix = endurlprefix;

    std::promise<std::string> done;
    std::future<std::string> finished = done.get_future();
    std::thread worker(runSignInSession, state, std::move(done));

    // Blocks the calling (game) thread exactly like the system-browser dialog
    // did; the sign-in itself runs on its own thread with a private message
    // loop, so the game window's messages stay queued.
    std::string result = finished.get();
    worker.join();

    // Session end summary log
    const char* endReason = "unknown";
    if(state->accepted) {
        endReason = "accepted";
    } else if(state->failed) {
        endReason = "failed";
    } else if(state->userClosed) {
        endReason = "userClosed";
    } else if(state->cancelled) {
        endReason = "cancelled";
    } else {
        endReason = "noAcceptedRedirect";
    }
    Log::info("XalWebViewEmbed", "session ended: %s", endReason);

    if(state->accepted) {
        Log::info("XalWebViewEmbed", "the redirect URL was accepted (%zu chars)", result.size());
        return result;
    }

    // The embedded window did not return a redirect.  Without a way out the
    // sign-in would end here, so the system-browser flow takes over - that is
    // the flow that worked before the sign-in page was embedded, and it is
    // the one the user can always finish.
    if(state->failed) {
        Log::warn("XalWebViewEmbed", "the embedded sign-in could not start - prompting to continue in browser");
        int answer = MessageBoxW(nullptr,
                                 L"埋め込みサインインが完了しませんでした。\n\n"
                                 L"The embedded sign-in did not complete.\n\n"
                                 L"ブラウザでサインインを続行しますか？\n"
                                 L"Continue the sign-in in your default browser?",
                                 L"Microsoft sign-in / Microsoft サインイン", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        if(answer != IDYES) {
            return std::string();
        }
    } else if(state->userClosed) {
        Log::warn("XalWebViewEmbed", "the embedded sign-in window was closed without a redirect URL");
        int answer = MessageBoxW(nullptr,
                                 L"The Microsoft sign-in did not finish.\n\n"
                                 L"Continue the sign-in in your default browser?",
                                 L"Microsoft sign-in", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        if(answer != IDYES) {
            return std::string();
        }
    } else {
        Log::warn("XalWebViewEmbed", "the embedded sign-in ended without a redirect URL - prompting to continue in browser");
        int answer = MessageBoxW(nullptr,
                                 L"埋め込みサインインが完了しませんでした。\n\n"
                                 L"The embedded sign-in did not complete.\n\n"
                                 L"ブラウザでサインインを続行しますか？\n"
                                 L"Continue the sign-in in your default browser?",
                                 L"Microsoft sign-in / Microsoft サインイン", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        if(answer != IDYES) {
            return std::string();
        }
    }
#if defined(XAL_WEBVIEW_USE_WIN32)
    XalWebViewWindows fallback;
    return fallback.show(browserUrl, browserPrefix);
#else
    return std::string();
#endif
}

#else  // !XAL_WEBVIEW_USE_WEBVIEW2

bool XalWebViewWebview2::runtimeAvailable() {
    return false;
}

std::string XalWebViewWebview2::show(std::string starturl, std::string endurlprefix) {
    (void) starturl;
    (void) endurlprefix;
    return std::string();
}

#endif  // XAL_WEBVIEW_USE_WEBVIEW2
#else  // !_WIN32

bool XalWebViewWebview2::runtimeAvailable() {
    return false;
}

std::string XalWebViewWebview2::show(std::string starturl, std::string endurlprefix) {
    (void) starturl;
    (void) endurlprefix;
    return std::string();
}

#endif  // _WIN32

#include "xal_webview_webview2.h"

#ifdef _WIN32
#ifdef XAL_WEBVIEW_USE_WEBVIEW2

#include "xal_webview_win32.h"

#include <log.h>
#include <mcpelauncher/path_helper.h>

#include <windows.h>

#include <WebView2.h>

#include <atomic>
#include <filesystem>
#include <future>
#include <string>
#include <thread>
#include <utility>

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

// Resolves WebView2Loader.dll once.  LoadLibraryW searches the application
// directory first, so the DLL that is shipped (and copied beside the exe by
// the build) wins over anything else on the machine.
const WebView2Loader& webView2Loader() {
    static WebView2Loader loader = [] {
        WebView2Loader result;
        result.module = LoadLibraryW(L"WebView2Loader.dll");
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
    return url.find(prefix) != std::string::npos;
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
constexpr wchar_t kDefaultTitle[] = L"Microsoft Sign In";

struct SessionState {
    std::string startUrl;
    std::string endPrefix;

    HWND hwnd = nullptr;
    ICoreWebView2Environment* environment = nullptr;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;

    std::string result;
    bool accepted = false;   // the redirect address was captured
    bool cancelled = false;  // the user (or the page) closed the window
    bool userClosed = false; // the user closed the window (not the page)
    bool failed = false;     // WebView2 could not be created
    bool finished = false;   // the message loop should exit
};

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

// Takes over the redirect address and closes the sign-in window.  Every place
// that can see the address goes through here, so the sign-in result is never
// lost because it arrived through a different door (a normal navigation, a
// pop-up or an external scheme launch).
bool captureRedirect(const std::shared_ptr<SessionState>& state, const std::string& address) {
    if(!state || state->accepted || !isAcceptableUrl(address, state->endPrefix)) {
        return false;
    }
    if(!hasOAuthResult(address)) {
        // The address belongs to the sign-in (it carries the redirect prefix)
        // but holds neither a code nor an error, so it is not the answer: the
        // sign-in continues and the window stays open.  The user can retry,
        // or close the window and continue in the system browser.
        Log::warn("XalWebViewEmbed", "an address with the redirect prefix arrived without a sign-in code "
                                     "(%zu chars) - the sign-in continues", address.size());
        return false;
    }
    state->result = normalizeUrl(address, state->endPrefix);
    state->accepted = true;
    state->finished = true;
    Log::info("XalWebViewEmbed", "the sign-in returned a redirect URL (%zu chars), closing the window",
              state->result.size());
    if(state->hwnd) {
        DestroyWindow(state->hwnd);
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
            DestroyWindow(state->hwnd);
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
            DestroyWindow(state->hwnd);
            return S_OK;
        }
        result->AddRef();
        state->controller = result;
        if(FAILED(result->get_CoreWebView2(&state->webview)) || !state->webview) {
            state->failed = true;
            state->finished = true;
            DestroyWindow(state->hwnd);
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
    HRESULT created = environment->CreateCoreWebView2Controller(state->hwnd, new ControllerCompletedHandler(state));
    if(FAILED(created)) {
        Log::error("XalWebViewEmbed", "WebView2 controller request failed: 0x%08lx", (unsigned long) created);
        state->failed = true;
        state->finished = true;
        DestroyWindow(state->hwnd);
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
        // on when it stopped.
        Log::info("XalWebViewEmbed", "the sign-in window is navigating to: %.140s", address.c_str());
        if(!isAcceptableUrl(address, state->endPrefix)) {
            return S_OK;
        }
        // The address uses a custom scheme, which the engine cannot load, so
        // the navigation is always stopped here.  Whether the sign-in is over
        // is decided by captureRedirect (it needs a code or an error).
        args->put_Cancel(TRUE);
        captureRedirect(state, address);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2NavigationStartingEventHandler)

// Pop-ups are folded back into the same window instead of opening a second
// one.
struct NewWindowRequestedHandler : ComHandlerBase<ICoreWebView2NewWindowRequestedEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) override {
        auto state = state_;
        if(!state || !args || !state->webview) {
            return S_OK;
        }
        LPWSTR uri = nullptr;
        args->get_Uri(&uri);
        std::string address = takeUri(&uri);
        if(address.empty()) {
            return S_OK;
        }
        args->put_Handled(TRUE);
        if(isAcceptableUrl(address, state->endPrefix)) {
            // The sign-in result came in a pop-up.  It cannot be loaded into
            // the window (the address uses a custom scheme, which the engine
            // refuses to navigate to), so it is taken right here.
            captureRedirect(state, address);
            return S_OK;
        }
        if(address.find("://") == std::string::npos || address.compare(0, 7, "http://") == 0 ||
           address.compare(0, 8, "https://") == 0) {
            Log::info("XalWebViewEmbed", "a pop-up was redirected into the sign-in window: %.90s", address.c_str());
            state->webview->Navigate(toWide(address).c_str());
        } else {
            Log::warn("XalWebViewEmbed", "a pop-up asked for the address %.90s - it was not loaded", address.c_str());
        }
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
        Log::info("XalWebViewEmbed", "the sign-in window wants to open an external address: %.140s", address.c_str());
        if(!isAcceptableUrl(address, state->endPrefix)) {
            return S_OK;
        }
        args->put_Cancel(TRUE);
        captureRedirect(state, address);
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2LaunchingExternalUriSchemeEventHandler)

// The page closed itself (window.close()); treat that as the end of the flow.
struct WindowCloseRequestedHandler : ComHandlerBase<ICoreWebView2WindowCloseRequestedEventHandler> {
    using ComHandlerBase::ComHandlerBase;

    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, IUnknown* args) override {
        auto state = state_;
        if(!state || !state->hwnd) {
            return S_OK;
        }
        if(!state->accepted) {
            state->cancelled = true;
        }
        state->finished = true;
        DestroyWindow(state->hwnd);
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
        SetWindowTextW(state->hwnd, text.c_str());
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2DocumentTitleChangedEventHandler)

// The last step of the controller callback: keep every navigation inside this
// one window (a page that opens a pop-up must not produce a second window -
// that is how extra browser tabs appeared in the old flow), then load the
// sign-in page and hand focus to it.
void finishControllerSetup(std::shared_ptr<SessionState> state, ICoreWebView2Controller* controller) {
    if(!state || !controller || !state->webview || !state->hwnd) {
        return;
    }
    EventRegistrationToken token;
    state->webview->add_NavigationStarting(new NavigationStartingHandler(state), &token);
    state->webview->add_NewWindowRequested(new NewWindowRequestedHandler(state), &token);
    state->webview->add_WindowCloseRequested(new WindowCloseRequestedHandler(state), &token);
    state->webview->add_DocumentTitleChanged(new DocumentTitleChangedHandler(state), &token);

    // Newer runtimes report an address with a custom scheme separately from
    // the navigation itself.  The handler is optional: on an older runtime
    // the query simply fails and the navigation handler above stays in charge.
    ICoreWebView2_18* webview18 = nullptr;
    if(SUCCEEDED(state->webview->QueryInterface(IID_ICoreWebView2_18, reinterpret_cast<void**> (&webview18))) &&
       webview18) {
        webview18->add_LaunchingExternalUriScheme(new LaunchingExternalUriSchemeHandler(state), &token);
        webview18->Release();
    }

    // Present the window as Microsoft Edge.  The sign-in pages refuse to run
    // on a plain embedded webview (they answer with a block page); a full
    // Edge UA lets the normal sign-in form render.  Done before Navigate so
    // the very first request carries it.
    ICoreWebView2Settings* settings = nullptr;
    if(SUCCEEDED(state->webview->get_Settings(&settings)) && settings) {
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
        char temp[MAX_PATH];
        if(GetTempPathA(MAX_PATH, temp) > 0) {
            directory = temp;
        } else {
            directory = ".";
        }
    }
    if(!directory.empty() && directory.back() != '/' && directory.back() != '\\') {
        directory += '/';
    }
    directory += "xal/webview2";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if(error) {
        Log::warn("XalWebViewEmbed", "could not create the WebView2 data folder %s (%s), using the default",
                  directory.c_str(), error.message().c_str());
        return std::wstring();
    }
    return toWide(directory);
}

void runSignInSession(std::shared_ptr<SessionState> state, std::promise<std::string> done) {
    HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool comInitialized = SUCCEEDED(initialized);
    if(!comInitialized && initialized != RPC_E_CHANGED_MODE) {
        Log::error("XalWebViewEmbed", "CoInitializeEx failed: 0x%08lx", (unsigned long) initialized);
        state->failed = true;
        done.set_value(std::string());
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
        done.set_value(std::string());
        return;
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
        done.set_value(std::string());
        return;
    }

    ShowWindow(state->hwnd, SW_SHOW);
    UpdateWindow(state->hwnd);
    SetForegroundWindow(state->hwnd);
    SetFocus(state->hwnd);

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
        created = loader.create(nullptr, profileFolder.c_str(), nullptr, new EnvironmentCompletedHandler(state));
    }
    if(FAILED(created)) {
        Log::error("XalWebViewEmbed", "CreateCoreWebView2EnvironmentWithOptions failed: 0x%08lx",
                   (unsigned long) created);
        state->failed = true;
        state->finished = true;
    }

    MSG message;
    while(!state->finished) {
        int result = GetMessageW(&message, nullptr, 0, 0);
        if(result <= 0) {
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if(state->hwnd && IsWindow(state->hwnd)) {
        DestroyWindow(state->hwnd);
    }

    // Tear down in dependency order; every handler is released with the
    // webview, and no more callbacks arrive once the last message was
    // dispatched.
    if(state->webview) {
        state->webview->Release();
        state->webview = nullptr;
    }
    if(state->controller) {
        state->controller->Close();
        state->controller->Release();
        state->controller = nullptr;
    }
    if(state->environment) {
        state->environment->Release();
        state->environment = nullptr;
    }
    if(classRegistered) {
        UnregisterClassW(kClassName, instance);
    }
    if(comInitialized) {
        CoUninitialize();
    }

    done.set_value(state->accepted ? state->result : std::string());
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

    if(state->accepted) {
        Log::info("XalWebViewEmbed", "the redirect URL was accepted (%zu chars)", result.size());
        return result;
    }

    // The embedded window did not return a redirect.  Without a way out the
    // sign-in would end here, so the system-browser flow takes over - that is
    // the flow that worked before the sign-in page was embedded, and it is
    // the one the user can always finish.
    if(state->failed) {
        Log::warn("XalWebViewEmbed", "the embedded sign-in could not start - falling back to the system browser flow");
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
        Log::warn("XalWebViewEmbed", "the embedded sign-in ended without a redirect URL - falling back to the "
                                     "system browser flow");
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

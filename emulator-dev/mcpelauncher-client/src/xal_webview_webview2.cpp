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
    bool failed = false;     // WebView2 could not be created
    bool finished = false;   // the message loop should exit
};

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
        if(!isAcceptableUrl(address, state->endPrefix)) {
            return S_OK;
        }
        args->put_Cancel(TRUE);
        state->result = normalizeUrl(address, state->endPrefix);
        state->accepted = true;
        state->finished = true;
        Log::info("XalWebViewEmbed", "the sign-in returned a redirect URL (%zu chars), closing the window",
                  state->result.size());
        if(state->hwnd) {
            DestroyWindow(state->hwnd);
        }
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
        Log::info("XalWebViewEmbed", "a pop-up was redirected into the sign-in window: %.90s", address.c_str());
        state->webview->Navigate(toWide(address).c_str());
        return S_OK;
    }
};
EMBED_HANDLER_IID(ICoreWebView2NewWindowRequestedEventHandler)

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
    if(!runtimeAvailable()) {
        Log::warn("XalWebViewEmbed", "the WebView2 runtime is not installed - using the system browser flow");
#if defined(XAL_WEBVIEW_USE_WIN32)
        XalWebViewWindows fallback;
        return fallback.show(std::move(starturl), std::move(endurlprefix));
#else
        return std::string();
#endif
    }

    Log::info("XalWebViewEmbed", "opening the sign-in page inside the app (redirect prefix: %s)", endurlprefix.c_str());

    auto state = std::make_shared<SessionState>();
    state->startUrl = std::move(starturl);
    state->endPrefix = std::move(endurlprefix);

    std::promise<std::string> done;
    std::future<std::string> finished = done.get_future();
    std::thread worker(runSignInSession, state, std::move(done));

    // Blocks the calling (game) thread exactly like the system-browser dialog
    // did; the sign-in itself runs on its own thread with a private message
    // loop, so the game window's messages stay queued.
    std::string result = finished.get();
    worker.join();

    if(result.empty() && state->failed) {
        Log::warn("XalWebViewEmbed", "the embedded sign-in could not start - falling back to the system browser flow");
#if defined(XAL_WEBVIEW_USE_WIN32)
        XalWebViewWindows fallback;
        return fallback.show(std::move(starturl), std::move(endurlprefix));
#endif
    }
    if(state->accepted) {
        Log::info("XalWebViewEmbed", "the redirect URL was accepted (%zu chars)", result.size());
    } else if(state->cancelled) {
        Log::warn("XalWebViewEmbed", "the embedded sign-in window was closed without a redirect URL");
    }
    return result;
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

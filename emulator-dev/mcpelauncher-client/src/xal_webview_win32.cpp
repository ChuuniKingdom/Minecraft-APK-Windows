#include "xal_webview_win32.h"

#ifdef _WIN32

#include <windows.h>
#include <shellapi.h>

#include <log.h>

#include <cstdio>
#include <string>

namespace {

// ---------------------------------------------------------------------------
// Small string helpers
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

// Removes whitespace and the quoting characters that browsers and shells add
// when a URL is copied.
std::string trimUrl(const std::string& in) {
    size_t begin = 0;
    size_t end = in.size();
    auto isJunk = [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '"' || c == '\'' || c == '<' || c == '>' ||
               c == '\0';
    };
    while(begin < end && isJunk(in[begin])) {
        begin++;
    }
    while(end > begin && isJunk(in[end - 1])) {
        end--;
    }
    return in.substr(begin, end - begin);
}

// ---------------------------------------------------------------------------
// Dialog state
// ---------------------------------------------------------------------------

constexpr wchar_t kClassName[] = L"XalWebViewWindowsDialog";
constexpr UINT_PTR kClipboardTimer = 1;

constexpr int kIdPaste = 1001;
constexpr int kIdOk = 1002;
constexpr int kIdCancel = 1003;

constexpr int kDialogWidth = 700;
constexpr int kDialogHeight = 300;

struct DialogState {
    std::wstring prefix;
    HWND edit = nullptr;
    HWND status = nullptr;
    bool accepted = false;
    bool cancelled = false;
    bool finished = false;
    // The accepted URL is stored here before the window is destroyed, because
    // the edit control cannot be read after its parent window is gone.
    std::string result;
};

void setStatus(DialogState* state, const wchar_t* text) {
    if(state && state->status) {
        SetWindowTextW(state->status, text);
    }
}

std::wstring readEditText(HWND edit) {
    if(!edit) {
        return std::wstring();
    }
    int length = GetWindowTextLengthW(edit);
    if(length <= 0) {
        return std::wstring();
    }
    std::wstring text((size_t) length + 1, L'\0');
    GetWindowTextW(edit, &text[0], length + 1);
    text.resize((size_t) length);
    return text;
}

// Reads CF_UNICODETEXT from the clipboard. Returns an empty string when the
// clipboard holds no text or is locked by another process.
std::string readClipboardText() {
    for(int attempt = 0; attempt < 5; attempt++) {
        if(!OpenClipboard(nullptr)) {
            Sleep(20);
            continue;
        }
        HANDLE handle = GetClipboardData(CF_UNICODETEXT);
        if(!handle) {
            CloseClipboard();
            return std::string();
        }
        const wchar_t* data = (const wchar_t*) GlobalLock(handle);
        std::wstring text = data ? std::wstring(data) : std::wstring();
        if(data) {
            GlobalUnlock(handle);
        }
        CloseClipboard();
        return fromWide(text);
    }
    return std::string();
}

LRESULT CALLBACK dialogProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    DialogState* state = (DialogState*) GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch(message) {
        case WM_CREATE: {
            CREATESTRUCTW* create = (CREATESTRUCTW*) lparam;
            state = (DialogState*) create->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR) state);
            if(!state) {
                return -1;
            }
            // The default GUI font is used on purpose: setting a font would
            // pull in gdi32, which the client does not link today.
            auto makeControl = [&](const wchar_t* type, const wchar_t* text, DWORD style, int x, int y, int w, int h,
                                   int id) -> HWND {
                return CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, hwnd,
                                       (HMENU) (intptr_t) id, GetModuleHandleW(nullptr), nullptr);
            };

            const wchar_t* instructions =
                    L"A Microsoft sign-in page was opened in your default browser.\r\n"
                    L"Finish the sign-in there. The browser will end up on a page whose address starts with:\r\n"
                    L"%s\r\n"
                    L"Copy that address (Ctrl+C in the browser) and paste it below (Ctrl+V).";
            std::wstring instructionText = instructions;
            size_t prefixPos = instructionText.find(L"%s");
            if(prefixPos != std::wstring::npos) {
                instructionText.replace(prefixPos, 2, state->prefix);
            }
            // The instruction text needs four lines; the label is given enough
            // room for them, otherwise the last line is clipped by the edit
            // control below it.
            HWND label = makeControl(L"STATIC", instructionText.c_str(), 0, 16, 10, kDialogWidth - 32, 78, 0);
            (void) label;

            state->edit = makeControl(L"EDIT", L"", ES_AUTOHSCROLL, 16, 92, kDialogWidth - 32, 26, 0);

            state->status = makeControl(L"STATIC", L"Waiting for the final URL...", 0, 16, 126, kDialogWidth - 32, 30, 0);

            makeControl(L"BUTTON", L"Paste from clipboard", BS_PUSHBUTTON, 16, 160, 180, 30, kIdPaste);
            makeControl(L"BUTTON", L"OK", BS_DEFPUSHBUTTON, kDialogWidth - 250, 160, 110, 30, kIdOk);
            makeControl(L"BUTTON", L"Cancel", BS_PUSHBUTTON, kDialogWidth - 130, 160, 110, 30, kIdCancel);

            SetTimer(hwnd, kClipboardTimer, 500, nullptr);
            SetFocus(state->edit);
            return 0;
        }
        case WM_COMMAND: {
            if(!state) {
                break;
            }
            int id = LOWORD(wparam);
            if(id == kIdCancel) {
                state->cancelled = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if(id == kIdPaste) {
                std::string text = trimUrl(readClipboardText());
                if(text.empty()) {
                    setStatus(state, L"The clipboard does not contain any text.");
                    return 0;
                }
                SetWindowTextW(state->edit, toWide(text).c_str());
                setStatus(state, XalWebViewWindows::isAcceptableUrl(text, fromWide(state->prefix))
                                          ? L"URL pasted from the clipboard. Press OK to continue."
                                          : L"Pasted text does not look like the expected URL. Paste the full address.");
                return 0;
            }
            if(id == kIdOk) {
                std::string text = trimUrl(fromWide(readEditText(state->edit)));
                if(text.empty()) {
                    setStatus(state, L"Please paste the final URL first.");
                    return 0;
                }
                if(!XalWebViewWindows::isAcceptableUrl(text, fromWide(state->prefix))) {
                    setStatus(state, L"This URL does not match the expected address. Copy the address bar of the "
                                     L"browser after the sign-in finished.");
                    return 0;
                }
                state->result = text;
                state->accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }
        case WM_TIMER: {
            if(state && wparam == kClipboardTimer) {
                std::string text = trimUrl(readClipboardText());
                if(!text.empty() && XalWebViewWindows::isAcceptableUrl(text, fromWide(state->prefix))) {
                    std::wstring current = readEditText(state->edit);
                    if(current.empty()) {
                        SetWindowTextW(state->edit, toWide(text).c_str());
                        setStatus(state, L"Final URL detected on the clipboard. Press OK to continue.");
                    }
                }
            }
            break;
        }
        case WM_CLOSE: {
            if(state) {
                state->cancelled = true;
            }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY: {
            KillTimer(hwnd, kClipboardTimer);
            // Do not call PostQuitMessage here: show() may run on the game's
            // main thread, and a thread-wide WM_QUIT would terminate the
            // game's own message loop when this dialog closes.
            state->finished = true;
            return 0;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace

bool XalWebViewWindows::isAcceptableUrl(const std::string& url, const std::string& prefix) {
    if(url.empty()) {
        return false;
    }
    if(prefix.empty()) {
        return true;
    }
    return url.find(prefix) != std::string::npos;
}

std::string XalWebViewWindows::normalizeUrl(const std::string& url, const std::string& prefix) {
    std::string trimmed = trimUrl(url);
    size_t prefixPos = trimmed.find(prefix);
    if(prefixPos != std::string::npos && prefixPos > 0) {
        trimmed = trimmed.substr(prefixPos);
    }
    return trimmed;
}

bool XalWebViewWindows::openInDefaultBrowser(const std::string& url) {
    if(url.empty()) {
        return false;
    }
    std::wstring wide = toWide(url);
    HINSTANCE result = ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR) result > 32;
}

std::string XalWebViewWindows::show(std::string starturl, std::string endurlprefix) {
    // The sign-in URL carries the OAuth parameters of the authorize request
    // (client id, code challenge, redirect uri).  They are not secrets, but
    // the URL is long, so only its head is printed.
    Log::info("XalWebViewWin32", "opening the sign-in page in the default browser: %s%s",
              starturl.substr(0, 120).c_str(), starturl.size() > 120 ? "..." : "");
    Log::info("XalWebViewWin32", "waiting for a redirect URL that starts with: %s", endurlprefix.c_str());

    if(!openInDefaultBrowser(starturl)) {
        MessageBoxW(nullptr, L"The sign-in page could not be opened in a browser.", L"Microsoft sign-in",
                    MB_OK | MB_ICONERROR);
        Log::error("XalWebViewWin32", "the default browser refused the sign-in URL");
        return std::string();
    }

    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = dialogProc;
    windowClass.hInstance = instance;
    // IDC_ARROW / OCR_NORMAL is 32512. The symbolic names are only visible
    // in the ANSI headers of some SDK versions, so the value is used directly.
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.hbrBackground = (HBRUSH) (COLOR_BTNFACE + 1);
    windowClass.lpszClassName = kClassName;
    if(RegisterClassW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return std::string();
    }

    DialogState state;
    state.prefix = toWide(endurlprefix);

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
    int x = workArea.left + (workWidth - kDialogWidth) / 2;
    int y = workArea.top + (workHeight - kDialogHeight) / 2;

    RECT rect = {0, 0, kDialogWidth, kDialogHeight};
    AdjustWindowRect(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, 0);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, kClassName, L"Microsoft sign-in",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, x, y,
                                rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, instance, &state);
    if(!hwnd) {
        return std::string();
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(state.edit);

    MSG message;
    while(!state.finished) {
        // Only the dialog's own messages are fetched here. When the sign-in
        // runs on the game's main thread, the game window keeps its messages
        // queued and resumes as soon as the dialog closes.
        BOOL result = GetMessageW(&message, hwnd, 0, 0);
        if(result <= 0) {
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if(!state.accepted) {
        Log::warn("XalWebViewWin32", "the sign-in dialog was closed without a redirect URL");
        return std::string();
    }
    std::string normalized = normalizeUrl(state.result, endurlprefix);
    Log::info("XalWebViewWin32", "the redirect URL was accepted (%zu chars)", normalized.size());
    return normalized;
}

#else  // !_WIN32

#include <cctype>
#include <cstdio>

bool XalWebViewWindows::isAcceptableUrl(const std::string& url, const std::string& prefix) {
    if(url.empty()) {
        return false;
    }
    if(prefix.empty()) {
        return true;
    }
    return url.find(prefix) != std::string::npos;
}

std::string XalWebViewWindows::normalizeUrl(const std::string& url, const std::string& prefix) {
    size_t begin = 0;
    size_t end = url.size();
    while(begin < end && isspace((unsigned char) url[begin])) {
        begin++;
    }
    while(end > begin && isspace((unsigned char) url[end - 1])) {
        end--;
    }
    std::string trimmed = url.substr(begin, end - begin);
    size_t prefixPos = trimmed.find(prefix);
    if(prefixPos != std::string::npos && prefixPos > 0) {
        trimmed = trimmed.substr(prefixPos);
    }
    return trimmed;
}

bool XalWebViewWindows::openInDefaultBrowser(const std::string& url) {
    (void) url;
    return false;
}

std::string XalWebViewWindows::show(std::string starturl, std::string endurlprefix) {
    (void) starturl;
    (void) endurlprefix;
    fprintf(stderr, "XalWebViewWindows is only available on Windows\n");
    return std::string();
}

#endif  // _WIN32
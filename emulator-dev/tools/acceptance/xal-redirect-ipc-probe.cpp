// Diagnostic for the Windows sign-in continuation path.
//
// Question this probe answers: can a second process (the instance a browser
// starts through a registered ms-xal-*:// protocol handler) hand the final
// redirect URL to the EDIT control of the sign-in dialog, which belongs to the
// already running client?
//
// Why it matters: the guest asks the host to wait for a redirect that starts
// with a custom scheme (measured: ms-xal-0000000048183522://auth).  Android
// receives that scheme through the game's intent filter, Windows has no such
// handler unless one is registered, so the URL never reaches the client.
//
// Measured facts (Windows 11 x64, 2026-12-03):
//   * GetWindowTextW / SetWindowTextW on an EDIT of another process do not
//     work (the read returns the old text, the write is ignored).
//   * SendMessage(WM_SETTEXT) DOES reach the control, but blocks forever when
//     the owner does not pump messages - use SendMessageTimeoutW.
//   * The sign-in dialog pumps with GetMessageW(&msg, hwnd=dialog, 0, 0),
//     which also delivers the messages of its child controls.
//
// Build and run (MSYS2 CLANG64):
//   clang++ -std=c++17 -O1 -include vector -o xal-redirect-ipc-probe.exe xal-redirect-ipc-probe.cpp
//   ./xal-redirect-ipc-probe.exe host
//
// The host role creates a window with an EDIT child, pumps messages the way the
// dialog does and spawns the sender role; the sender role uses
// SendMessageTimeoutW.  Exit code 0 means the cross process write reached the
// control.

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const wchar_t kClass[] = L"IpcProbeHost";

static LRESULT CALLBACK hostProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if(msg == WM_CREATE) {
        CreateWindowExW(0, L"EDIT", L"initial", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                        10, 10, 300, 24, hwnd, (HMENU) 100, GetModuleHandleW(nullptr), nullptr);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int runSender(const char* hwndText, const char* value) {
    HWND edit = (HWND) (uintptr_t) _strtoui64(hwndText, nullptr, 0);
    if(!edit || !IsWindow(edit)) {
        printf("SEND: no such window %s\n", hwndText);
        return 2;
    }
    int length = GetWindowTextLengthW(edit);
    printf("SEND: GetWindowTextLengthW before = %d\n", length);

    std::wstring wide(value, value + strlen(value));
    DWORD_PTR result = 0;
    // SMTO_ABORTIFHUNG: do not wait for an owner that stopped pumping.
    LRESULT ok = SendMessageTimeoutW(edit, WM_SETTEXT, 0, (LPARAM) wide.c_str(),
                                      SMTO_ABORTIFHUNG | SMTO_BLOCK, 3000, &result);
    if(ok == 0) {
        printf("SEND: SendMessageTimeoutW(WM_SETTEXT) TIMED OUT (err=%lu)\n", GetLastError());
        printf("SEND: a plain SendMessage would have blocked forever here\n");
        return 3;
    }
    printf("SEND: SendMessageTimeoutW(WM_SETTEXT) returned %lld\n", (long long) ok);

    // Read back through GetWindowTextW, which is documented not to work for
    // controls of another process.
    wchar_t buffer[512];
    buffer[0] = 0;
    int got = GetWindowTextW(edit, buffer, 512);
    printf("SEND: GetWindowTextW after = %d chars\n", got);
    return 0;
}

int main(int argc, char** argv) {
    if(argc >= 2 && strcmp(argv[1], "send") == 0) {
        return runSender(argc >= 3 ? argv[2] : "0", argc >= 4 ? argv[3] : "world");
    }

    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = hostProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = kClass;
    RegisterClassW(&windowClass);

    HWND host = CreateWindowExW(0, kClass, L"probe", WS_OVERLAPPEDWINDOW, 100, 100, 400, 200,
                                nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HWND edit = GetDlgItem(host, 100);
    printf("HOST_EDIT_HWND=%llu\n", (unsigned long long) (uintptr_t) edit);

    std::string command = std::string("\"") + argv[0] + "\" send " + std::to_string((uintptr_t) edit) +
                          " world-from-the-browser";
    printf("HOST: running %s\n", command.c_str());

    STARTUPINFOA startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    std::vector<char> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back('\0');
    if(!CreateProcessA(nullptr, commandBuffer.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                       &startup, &process)) {
        printf("HOST: CreateProcess failed (%lu)\n", GetLastError());
        return 4;
    }

    DWORD deadline = GetTickCount() + 15000;
    MSG message;
    BOOL finished = FALSE;
    while(GetTickCount() < deadline) {
        // The same shape as the sign-in dialog: only this window's messages.
        while(PeekMessageW(&message, host, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if(WaitForSingleObject(process.hProcess, 0) == WAIT_OBJECT_0) {
            finished = TRUE;
            break;
        }
        Sleep(20);
    }
    if(!finished) {
        printf("HOST: the sender did not finish in time\n");
        TerminateProcess(process.hProcess, 1);
    }
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);

    wchar_t buffer[512];
    buffer[0] = 0;
    GetWindowTextW(edit, buffer, 512);
    printf("HOST_SEES=[%ls]\n", buffer);
    if(wcscmp(buffer, L"world-from-the-browser") == 0) {
        printf("RESULT: cross-process WM_SETTEXT REACHED the edit control\n");
        return 0;
    }
    printf("RESULT: cross-process WM_SETTEXT did NOT reach the edit control\n");
    return 1;
}

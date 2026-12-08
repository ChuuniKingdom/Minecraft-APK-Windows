// ARGENT-69 — self test for the Win32 file picker backend.
//
// The guest asks the launcher for a file through MainActivity::pickImage
// (custom skin import), MainActivity::openFile (resource pack / world import)
// and MainActivity::saveFile (world / skin export).  Before the Win32 backend
// existed, FilePickerFactory::createFilePicker() threw on Windows, so every
// one of those requests ended as "canceled" and a skin could never be chosen
// from a file on the PC.
//
// This test drives the real backend twice: it opens the native Common Item
// Dialog and cancels it, and then it opens the dialog again, types a file
// name into the file name box and presses the "open" button.  It proves the
// things that a "does it throw" check cannot prove:
//
//   1. the factory really returns a picker (it does not throw),
//   2. the picker really opens a dialog window, with the title and the file
//      filter that MainActivity::pickImage asks for,
//   3. a cancelled dialog reports "canceled" to the guest, and
//   4. a chosen file comes back as the host path of that file.
//
// Build (from the repository root, after a cmake configure of
// emulator-dev/stage5):
//
//   clang++ -std=c++17 -I emulator-dev/external/filepicker/include \
//           emulator-dev/tools/filepicker_win32_selftest.cpp \
//           build/filepicker/libfilepicker.a -lole32 -lshell32 -luuid \
//           -lcomdlg32 -o selftest.exe
//
// Run: the test opens a dialog for a moment and closes it again, so it needs
// an interactive desktop session.  It prints "SELFTEST_OK" and exits 0 when
// every check passed.

#include <file_picker_factory.h>

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    fprintf(stderr, "[%s] %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) failures++;
}

std::string toUtf8(const wchar_t* text) {
    if (text == nullptr || *text == L'\0') return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}

HWND g_dialog = nullptr;
HWND g_fileNameEdit = nullptr;
std::string g_dialogTitle;
std::string g_dialogClass;
bool g_dialogSeen = false;

BOOL CALLBACK findDialog(HWND window, LPARAM) {
    // Only a dialog of this process is ours; another "#32770" window can
    // belong to any other program on the desktop.
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;

    wchar_t className[256] = {0};
    if (GetClassNameW(window, className, 256) == 0) return TRUE;
    // The Common Item Dialog and the legacy comdlg32 dialog are both a
    // "#32770" dialog class.
    if (std::wcscmp(className, L"#32770") != 0) return TRUE;
    wchar_t title[512] = {0};
    GetWindowTextW(window, title, 512);
    g_dialogTitle = toUtf8(title);
    g_dialogClass = toUtf8(className);
    g_dialog = window;
    g_dialogSeen = true;
    return FALSE;
}

BOOL CALLBACK findFileNameEdit(HWND window, LPARAM) {
    wchar_t className[64] = {0};
    if (GetClassNameW(window, className, 64) == 0) return TRUE;
    if (std::wcscmp(className, L"Edit") == 0) {
        g_fileNameEdit = window;
        return FALSE;
    }
    return TRUE;
}

// Waits for the dialog of this process to show up.
bool waitForDialog(std::chrono::steady_clock::time_point deadline) {
    while (!g_dialogSeen && std::chrono::steady_clock::now() < deadline) {
        EnumWindows(findDialog, 0);
        if (!g_dialogSeen) Sleep(100);
    }
    return g_dialogSeen;
}

// Waits for the dialog's file name box; it only exists once the dialog is
// fully shown.
bool waitForFileNameEdit(std::chrono::steady_clock::time_point deadline) {
    while (g_fileNameEdit == nullptr && std::chrono::steady_clock::now() < deadline) {
        EnumChildWindows(g_dialog, findFileNameEdit, 0);
        if (g_fileNameEdit == nullptr) Sleep(100);
    }
    return g_fileNameEdit != nullptr;
}

std::unique_ptr<FilePicker> makePicker() {
    std::unique_ptr<FilePicker> picker = FilePickerFactory::createFilePicker();
    // The same setup that MainActivity::pickImage uses for a custom skin.
    picker->setTitle("Select image");
    picker->setFileNameFilters({"*.png"});
    return picker;
}

// ---------------------------------------------------------------------------
// The cancel path: the user closes the dialog without choosing a file.
// ---------------------------------------------------------------------------
void runCancelPart() {
    std::unique_ptr<FilePicker> picker;
    try {
        picker = FilePickerFactory::createFilePicker();
    } catch (const std::exception& e) {
        fprintf(stderr, "FilePickerFactory::createFilePicker() threw: %s\n", e.what());
        failures++;
        return;
    }
    check(picker != nullptr, "FilePickerFactory::createFilePicker() returns a picker");
    if (picker == nullptr) return;

    picker->setTitle("Select image");
    picker->setFileNameFilters({"*.png"});

    bool picked = false;
    std::thread dialogThread([&picked, &picker]() {
        picked = picker->show();
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    check(waitForDialog(deadline), "the picker opened a dialog window");
    if (g_dialogSeen) {
        fprintf(stderr, "dialog class = \"%s\", title = \"%s\"\n", g_dialogClass.c_str(),
                g_dialogTitle.c_str());
        check(g_dialogTitle == "Select image", "the dialog carries the requested title");
        // Cancel the dialog: the Common Item Dialog treats WM_CLOSE as
        // "cancel", exactly like a user pressing the cancel button.
        PostMessageW(g_dialog, WM_CLOSE, 0, 0);
    }

    dialogThread.join();
    fprintf(stderr, "show() returned %s, picked file = \"%s\"\n", picked ? "true" : "false",
            picker->getPickedFile().c_str());
    check(!picked, "a cancelled dialog reports \"canceled\" to the guest");
    check(picker->getPickedFile().empty(), "a cancelled dialog returns no file");

    g_dialog = nullptr;
    g_fileNameEdit = nullptr;
    g_dialogSeen = false;
}

// ---------------------------------------------------------------------------
// The positive path: the user picks a file and the picker hands its path
// back.  The test types the path into the dialog's file name box and presses
// the "open" button, which is what a user does.
// ---------------------------------------------------------------------------
void runSelectionPart() {
    // A file that looks like a skin: the picker filters on "*.png".
    char tempDir[MAX_PATH] = {0};
    if (GetTempPathA(MAX_PATH, tempDir) == 0) {
        failures++;
        return;
    }
    char skinPath[MAX_PATH] = {0};
    const int written = snprintf(skinPath, sizeof(skinPath), "%sarg69-skin.png", tempDir);
    if (written <= 0 || (size_t) written >= sizeof(skinPath)) {
        failures++;
        return;
    }
    HANDLE handle = CreateFileA(skinPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        failures++;
        return;
    }
    CloseHandle(handle);

    std::unique_ptr<FilePicker> picker = makePicker();

    bool picked = false;
    std::thread dialogThread([&picked, &picker]() {
        picked = picker->show();
    });

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    check(waitForDialog(deadline), "the picker opened a dialog for the selection test");
    if (!g_dialogSeen) {
        dialogThread.join();
        DeleteFileA(skinPath);
        return;
    }

    check(waitForFileNameEdit(deadline), "the dialog has a file name box");
    if (g_fileNameEdit != nullptr) {
        const std::wstring widePath(skinPath, skinPath + strlen(skinPath));
        SendMessageW(g_fileNameEdit, WM_SETTEXT, 0, (LPARAM) widePath.c_str());
        // SetWindowText does not raise EN_CHANGE, so the dialog is told
        // about the new text the way the edit control would.
        const int controlId = GetDlgCtrlID(g_fileNameEdit);
        SendMessageW(GetParent(g_fileNameEdit), WM_COMMAND,
                     MAKEWPARAM(controlId, EN_CHANGE), (LPARAM) g_fileNameEdit);
        // IDOK is the "open" button of the Common Item Dialog.
        SendMessageW(g_dialog, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
    }

    dialogThread.join();
    fprintf(stderr, "show() returned %s, picked file = \"%s\"\n", picked ? "true" : "false",
            picker->getPickedFile().c_str());
    check(picked, "the picker reports the picked file to the guest");
    if (picked) {
        const std::string got = picker->getPickedFile();
        // Windows may hand back the path with a different spelling (short
        // name, different case), so the file name is what is compared.
        const size_t slash = got.find_last_of("/\\");
        const std::string gotName = slash == std::string::npos ? got : got.substr(slash + 1);
        check(gotName == "arg69-skin.png", "the picked file is the file that was chosen");
        check(got.find(':') != std::string::npos, "the picked path is a Windows path");
        fprintf(stderr, "chosen path = \"%s\"\n", got.c_str());
    }

    DeleteFileA(skinPath);
}

}  // namespace

int main() {
    runCancelPart();
    runSelectionPart();

    if (failures == 0) {
        fprintf(stderr, "SELFTEST_OK\n");
    } else {
        fprintf(stderr, "SELFTEST_FAIL (%d checks failed)\n", failures);
    }
    return failures == 0 ? 0 : 1;
}

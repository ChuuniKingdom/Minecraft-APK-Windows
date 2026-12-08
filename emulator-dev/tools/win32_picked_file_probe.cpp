// ARGENT-69 — proof that a file the user picked on the PC is readable by the
// guest.
//
// The guest asks the launcher for a file through MainActivity::pickImage
// (custom skin import), MainActivity::openFile (resource pack / world import)
// and MainActivity::saveFile (world / skin export).  The launcher answers with
// the host path of the picked file ("C:\Users\me\skin.png"), and the guest
// opens that path as it is.
//
// Two things have to hold for that to work on Windows:
//
//   1. the guest's path rewriting must not touch a path that already is a
//      Windows path.  The rewrite table has an entry for "." (a relative path
//      is relative to the game's assets), and a drive-letter path does not
//      start with '/', so without the check the path became
//      "<assets>C:\Users\me\skin.png" and the open failed.
//
//   2. the shim's file entry points must be able to open such a path.
//
// This probe calls the very same shim entry points the guest's PLT binds to
// (__open_2) with the very same rewrite table the client installs, and then
// opens a real file at a real Windows absolute path.
//
// IMPORTANT (ABI): every shim entry point is compiled with
// __attribute__((sysv_abi)) (libc-shim/win32/abi.h) because the guest is an
// Android x86_64 ELF.  Such a function takes its arguments in the System V
// registers (rdi, rsi, rdx, rcx), NOT in the Windows registers (rcx, rdx, r8,
// r9), so the function-pointer type below carries the sysv_abi attribute.
//
// Build (from the repository root, after a cmake configure of
// emulator-dev/stage5):
//
//   clang++ -std=c++17 -I emulator-dev/libc-shim/include \
//           -I emulator-dev/libc-shim/win32 \
//           emulator-dev/tools/win32_picked_file_probe.cpp \
//           build/libc-shim/liblibc-shim.a -lbcrypt -lws2_32 -lz -o probe.exe
//
// Run: the probe writes its own test file, so it needs a writable temporary
// directory; it prints "PROBE_OK" and exits 0 when every check passed.

#include <libc_shim.h>

#include "abi.h"
#include "path_rewrite.h"

#include <cstdio>
#include <cstring>
#include <cerrno>
#include <cstdint>
#include <string>
#include <fcntl.h>
#include <io.h>
#include <windows.h>

namespace {

using open2_fn = int (SHIM_SYSV*)(const char* path, int flags);
using open_fn = int (SHIM_SYSV*)(const char* path, int flags, int mode);
using read_chk_fn = intptr_t (SHIM_SYSV*)(int fd, void* buffer, size_t count, size_t buffer_size);
using write_fn = intptr_t (SHIM_SYSV*)(int fd, const void* buffer, size_t count);
using close_fn = int (SHIM_SYSV*)(int fd);

int failures = 0;

void check(bool condition, const char* what) {
    fprintf(stderr, "[%s] %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) failures++;
}

// The same entries the client installs (mcpelauncher-client/src/main.cpp).
void install_client_rewrite_table() {
    shim::rewrite_filesystem_access.push_back(
        {"/data/data/com.mojang.minecraftpe", "../data/"});
    shim::rewrite_filesystem_access.push_back({"/data/data", "../data/"});
    shim::rewrite_filesystem_access.push_back({".", "../assets/"});
    shim::rewrite_filesystem_access.push_back({"/proc", "../data/proc/"});
    shim::rewrite_filesystem_access.push_back({"/sys", "../data/sys/"});
}

}  // namespace

int main() {
    install_client_rewrite_table();

    // ---- 1. the rewrite table must leave Windows paths alone -------------
    const std::string drive_path = "C:\\Users\\me\\skin.png";
    const std::string forward_slash_path = "C:/Users/me/skin.png";
    const std::string unc_path = "\\\\server\\share\\skin.png";
    const std::string lowercase_drive_path = "d:\\skins\\me.png";

    check(shim::win32::rewrite_path(drive_path.c_str()) == drive_path,
          "rewrite_path keeps \"C:\\\\Users\\\\me\\\\skin.png\" unchanged");
    check(shim::win32::rewrite_path(forward_slash_path.c_str()) == forward_slash_path,
          "rewrite_path keeps \"C:/Users/me/skin.png\" unchanged");
    check(shim::win32::rewrite_path(unc_path.c_str()) == unc_path,
          "rewrite_path keeps the UNC path unchanged");
    check(shim::win32::rewrite_path(lowercase_drive_path.c_str()) == lowercase_drive_path,
          "rewrite_path keeps a lower-case drive path unchanged");

    // ---- 2. the guest paths must still be rewritten ----------------------
    check(shim::win32::rewrite_path("/data/data/com.mojang.minecraftpe/x") ==
              "../data//x",
          "rewrite_path still maps the guest data directory");
    check(shim::win32::rewrite_path("/proc/cpuinfo") == "../data/proc//cpuinfo",
          "rewrite_path still maps /proc");
    check(shim::win32::rewrite_path("assets/vanilla/x.png") == "../assets/assets/vanilla/x.png",
          "rewrite_path still maps a relative path onto the assets directory");

    // ---- 3. the shim must be able to open a picked file ------------------
    // Write a file with a known content, then open it through the guest's
    // own entry point with the Windows absolute path the picker returns.
    char tempDir[MAX_PATH] = {0};
    if (GetTempPathA(MAX_PATH, tempDir) == 0) {
        fprintf(stderr, "GetTempPathA failed, GetLastError = %lu\n", GetLastError());
        return 2;
    }
    char pickedPath[MAX_PATH] = {0};
    const int written = snprintf(pickedPath, sizeof(pickedPath), "%sarg69-picked-skin.png",
                                 tempDir);
    if (written <= 0 || (size_t) written >= sizeof(pickedPath)) {
        fprintf(stderr, "could not build the test path\n");
        return 2;
    }

    static const char kContent[] = "ARGENT-69 picked-file probe content\n";
    HANDLE handle = CreateFileA(pickedPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "CreateFileA(\"%s\") failed, GetLastError = %lu\n", pickedPath,
                GetLastError());
        return 2;
    }
    DWORD writtenBytes = 0;
    WriteFile(handle, kContent, (DWORD) (sizeof(kContent) - 1), &writtenBytes, nullptr);
    CloseHandle(handle);

    const auto symbols = shim::get_shimmed_symbols();
    open2_fn open_2 = nullptr;
    open_fn open_ = nullptr;
    read_chk_fn read_chk = nullptr;
    write_fn write_ = nullptr;
    close_fn close_ = nullptr;
    for (const auto& symbol : symbols) {
        if (std::strcmp(symbol.name, "__open_2") == 0) {
            open_2 = reinterpret_cast<open2_fn>(symbol.value);
        }
        if (std::strcmp(symbol.name, "open") == 0) {
            open_ = reinterpret_cast<open_fn>(symbol.value);
        }
        if (std::strcmp(symbol.name, "__read_chk") == 0) {
            read_chk = reinterpret_cast<read_chk_fn>(symbol.value);
        }
        if (std::strcmp(symbol.name, "write") == 0) {
            write_ = reinterpret_cast<write_fn>(symbol.value);
        }
        if (std::strcmp(symbol.name, "close") == 0) {
            close_ = reinterpret_cast<close_fn>(symbol.value);
        }
    }
    check(open_2 != nullptr, "the shim publishes __open_2");
    if (open_2 == nullptr) {
        fprintf(stderr, "PROBE_FAIL\n");
        return 1;
    }

    errno = 0;
    const int fd = open_2(pickedPath, 0);
    fprintf(stderr, "shim __open_2(\"%s\", 0) = %d, errno = %d (%s)\n", pickedPath, fd, errno,
            std::strerror(errno));
    check(fd >= 0, "the shim opens the picked file through the guest's entry point");

    if (fd >= 0) {
        char buffer[256] = {0};
        errno = 0;
        const intptr_t got = read_chk ? read_chk(fd, buffer, sizeof(buffer), sizeof(buffer)) : -1;
        fprintf(stderr, "shim __read_chk(%d, 0x100) = %lld, errno = %d (%s)\n", fd,
                static_cast<long long>(got), errno, std::strerror(errno));
        check(got == (intptr_t) (sizeof(kContent) - 1), "the read returns the whole file");
        check(std::strcmp(buffer, kContent) == 0, "the content is the file that was written");
        if (close_) close_(fd);
    }

    // ---- 4. the guest must be able to write at a Windows path ------------
    // The guest copies the picked skin into its own storage, and the export
    // path (saveFile) writes to the path the user picked.  Both need the
    // guest's create/write entry points to work on a Windows path.
    char writtenPath[MAX_PATH] = {0};
    const int writtenLen = snprintf(writtenPath, sizeof(writtenPath), "%sarg69-written.png",
                                    tempDir);
    if (writtenLen <= 0 || (size_t) writtenLen >= sizeof(writtenPath)) {
        fprintf(stderr, "could not build the write path\n");
        return 2;
    }
    DeleteFileA(writtenPath);

    // Android's O_WRONLY is 1 and O_CREAT is 0x40.  The create case goes
    // through the three argument "open"; "__open_2" is the fortified
    // read-only entry point and rejects O_CREAT on purpose.
    const int writeFlags = 1 | 0x40;
    errno = 0;
    const int writeFd = open_ ? open_(writtenPath, writeFlags, 0644) : -1;
    fprintf(stderr, "shim open(\"%s\", 0x%x, 0644) = %d, errno = %d (%s)\n", writtenPath,
            writeFlags, writeFd, errno, std::strerror(errno));
    check(writeFd >= 0, "the shim creates a file at a Windows path");
    if (writeFd >= 0) {
        errno = 0;
        const intptr_t put = write_ ? write_(writeFd, kContent, sizeof(kContent) - 1) : -1;
        fprintf(stderr, "shim write(%d, %zu bytes) = %lld, errno = %d (%s)\n", writeFd,
                sizeof(kContent) - 1, static_cast<long long>(put), errno, std::strerror(errno));
        check(put == (intptr_t) (sizeof(kContent) - 1), "the guest can write to a Windows path");
        if (close_) close_(writeFd);

        // Read the file back through the host to see what the guest wrote.
        HANDLE readBack = CreateFileA(writtenPath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(readBack != INVALID_HANDLE_VALUE, "the written file exists on the host");
        if (readBack != INVALID_HANDLE_VALUE) {
            char buffer[256] = {0};
            DWORD got = 0;
            ReadFile(readBack, buffer, sizeof(buffer) - 1, &got, nullptr);
            CloseHandle(readBack);
            check(got == sizeof(kContent) - 1 && std::strcmp(buffer, kContent) == 0,
                  "the file on the host holds what the guest wrote");
        }
    }

    DeleteFileA(pickedPath);
    DeleteFileA(writtenPath);

    if (failures == 0) {
        fprintf(stderr, "PROBE_OK\n");
        return 0;
    }
    fprintf(stderr, "PROBE_FAIL (%d checks failed)\n", failures);
    return 1;
}

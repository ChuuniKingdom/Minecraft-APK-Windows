// ARGENT-69 — proof that the file the user picked on the PC reaches the
// guest's own storage.
//
// The custom skin import goes through the file picker: the user picks
// "C:\Users\me\skin.png", the launcher hands the guest the path, and the
// guest asks the platform to move that file into its own storage:
//
//   MainActivity::copyToPickedFile(String)   the platform holds the file
//   MainActivity::copyFromPickedFile(String) the platform writes it out
//
// The port does not interpret the guest's Java code, so both natives are
// answered by the host (src/jni/main_activity.cpp).  They map the guest's
// path with the same rewrite table the guest's own file APIs use, so the
// guest's "/data/data/com.mojang.minecraftpe/files/custom.png" ends up in
// the data directory on the PC.
//
// When that was missing, the guest found an empty (or missing) file and
// answered "Please import a .png file of dimensions 64x64, 64x32, or
// 128x128" — the error the user reported for a perfectly good 64x64 skin.
//
// This probe checks the two helpers the natives use:
//   * a Windows path (the file the user picked) is passed through unchanged,
//   * a guest path (the file in the game's storage) is mapped into the data
//     directory,
//   * a copy into a guest path works byte for byte and creates the
//     directory that holds the destination.
//
// Build (from the repository root, after a cmake configure of emulator-dev):
//
//   clang++ -std=c++17 -I emulator-dev/libc-shim/include \
//           -I emulator-dev/libc-shim/win32 \
//           -I emulator-dev/file-util/include \
//           -I emulator-dev/logger/include \
//           emulator-dev/tools/picked_file_copy_probe.cpp \
//           emulator-dev/mcpelauncher-client/src/jni/picked_file.cpp \
//           build/libc-shim/liblibc-shim.a build/file-util/libfile-util.a \
//           build/logger/liblogger.a -lwinpthread -lbcrypt -lws2_32 -lz \
//           -o probe.exe
//
// Run: the probe writes into a temporary directory of its own; it prints
// "PROBE_OK" and exits 0 when every check passed.

#include <libc_shim.h>

// The header is included by its path: the directory of the client's JNI
// sources holds a "locale.h" of its own, which would shadow the <locale.h>
// of the C library when the directory is on the include path.
#include "../mcpelauncher-client/src/jni/picked_file.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <windows.h>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    fprintf(stderr, "[%s] %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition) failures++;
}

// The entries the client installs (mcpelauncher-client/src/main.cpp), with a
// data directory of its own so that the probe does not touch a real install.
std::string gDataDir;

void install_client_rewrite_table() {
    shim::rewrite_filesystem_access = {
        {"/data/data/com.mojang.minecraftpe", gDataDir + "/"},
        {"/data/data", gDataDir + "/"},
        {".", gDataDir + "/assets/"},
        {"/proc", gDataDir + "/proc/"},
        {"/sys", gDataDir + "/sys/"},
    };
}

// A minimal but real PNG: the 8 byte signature and an IHDR chunk that says
// 64x64.  The game validates the size of the file it reads, so the probe
// checks that the bytes survive the copy untouched.
std::string make_png_64x64() {
    static const unsigned char kHeader[] = {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,  // signature
        0x00, 0x00, 0x00, 0x0D,                          // IHDR length
        0x49, 0x48, 0x44, 0x52,                          // "IHDR"
        0x00, 0x00, 0x00, 0x40,                          // width  = 64
        0x00, 0x00, 0x00, 0x40,                          // height = 64
        0x08, 0x06, 0x00, 0x00, 0x00,                    // 8 bit RGBA
    };
    return std::string(reinterpret_cast<const char*>(kHeader), sizeof(kHeader));
}

bool read_file(const std::string& path, std::string& out) {
    // The path is UTF-8: the narrow stream APIs of Windows read it as the
    // ANSI code page, so a file whose name is not ASCII would not be found.
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in.is_open()) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

// The path of a file whose name is not ASCII: the launcher hands the guest
// UTF-8, and the narrow file APIs of Windows read a path as the ANSI code
// page, so such a file would not be found.
std::wstring to_wide(const std::string& utf8) {
    if (utf8.empty()) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), nullptr, 0);
    if (len <= 0) return std::wstring();
    std::wstring out;
    out.resize((size_t) len);
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), (int) utf8.size(), &out[0], len);
    return out;
}

bool write_file(const std::string& utf8Path, const std::string& data) {
    const auto wide = to_wide(utf8Path);
    HANDLE handle = CreateFileW(wide.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    WriteFile(handle, data.data(), (DWORD) data.size(), &written, nullptr);
    CloseHandle(handle);
    return written == data.size();
}

}  // namespace

int main() {
    char tempDir[MAX_PATH] = {0};
    if (GetTempPathA(MAX_PATH, tempDir) == 0) {
        fprintf(stderr, "GetTempPathA failed, GetLastError = %lu\n", GetLastError());
        return 2;
    }
    char dataDir[MAX_PATH] = {0};
    if (snprintf(dataDir, sizeof(dataDir), "%sarg69-picked-copy", tempDir) <= 0) {
        fprintf(stderr, "could not build the data directory path\n");
        return 2;
    }
    CreateDirectoryA(dataDir, nullptr);
    gDataDir = dataDir;

    install_client_rewrite_table();

    // ---- 1. the file the user picked is a Windows path -------------------
    const std::string picked = "C:\\Users\\me\\skin.png";
    const auto pickedHost = picked_file::guest_path_to_host_path(picked);
    check(pickedHost == picked, "the path of the picked file is passed through unchanged");
    fprintf(stderr, "     picked      -> %s\n", pickedHost.c_str());

    // ---- 2. the guest's own path is mapped into the data directory ------
    const std::string guest = "/data/data/com.mojang.minecraftpe/files/custom.png";
    const auto guestHost = picked_file::guest_path_to_host_path(guest);
    const std::string expected = gDataDir + "//files/custom.png";
    check(guestHost == expected, "the guest's own path is mapped into the data directory");
    fprintf(stderr, "     guest       -> %s\n", guestHost.c_str());

    // ---- 3. the copy brings the picked file into the guest's storage -----
    // Write the "picked" skin into a real file first.
    char pickedPath[MAX_PATH] = {0};
    if (snprintf(pickedPath, sizeof(pickedPath), "%sarg69-source-skin.png", tempDir) <= 0) {
        fprintf(stderr, "could not build the source path\n");
        return 2;
    }
    const auto png = make_png_64x64();
    {
        std::ofstream out(pickedPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            fprintf(stderr, "could not write the source file\n");
            return 2;
        }
        out.write(png.data(), (std::streamsize)png.size());
    }

    // The destination directory does not exist yet: a fresh install has no
    // "files" directory in the game's storage.
    const auto destination = picked_file::guest_path_to_host_path(guest);
    const bool copied = picked_file::copy_file_bytes(pickedPath, destination);
    check(copied, "the picked file is copied into the guest's storage");
    check(GetFileAttributesA(destination.c_str()) != INVALID_FILE_ATTRIBUTES,
          "the destination exists on the host");

    std::string readBack;
    check(read_file(destination, readBack), "the destination can be read back");
    check(readBack == png, "the destination holds exactly the bytes of the picked file");
    fprintf(stderr, "     copied      %zu bytes\n", readBack.size());

    // The size the game validates: 64x64.
    if (readBack.size() >= 24) {
        const auto width = (static_cast<unsigned char>(readBack[16]) << 24) |
                           (static_cast<unsigned char>(readBack[17]) << 16) |
                           (static_cast<unsigned char>(readBack[18]) << 8) |
                           static_cast<unsigned char>(readBack[19]);
        const auto height = (static_cast<unsigned char>(readBack[20]) << 24) |
                            (static_cast<unsigned char>(readBack[21]) << 16) |
                            (static_cast<unsigned char>(readBack[22]) << 8) |
                            static_cast<unsigned char>(readBack[23]);
        check(width == 64 && height == 64, "the copied file still says 64x64");
        fprintf(stderr, "     size        %ux%u\n", width, height);
    }

    // ---- 4. a copy of a file that does not exist fails cleanly -----------
    check(!picked_file::copy_file_bytes("C:\\does\\not\\exist.png", destination),
          "a copy of a missing source fails instead of writing something");

    DeleteFileA(pickedPath);
    DeleteFileA(destination.c_str());

    // ---- 5. a file whose name is not ASCII ------------------------------
    // The launcher hands the guest UTF-8.  The narrow file APIs of Windows
    // read a path as the ANSI code page, so a file in a directory whose name
    // is Japanese would not be found at all.
    const std::string japanese = std::string(gDataDir) + "/\u30b9\u30ad\u30f3\u30c6\u30b9\u30c8/skin.png";
    const std::string japaneseSource = std::string(gDataDir) + "/\u30b9\u30ad\u30f3.png";
    check(write_file(japaneseSource, png), "a file with a Japanese name can be written");
    check(picked_file::copy_file_bytes(japaneseSource, japanese),
          "a file with a Japanese name is copied into the guest's storage");
    std::string japaneseRead;
    check(read_file(japanese, japaneseRead) && japaneseRead == png,
          "the copy of the file with a Japanese name holds the same bytes");
    DeleteFileW(to_wide(japaneseSource).c_str());
    DeleteFileW(to_wide(japanese).c_str());

    if (failures == 0) {
        fprintf(stderr, "PROBE_OK\n");
        return 0;
    }
    fprintf(stderr, "PROBE_FAIL (%d checks failed)\n", failures);
    return 1;
}

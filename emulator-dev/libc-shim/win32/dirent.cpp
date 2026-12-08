// GAMMA (Stage 4): POSIX dirent over FindFirstFileW, in bionic layout.
// bionic struct dirent: d_ino u64, d_off i64, d_reclen u16, d_type u8,
// d_name[256] -> 280 bytes with padding; d_reclen is the padded size.
#include "abi.h"
#include "path_rewrite.h"

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <windows.h>
#include <io.h>

namespace shim::win32 {
namespace {

constexpr uint8_t kDtUnknown = 0;
constexpr uint8_t kDtFifo = 1;
constexpr uint8_t kDtChr = 2;
constexpr uint8_t kDtDir = 4;
constexpr uint8_t kDtBlk = 6;
constexpr uint8_t kDtReg = 8;
constexpr uint8_t kDtLnk = 10;
constexpr uint8_t kDtSock = 12;

struct bionic_dirent {
    uint64_t d_ino;
    int64_t d_off;
    uint16_t d_reclen;
    uint8_t d_type;
    char d_name[256];
};
static_assert(sizeof(bionic_dirent) == 280, "bionic dirent must be 280 bytes");

struct bionic_dir {
    HANDLE find;
    WIN32_FIND_DATAW data;
    bool first;   // FindFirstFileW already produced the first entry
    bool done;
    int64_t cookie;
    bionic_dirent current;
};

uint8_t type_of(const WIN32_FIND_DATAW& data) {
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return kDtDir;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) return kDtLnk;
    if (data.dwFileAttributes & (FILE_ATTRIBUTE_DEVICE)) return kDtChr;
    return kDtReg;
}

std::string utf8_of(const wchar_t* wide) {
    int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring wide_of(const char* utf8) {
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring out(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, out.data(), size);
    return out;
}

// A guest path first goes through the client's redirection table (see
// path_rewrite.h) and only then becomes a Windows path.
std::wstring path_wide(const char* path) {
    if (!path) return {};
    const std::string rewritten = rewrite_path(path);
    return wide_of(rewritten.c_str());
}

SHIM_SYSV void* api_opendir(const char* path) {
    if (!path) { errno = EINVAL; return nullptr; }
    std::wstring pattern = path_wide(path);
    if (pattern.empty()) { errno = ENOENT; return nullptr; }
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern += L'\\';
    pattern += L'*';
    auto* dir = static_cast<bionic_dir*>(std::calloc(1, sizeof(bionic_dir)));
    if (!dir) { errno = ENOMEM; return nullptr; }
    dir->find = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &dir->data,
                                 FindExSearchNameMatch, nullptr, 0);
    if (dir->find == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        std::free(dir);
        errno = error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? ENOENT : EACCES;
        return nullptr;
    }
    dir->first = true;
    dir->done = false;
    dir->cookie = 0;
    return dir;
}

SHIM_SYSV int api_closedir(void* handle) {
    auto* dir = static_cast<bionic_dir*>(handle);
    if (!dir || dir->find == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
    int result = FindClose(dir->find) ? 0 : -1;
    std::free(dir);
    return result;
}

SHIM_SYSV void* api_readdir(void* handle) {
    auto* dir = static_cast<bionic_dir*>(handle);
    if (!dir || dir->find == INVALID_HANDLE_VALUE) { errno = EBADF; return nullptr; }
    for (;;) {
        if (dir->done) {
            errno = 0; // end of stream, not an error
            return nullptr;
        }
        if (!dir->first) {
            if (!FindNextFileW(dir->find, &dir->data)) {
                if (GetLastError() == ERROR_NO_MORE_FILES) {
                    dir->done = true;
                    errno = 0;
                    return nullptr;
                }
                errno = EIO;
                return nullptr;
            }
        }
        dir->first = false;

        // Skip "." and ".." like POSIX never lists them via readdir on Linux?
        // Linux DOES list them; bionic keeps them. Keep both.
        std::string name = utf8_of(dir->data.cFileName);
        if (name.size() >= sizeof(dir->current.d_name)) continue; // too long, skip
        dir->cookie += 1;
        // WIN32_FIND_DATAW carries no file-id (nFileIndex* live in
        // FILE_ID_INFO, not here); a stable per-entry id is enough for
        // readdir - derive one from the name (FNV-1a 64) so consecutive
        // reads of the same directory see consistent inode numbers.
        dir->current.d_ino = 0xcbf29ce484222325ull;
        for (unsigned char c : std::string_view(name)) {
            dir->current.d_ino ^= c;
            dir->current.d_ino *= 0x100000001b3ull;
        }
        if (!dir->current.d_ino) dir->current.d_ino = static_cast<uint64_t>(dir->cookie) * 0x1000;
        dir->current.d_off = dir->cookie * sizeof(bionic_dirent);
        dir->current.d_reclen = sizeof(bionic_dirent);
        dir->current.d_type = type_of(dir->data);
        memcpy(dir->current.d_name, name.c_str(), name.size() + 1);
        return &dir->current;
    }
}

// bionic also exposes readdir64 as an alias of readdir's layout on LP64.
SHIM_SYSV void* api_readdir64(void* handle) { return api_readdir(handle); }

// ALPHA (Stage 5): fdopendir. Windows cannot reopen a directory straight
// from a descriptor, so the path behind the descriptor is resolved and the
// directory is opened through the normal path.
SHIM_SYSV void* api_fdopendir(int fd) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1) {
        errno = EBADF;
        return nullptr;
    }
    HANDLE file = reinterpret_cast<HANDLE>(handle);
    DWORD needed = GetFinalPathNameByHandleW(file, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (needed == 0) {
        errno = ENOTDIR;
        return nullptr;
    }
    std::wstring buffer(needed, L'\0');
    DWORD written = GetFinalPathNameByHandleW(file, buffer.data(), needed,
                                               FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (written == 0 || written >= needed) {
        errno = ENOTDIR;
        return nullptr;
    }
    buffer.resize(written);
    std::string path = utf8_of(buffer.c_str());
    if (path.empty()) {
        errno = ENOTDIR;
        return nullptr;
    }
    return api_opendir(path.c_str());
}

} // namespace

void add_dirent_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"opendir", (void*)api_opendir},
        {"closedir", (void*)api_closedir},
        {"readdir", (void*)api_readdir},
        {"readdir64", (void*)api_readdir64},
        {"fdopendir", (void*)api_fdopendir},
    });
}

} // namespace shim::win32

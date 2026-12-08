// MCEmulator Windows port - POSIX API implementations over Win32/CRT.
// See winport_shim.h for the design notes.
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <stdio.h>
#include <string>
#include <windows.h>
#include "winport_shim.h"

// UTF-8 <-> UTF-16 helpers: the winport layer presents the UTF-8 ABI to the
// ported code (Linux semantics: paths are UTF-8 bytes), converting at the
// Win32 boundary. This matches AOSP's android::base::utf8 wrappers and keeps
// Japanese directory names working end to end.
static std::wstring wp_utf8_to_wide(const char* s) {
    if (!s) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

static std::string wp_wide_to_utf8(const wchar_t* w) {
    if (!w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

static DWORD page_prot(int prot) {
    switch (prot & (PROT_NONE | PROT_READ | PROT_WRITE | PROT_EXEC)) {
        case PROT_EXEC:                    return PAGE_EXECUTE;
        case PROT_READ | PROT_EXEC:        return PAGE_EXECUTE_READ;
        case PROT_READ | PROT_WRITE | PROT_EXEC: return PAGE_EXECUTE_READWRITE;
        case PROT_READ | PROT_WRITE:       return PAGE_READWRITE;
        case PROT_READ:                    return PAGE_READONLY;
        default:                           return PAGE_NOACCESS;
    }
}

static SIZE_T page_align_down(SIZE_T x) { return x & ~(SIZE_T)0xFFF; }
static SIZE_T page_align_up(SIZE_T x)   { return (x + 0xFFF) & ~(SIZE_T)0xFFF; }

extern "C" {

int wp_open(const char* path, int flags, ...) {
    int crt = flags & (_O_RDONLY | _O_WRONLY | _O_RDWR | _O_APPEND | _O_TRUNC | _O_EXCL);
    if (flags & O_CREAT) crt |= _O_CREAT;
    crt |= _O_BINARY | _O_NOINHERIT;
    std::wstring wpath = wp_utf8_to_wide(path);
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        int mode = va_arg(ap, int);
        va_end(ap);
        return _wopen(wpath.c_str(), crt, mode);
    }
    return _wopen(wpath.c_str(), crt);
}

int wp_close(int fd) { return _close(fd); }

ssize_t wp_read(int fd, void* buf, size_t n) {
    if (n > 0x7FFFFF00) n = 0x7FFFFF00;
    int r = _read(fd, buf, (unsigned)n);
    return r;
}

ssize_t wp_write(int fd, const void* buf, size_t n) {
    if (n > 0x7FFFFF00) n = 0x7FFFFF00;
    int r = _write(fd, buf, (unsigned)n);
    return r;
}

ssize_t wp_pread(int fd, void* buf, size_t n, int64_t off) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
    if (n > 0xFFFFFFF0ull) n = 0xFFFFFFF0ull;
    OVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));
    ov.Offset = (DWORD)(uint32_t)(off & 0xFFFFFFFFll);
    ov.OffsetHigh = (DWORD)(uint32_t)((uint64_t)off >> 32);
    DWORD got = 0;
    if (!ReadFile(h, buf, (DWORD)n, &got, &ov)) {
        DWORD e = GetLastError();
        if (e == ERROR_HANDLE_EOF) return (ssize_t)got;
        errno = EIO;
        return -1;
    }
    return (ssize_t)got;
}

int64_t wp_lseek(int fd, int64_t off, int whence) {
    return _lseeki64(fd, off, whence);
}

int wp_fstat(int fd, int64_t* out_size) {
    HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) { errno = EBADF; return -1; }
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz)) { errno = EIO; return -1; }
    *out_size = sz.QuadPart;
    return 0;
}

void* wp_mmap(void* addr, size_t len, int prot, int flags, int fd, int64_t off) {
    if (len == 0) { errno = EINVAL; return MAP_FAILED; }
    SIZE_T alen = page_align_up(len);

    if (!(flags & MAP_FIXED)) {
        // Fresh mapping anywhere: reserve+commit a new region.
        void* base = VirtualAlloc(NULL, alen, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!base) { errno = ENOMEM; return MAP_FAILED; }
        if (fd != -1 && !(flags & MAP_ANONYMOUS) && !(flags & MAP_ANON)) {
            int64_t total = 0;
            if (wp_fstat(fd, &total) != 0) { VirtualFree(base, 0, MEM_RELEASE); errno = EIO; return MAP_FAILED; }
            int64_t avail = total > off ? total - off : 0;
            size_t toread = len < (size_t)avail ? len : (size_t)avail;
            size_t done = 0;
            while (done < toread) {
                ssize_t r = wp_pread(fd, (char*)base + done, toread - done, off + (int64_t)done);
                if (r <= 0) break;
                done += (size_t)r;
            }
        }
        DWORD want = page_prot(prot);
        DWORD old = 0;
        if (want != PAGE_READWRITE) VirtualProtect(base, alen, want, &old);
        return base;
    }

    // MAP_FIXED: the linker reserves the ELF image range PROT_NONE first, then
    // maps each segment MAP_FIXED into that range, and maps anonymous .bss
    // tails over already-committed pages. A VirtualAlloc RESERVE|COMMIT fails
    // when ANY page in the range is not free, so split by current state:
    //  - free range -> reserve + commit in one shot;
    //  - in use (our earlier reservation) -> decommit the committed pages,
    //    then commit fresh ones (decommit + recommit yields zeroed pages,
    //    which is exactly mmap's MAP_FIXED semantics).
    void* base = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery(addr, &mbi, sizeof(mbi)) && mbi.State != MEM_FREE) {
        VirtualFree(addr, alen, MEM_DECOMMIT);
        base = VirtualAlloc(addr, alen, MEM_COMMIT, PAGE_READWRITE);
    } else {
        base = VirtualAlloc(addr, alen, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    }
    if (!base || base != addr) { errno = ENOMEM; return MAP_FAILED; }
    if (fd != -1 && !(flags & MAP_ANONYMOUS) && !(flags & MAP_ANON)) {
        size_t done = 0;
        while (done < len) {
            ssize_t r = wp_pread(fd, (char*)base + done, len - done, off + (int64_t)done);
            if (r <= 0) break;
            done += (size_t)r;
        }
    }
    DWORD want = page_prot(prot);
    DWORD old = 0;
    if (want != PAGE_READWRITE) VirtualProtect(base, alen, want, &old);
    return base;
}

int wp_munmap(void* addr, size_t len) {
    SIZE_T alen = page_align_up(len);
    // Decommit works page-wise inside a reservation. We intentionally keep
    // reservations alive until process exit; the linker performs only a
    // handful of loads, so this is acceptable.
    VirtualFree(addr, alen, MEM_DECOMMIT);
    return 0;
}

int wp_mprotect(void* addr, size_t len, int prot) {
    void* base = (void*)page_align_down((SIZE_T)addr);
    SIZE_T alen = page_align_up((SIZE_T)addr - (SIZE_T)base + len);
    DWORD old = 0;
    if (!VirtualProtect(base, alen, page_prot(prot), &old)) { errno = EACCES; return -1; }
    return 0;
}

int wp_msync(void* addr, size_t len) { return 0; }

ssize_t wp_writev(int fd, const wp_iovec* iov, int cnt) {
    ssize_t total = 0;
    for (int i = 0; i < cnt; i++) {
        ssize_t r = wp_write(fd, iov[i].iov_base, iov[i].iov_len);
        if (r < 0) return r;
        total += r;
        if ((size_t)r != iov[i].iov_len) break;
    }
    return total;
}

// UNIX domain sockets are not implemented on this port. async_safe_log's
// logd path is the only caller; it degrades to stderr logging on failure.
// EAFNOSUPPORT (not EINTR) so TEMP_FAILURE_RETRY returns immediately.
int wp_socket(int domain, int type, int protocol) {
    (void)domain; (void)type; (void)protocol;
    errno = EAFNOSUPPORT;
    return -1;
}

int wp_connect(int fd, const struct sockaddr* addr, socklen_t len) {
    (void)fd; (void)addr; (void)len;
    errno = EAFNOSUPPORT;
    return -1;
}

// basename: C-linkage definition for the <libgen.h> callers (file.cpp,
// logger_write.cpp). The shim additionally provides a C++ static inline
// overload taking const char* for the bionic-linker call sites.
char* wp_basename_impl(char* path) {
    char* s1 = strrchr(path, '/');
    char* s2 = strrchr(path, '\\');
    char* s = (s1 > s2) ? s1 : s2;
    return s ? s + 1 : path;
}

// bionic assert.h's runtime assertion hook (called directly by
// async_safe_log's format engine on unsupported conversions).
void __assert(const char* file, int line, const char* failed_expression) {
    fprintf(stderr, "FATAL: assertion failed: %s (%s:%d)\n",
            failed_expression ? failed_expression : "?",
            file ? file : "?", line);
    abort();
}

// Linux readlink truncates silently (returns the written length, no error);
// keep that behavior. The paths that have meaning on this port:
//   /proc/self/exe   -> GetModuleFileNameA (the running executable)
//   /proc/self/fd/N  -> GetFinalPathNameByHandle (CRT fd -> file path)
// Anything else is not a symlink on Windows: fail with EINVAL, the same
// result Linux gives for a regular file (linker_main.cpp relies on the
// /init lookup failing and falling through to /proc/self/exe).
ssize_t wp_readlink(const char* path, char* buf, size_t bufsz) {
    if (!path || !buf || bufsz == 0) { errno = EINVAL; return -1; }

    // Linux readlink truncates silently (returns the written length, no
    // error); keep that behavior. The paths that have meaning on this port:
    //   /proc/self/exe   -> GetModuleFileNameW (the running executable)
    //   /proc/self/fd/N  -> GetFinalPathNameByHandleW (CRT fd -> file path)
    // Anything else is not a symlink on Windows: fail with EINVAL, the same
    // result Linux gives for a regular file (linker_main.cpp relies on the
    // /init lookup failing and falling through to /proc/self/exe).

    auto write_result = [&](const std::string& u) -> ssize_t {
        if (u.size() >= bufsz) {
            memcpy(buf, u.c_str(), bufsz - 1);
            buf[bufsz - 1] = 0;
            return (ssize_t)(bufsz - 1);
        }
        memcpy(buf, u.c_str(), u.size() + 1);
        return (ssize_t)u.size();
    };

    if (strcmp(path, "/proc/self/exe") == 0) {
        wchar_t wbuf[4096];
        DWORD n = GetModuleFileNameW(nullptr, wbuf, 4096);
        if (n == 0 || n >= 4096) { errno = EINVAL; return -1; }
        return write_result(wp_wide_to_utf8(wbuf));
    }

    int fd = -1;
    if (sscanf(path, "/proc/self/fd/%d", &fd) != 1) {
        errno = EINVAL;
        return -1;
    }
    intptr_t h = _get_osfhandle(fd);
    if (h == -1 || h == -2) { errno = EBADF; return -1; }

    DWORD wn = GetFinalPathNameByHandleW((HANDLE)h, nullptr, 0,
                                         FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (wn == 0) { errno = EINVAL; return -1; }
    std::wstring wbuf(wn, L'\0');
    if (GetFinalPathNameByHandleW((HANDLE)h, &wbuf[0], wn,
                                  FILE_NAME_NORMALIZED | VOLUME_NAME_DOS) == 0) {
        errno = EINVAL;
        return -1;
    }
    wbuf.resize(wcslen(wbuf.c_str()));

    // strip the \\?\ prefix (and \\?\UNC\ -> \\) so paths look normal
    if (wbuf.size() >= 8 && wbuf.compare(0, 8, L"\\\\?\\UNC\\") == 0) {
        wbuf.erase(2, 6);
    } else if (wbuf.size() >= 4 && wbuf.compare(0, 4, L"\\\\?\\") == 0) {
        wbuf.erase(0, 4);
    }
    return write_result(wp_wide_to_utf8(wbuf.c_str()));
}

// POSIX realpath for the linker's path canonicalization (linker_utils /
// linker_config). GetFullPathNameW resolves '.', '..' and folds forward
// slashes, which covers everything the linker does here; symlinks are not
// resolved because this Windows checkout has none (the build script
// materializes them into real directories). Input/output are UTF-8.
char* wp_realpath(const char* path, char* resolved) {
    if (!path || !*path) { errno = ENOENT; return nullptr; }

    std::wstring wpath = wp_utf8_to_wide(path);
    DWORD n = GetFullPathNameW(wpath.c_str(), 0, nullptr, nullptr);
    if (n == 0) { errno = EINVAL; return nullptr; }

    std::wstring wout(n, L'\0');
    DWORD got = GetFullPathNameW(wpath.c_str(), n, &wout[0], nullptr);
    if (got == 0 || got >= n) {
        errno = (got == 0) ? EINVAL : ENAMETOOLONG;
        return nullptr;
    }
    wout.resize(wcslen(wout.c_str()));

    DWORD attr = GetFileAttributesW(wout.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) { errno = ENOENT; return nullptr; }

    std::string u = wp_wide_to_utf8(wout.c_str());
    if (u.size() >= PATH_MAX) { errno = ENAMETOOLONG; return nullptr; }

    if (resolved == nullptr) {
        char* out = (char*)malloc(u.size() + 1);
        if (!out) { errno = ENOMEM; return nullptr; }
        memcpy(out, u.c_str(), u.size() + 1);
        return out;
    }
    memcpy(resolved, u.c_str(), u.size() + 1);
    return resolved;
}

// UTF-8 path-aware directory check. The CRT stat()/fstat() family uses the
// active ANSI code page on Windows and therefore misreports paths containing
// Japanese characters. Convert to UTF-16 and query the file attributes
// directly so linker path resolution remains valid for the real game tree.
int wp_path_is_directory(const char* path) {
    if (!path || !*path) {
        errno = EINVAL;
        return 0;
    }

    std::wstring wpath = wp_utf8_to_wide(path);
    if (wpath.empty()) {
        errno = ENOENT;
        return 0;
    }

    DWORD attr = GetFileAttributesW(wpath.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        errno = ENOENT;
        return 0;
    }
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
        errno = ENOTDIR;
        return 0;
    }
    return 1;
}

} // extern "C"

// MCEmulator Windows port - POSIX API shim for the mcpelauncher ELF linker.
// Part of the from-scratch Windows port of the Android-native Bedrock runtime.
//
// This header is force-included into every translation unit of the linker via
// include/compat.h (which itself is force-included by -include compat.h).
// It renames the POSIX calls the AOSP-derived linker code makes to wp_*
// implementations in winport.cpp, backed by Win32 (VirtualAlloc / CRT fds).
//
// Strategy notes:
//  - File-backed mmap is implemented as anon VirtualAlloc + pread fill, which
//    is what the Windows loader effectively does. The linker never writes
//    segments back to the file, so MAP_SHARED write-back is not needed.
//  - MAP_FIXED is honored exactly (VirtualAlloc at the requested address),
//    because linker_phdr reserves a region then maps segments MAP_FIXED into
//    it. Segments must land contiguously at the reserved base.
#pragma once

#ifndef _WIN32
#error "winport_shim.h is Windows-only"
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <errno.h>
#include <sys/types.h>
// Pull in the CRT headers BEFORE the POSIX renames further below, so the CRT's
// own declarations (read/write/lseek/fstat/open in io.h & sys/stat.h) keep
// their original names and don't clash with the wp_* declarations.
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// iovec: same layout glibc/bionic use. async_safe_log uses both the bare
// C++-style name and "struct iovec", so the tag itself must exist.
struct iovec {
    void*   iov_base;
    size_t  iov_len;
};
typedef struct iovec iovec;
typedef struct iovec wp_iovec;  // internal alias used by the wp_* decls

// Minimal socket types (winsock is deliberately not pulled in).
// Full declarations/constants live in winport/include/sys/socket.h.
typedef unsigned short sa_family_t;
typedef unsigned int   socklen_t;
struct sockaddr {
    sa_family_t sa_family;  // big-endian on Linux; irrelevant here
    char        sa_data[14];
};

int     wp_open(const char* path, int flags, ...);
int     wp_close(int fd);
ssize_t wp_read(int fd, void* buf, size_t n);
ssize_t wp_write(int fd, const void* buf, size_t n);
ssize_t wp_pread(int fd, void* buf, size_t n, int64_t off);
int64_t wp_lseek(int fd, int64_t off, int whence);
void*   wp_mmap(void* addr, size_t len, int prot, int flags, int fd, int64_t off);
int     wp_munmap(void* addr, size_t len);
int     wp_mprotect(void* addr, size_t len, int prot);
int     wp_msync(void* addr, size_t len);
ssize_t wp_writev(int fd, const wp_iovec* iov, int cnt);
int     wp_fstat(int fd, int64_t* out_size);
char*   wp_realpath(const char* path, char* resolved);
int     wp_path_is_directory(const char* path);
ssize_t wp_readlink(const char* path, char* buf, size_t bufsz);
// basename: for TUs that include <libgen.h>, mingw's own declaration
// (extern "C" char* basename(char*) __MINGW_NOTHROW) serves after the macro
// rename below - adding a plain declaration here clashes with its exception
// specification. The C-linkage definition lives in winport.cpp; the C++
// static inline overload below covers call sites without libgen.h.

#ifdef __cplusplus
}
#endif

// ---- rename POSIX names to the wp_ implementations ----
// (defined after all includes above, so CRT declarations keep their names)
#define open        wp_open
#define close       wp_close
#define read        wp_read
#define write       wp_write
#define pread       wp_pread
#define lseek       wp_lseek
#define mmap        wp_mmap
#define munmap      wp_munmap
#define mprotect    wp_mprotect
#define msync       wp_msync
#define writev      wp_writev
// mingw has no realpath; GetFullPathNameA-based implementation below
#define realpath    wp_realpath
// readlink: only /proc/self/fd/N is meaningful on this port (CRT fd -> path)
#define readlink    wp_readlink
// fstat / fstat64: use the CRT versions declared in <sys/stat.h> above - the
// callers pass a real struct stat.

#define open64      wp_open
#define pread64     wp_pread
#define lseek64     wp_lseek
#define mmap64      wp_mmap

// mmap constants (values are ours; code is self-consistent because all TUs
// see these definitions via the force-include)
#ifndef PROT_READ
#define PROT_NONE   0
#define PROT_READ   1
#define PROT_WRITE  2
#define PROT_EXEC   4
#endif

#ifndef MAP_PRIVATE
#define MAP_SHARED      0x01
#define MAP_PRIVATE     0x02
#define MAP_FIXED       0x10
#define MAP_ANONYMOUS   0x20
#define MAP_ANON        MAP_ANONYMOUS
#define MAP_NORESERVE   0x4000
#endif

#ifndef MAP_FAILED
#define MAP_FAILED      ((void*)-1)
#endif

// misc pieces the AOSP-derived code expects from a Linux libc
#define gettid() ((int)GetCurrentThreadId())

// stpcpy: returns a pointer to the END of the copied string (glibc/bionic)
static inline char* wp_stpcpy(char* dst, const char* src) {
    size_t n = strlen(src);
    memcpy(dst, src, n + 1);
    return dst + n;
}
#define stpcpy wp_stpcpy

// bionic sys/macros.h
#define powerof2(x) ((((x) - 1) & (x)) == 0)

// mingw has no O_CLOEXEC; _O_NOINHERIT (from <fcntl.h>, pre-included above)
// is the CRT equivalent and is also forced on inside wp_open.
#ifndef O_CLOEXEC
#define O_CLOEXEC _O_NOINHERIT
#endif

// mingw has no setenv; _putenv_s is the UCRT equivalent.
#if defined(__cplusplus)
static inline int wp_setenv(const char* name, const char* value, int overwrite) {
    if (!overwrite && getenv(name) != nullptr)
        return 0;
    return _putenv_s(name, value);
}
#define setenv wp_setenv
#endif

#if defined(__cplusplus)
static inline const char* wp_basename_impl(const char* p) {
    const char* s1 = strrchr(p, '/');
    const char* s2 = strrchr(p, '\\');
    const char* s = (s1 > s2) ? s1 : s2;
    return s ? s + 1 : p;
}
#define basename(p) wp_basename_impl(p)
#endif

#ifndef PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
#endif

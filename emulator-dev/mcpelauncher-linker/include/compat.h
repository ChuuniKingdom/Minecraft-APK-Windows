#if defined(_WIN32)
// resolve from the bionic submodule (same pattern as dlext.h below)
#include "../bionic/libc/include/android/versioning.h"
#else
#include <android/versioning.h>
#endif
#include <string.h>
#define PAGE_SIZE 4096
#define PAGE_MASK (~(PAGE_SIZE - 1))
#if defined(_WIN32)
// MCEmulator Windows port: inject the Win32 POSIX shim into every TU.
// Windows x64 is LLP64 (long = 32-bit), so clang does not define __LP64__.
// The bionic headers use __LP64__ to select the 32- vs 64-bit ELF types
// (include/link.h: ElfW -> Elf64_*). We are loading x86_64 Android ELFs,
// so force the LP64 selection on.
#if defined(_WIN64) && !defined(__LP64__)
#define __LP64__ 1
#endif
// MCEmulator Windows port: the ABI to use when calling INTO the guest.
//
// The guest libraries are Android/System V AMD64 ELF objects; the host is
// Windows/Microsoft x64. The two ABIs disagree about the vector registers:
//
//   Microsoft x64 : xmm0-xmm5 volatile, xmm6-xmm15 NON-VOLATILE (callee-saved)
//   System V AMD64: xmm0-xmm15 ALL volatile. SysV has no callee-saved xmm.
//
// A guest function is therefore free to destroy xmm6-xmm15, while a Win64
// caller was compiled on the assumption that they survive. If the guest
// pointer carries the HOST ABI, the compiler keeps live values in xmm6-xmm15
// across the call and the guest silently destroys them; the integer argument
// registers differ too (RCX/RDX/R8/R9 vs RDI/RSI/RDX/RCX), so the guest also
// receives the wrong arguments.
//
// Typing the guest pointers with the guest's real ABI fixes both problems:
// the compiler spills xmm6-xmm15 across the call and saves/restores them
// around it (so the guest's destruction no longer escapes to our caller),
// and the integer arguments are passed in RDI/RSI/RDX/RCX (SysV) instead of
// RCX/RDX/R8/R9 (Win64).
//
// Measurement: emulator-dev/helix-workspace/sse_guard/ (10 rounds x 4 live
// values) and the A/B disassembly of linker_soinfo.cpp recorded in
// AGENT-COMMS/messages/20261201-HELIX-SSE-ABI-BOUNDARY.md.
#if defined(__x86_64__) && (defined(__clang__) || defined(__GNUC__))
#define LINKER_GUEST_ABI __attribute__((sysv_abi))
#else
#define LINKER_GUEST_ABI
#endif
#include <errno.h>
#if defined(__cplusplus)
// linker.cpp uses std::back_inserter; on Linux a libc++/libstdc++ header
// pulled <iterator> in transitively, mingw does not.
#include <iterator>
#endif
#define DEF_WEAK(a)
#define __BIONIC_ALIGN(__value, __alignment) (((__value) + (__alignment)-1) & ~((__alignment)-1))
#define	__predict_true(exp)	__builtin_expect((exp) != 0, 1)
#define	__predict_false(exp)	__builtin_expect((exp) != 0, 0)
#define TEMP_FAILURE_RETRY(exp) ({         \
    __typeof__(exp) _rc;                   \
    do {                                   \
        _rc = (exp);                       \
    } while (_rc == -1 && errno == EINTR); \
    _rc; })
#include "../winport/winport_shim.h"
// Must match bionic/libc/include/sys/cdefs.h exactly (it re-defines this),
// otherwise every TU gets a macro-redefinition warning. clang accepts the
// visibility attribute on Windows (it is a no-op for PE exports).
#define __LIBC_HIDDEN__ __attribute__((visibility("hidden")))
extern
#ifdef __cplusplus
"C"
#endif
size_t strlcpy(char *dst, const char *src, size_t dsize);
extern
#ifdef __cplusplus
"C"
#endif
size_t strlcat(char *dst, const char *src, size_t dsize);
#elif !defined(__APPLE__) && !defined(__FreeBSD__)
#define DEF_WEAK(a)
#define __BIONIC_ALIGN(__value, __alignment) (((__value) + (__alignment)-1) & ~((__alignment)-1))
#define	__predict_true(exp)	__builtin_expect((exp) != 0, 1)
#define	__predict_false(exp)	__builtin_expect((exp) != 0, 0)
#include <features.h>
#include <stdint.h>
#if defined(__GLIBC__) && (__GLIBC__ < 2 || __GLIBC__ == 2 && __GLIBC_MINOR__ < 30)
#include <unistd.h>
#include <sys/syscall.h>
#ifdef SYS_gettid
#define gettid() syscall(SYS_gettid)
#else
#define gettid() 0
#endif
#endif
extern
#ifdef __cplusplus
"C"
#endif
size_t strlcpy(char *dst, const char *src, size_t dsize);
extern
#ifdef __cplusplus
"C"
#endif
size_t strlcat(char *dst, const char *src, size_t dsize);

#else /* APPLE || FreeBSD */
#define gettid() 0
#define __assert __loader_assert
extern 
#ifdef __cplusplus
"C"
#endif
void __loader_assert(const char* file, int line, const char* msg);
/* Used to retry syscalls that can return EINTR. */
#define TEMP_FAILURE_RETRY(exp) ({         \
    __typeof__(exp) _rc;                   \
    do {                                   \
        _rc = (exp);                       \
    } while (_rc == -1 && errno == EINTR); \
    _rc; })

#include <stdio.h>
#include <sys/types.h>
#include "../core/base/include/android-base/off64_t.h"
#  define fopen64 fopen
#  define mmap64 mmap
#  define pread64 pread
#ifdef __FreeBSD__
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_MUTEX_INITIALIZER
#define MAP_NORESERVE 0
#define DEF_WEAK(a)
#else
#define __LIBC_HIDDEN__
#define PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP PTHREAD_RECURSIVE_MUTEX_INITIALIZER
// macos-14 arm64 VM of GitHub error marks them as non existent
#define	__predict_true(exp)	__builtin_expect((exp) != 0, 1)
#define	__predict_false(exp)	__builtin_expect((exp) != 0, 0)
#endif
#include <libgen.h>
#ifndef basename
#define basename(name) basename((char*)name)
#endif
// Returns the address of the page containing address 'x'.
#define PAGE_START(x) ((x) & PAGE_MASK)

// Returns the offset of address 'x' in its page.
#define PAGE_OFFSET(x) ((x) & ~PAGE_MASK)

// Returns the address of the next page after address 'x', unless 'x' is
// itself at the start of a page.
#define PAGE_END(x) PAGE_START((x) + (PAGE_SIZE-1))
#endif

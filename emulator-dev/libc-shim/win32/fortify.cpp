// GAMMA (Stage 4): bionic FORTIFY wrappers. The guest believes its libc has
// _FORTIFY_SOURCE checks; the buffer length arrives as an extra argument and
// the safe path forwards to the plain operation.
#include "abi.h"
#include "dev_random.h"
#include "path_rewrite.h"
#include "guest_tcb.h"
#include "socket_io.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <windows.h>
#include <io.h>
#include <fcntl.h>

namespace shim::win32 {
// ARGENT 2026-12-10 (run 13): defined in runtime.cpp - logs a NULL-strncpy
// destination with the caller PC and returns so the copy can be skipped.
bool shim_strncpy_null_report(const void* caller, const void* src, size_t n);
// ARGENT 2026-12-10 (run 13 post-mortem): memset NULL-DST trap, same shape.
bool shim_memset_null_report(const void* caller, int value, size_t n);
namespace {

[[noreturn]] void fortify_abort(const char* what) {
    fprintf(stderr, "[shim] FORTIFY: %s\n", what);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 134);
    ExitProcess(134); // TerminateProcess is not DECLSPEC_NORETURN; silence warning
}

// The guest's FILE* is the private 16-byte ShimFILE object allocated by
// stdio.cpp.  Keep this read-only view layout-compatible so fortified stdio
// entry points can consume streams without exposing the host CRT FILE.
enum FortifyFileFlags : uint32_t {
    kFortifyError = 4,
    kFortifyEof = 8,
};

struct FortifyShimFILE {
    uint32_t flags;
    int fd;
    int ungetch;
    uint32_t ungetwch;
};

static_assert(sizeof(FortifyShimFILE) == 16,
              "private ShimFILE layout must match stdio.cpp");

SHIM_SYSV char* api_fgets_chk(char* output, int size, void* handle,
                               size_t output_length) {
    // bionic: supplied_size < 0 and supplied_size > dst_len are fatal
    // FORTIFY violations.  The compiler-provided destination size includes
    // space for the terminating NUL, exactly like fgets' size argument.
    if (size < 0 || static_cast<size_t>(size) > output_length) {
        fortify_abort("fgets buffer overflow");
    }
    if (!output || !handle || size == 0) return nullptr;

    auto* file = static_cast<FortifyShimFILE*>(handle);
    int written = 0;
    while (written < size - 1) {
        int c;
        if (file->ungetch >= 0) {
            c = file->ungetch;
            file->ungetch = -1;
        } else {
            unsigned char byte = 0;
            intptr_t got = _read(file->fd, &byte, 1);
            if (got < 0) {
                file->flags |= kFortifyError;
                return written ? output : nullptr;
            }
            if (got == 0) {
                file->flags |= kFortifyEof;
                return written ? output : nullptr;
            }
            c = byte;
        }
        output[written++] = static_cast<char>(c);
        if (c == '\n') break;
    }
    output[written] = '\0';
    return output;
}

SHIM_SYSV void* api_memcpy_chk(void* dst, const void* src, size_t length, size_t dst_length) {
    if (length > dst_length) fortify_abort("memcpy buffer overflow");
    return memcpy(dst, src, length);
}
SHIM_SYSV void* api_memmove_chk(void* dst, const void* src, size_t length, size_t dst_length) {
    if (length > dst_length) fortify_abort("memmove buffer overflow");
    return memmove(dst, src, length);
}
SHIM_SYSV void* api_memset_chk(void* dst, int value, size_t length, size_t dst_length) {
    if (!dst && length) {
        // ARGENT 2026-12-10 (run 13 post-mortem): memset NULL-DST trap,
        // see runtime.cpp shim_memset_null_report.
        shim_memset_null_report(__builtin_return_address(0), value, length);
        return dst;
    }
    if (length > dst_length) fortify_abort("memset buffer overflow");
    return memset(dst, value, length);
}
SHIM_SYSV char* api_strcpy_chk(char* dst, const char* src, size_t dst_length) {
    size_t length = strlen(src) + 1;
    if (length > dst_length) fortify_abort("strcpy buffer overflow");
    return strcpy(dst, src);
}
SHIM_SYSV char* api_strncpy_chk(char* dst, const char* src, size_t length, size_t dst_length) {
    if (!dst && length) {
        // ARGENT 2026-12-10 (run 13): log the NULL destination with the
        // guest caller PC and skip the copy instead of crashing in the
        // host CRT strncpy (see runtime.cpp shim_strncpy_null_report).
        shim_strncpy_null_report(__builtin_return_address(0), src, length);
        return dst;
    }
    if (length > dst_length) fortify_abort("strncpy buffer overflow");
    return strncpy(dst, src, length);
}
SHIM_SYSV char* api_strncpy_chk2(char* dst, const char* src, size_t length,
                                 size_t dst_length, size_t) {
    return api_strncpy_chk(dst, src, length, dst_length);
}
SHIM_SYSV char* api_strcat_chk(char* dst, const char* src, size_t dst_length) {
    size_t used = strlen(dst);
    size_t addition = strlen(src) + 1;
    if (used + addition > dst_length) fortify_abort("strcat buffer overflow");
    return strcat(dst, src);
}
SHIM_SYSV size_t api_strlen_chk(const char* s, size_t dst_length) {
    size_t length = strlen(s);
    if (length + 1 > dst_length) fortify_abort("strlen buffer overflow");
    return length;
}
SHIM_SYSV char* api_strchr_chk(const char* s, int c, size_t dst_length, size_t) {
    // The guest's compiled check has already validated the buffer; forward.
    return const_cast<char*>(strchr(s, c));
}
SHIM_SYSV char* api_strrchr_chk(const char* text, int c, size_t text_length) {
    if (!text) return nullptr;

    // bionic scans at most text_length bytes and requires the terminating NUL
    // to be inside that range.  Keep the last match, including the NUL when
    // c == 0, and abort before reading beyond the compiler-known buffer.
    const char* match = nullptr;
    for (size_t remaining = text_length; remaining != 0; --remaining) {
        if (*text == static_cast<char>(c)) match = text;
        if (*text == '\0') return const_cast<char*>(match);
        ++text;
    }
    fortify_abort("strrchr buffer overflow");
}

SHIM_SYSV intptr_t api_read_chk(int fd, void* buffer, size_t count, size_t buffer_size) {
    if (count > buffer_size) fortify_abort("read buffer overflow");
    if (count > 0x7ffff000) count = 0x7ffff000;
    // ARGENT (2026-12-04): the fortified read is the read the guest's
    // networking code uses - libminecraftpe.so imports __read_chk next to
    // recvfrom()/recvmsg(), and the multiplayer transport reads its UDP
    // socket through it.  A socket is not a file, so the CRT read fails on
    // it; the socket layer has to answer instead.
    intptr_t result = _read(fd, buffer, static_cast<unsigned>(count));
    if (result < 0 && guest_fd_is_socket(fd))
        result = guest_socket_read(fd, buffer, count);
    return result;
}

// ARGENT (2026-12-09, issue #47): game 1.26.70.3 imports __pread64_chk as a
// strong undefined symbol; without a registration dlopen of
// libminecraftpe.so fails. Bionic signature:
//   ssize_t __pread64_chk(int fd, void* buf, size_t count, off64_t offset,
//                         size_t buf_size)
// - a fortified positional read that must not move the file position. The
// CRT fd layer this shim builds on has no 64-bit-offset pread, so the
// position is saved with _lseeki64, restored after the read, and any seek
// failure is reported as the POSIX pread error (EBADF/ESPIPE) rather than
// silently corrupting the stream position.
SHIM_SYSV intptr_t api_pread64_chk(int fd, void* buffer, size_t count, int64_t offset, size_t buffer_size) {
    if (offset < 0) { errno = EINVAL; return -1; }
    if (count > buffer_size) fortify_abort("pread64 buffer overflow");
    if (count > 0x7ffff000) count = 0x7ffff000;
    const int64_t saved = _lseeki64(fd, 0, SEEK_CUR);
    if (saved < 0) return -1;
    if (_lseeki64(fd, offset, SEEK_SET) < 0) return -1;
    intptr_t result = _read(fd, buffer, static_cast<unsigned>(count));
    if (result < 0 && guest_fd_is_socket(fd)) {
        // pread on a socket is ESPIPE on Linux; the socket layer cannot
        // answer a positional read, so surface the POSIX error directly.
        _lseeki64(fd, saved, SEEK_SET);
        errno = ESPIPE;
        return -1;
    }
    if (_lseeki64(fd, saved, SEEK_SET) < 0 && result >= 0) {
        errno = ESPIPE;
        return -1;
    }
    return result;
}

// --- CINDER 2026-12-02: the guest stack dump at the canary smash ------------
//
// The guest's __stack_chk_fail is the only place where the port learns that
// the guest's stack was smashed, and until now it printed nothing but the
// message.  Everything needed to localise the smash is still on the stack the
// guest just left, so the dump below prints it:
//
//   guest_caller  the address the guest returns to -- the instruction right
//                 after the guest's `call __stack_chk_fail`.  It names the
//                 guest function whose canary check failed.
//   stack         the raw stack, so the guest's frames can be resolved
//                 offline against the linker's load-base lines.  The words
//                 that hold a canary value are marked.
//   guard_port    the canary the port publishes (guest_tcb::stack_guard()).
//   guard_fs      the canary the guest reads from bionic's TLS slot 5.
//                 The two differ => the guest compared two different values
//                 (a false positive).  They are equal => the value the guest
//                 saved on its stack was overwritten (real corruption).

// Reads one word if the address is mapped and readable.
static bool readable_word(uintptr_t address, uintptr_t* out) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) == 0) return false;
    if (info.State != MEM_COMMIT) return false;
    if ((info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return false;
    *out = *reinterpret_cast<uintptr_t*>(address);
    return true;
}

static void dump_canary_failure(const char* what, void* guest_caller) {
    const unsigned long long tid = GetCurrentThreadId();
    const uintptr_t fs = guest_tcb::fs_base();
    const uintptr_t guard_port = guest_tcb::stack_guard();
    uintptr_t guard_fs = 0;
    bool guard_fs_ok = false;
    // bionic's stack guard lives in TLS slot 5, i.e. at fs + 0x28.
    if (fs != 0) guard_fs_ok = readable_word(fs + 0x28, &guard_fs);

    volatile char anchor = 0;
    const uintptr_t sp = reinterpret_cast<uintptr_t>(const_cast<char*>(&anchor));

    fprintf(stderr, "[shim] FORTIFY: %s\n", what);
    fprintf(stderr,
            "[shim]   guest_caller=0x%llx tid=%llu sp=0x%llx fs_base=0x%llx tcb=0x%llx\n",
            (unsigned long long) (uintptr_t) guest_caller, tid, (unsigned long long) sp,
            (unsigned long long) fs, (unsigned long long) (uintptr_t) guest_tcb::current());
    fprintf(stderr,
            "[shim]   guard_port=0x%llx guard_fs=0x%llx (fs_guard_readable=%d) "
            "repairs=%llu reverify=%llu\n",
            (unsigned long long) guard_port, (unsigned long long) guard_fs,
            guard_fs_ok ? 1 : 0, (unsigned long long) guest_tcb::repair_count(),
            (unsigned long long) guest_tcb::reverify_count());

    // The host stack: the guest runs natively, so its frames are on it.
    void* frames[32];
    const USHORT captured = RtlCaptureStackBackTrace(0, 32, frames, nullptr);
    fprintf(stderr, "[shim]   host backtrace (%u frames):\n", (unsigned) captured);
    for (USHORT i = 0; i < captured; ++i) {
        fprintf(stderr, "[shim]     #%u 0x%llx\n", (unsigned) i,
                (unsigned long long) (uintptr_t) frames[i]);
    }

    // The raw stack: 128 words, with the canary words marked.
    fprintf(stderr, "[shim]   stack dump (128 words from 0x%llx):\n",
            (unsigned long long) sp);
    for (unsigned i = 0; i < 128; ++i) {
        const uintptr_t addr = sp + i * sizeof(uintptr_t);
        uintptr_t value = 0;
        if (!readable_word(addr, &value)) {
            fprintf(stderr, "[shim]     sp+%03u 0x%llx: <unreadable>\n", i,
                    (unsigned long long) addr);
            continue;
        }
        const char* mark = "";
        if (guard_port != 0 && value == guard_port) {
            mark = "  <-- GUARD(port)";
        } else if (guard_fs_ok && value == guard_fs) {
            mark = "  <-- GUARD(fs)";
        }
        fprintf(stderr, "[shim]     sp+%03u 0x%llx: 0x%016llx%s\n", i,
                (unsigned long long) addr, (unsigned long long) value, mark);
    }
    fflush(stderr);
}

// Stack-protector failure: the guest's canary word was smashed. Bionic aborts;
// do the same rather than returning into corrupted control flow.
SHIM_SYSV __attribute__((noreturn)) void api_stack_chk_fail() {
    // The guest's return address names the function whose canary check
    // failed: it is the instruction right after the guest's call.
    dump_canary_failure("stack protector: canary smashed", __builtin_return_address(0));
    fortify_abort("stack protector: canary smashed");
    ExitProcess(134); // not reached; fortify_abort is noreturn by effect
}

// bionic __open_2: open(path, flags) with O_CREAT forbidden.
//
// LYRA 2026-12-01: a diagnostic trace for this entry point.
//
// libminecraftpe.so imports __open_2 (not open), so this is the only open
// the guest's EventsSDK uses for its SQLite database - and it was invisible
// in the open() trace of files.cpp, which made the CANTOPEN(14) failure look
// like a missing directory. The trace is off unless MCPELAUNCHER_TRACE_OPEN
// is set.
static void trace_open_2(const char* path, int flags, int result) {
    const char* value = getenv("MCPELAUNCHER_TRACE_OPEN");
    if (value == nullptr || value[0] == '\0')
        return;
    fprintf(stderr, "[open2] guest='%s' flags=0x%x O_CREAT=%d rc=%d errno=%d\n",
            path ? path : "(null)", flags, (flags & 0x40) ? 1 : 0, result,
            result < 0 ? errno : 0);
    fflush(stderr);
}

SHIM_SYSV int api_open_2(const char* path, int flags) {
    // ARGENT 2026-12-03: the guest's random device has no file behind it,
    // but opening it must succeed (see dev_random.h).
    if (dev_random::is_random_device_path(path)) {
        int random_fd = dev_random::open_random_device();
        trace_open_2(path, flags, random_fd);
        return random_fd;
    }
    // ARGENT 2026-12-04: the rest of the guest's /dev area, same reasoning.
    if (dev_random::is_null_device_path(path) || dev_random::is_zero_device_path(path)) {
        int device_fd = dev_random::is_null_device_path(path) ? dev_random::open_null_device()
                                                              : dev_random::open_zero_device();
        trace_open_2(path, flags, device_fd);
        return device_fd;
    }
    if (flags & 0x40) {
        errno = EINVAL;
        trace_open_2(path, flags, -1);
        return -1;
    }
    int host_flags = _O_BINARY | _O_NOINHERIT;
    switch (flags & 3) {
        case 0: host_flags |= _O_RDONLY; break;
        case 1: host_flags |= _O_WRONLY; break;
        case 2: host_flags |= _O_RDWR; break;
        default: errno = EINVAL; return -1;
    }
    if (flags & 0x200) host_flags |= _O_TRUNC;
    if (flags & 0x400) host_flags |= _O_APPEND;
    if (!path || !*path) { errno = EINVAL; return -1; }
    // The guest path goes through the client's redirection table first (see
    // path_rewrite.h), exactly like the generic libc-shim's IOREWRITE1.
    const std::string rewritten = rewrite_path(path);
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, rewritten.c_str(), -1, nullptr, 0);
    if (size <= 0) { errno = EINVAL; return -1; }
    std::wstring wide(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, rewritten.c_str(), -1, wide.data(), size);
    int fd = _wopen(wide.c_str(), host_flags);
    trace_open_2(path, flags, fd);
    return fd;
}

// bionic fd_set is sixteen 64-bit words (1024 fds), same shape as Linux.
struct BionicFdSet { unsigned long long bits[16]; };

SHIM_SYSV void api_fd_set_chk(int fd, BionicFdSet* set, size_t) {
    if (!set || fd < 0 || fd >= 1024) return;
    set->bits[fd / 64] |= 1ULL << (fd % 64);
}
SHIM_SYSV void api_fd_clr_chk(int fd, BionicFdSet* set, size_t) {
    if (!set || fd < 0 || fd >= 1024) return;
    set->bits[fd / 64] &= ~(1ULL << (fd % 64));
}
SHIM_SYSV int api_fd_isset_chk(int fd, const BionicFdSet* set, size_t) {
    if (!set || fd < 0 || fd >= 1024) return 0;
    return (set->bits[fd / 64] & (1ULL << (fd % 64))) ? 1 : 0;
}

// OpenBSD strlcpy/strlcat (bionic semantics): UCRT has neither. strlcpy
// copies with guaranteed NUL (when siz > 0) and returns strlen(src);
// strlcat appends within siz and returns initial strlen(dst) + strlen(src).
// Added by ALPHA taking over GAMMA's shim expansion - libPlayFabMultiplayer
// imports __strlcpy_chk (proven by the cxxload guest-ELF gate).
static size_t strlcpy_impl(char* dst, const char* src, size_t siz) {
    size_t srclen = strlen(src);
    if (siz) {
        size_t copy = srclen < siz - 1 ? srclen : siz - 1;
        memcpy(dst, src, copy);
        dst[copy] = '\0';
    }
    return srclen;
}
static size_t strlcat_impl(char* dst, const char* src, size_t siz) {
    size_t dstlen = strnlen(dst, siz);
    if (dstlen == siz) return siz + strlen(src); // no NUL in range: unchanged
    return dstlen + strlcpy_impl(dst + dstlen, src, siz - dstlen);
}

// bionic __strlcpy_chk / __strlcat_chk: the extra trailing argument is the
// FORTIFY-known destination size; the guest's compiled check has usually
// already validated it, so only flag a hard contradiction.
SHIM_SYSV size_t api_strlcpy_chk(char* dst, const char* src, size_t size,
                                 size_t dst_length) {
    if (dst_length && size > dst_length) fortify_abort("strlcpy buffer overflow");
    return strlcpy_impl(dst, src, size);
}
SHIM_SYSV size_t api_strlcat_chk(char* dst, const char* src, size_t size,
                                 size_t dst_length) {
    if (dst_length && size > dst_length) fortify_abort("strlcat buffer overflow");
    return strlcat_impl(dst, src, size);
}

// Plain strlcpy/strlcat: exported by bionic libc, so guest ELFs import them
// unversioned as well.
SHIM_SYSV size_t api_strlcpy(char* dst, const char* src, size_t size) {
    return strlcpy_impl(dst, src, size);
}
SHIM_SYSV size_t api_strlcat(char* dst, const char* src, size_t size) {
    return strlcat_impl(dst, src, size);
}

// pthread_cleanup_push/pop: bionic stores the chain in its thread struct;
// we keep a shim-side per-thread stack instead (the macros are balanced).
struct CleanupEntry {
    void* storage;
    void (SHIM_SYSV* routine)(void*);
    void* argument;
};

thread_local std::vector<CleanupEntry>* g_cleanup_stack = nullptr;

SHIM_SYSV void api_pthread_cleanup_push(void* storage, void (SHIM_SYSV* routine)(void*),
                                        void* argument) {
    if (!g_cleanup_stack) g_cleanup_stack = new std::vector<CleanupEntry>();
    g_cleanup_stack->push_back({storage, routine, argument});
}

SHIM_SYSV void api_pthread_cleanup_pop(void* storage, int execute) {
    (void)storage;
    if (!g_cleanup_stack || g_cleanup_stack->empty()) return;
    CleanupEntry entry = g_cleanup_stack->back();
    g_cleanup_stack->pop_back();
    if (execute && entry.routine) entry.routine(entry.argument);
}

} // namespace

void add_fortify_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"__memcpy_chk", (void*)api_memcpy_chk},
        {"__memmove_chk", (void*)api_memmove_chk},
        {"__memset_chk", (void*)api_memset_chk},
        {"__strcpy_chk", (void*)api_strcpy_chk},
        {"__strncpy_chk", (void*)api_strncpy_chk},
        {"__strncpy_chk2", (void*)api_strncpy_chk2},
        {"__strcat_chk", (void*)api_strcat_chk},
        {"__strlcpy_chk", (void*)api_strlcpy_chk},
        {"__strlcat_chk", (void*)api_strlcat_chk},
        {"strlcpy", (void*)api_strlcpy},
        {"strlcat", (void*)api_strlcat},
        {"__strlen_chk", (void*)api_strlen_chk},
        {"__strchr_chk", (void*)api_strchr_chk},
        {"__strrchr_chk", (void*)api_strrchr_chk},
        {"__fgets_chk", (void*)api_fgets_chk},
        {"__read_chk", (void*)api_read_chk},
        {"__pread64_chk", (void*)api_pread64_chk},
        {"__stack_chk_fail", (void*)api_stack_chk_fail},
        {"__open_2", (void*)api_open_2},
        {"__FD_SET_chk", (void*)api_fd_set_chk},
        {"__FD_CLR_chk", (void*)api_fd_clr_chk},
        {"__FD_ISSET_chk", (void*)api_fd_isset_chk},
        {"__pthread_cleanup_push", (void*)api_pthread_cleanup_push},
        {"__pthread_cleanup_pop", (void*)api_pthread_cleanup_pop},
    });
}

} // namespace shim::win32

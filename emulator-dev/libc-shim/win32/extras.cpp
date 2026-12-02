// GAMMA (Stage 4): remaining misc imports — setjmp/longjmp (bionic x86_64
// jmp_buf), epoll_wait (poll-shy stand-in), mbsrtowcs (UTF-8 -> UTF-32).
#include "abi.h"
#include "errno_shim.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <windows.h>
#include <io.h>

namespace shim::win32 {
namespace {

// ---------------------------------------------------------------------------
// setjmp / longjmp
//
// Bionic x86_64 jmp_buf (struct __jmp_buf_tag, 88 bytes -- the port's own
// bionic/libc/include/setjmp.h defines _JBLEN 11 for x86_64, i.e. 11 longs):
//   +0   __jmpbuf: long[8] = rbx, rbp, r12, r13, r14, r15, rsp, ret_rip
//   +64  __mask_was_saved (int)
//   +68  padding
//   +72  __saved_mask (16 bytes)
// The buffer is 88 bytes; sigjmp_buf is 96 (_JBLEN + 1 longs).
// setjmp is a real function: at entry, (%rsp) is our caller's return address
// and 8(%rsp) is the caller's stack pointer, exactly the glibc layout.
//
// CINDER 2026-12-02: this used to zero +72..+104 -- it wrote 104 bytes into
// the caller's 88-byte jmp_buf.  The guest's PNG writer (libminecraftpe.so
// +0x13217c20) keeps its jmp_buf at [rbp-0x90] and its stack canary at
// [rbp-0x30], exactly 96 bytes further up, so the tail of the old write
// landed on the canary and zeroed it.  The guest's canary check then failed
// and the client died with exit 134 ("stack protector: canary smashed").
// The writes are now bounded to the buffer's real size.
// ---------------------------------------------------------------------------

static const size_t kJmpBufSize = 88;   // _JBLEN * sizeof(long)
static const size_t kSigJmpBufSize = 96; // (_JBLEN + 1) * sizeof(long)

// The register save has to happen in the function the guest calls: at its
// entry (%rsp) holds the guest's return address and 8(%rsp) the guest's
// stack pointer.  A shared helper would capture its own frame instead.
#define BIONIC_SETJMP_SAVE(env)                                                   \
    __asm__ volatile(                                                              \
        "movq %%rbx, 0(%0)\n\t" "movq %%rbp, 8(%0)\n\t" "movq %%r12, 16(%0)\n\t"  \
        "movq %%r13, 24(%0)\n\t" "movq %%r14, 32(%0)\n\t" "movq %%r15, 40(%0)\n\t"  \
        "leaq 8(%%rsp), %%rdx\n\t" "movq %%rdx, 48(%0)\n\t"                        \
        "movq (%%rsp), %%rdx\n\t" "movq %%rdx, 56(%0)\n\t"                          \
        :                                                                         \
        : "r"(env)                                                                \
        : "rdx", "memory")

// Optional trace: proves which implementation the guest's setjmp@plt reaches.
static bool setjmp_trace_enabled() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_TRACE_SETJMP");
        return value != nullptr && value[0] != '\0';
    }();
    return enabled;
}

SHIM_SYSV __attribute__((returns_twice)) int api_setjmp(void* env) {
    BIONIC_SETJMP_SAVE(env);
    if (env) {
        // +64 __mask_was_saved, +68 padding, +72..+87 __saved_mask.
        memset(static_cast<char*>(env) + 64, 0, kJmpBufSize - 64);
    }
    if (setjmp_trace_enabled()) {
        fprintf(stderr, "[setjmp] env=%p ret=%p\n", env, __builtin_return_address(0));
        fflush(stderr);
    }
    return 0;
}

// bionic's sigsetjmp(env, savemask).  The guest's signal mask is never
// restored on this port, but the buffer is 96 bytes, so the extra 8 bytes
// are cleared as well -- and never a byte beyond the buffer.
SHIM_SYSV __attribute__((returns_twice)) int api_sigsetjmp(void* env, int savemask) {
    (void) savemask;
    BIONIC_SETJMP_SAVE(env);
    if (env) {
        memset(static_cast<char*>(env) + 64, 0, kSigJmpBufSize - 64);
    }
    if (setjmp_trace_enabled()) {
        fprintf(stderr, "[sigsetjmp] env=%p ret=%p\n", env, __builtin_return_address(0));
        fflush(stderr);
    }
    return 0;
}

SHIM_SYSV __attribute__((noreturn)) void api_longjmp(void* env, int value) {
    int rv = value ? value : 1;
    __asm__ volatile(
        "movq 0(%0), %%rbx\n\t"
        "movq 8(%0), %%rbp\n\t"
        "movq 16(%0), %%r12\n\t"
        "movq 24(%0), %%r13\n\t"
        "movq 32(%0), %%r14\n\t"
        "movq 40(%0), %%r15\n\t"
        "movq 48(%0), %%rsp\n\t"
        "movl %1, %%eax\n\t"
        "jmpq *56(%0)\n\t"
        :
        : "r"(env), "r"(rv)
        : "rax", "rbx", "rbp", "r12", "r13", "r14", "r15", "memory");
    __builtin_unreachable();
}

// siglongjmp has longjmp's semantics on this port: the buffer already holds
// everything the jump needs.
SHIM_SYSV __attribute__((noreturn)) void api_siglongjmp(void* env, int value) {
    api_longjmp(env, value);
}

// ---------------------------------------------------------------------------
// mbsrtowcs: UTF-8 -> UTF-32 (bionic wchar_t = 4 bytes), stateless.
// ---------------------------------------------------------------------------

size_t utf8_decode(const char* input, size_t limit, uint32_t& out) {
    unsigned char c0 = static_cast<unsigned char>(input[0]);
    if (c0 < 0x80) {
        out = c0;
        return 1;
    }
    int extra = c0 >= 0xf0 ? 3 : c0 >= 0xe0 ? 2 : c0 >= 0xc0 ? 1 : -1;
    if (extra < 0 || static_cast<size_t>(extra) + 1 > limit) {
        out = 0xfffd;
        return 0;
    }
    uint32_t value = c0 & (extra == 1 ? 0x1f : extra == 2 ? 0x0f : 0x07);
    for (int i = 1; i <= extra; ++i) {
        unsigned char ci = static_cast<unsigned char>(input[i]);
        if ((ci & 0xc0) != 0x80) {
            out = 0xfffd;
            return 0;
        }
        value = (value << 6) | (ci & 0x3f);
    }
    out = value;
    return static_cast<size_t>(extra) + 1;
}

SHIM_SYSV uint64_t api_mbsrtowcs(uint32_t* dst, const char** src, uint64_t len, void*) {
    if (!src || !*src) return 0;
    const char* cursor = *src;
    uint64_t produced = 0;
    while (*cursor) {
        if (dst && produced >= len) {
            errno = E2BIG;
            return static_cast<uint64_t>(-1);
        }
        uint32_t code = 0;
        size_t used = utf8_decode(cursor, 4, code);
        if (!used) {
            errno = guest_errno::from_host(EILSEQ);
            return static_cast<uint64_t>(-1);
        }
        if (dst) dst[produced] = code;
        ++produced;
        cursor += used;
    }
    if (dst && produced < len) {
        dst[produced] = 0;
        *src = nullptr; // completed
    }
    return produced;
}

// ---------------------------------------------------------------------------
// ALPHA (Stage 5): the libc.so imports that the measured guest-ELF closure
// still needs (libc++_shared.so, libminecraftpe.so, libconscrypt_jni.so, ...).
//
// The measurement behind this list is in sigma-workspace/symbol-diff and in
// the whole-closure gate log (alpha-workspace/cxxload/gate-all.log).
//
// Everything below is a fixed-argument SysV function. A guest variadic call
// is compatible with a fixed-argument callee: SysV hands the variadic
// arguments over in the same registers and the callee ignores the ones the
// caller did not supply. Functions whose argument COUNT depends on the
// format string (swprintf/asprintf) keep using the guest bridge ELF
// forwarders instead - see libc-shim/win32/bridge-libc.c.
// ---------------------------------------------------------------------------

// Mirror of the shim's ShimFILE (win32/stdio.cpp). Only the descriptor and
// the pushback slot are touched here; the static_assert catches a size
// change in stdio.cpp.
struct ShimFileMirror {
    uint32_t flags;
    int fd;
    int ungetch;
    uint32_t ungetwch;
};
static_assert(sizeof(ShimFileMirror) == 16, "ShimFILE layout changed in stdio.cpp");

// WEOF for the guest's 32-bit wchar_t/wint_t.
constexpr int kWEOF = -1;
constexpr uint32_t kGuestWEOF = 0xffffffffu;
constexpr uint32_t kFileError = 4;
constexpr uint32_t kFileEof = 8;

// exit() / _exit() are NOT registered here.
//
// ALPHA (Stage 5): this file used to publish a stand-in that only logged the
// request. add_extras_symbols() runs after add_misc_symbols() and the libc
// symbol table keeps the last entry per name, so the stand-in shadowed
// misc.cpp's real implementations and the guest kept running past its own
// exit() call. misc.cpp owns the atexit/__cxa_atexit chain and now publishes
// both symbols.

// ctype: the C locale only (no locale-dependent classification).
SHIM_SYSV int api_islower(int c) { return (c >= 'a' && c <= 'z') ? 1 : 0; }
SHIM_SYSV int api_isspace(int c) { return (c == ' ' || (c >= 0x09 && c <= 0x0d)) ? 1 : 0; }
SHIM_SYSV int api_isxdigit(int c) {
    return ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) ? 1 : 0;
}

// Credentials: the guest runs as an ordinary user.
SHIM_SYSV unsigned int api_geteuid() { return 0; }
SHIM_SYSV unsigned int api_getuid() { return 0; }

// drand48 family: 48-bit LCG; lrand48 returns the top 31 bits.
unsigned long long g_rand48_state = 0x1234ABCD330EULL;

unsigned long long rand48_next() {
    g_rand48_state = (0x5DEECE66DULL * g_rand48_state + 0xBULL) & 0xFFFFFFFFFFFFULL;
    return g_rand48_state;
}

SHIM_SYSV long api_lrand48() { return static_cast<long>(rand48_next() >> 17); }
SHIM_SYSV long api_srand48(long seedval) {
    g_rand48_state = ((static_cast<unsigned long long>(seedval) & 0xFFFFFFFFFFFFULL) << 16) | 0x330EULL;
    return 0;
}
SHIM_SYSV double api_drand48() {
    return static_cast<double>(rand48_next()) / 281474976710656.0;
}

// Itanium ABI: a pure virtual call that reaches the definition is fatal.
SHIM_SYSV void api___cxa_pure_virtual() {
    fprintf(stderr, "[shim] pure virtual method called\n");
    fflush(stderr);
    abort();
}

// ---------------------------------------------------------------------------
// Wide-character stdio on the shim's own stream objects. The guest stream is
// a ShimFILE (see the mirror above) and the shim does no buffering, so a
// wide character is UTF-8 encoded bytes on the underlying descriptor.
// ---------------------------------------------------------------------------

size_t utf8_encode(uint32_t code, char* out) {
    if (code <= 0x7F) {
        out[0] = static_cast<char>(code);
        return 1;
    }
    if (code <= 0x7FF) {
        out[0] = static_cast<char>(0xC0 | (code >> 6));
        out[1] = static_cast<char>(0x80 | (code & 0x3F));
        return 2;
    }
    if (code >= 0xD800 && code <= 0xDFFF) return 0;
    if (code <= 0xFFFF) {
        out[0] = static_cast<char>(0xE0 | (code >> 12));
        out[1] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (code & 0x3F));
        return 3;
    }
    if (code > 0x10FFFF) return 0;
    out[0] = static_cast<char>(0xF0 | (code >> 18));
    out[1] = static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (code & 0x3F));
    return 4;
}

// Decode one well-formed UTF-8 scalar. kGuestWEOF reports an encoding error;
// `limit` is always the actual readable byte count, never a rounded-up four.
uint32_t utf8_decode_one(const unsigned char* data, size_t limit, size_t* used) {
    *used = 0;
    if (!data || !limit) return kGuestWEOF;
    unsigned char first = data[0];
    if (first <= 0x7F) {
        *used = 1;
        return first;
    }
    unsigned expected;
    uint32_t value;
    uint32_t minimum;
    if (first >= 0xC2 && first <= 0xDF) {
        expected = 2; value = first & 0x1F; minimum = 0x80;
    } else if (first >= 0xE0 && first <= 0xEF) {
        expected = 3; value = first & 0x0F; minimum = 0x800;
    } else if (first >= 0xF0 && first <= 0xF4) {
        expected = 4; value = first & 0x07; minimum = 0x10000;
    } else {
        *used = 1;
        return kGuestWEOF;
    }
    if (limit < expected) { *used = 1; return kGuestWEOF; }
    for (unsigned i = 1; i < expected; ++i) {
        if ((data[i] & 0xC0) != 0x80) { *used = 1; return kGuestWEOF; }
        value = (value << 6) | (data[i] & 0x3F);
    }
    if (value < minimum || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
        *used = 1;
        return kGuestWEOF;
    }
    *used = expected;
    return value;
}

SHIM_SYSV int api_fputwc(int wc, void* handle) {
    auto* file = static_cast<ShimFileMirror*>(handle);
    if (!file || file->fd < 0) { errno = EBADF; return kWEOF; }
    if (wc < 0) { errno = guest_errno::from_host(EILSEQ); return kWEOF; }
    char bytes[4];
    size_t length = utf8_encode(static_cast<uint32_t>(wc), bytes);
    if (!length) { errno = guest_errno::from_host(EILSEQ); return kWEOF; }
    size_t done = 0;
    while (done < length) {
        intptr_t put = _write(file->fd, bytes + done, static_cast<unsigned>(length - done));
        if (put <= 0) { file->flags |= kFileError; return kWEOF; }
        done += static_cast<size_t>(put);
    }
    return wc;
}

SHIM_SYSV int api_getwc(void* handle) {
    auto* file = static_cast<ShimFileMirror*>(handle);
    if (!file || file->fd < 0) { errno = EBADF; return kWEOF; }
    if (file->ungetwch != kGuestWEOF) {
        uint32_t code = file->ungetwch;
        file->ungetwch = kGuestWEOF;
        return static_cast<int>(code);
    }
    unsigned char buffer[4];
    if (file->ungetch >= 0) {
        buffer[0] = static_cast<unsigned char>(file->ungetch);
        file->ungetch = -1;
    } else {
        int got = _read(file->fd, buffer, 1);
        if (got < 0) { file->flags |= kFileError; return kWEOF; }
        if (got == 0) { file->flags |= kFileEof; return kWEOF; }
    }
    unsigned expected = buffer[0] <= 0x7F ? 1
                      : buffer[0] >= 0xC2 && buffer[0] <= 0xDF ? 2
                      : buffer[0] >= 0xE0 && buffer[0] <= 0xEF ? 3
                      : buffer[0] >= 0xF0 && buffer[0] <= 0xF4 ? 4 : 0;
    if (!expected) { errno = guest_errno::from_host(EILSEQ); file->flags |= kFileError; return kWEOF; }
    for (unsigned have = 1; have < expected; ++have) {
        int got = _read(file->fd, buffer + have, 1);
        if (got <= 0) {
            if (got == 0) file->flags |= kFileEof;
            errno = guest_errno::from_host(EILSEQ);
            file->flags |= kFileError;
            return kWEOF;
        }
    }
    size_t used = 0;
    uint32_t code = utf8_decode_one(buffer, expected, &used);
    if (code == kGuestWEOF) { errno = guest_errno::from_host(EILSEQ); file->flags |= kFileError; return kWEOF; }
    return static_cast<int>(code);
}

SHIM_SYSV int api_ungetwc(int wc, void* handle) {
    auto* file = static_cast<ShimFileMirror*>(handle);
    if (!file || file->fd < 0) { errno = EBADF; return kWEOF; }
    if (wc < 0 || file->ungetwch != kGuestWEOF) return kWEOF;
    char encoded[4];
    if (!utf8_encode(static_cast<uint32_t>(wc), encoded)) { errno = guest_errno::from_host(EILSEQ); return kWEOF; }
    file->ungetwch = static_cast<uint32_t>(wc);
    file->flags &= ~kFileEof;
    return wc;
}

// ---------------------------------------------------------------------------
// vswprintf: the fixed-argument half of swprintf. The guest bridge ELF
// (bridge-libc.c) owns the variadic entry point and hands the argument
// block over as a SysV va_list tag.
// ---------------------------------------------------------------------------

struct SysVVaTag {
    unsigned int gp_offset;
    unsigned int fp_offset;
    void* overflow_arg_area;
    void* reg_save_area;
};

unsigned long long va_gp(SysVVaTag* tag) {
    unsigned long long value;
    if (tag->gp_offset < 48) {
        value = *reinterpret_cast<unsigned long long*>(
                static_cast<char*>(tag->reg_save_area) + tag->gp_offset);
        tag->gp_offset += 8;
    } else {
        value = *reinterpret_cast<unsigned long long*>(tag->overflow_arg_area);
        tag->overflow_arg_area = static_cast<char*>(tag->overflow_arg_area) + 8;
    }
    return value;
}

double va_fp(SysVVaTag* tag) {
    double value;
    if (tag->fp_offset < 176) {
        value = *reinterpret_cast<double*>(static_cast<char*>(tag->reg_save_area) + tag->fp_offset);
        tag->fp_offset += 16;
    } else {
        value = *reinterpret_cast<double*>(tag->overflow_arg_area);
        tag->overflow_arg_area = static_cast<char*>(tag->overflow_arg_area) + 8;
    }
    return value;
}

// Length modifiers: 0 none, 1 h, 2 hh, 3 l, 4 ll, 5 z/j/t (64-bit here).
long long va_int(SysVVaTag* tag, int length) {
    unsigned long long raw = va_gp(tag);
    switch (length) {
    case 1: return static_cast<short>(raw);
    case 2: return static_cast<signed char>(raw);
    case 0: return static_cast<int>(raw); // only the low half is defined for int
    default: return static_cast<long long>(raw);
    }
}

SHIM_SYSV int api_vswprintf(uint32_t* buffer, size_t count, const uint32_t* format, SysVVaTag* tag) {
    if (!format || !tag || (!buffer && count))
        return -1;
    std::vector<uint32_t> out;
    const uint32_t* p = format;
    char scratch[512];
    while (*p) {
        if (*p != U'%') {
            out.push_back(*p++);
            continue;
        }
        ++p;
        bool left = false, zero = false, plus = false, space = false, alt = false;
        for (;;) {
            if (*p == U'-') { left = true; ++p; }
            else if (*p == U'0') { zero = true; ++p; }
            else if (*p == U'+') { plus = true; ++p; }
            else if (*p == U' ') { space = true; ++p; }
            else if (*p == U'#') { alt = true; ++p; }
            else break;
        }
        int width = 0;
        if (*p == U'*') {
            width = static_cast<int>(va_gp(tag));
            if (width < 0) { width = -width; left = true; }
            ++p;
        } else {
            while (*p >= U'0' && *p <= U'9')
                width = width * 10 + static_cast<int>(*p++ - U'0');
        }
        int precision = -1;
        if (*p == U'.') {
            ++p;
            precision = 0;
            if (*p == U'*') {
                precision = static_cast<int>(va_gp(tag));
                ++p;
            } else {
                while (*p >= U'0' && *p <= U'9')
                    precision = precision * 10 + static_cast<int>(*p++ - U'0');
            }
        }
        int length = 0;
        bool wide_string = false;
        switch (*p) {
        case U'h': ++p; length = (*p == U'h') ? (++p, 2) : 1; break;
        case U'l':
            ++p;
            if (*p == U'l') { ++p; length = 4; }
            else { length = 3; wide_string = true; }
            break;
        case U'z': case U'j': case U't': ++p; length = 5; break;
        default: break;
        }
        uint32_t conv = *p;
        if (conv == 0)
            break;
        ++p;

        if (conv == U'%') {
            out.push_back(U'%');
            continue;
        }

        // Numeric conversions are rendered by the host's narrow printf (its
        // flag set matches the guest's apart from the thousands separator,
        // which the guest never asks for in a wide format).
        std::string spec = "%";
        if (left) spec += '-';
        if (plus) spec += '+';
        if (space) spec += ' ';
        if (alt) spec += '#';
        if (zero) spec += '0';
        if (width > 0) spec += std::to_string(width);
        if (precision >= 0) { spec += '.'; spec += std::to_string(precision); }

        std::vector<uint32_t> text;
        bool pad = false;
        switch (conv) {
        case U'd': case U'i': {
            long long value = va_int(tag, length);
            if (length == 0 || length == 1 || length == 2) {
                spec += 'd';
                snprintf(scratch, sizeof scratch, spec.c_str(), static_cast<int>(value));
            } else {
                spec += "ll";
                spec += 'd';
                snprintf(scratch, sizeof scratch, spec.c_str(), value);
            }
            break;
        }
        case U'u': case U'x': case U'X': case U'o': {
            unsigned long long value = static_cast<unsigned long long>(va_int(tag, length));
            if (length == 0 || length == 1 || length == 2) {
                spec += static_cast<char>(conv);
                snprintf(scratch, sizeof scratch, spec.c_str(), static_cast<unsigned int>(value));
            } else {
                spec += "ll";
                spec += static_cast<char>(conv);
                snprintf(scratch, sizeof scratch, spec.c_str(), value);
            }
            break;
        }
        case U'f': case U'F': case U'e': case U'E': case U'g': case U'G': {
            double value = va_fp(tag);
            spec += static_cast<char>(conv);
            snprintf(scratch, sizeof scratch, spec.c_str(), value);
            break;
        }
        case U'p': {
            void* value = reinterpret_cast<void*>(static_cast<uintptr_t>(va_gp(tag)));
            spec += 'p';
            snprintf(scratch, sizeof scratch, spec.c_str(), value);
            break;
        }
        case U'c': {
            int value = static_cast<int>(va_gp(tag));
            text.push_back(static_cast<uint32_t>(value));
            pad = true;
            break;
        }
        case U's': {
            if (wide_string) {
                static const uint32_t null_text[] = {'(', 'n', 'u', 'l', 'l', ')', 0};
                const uint32_t* source = reinterpret_cast<const uint32_t*>(va_gp(tag));
                if (!source) source = null_text;
                for (; *source; ++source) {
                    if (precision >= 0 && static_cast<int>(text.size()) >= precision)
                        break;
                    if (*source > 0x10FFFF || (*source >= 0xD800 && *source <= 0xDFFF)) {
                        errno = guest_errno::from_host(EILSEQ);
                        return -1;
                    }
                    text.push_back(*source);
                }
            } else {
                const char* source = reinterpret_cast<const char*>(va_gp(tag));
                if (!source) source = "(null)";
                const auto* bytes = reinterpret_cast<const unsigned char*>(source);
                size_t length = strlen(source);
                size_t offset = 0;
                while (offset < length) {
                    if (precision >= 0 && static_cast<int>(text.size()) >= precision)
                        break;
                    size_t used = 0;
                    uint32_t code = utf8_decode_one(bytes + offset, length - offset, &used);
                    if (code == kGuestWEOF) { errno = guest_errno::from_host(EILSEQ); return -1; }
                    text.push_back(code);
                    offset += used;
                }
            }
            pad = true;
            break;
        }
        default:
            // Unknown conversion: reproduce it verbatim, as glibc does.
            out.push_back(U'%');
            out.push_back(conv);
            continue;
        }

        if (conv != U'c' && conv != U's') {
            for (const char* c = scratch; *c; ++c)
                text.push_back(static_cast<unsigned char>(*c));
        }
        if (pad && static_cast<int>(text.size()) < width) {
            size_t fill = static_cast<size_t>(width) - text.size();
            if (left) {
                out.insert(out.end(), text.begin(), text.end());
                out.insert(out.end(), fill, U' ');
            } else {
                out.insert(out.end(), fill, U' ');
                out.insert(out.end(), text.begin(), text.end());
            }
        } else {
            out.insert(out.end(), text.begin(), text.end());
        }
    }

    if (out.size() + 1 > count)
        return -1;
    for (size_t i = 0; i < out.size(); ++i)
        buffer[i] = out[i];
    buffer[out.size()] = 0;
    return static_cast<int>(out.size());
}

} // namespace

void add_extras_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"setjmp", (void*)api_setjmp},
        {"_setjmp", (void*)api_setjmp},
        {"longjmp", (void*)api_longjmp},
        {"_longjmp", (void*)api_longjmp},
        // CINDER 2026-12-02: the host CRT's __sigsetjmp writes 200 bytes
        // (64 registers + 8 + a 128-byte signal mask) into the guest's
        // 96-byte sigjmp_buf and overwrites its stack frame the same way
        // api_setjmp used to.  The guest's own bionic-ABI implementations
        // have to win here.
        {"sigsetjmp", (void*)api_sigsetjmp},
        {"__sigsetjmp", (void*)api_sigsetjmp},
        {"siglongjmp", (void*)api_siglongjmp},
        {"mbsrtowcs", (void*)api_mbsrtowcs},
        // ALPHA (Stage 5): closure gap, see the block comment above.
        {"islower", (void*)api_islower},
        {"isspace", (void*)api_isspace},
        {"isxdigit", (void*)api_isxdigit},
        {"geteuid", (void*)api_geteuid},
        {"getuid", (void*)api_getuid},
        {"lrand48", (void*)api_lrand48},
        {"srand48", (void*)api_srand48},
        {"drand48", (void*)api_drand48},
        {"__cxa_pure_virtual", (void*)api___cxa_pure_virtual},
        {"fputwc", (void*)api_fputwc},
        {"getwc", (void*)api_getwc},
        {"ungetwc", (void*)api_ungetwc},
        {"vswprintf", (void*)api_vswprintf},
    });
}

} // namespace shim::win32

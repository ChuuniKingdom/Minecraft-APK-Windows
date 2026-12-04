// GAMMA (Stage 4): stdio for the guest. Bionic's FILE is opaque and private,
// so the guest never touches host CRT FILE objects: every FILE* in guest code
// comes from this implementation. printf-family formatting walks the guest's
// SysV va_list tag directly (the Windows compiler cannot va_start in SysV
// code, so true variadic entry points live in the cross-compiled bridge ELF,
// which forwards here with the tag pointer).
//
// Bionic LP64 notes baked into the formatter:
//   - long / size_t / ssize_t / ptrdiff_t / intmax_t are ALL 8 bytes, so
//     %ld %zu %zd %td %jd must format full 64-bit values (the Win64 host
//     long is 4 bytes; casting through it would truncate).
//   - int arguments arrive in 8-byte slots; narrow to the exact width.
#include "abi.h"
#include "dev_random.h"
#include "mce-bridge.h"
#include "path_rewrite.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>

namespace shim::win32 {
namespace {

// ------------------------------------------------------------------ FILE
enum FileFlags : uint32_t {
    kReadable = 1,
    kWritable = 2,
    kError = 4,
    kEof = 8,
};

constexpr uint32_t kGuestWEOF = 0xffffffffu;

struct ShimFILE {
    uint32_t flags;
    int fd;
    int ungetch; // -1 when empty
    uint32_t ungetwch; // kGuestWEOF when empty; one full 32-bit guest wchar_t
};

static_assert(sizeof(ShimFILE) == 16, "private ShimFILE layout");

// Bionic's FILE is opaque to the guest, but its SIZE and ORDER are part of the
// ABI the guest links against. Bionic's <stdio.h> declares
//
//     extern FILE __sF[3];
//     #define stdin  (&__sF[0])
//     #define stdout (&__sF[1])
//     #define stderr (&__sF[2])
//
// so guest code built against bionic's headers reaches the standard streams by
// POINTER ARITHMETIC on __sF instead of loading a "stdout" symbol. Bionic's
// public struct is `char __private[152]` on LP64, so the stride is 152 (0x98)
// bytes:
//
//     emulator-dev/android_bionic/libc/include/bits/struct_file.h
//     emulator-dev/android_bionic/libc/stdio/stdio.cpp  (__sF[3], stdin..stderr)
//
// The guest's libc++abi does exactly this: its verbose terminate handler
// computes __sF + 0x130 (= __sF[2] = stderr) and hands that to fwrite().
//
// The shim's __sF used to be three 16-byte ShimFILEs in a row, so the guest's
// arithmetic ran off the end of the array and produced a garbage FILE*; every
// guest-side diagnostic (the terminate message, for one) was written to that
// garbage handle and silently dropped.
//
// Each slot is therefore padded out to bionic's stride and keeps the shim's
// ShimFILE-compatible prefix at offset 0, so BOTH the guest's pointer
// arithmetic (__sF + 0x98 == stdout) and the shim's own handle handling
// (flags at 0, fd at 4) land on the same bytes.
constexpr size_t kBionicFileSize = 0x98;
struct ShimFileSlot {
    ShimFILE file;
    uint8_t pad[kBionicFileSize - sizeof(ShimFILE)];
};
static_assert(sizeof(ShimFileSlot) == kBionicFileSize, "bionic FILE stride");
static_assert(offsetof(ShimFileSlot, file) == 0, "ShimFILE prefix must stay at offset 0");

// bionic stdin/stdout/stderr are pointers INTO __sF[3]; publish the pointer
// variables' addresses so guest loads of "stdout" yield &g_sF[1].file.
ShimFileSlot g_sF[3] = {
    {{kReadable, 0, -1, kGuestWEOF}, {}},
    {{kReadable | kWritable, 1, -1, kGuestWEOF}, {}},
    {{kReadable | kWritable, 2, -1, kGuestWEOF}, {}},
};
ShimFILE* g_stdin_ptr = &g_sF[0].file;
ShimFILE* g_stdout_ptr = &g_sF[1].file;
ShimFILE* g_stderr_ptr = &g_sF[2].file;

bool parse_open_mode(const char* mode, int& flags, bool& truncate, bool& append) {
    if (!mode || !*mode) return false;

    bool read = false;
    bool write = false;
    bool have_base = false;
    bool update = false;
    truncate = false;
    append = false;

    for (const char* m = mode; *m; ++m) {
        switch (*m) {
            case 'r':
                if (have_base) return false;
                read = true;
                have_base = true;
                break;
            case 'w':
                if (have_base) return false;
                write = true;
                have_base = true;
                truncate = true;
                break;
            case 'a':
                if (have_base) return false;
                write = true;
                have_base = true;
                append = true;
                break;
            case '+':
                update = true;
                break;
            case 'b':
            case 'c':
            case 'e':
                break;
            default:
                return false;
        }
    }
    if (!have_base) return false;

    if (update) {
        flags = _O_RDWR;
    } else if (read) {
        flags = _O_RDONLY;
    } else {
        flags = _O_WRONLY;
    }
    return true;
}

uint32_t stream_flags_for(int open_flags) {
    uint32_t flags = 0;
    if (open_flags != _O_WRONLY) flags |= kReadable;
    if (open_flags != _O_RDONLY) flags |= kWritable;
    return flags;
}

bool is_standard_stream(const ShimFILE* file) {
    return file == &g_sF[0].file || file == &g_sF[1].file || file == &g_sF[2].file;
}

std::wstring utf8_wide(const char* path) {
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring wide(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide.data(), size);
    return wide;
}

// A guest path first goes through the client's redirection table (see
// path_rewrite.h) and only then becomes a Windows path.
std::wstring path_wide(const char* path) {
    if (!path) return {};
    const std::string rewritten = rewrite_path(path);
    return utf8_wide(rewritten.c_str());
}

SHIM_SYSV void* api_fopen(const char* path, const char* mode) {
    if (!path || !mode) { errno = EINVAL; return nullptr; }
    int flags = 0;
    bool truncate = false;
    bool append = false;
    if (!parse_open_mode(mode, flags, truncate, append)) {
        errno = EINVAL;
        return nullptr;
    }
    // ARGENT 2026-12-03: the guest's random device has no file behind it.
    // Opening it must succeed, because a guest that fails to open it aborts
    // (see dev_random.h).
    if (dev_random::is_random_device_path(path)) {
        int random_fd = dev_random::open_random_device();
        if (random_fd < 0) return nullptr;
        auto* random_file = static_cast<ShimFILE*>(std::malloc(sizeof(ShimFILE)));
        if (!random_file) { _close(random_fd); dev_random::forget_device(random_fd); errno = ENOMEM; return nullptr; }
        *random_file = {stream_flags_for(flags), random_fd, -1, kGuestWEOF};
        return random_file;
    }
    // ARGENT 2026-12-04: the rest of the guest's /dev area.  A FILE* on
    // /dev/null must open (bionic's init and libmaesdk reference the path)
    // and its writes are discarded by the host "NUL" device itself; reads on
    // /dev/zero are answered by the fread hook below.
    if (dev_random::is_null_device_path(path) || dev_random::is_zero_device_path(path)) {
        const bool null_path = dev_random::is_null_device_path(path);
        int device_fd = null_path ? dev_random::open_null_device() : dev_random::open_zero_device();
        if (device_fd < 0) return nullptr;
        auto* device_file = static_cast<ShimFILE*>(std::malloc(sizeof(ShimFILE)));
        if (!device_file) {
            _close(device_fd);
            dev_random::forget_device(device_fd);
            errno = ENOMEM;
            return nullptr;
        }
        *device_file = {stream_flags_for(flags), device_fd, -1, kGuestWEOF};
        return device_file;
    }
    int host = _O_BINARY | _O_NOINHERIT | flags;
    if (truncate) host |= _O_CREAT | _O_TRUNC;
    if (append) host |= _O_CREAT | _O_APPEND;
    std::wstring wide = path_wide(path);
    if (wide.empty()) { errno = EINVAL; return nullptr; }
    int fd = _wopen(wide.c_str(), host, _S_IREAD | _S_IWRITE);
    if (fd < 0) return nullptr;
    auto* file = static_cast<ShimFILE*>(std::malloc(sizeof(ShimFILE)));
    if (!file) { _close(fd); errno = ENOMEM; return nullptr; }
    *file = {stream_flags_for(flags), fd, -1, kGuestWEOF};
    return file;
}

SHIM_SYSV void* api_fdopen(int fd, const char* mode) {
    if (fd < 0 || !mode) { errno = EINVAL; return nullptr; }
    int flags = 0;
    bool truncate = false;
    bool append = false;
    if (!parse_open_mode(mode, flags, truncate, append)) {
        errno = EINVAL;
        return nullptr;
    }
    auto* file = static_cast<ShimFILE*>(std::malloc(sizeof(ShimFILE)));
    if (!file) { errno = ENOMEM; return nullptr; }
    *file = {stream_flags_for(flags), fd, -1, kGuestWEOF};
    return file;
}

SHIM_SYSV int api_fclose(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file) { errno = EBADF; return EOF; }
    int result = 0;
    if (file->fd < 0 && file->flags == 0) {
        errno = EBADF;
        result = EOF;
    } else {
        if (file->fd >= 0) {
            // ARGENT 2026-12-03: the virtual devices are forgotten
            // before their descriptor is closed, because the number can be
            // handed out again afterwards.
            if (dev_random::is_virtual_device(file->fd)) dev_random::forget_device(file->fd);
            result = _close(file->fd);
        }
        file->fd = -1;
        file->flags = 0;
        file->ungetch = -1;
        file->ungetwch = kGuestWEOF;
    }
    if (!is_standard_stream(file)) std::free(file);
    return result ? EOF : 0;
}

// Reuse the caller's ShimFILE object so guest code that retains the FILE*
// observes the redirected stream.  The replacement is opened before the
// stream is touched: if opening fails, the original fd and its ownership stay
// intact and the stream remains usable.
SHIM_SYSV void* api_freopen(const char* path, const char* mode, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !path || !mode) { errno = EINVAL; return nullptr; }

    int flags = 0;
    bool truncate = false;
    bool append = false;
    if (!parse_open_mode(mode, flags, truncate, append)) {
        errno = EINVAL;
        return nullptr;
    }

    std::wstring wide = path_wide(path);
    if (wide.empty()) { errno = EINVAL; return nullptr; }
    int host = _O_BINARY | _O_NOINHERIT | flags;
    if (truncate) host |= _O_CREAT | _O_TRUNC;
    if (append) host |= _O_CREAT | _O_APPEND;
    // ARGENT 2026-12-04: the emulated /dev entries are freopen targets as
    // well - redirecting a stream to /dev/null is the classic way to silence
    // it, and a literal open would go looking for a file called "dev\null".
    int new_fd = -1;
    if (dev_random::is_random_device_path(path)) {
        new_fd = dev_random::open_random_device();
    } else if (dev_random::is_null_device_path(path)) {
        new_fd = dev_random::open_null_device();
    } else if (dev_random::is_zero_device_path(path)) {
        new_fd = dev_random::open_zero_device();
    } else {
        new_fd = _wopen(wide.c_str(), host, _S_IREAD | _S_IWRITE);
    }
    if (new_fd < 0) return nullptr;

    int old_fd = file->fd;
    file->fd = new_fd;
    file->flags = stream_flags_for(flags);
    file->ungetch = -1;
    file->ungetwch = kGuestWEOF;
    // ARGENT 2026-12-04: forget a replaced virtual device before its
    // descriptor number can be handed out again - a stale registration would
    // hijack the reads of whichever file reuses the number.
    if (old_fd >= 0 && old_fd != new_fd) {
        dev_random::forget_device(old_fd);
        _close(old_fd);
    }
    if (append) _lseeki64(file->fd, 0, SEEK_END);
    return file;
}

SHIM_SYSV int api_fflush(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    // No write buffering; flush commits nothing for regular files.
    if (file && file->fd >= 0) return _commit(file->fd) == 0 ? 0 : EOF;
    return 0;
}

SHIM_SYSV size_t api_fread(void* output, size_t size, size_t count, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !output || size == 0 || count == 0) return 0;
    size_t total = size * count;
    size_t done = 0;
    if (file->ungetch >= 0 && total) {
        *static_cast<unsigned char*>(output) = static_cast<unsigned char>(file->ungetch);
        file->ungetch = -1;
        done = 1;
    }
    // ARGENT 2026-12-03: a read from the random device never reaches end of
    // file: every byte is fresh entropy.
    if (dev_random::device_kind(file->fd) == dev_random::DeviceKind::Random) {
        int filled = dev_random::fill_random(static_cast<char*>(output) + done, total - done);
        if (filled < 0) { file->flags |= kError; return done / size; }
        done += static_cast<size_t>(filled);
        return done / size;
    }
    // ARGENT 2026-12-04: /dev/zero reads are an endless run of zero bytes,
    // and /dev/null reads report end of file like Linux's does.
    if (dev_random::device_kind(file->fd) == dev_random::DeviceKind::Zero) {
        dev_random::fill_zero(static_cast<char*>(output) + done, total - done);
        return total / size;
    }
    if (dev_random::device_kind(file->fd) == dev_random::DeviceKind::Null) {
        file->flags |= kEof;
        return done / size;
    }
    while (done < total) {
        intptr_t got = _read(file->fd, static_cast<char*>(output) + done,
                             static_cast<unsigned>(total - done));
        if (got < 0) { file->flags |= kError; break; }
        if (got == 0) { file->flags |= kEof; break; }
        done += static_cast<size_t>(got);
    }
    return done / size;
}

SHIM_SYSV size_t api_fwrite(const void* input, size_t size, size_t count, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !input || size == 0 || count == 0) return 0;
    size_t total = size * count;
    size_t done = 0;
    while (done < total) {
        intptr_t put = _write(file->fd, static_cast<const char*>(input) + done,
                              static_cast<unsigned>(total - done));
        if (put < 0) { file->flags |= kError; break; }
        done += static_cast<size_t>(put);
    }
    return done / size;
}

SHIM_SYSV char* api_fgets(char* output, int size, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !output || size <= 0) return nullptr;
    int written = 0;
    while (written < size - 1) {
        int c;
        if (file->ungetch >= 0) {
            c = file->ungetch;
            file->ungetch = -1;
        } else {
            unsigned char byte = 0;
            intptr_t got = _read(file->fd, &byte, 1);
            if (got < 0) { file->flags |= kError; return written ? output : nullptr; }
            if (got == 0) { file->flags |= kEof; return written ? output : nullptr; }
            c = byte;
        }
        output[written++] = static_cast<char>(c);
        if (c == '\n') break;
    }
    output[written] = '\0';
    return output;
}

SHIM_SYSV int api_fgetc(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file) return EOF;
    if (file->ungetch >= 0) {
        int c = file->ungetch;
        file->ungetch = -1;
        return c;
    }
    unsigned char byte = 0;
    intptr_t got = _read(file->fd, &byte, 1);
    if (got < 0) { file->flags |= kError; return EOF; }
    if (got == 0) { file->flags |= kEof; return EOF; }
    return byte;
}

SHIM_SYSV int api_ungetc(int c, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || c == EOF) return EOF;
    file->ungetch = static_cast<unsigned char>(c);
    file->flags &= ~kEof;
    return c;
}

SHIM_SYSV int api_fputc(int c, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file) return EOF;
    unsigned char byte = static_cast<unsigned char>(c);
    if (_write(file->fd, &byte, 1) != 1) { file->flags |= kError; return EOF; }
    return byte;
}

SHIM_SYSV int api_fputs(const char* text, void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !text) return EOF;
    size_t length = strlen(text);
    if (!length) return 0;
    if (_write(file->fd, text, static_cast<unsigned>(length)) != static_cast<intptr_t>(length)) {
        file->flags |= kError;
        return EOF;
    }
    return 0;
}

SHIM_SYSV int api_puts(const char* text) {
    if (!text) return EOF;
    size_t length = strlen(text);
    ShimFILE* out = g_stdout_ptr;
    if (_write(out->fd, text, static_cast<unsigned>(length)) != static_cast<intptr_t>(length)) {
        out->flags |= kError;
        return EOF;
    }
    if (_write(out->fd, "\n", 1) != 1) { out->flags |= kError; return EOF; }
    return 0;
}

SHIM_SYSV int api_fseek(void* handle, int64_t offset, int whence) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file) return -1;
    file->ungetch = -1;
    file->ungetwch = kGuestWEOF;
    file->flags &= ~kEof;
    if (_lseeki64(file->fd, offset, whence) < 0) { file->flags |= kError; return -1; }
    return 0;
}

SHIM_SYSV int64_t api_ftell(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file) return -1;
    return _lseeki64(file->fd, 0, SEEK_CUR);
}

SHIM_SYSV void api_rewind(void* handle) {
    api_fseek(handle, 0, SEEK_SET);
    auto* file = static_cast<ShimFILE*>(handle);
    if (file) file->flags &= ~kError;
}

SHIM_SYSV int api_feof(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    return file && (file->flags & kEof) ? 1 : 0;
}
SHIM_SYSV int api_ferror(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    return file && (file->flags & kError) ? 1 : 0;
}
SHIM_SYSV void api_clearerr(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (file) file->flags &= ~(kEof | kError);
}
SHIM_SYSV int api_fileno(void* handle) {
    auto* file = static_cast<ShimFILE*>(handle);
    return file ? file->fd : -1;
}
SHIM_SYSV int api_setvbuf(void*, char*, int, size_t) { return 0; }

SHIM_SYSV int api_remove(const char* path) {
    if (!path) { errno = EINVAL; return -1; }
    std::wstring wide = path_wide(path);
    if (wide.empty()) { errno = EINVAL; return -1; }
    if (_wunlink(wide.c_str()) == 0) return 0;
    return _wrmdir(wide.c_str());
}

SHIM_SYSV void* api_tmpfile() {
    char path[MAX_PATH];
    char file[MAX_PATH];
    if (!GetTempPathA(MAX_PATH, path)) return nullptr;
    if (!GetTempFileNameA(path, "mce", 0, file)) return nullptr;
    int fd = _open(file, _O_CREAT | _O_RDWR | _O_TEMPORARY | _O_BINARY | _O_NOINHERIT,
                   _S_IREAD | _S_IWRITE);
    if (fd < 0) return nullptr;
    auto* handle = static_cast<ShimFILE*>(std::malloc(sizeof(ShimFILE)));
    if (!handle) { _close(fd); return nullptr; }
    *handle = {kReadable | kWritable, fd, -1, kGuestWEOF};
    return handle;
}

SHIM_SYSV void api_perror(const char* message) {
    const char* text = message && *message ? message : "";
    std::string line = text;
    if (*text) line += ": ";
    // errno is redirected to the guest's cell (see guest_errno_cell.h), so it
    // carries Linux's numbering. The host's strerror expects a host number,
    // so the value has to be translated first - otherwise perror() reports a
    // message for the wrong error.
    line += strerror(guest_errno::to_host(errno));
    line += "\n";
    ShimFILE* err = g_stderr_ptr;
    _write(err->fd, line.data(), static_cast<unsigned>(line.size()));
}

// ---------------------------------------------------- SysV va_list walker
// reg_save_area: rdi@0 rsi@8 rdx@16 rcx@24 r8@32 r9@40, xmm0@48..xmm7@168.
uint64_t va_next_gp(SysVVaTag* tag) {
    uint64_t value;
    if (tag->gp_offset < 48) {
        value = *reinterpret_cast<uint64_t*>(static_cast<char*>(tag->reg_save_area) + tag->gp_offset);
        tag->gp_offset += 8;
    } else {
        value = *reinterpret_cast<uint64_t*>(tag->overflow_arg_area);
        tag->overflow_arg_area = static_cast<char*>(tag->overflow_arg_area) + 8;
    }
    return value;
}

double va_next_fp(SysVVaTag* tag) {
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

// ------------------------------------------------------- printf formatter
struct OutBuf {
    std::string* out;
    void put(char c) { out->push_back(c); }
    void write(const char* text, size_t count) { out->append(text, count); }
    size_t length() const { return out->size(); }
};

void pad(OutBuf& out, char filler, size_t amount) {
    for (size_t i = 0; i < amount; ++i) out.put(filler);
}

// flags bits: 1 '+', 2 ' ', 4 '0', 8 '#', 16 '-'
void emit_number(OutBuf& out, uint64_t value, bool negative, unsigned base, bool upper,
                 int precision, int width, char flags) {
    char digits[80];
    const char* alphabet = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    bool nonzero = value != 0;
    int used = 0;
    do {
        digits[used++] = alphabet[value % base];
        value /= base;
    } while (value);
    while (used < precision) digits[used++] = '0';

    bool hash_zero = (flags & 8) && base == 8 && (used == 0 || digits[used - 1] != '0');
    bool hash_hex = (flags & 8) && base == 16 && nonzero;
    char sign = negative ? '-' : (flags & 1) ? '+' : (flags & 2) ? ' ' : 0;
    size_t prefix = (sign ? 1u : 0u) + (hash_zero ? 1u : 0u) + (hash_hex ? 2u : 0u);
    size_t body = static_cast<size_t>(used) + prefix;
    // An omitted width is -1. Never cast that sentinel to size_t: doing so
    // turns every ordinary %d/%x into an effectively unbounded padding loop.
    size_t field_width = width > 0 ? static_cast<size_t>(width) : 0;

    if (!(flags & 0x10) && !(flags & 4) && body < field_width)
        pad(out, ' ', field_width - body);
    if (sign) out.put(sign);
    if (hash_hex) out.write(upper ? "0X" : "0x", 2);
    if (hash_zero) out.put('0');
    if (!(flags & 0x10) && (flags & 4) && body < field_width)
        pad(out, '0', field_width - body);
    while (used) out.put(digits[--used]);
    if ((flags & 0x10) && body < field_width)
        pad(out, ' ', field_width - body);
}

// UCRT prints 3-digit exponents (1.5e+000); bionic/glibc print 2 (1.5e+00).
void normalize_exponent(char* number) {
    char* e = strchr(number, 'e');
    if (!e) return;
    ++e;
    if (*e == '+' || *e == '-') ++e;
    if (strlen(e) == 3 && e[0] == '0') {
        e[0] = e[1];
        e[1] = e[2];
        e[2] = '\0';
    }
}

void emit_float(OutBuf& out, double value, char conversion, int precision, int width, char flags) {
    if (precision < 0) precision = 6;
    char spec[32];
    snprintf(spec, sizeof(spec), "%%.%d%c", precision, conversion);
    char number[512];
    snprintf(number, sizeof(number), spec, value);
    normalize_exponent(number);

    const char* text = number;
    char sign = 0;
    if (*text == '-') { sign = '-'; ++text; }
    else if (flags & 1) sign = '+';
    else if (flags & 2) sign = ' ';

    size_t body = strlen(text) + (sign ? 1 : 0);
    size_t field_width = width > 0 ? static_cast<size_t>(width) : 0;
    if (!(flags & 0x10) && !(flags & 4) && body < field_width)
        pad(out, ' ', field_width - body);
    if (sign) out.put(sign);
    if ((flags & 4) && body < field_width)
        pad(out, '0', field_width - body);
    out.write(text, strlen(text));
    if ((flags & 0x10) && body < field_width)
        pad(out, ' ', field_width - body);
}

int format_walk(OutBuf& out, const char* format, SysVVaTag* tag) {
    for (const char* p = format; *p; ++p) {
        if (*p != '%') {
            out.put(*p);
            continue;
        }
        ++p;
        char flags = 0;
        for (;; ++p) {
            if (*p == '-') flags |= 0x10;
            else if (*p == '+') flags |= 1;
            else if (*p == ' ') flags |= 2;
            else if (*p == '#') flags |= 8;
            else if (*p == '0') flags |= 4;
            else break;
        }
        int width = -1;
        if (*p == '*') {
            width = static_cast<int>(va_next_gp(tag));
            if (width < 0) { width = -width; flags |= 0x10; }
            ++p;
        } else {
            bool saw_digit = false;
            width = 0;
            while (*p >= '0' && *p <= '9') { width = width * 10 + (*p - '0'); ++p; saw_digit = true; }
            if (!saw_digit) width = -1;
        }
        int precision = -1;
        if (*p == '.') {
            ++p;
            precision = 0;
            if (*p == '*') { precision = static_cast<int>(va_next_gp(tag)); ++p; }
            else {
                while (*p >= '0' && *p <= '9') { precision = precision * 10 + (*p - '0'); ++p; }
            }
        }
        // 0 none, 1 hh, 2 h, 3 l, 4 ll, 5 j, 6 z, 7 t, 8 L
        int length = 0;
        switch (*p) {
            case 'h': ++p; length = (*p == 'h') ? (++p, 1) : 2; break;
            case 'l': ++p; length = (*p == 'l') ? (++p, 4) : 3; break;
            case 'j': ++p; length = 5; break;
            case 'z': ++p; length = 6; break;
            case 't': ++p; length = 7; break;
            case 'L': ++p; length = 8; break;
            case 'q': ++p; length = 4; break;
            default: break;
        }
        char conversion = *p;
        if (!conversion) break;
        // Keep p on the conversion character. The for-loop's ++p advances to
        // the next literal; incrementing here as well skips that literal and
        // walks beyond the terminating NUL when the format ends in a conversion.

        switch (conversion) {
            case '%': out.put('%'); break;
            case 'c': {
                char c = static_cast<char>(va_next_gp(tag));
                if (width > 1 && !(flags & 0x10)) pad(out, ' ', static_cast<size_t>(width) - 1);
                out.put(c);
                if (width > 1 && (flags & 0x10)) pad(out, ' ', static_cast<size_t>(width) - 1);
                break;
            }
            case 's': {
                const char* text = reinterpret_cast<const char*>(va_next_gp(tag));
                if (!text) text = "(null)";
                size_t count = precision >= 0
                    ? strnlen(text, static_cast<size_t>(precision))
                    : strlen(text);
                if (width > 0 && static_cast<size_t>(width) > count && !(flags & 0x10))
                    pad(out, ' ', static_cast<size_t>(width) - count);
                out.write(text, count);
                if (width > 0 && static_cast<size_t>(width) > count && (flags & 0x10))
                    pad(out, ' ', static_cast<size_t>(width) - count);
                break;
            }
            case 'd': case 'i': {
                int64_t value = static_cast<int64_t>(va_next_gp(tag));
                switch (length) {
                    case 1: value = static_cast<signed char>(value); break;
                    case 2: value = static_cast<short>(value); break;
                    case 0: value = static_cast<int>(value); break;
                    default: break; // 3,4,5,6,7: LP64 long/ll/j/z/t stay 64-bit
                }
                emit_number(out, static_cast<uint64_t>(value < 0 ? -static_cast<uint64_t>(value) : static_cast<uint64_t>(value)),
                            value < 0, 10, false, precision, width, flags);
                break;
            }
            case 'o': case 'u': case 'x': case 'X': {
                uint64_t value = va_next_gp(tag);
                switch (length) {
                    case 1: value = static_cast<unsigned char>(value); break;
                    case 2: value = static_cast<unsigned short>(value); break;
                    case 0: value = static_cast<unsigned int>(value); break;
                    default: break; // 3,4,5,6,7: stay 64-bit
                }
                unsigned base = conversion == 'o' ? 8 : conversion == 'u' ? 10 : 16;
                emit_number(out, value, false, base, conversion == 'X', precision, width, flags);
                break;
            }
            case 'p': {
                uint64_t value = va_next_gp(tag);
                if (!value) {
                    const char* nil = "(nil)";
                    out.write(nil, 5);
                } else {
                    emit_number(out, value, false, 16, false, 0, width, flags);
                }
                break;
            }
            case 'n': {
                void* target = reinterpret_cast<void*>(va_next_gp(tag));
                switch (length) {
                    case 1: *static_cast<signed char*>(target) = static_cast<signed char>(out.length()); break;
                    case 2: *static_cast<short*>(target) = static_cast<short>(out.length()); break;
                    case 3: case 4: case 5: case 6: case 7:
                        *static_cast<int64_t*>(target) = static_cast<int64_t>(out.length()); break;
                    default: *static_cast<int*>(target) = static_cast<int>(out.length()); break;
                }
                break;
            }
            case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A': {
                double value = va_next_fp(tag);
                emit_float(out, value, conversion, precision, width, flags);
                break;
            }
            default:
                // Unknown conversion: emit verbatim and keep going.
                out.put('%');
                out.put(conversion);
                break;
        }
    }
    return static_cast<int>(out.length());
}

std::string format_string(const char* format, SysVVaTag* tag) {
    std::string text;
    text.reserve(256);
    OutBuf out {&text};
    format_walk(out, format, tag);
    return text;
}

SHIM_SYSV int api_vfprintf(void* handle, const char* format, SysVVaTag* tag) {
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !format) return -1;
    std::string text = format_string(format, tag);
    size_t done = api_fwrite(text.data(), 1, text.size(), file);
    return static_cast<int>(done);
}

SHIM_SYSV int api_vprintf(const char* format, SysVVaTag* tag) {
    return api_vfprintf(g_stdout_ptr, format, tag);
}

SHIM_SYSV int api_vsnprintf(char* buffer, size_t size, const char* format, SysVVaTag* tag) {
    if (!format) return -1;
    std::string text = format_string(format, tag);
    if (buffer && size) {
        size_t copy = text.size() < size - 1 ? text.size() : size - 1;
        memcpy(buffer, text.data(), copy);
        buffer[copy] = '\0';
    }
    return static_cast<int>(text.size());
}

// bionic snprintf: non-va_list entry; the variadic args arrive as a SysVVaTag
// pointer (same bridge mechanism as vsnprintf).
SHIM_SYSV int api_snprintf(char* buffer, size_t size, const char* format, SysVVaTag* tag) {
    return api_vsnprintf(buffer, size, format, tag);
}

SHIM_SYSV int api_vsprintf(char* buffer, const char* format, SysVVaTag* tag) {
    if (!buffer || !format) return -1;
    std::string text = format_string(format, tag);
    memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    return static_cast<int>(text.size());
}

// bionic vasprintf: format into a freshly allocated buffer (guest frees with
// free()). Variadic entry via SysVVaTag tag pointer, same as vsprintf.
// Added by T81bd 2026-11-29 to unblock libc++_shared.so load (mcpeprobe gate).
SHIM_SYSV int api_vasprintf(char** strp, const char* format, SysVVaTag* tag) {
    if (!strp || !format) return -1;
    std::string text = format_string(format, tag);
    char* buf = static_cast<char*>(std::malloc(text.size() + 1));
    if (!buf) return -1;
    memcpy(buf, text.data(), text.size() + 1);
    *strp = buf;
    return static_cast<int>(text.size());
}

// FORTIFY v-family: the compiler-known destination size arrives as an extra
// argument. Overflow is a contract violation in the game binary; report loudly
// (matching bionic's fortify abort) instead of silently corrupting memory.
void fortify_overflow_abort(const char* what) {
    fprintf(stderr, "[shim] FORTIFY: %s\n", what);
    fflush(stderr);
    ExitProcess(134);
}

SHIM_SYSV int api_vsnprintf_chk(char* buffer, size_t supplied_size, int,
                                size_t compiler_size, const char* format,
                                SysVVaTag* tag) {
    if (supplied_size > compiler_size) fortify_overflow_abort("vsnprintf overflow");
    return api_vsnprintf(buffer, supplied_size, format, tag);
}

SHIM_SYSV int api_vsprintf_chk(char* buffer, int, size_t compiler_size,
                               const char* format, SysVVaTag* tag) {
    if (!buffer || !format) return -1;
    std::string text = format_string(format, tag);
    if (text.size() + 1 > compiler_size) fortify_overflow_abort("vsprintf overflow");
    memcpy(buffer, text.data(), text.size());
    buffer[text.size()] = '\0';
    return static_cast<int>(text.size());
}

// -------------------------------------------------------- scanf engine
struct InBuf {
    const char* start;
    const char* data;
    const char* limit;
    int peek() { return data < limit ? static_cast<unsigned char>(*data) : EOF; }
    int next() { return data < limit ? static_cast<unsigned char>(*data++) : EOF; }
    bool at_end() { return data >= limit; }
    void skip_ws() {
        while (data < limit && (*data == ' ' || (*data >= 0x09 && *data <= 0x0d))) ++data;
    }
    size_t consumed() const { return static_cast<size_t>(data - start); }
};

// Returns number of assignments; EOF when input ends before any conversion.
int scan_core(const char* input, const char* format, SysVVaTag* tag) {
    InBuf in {input, input, input + strlen(input)};
    const char* f = format;
    int assigned = 0;
    bool any = false;

    auto pull_pointer = [&]() -> void* {
        return reinterpret_cast<void*>(va_next_gp(tag));
    };

    while (*f) {
        if (*f == ' ' || (*f >= 0x09 && *f <= 0x0d)) {
            in.skip_ws();
            ++f;
            continue;
        }
        if (*f != '%') {
            if (in.at_end()) return any ? assigned : EOF;
            if (in.next() != static_cast<unsigned char>(*f)) return any ? assigned : EOF;
            ++f;
            continue;
        }
        ++f;
        bool suppressed = false;
        if (*f == '*') { suppressed = true; ++f; }
        int width = -1;
        if (*f >= '0' && *f <= '9') {
            width = 0;
            while (*f >= '0' && *f <= '9') { width = width * 10 + (*f - '0'); ++f; }
        }
        int length = 0; // 0 none, 1 hh, 2 h, 3 l, 4 ll, 5 j, 6 z, 7 t, 8 L
        switch (*f) {
            case 'h': ++f; length = (*f == 'h') ? (++f, 1) : 2; break;
            case 'l': ++f; length = (*f == 'l') ? (++f, 4) : 3; break;
            case 'j': ++f; length = 5; break;
            case 'z': ++f; length = 6; break;
            case 't': ++f; length = 7; break;
            case 'L': ++f; length = 8; break;
            default: break;
        }
        char conversion = *f++;
        any = true;

        switch (conversion) {
            case '%': {
                in.skip_ws();
                if (in.next() != '%') return assigned;
                break;
            }
            case 'c': {
                if (width < 0) width = 1;
                char* out = suppressed ? nullptr : static_cast<char*>(pull_pointer());
                for (int i = 0; i < width; ++i) {
                    int c = in.next();
                    if (c == EOF) return assigned;
                    if (out) out[i] = static_cast<char>(c);
                }
                if (!suppressed) ++assigned;
                break;
            }
            case 's': {
                in.skip_ws();
                if (in.at_end()) return assigned;
                char* out = suppressed ? nullptr : static_cast<char*>(pull_pointer());
                int used = 0;
                while (!in.at_end() && in.peek() != ' ' && !(in.peek() >= 0x09 && in.peek() <= 0x0d)) {
                    if (width > 0 && used >= width) break;
                    if (out) out[used] = static_cast<char>(in.next());
                    else in.next();
                    ++used;
                }
                if (out) out[used] = '\0';
                if (!suppressed) ++assigned;
                break;
            }
            case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': {
                in.skip_ws();
                if (in.at_end()) return assigned;
                char token[70];
                int used = 0;
                int base = conversion == 'x' || conversion == 'X' ? 16
                         : conversion == 'o' ? 8 : 10;
                bool is_signed = conversion == 'd' || conversion == 'i';
                if (in.peek() == '+' || in.peek() == '-') {
                    token[used++] = static_cast<char>(in.next());
                }
                if (base == 16 && in.peek() == '0') {
                    if (used < 69) token[used++] = static_cast<char>(in.next());
                    if ((in.peek() == 'x' || in.peek() == 'X') && used < 69) {
                        token[used++] = static_cast<char>(in.next());
                    }
                }
                while (!in.at_end() && used < 69) {
                    char c = static_cast<char>(in.peek());
                    bool ok = (c >= '0' && c <= '9') ||
                              (base == 16 && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
                    if (!ok) break;
                    token[used++] = c;
                    in.next();
                }
                if (!used || (used == 1 && (token[0] == '+' || token[0] == '-'))) return assigned;
                token[used] = '\0';
                if (suppressed) break;
                void* target = pull_pointer();
                if (conversion == 'i') {
                    const char* t = token;
                    int detected = 10;
                    if (t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) detected = 16;
                    else if (t[0] == '0' && t[1]) detected = 8;
                    base = detected;
                }
                // strtoull already applies a leading minus modulo 2^64. Using
                // it for signed conversions and negating again turns -7 into +7.
                int64_t signed_value = is_signed
                    ? static_cast<int64_t>(strtoll(token, nullptr, base))
                    : static_cast<int64_t>(strtoull(token, nullptr, base));
                // bionic long/intmax_t/size_t/ptrdiff_t = 8 bytes.
                switch (length) {
                    case 1: *static_cast<signed char*>(target) = static_cast<signed char>(signed_value); break;
                    case 2: *static_cast<short*>(target) = static_cast<short>(signed_value); break;
                    case 3: case 4: case 5: case 6: case 7:
                        *static_cast<int64_t*>(target) = signed_value; break;
                    default: *static_cast<int*>(target) = static_cast<int>(signed_value); break;
                }
                ++assigned;
                break;
            }
            case 'n': {
                void* target = pull_pointer();
                switch (length) {
                    case 1: *static_cast<signed char*>(target) = static_cast<signed char>(in.consumed()); break;
                    case 2: *static_cast<short*>(target) = static_cast<short>(in.consumed()); break;
                    case 3: case 4: case 5: case 6: case 7:
                        *static_cast<int64_t*>(target) = static_cast<int64_t>(in.consumed()); break;
                    default: *static_cast<int*>(target) = static_cast<int>(in.consumed()); break;
                }
                break;
            }
            case 'f': case 'e': case 'g': case 'E': case 'F': case 'G': case 'a': case 'A': {
                in.skip_ws();
                if (in.at_end()) return assigned;
                char token[340];
                int used = 0;
                while (!in.at_end() && used < 330) {
                    char c = static_cast<char>(in.peek());
                    bool ok = (c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' ||
                              c == 'e' || c == 'E';
                    if (!ok) break;
                    token[used++] = c;
                    in.next();
                }
                if (!used) return assigned;
                token[used] = '\0';
                if (suppressed) break;
                void* target = pull_pointer();
                if (length == 8 || length == 3 || length == 4) {
                    *static_cast<double*>(target) = strtod(token, nullptr);
                } else {
                    *static_cast<float*>(target) = strtof(token, nullptr);
                }
                ++assigned;
                break;
            }
            case '[': {
                bool negate = false;
                if (*f == '^') { negate = true; ++f; }
                const char* set_start = f;
                if (*f == ']') ++f;
                while (*f && *f != ']') ++f;
                size_t set_length = static_cast<size_t>(f - set_start);
                if (*f == ']') ++f;
                char* out = suppressed ? nullptr : static_cast<char*>(pull_pointer());
                int used = 0;
                while (!in.at_end() && (width < 0 || used < width)) {
                    char c = static_cast<char>(in.peek());
                    bool in_set = set_length && memchr(set_start, c, set_length) != nullptr;
                    if (in_set == negate) break;
                    if (out) out[used] = c;
                    ++used;
                    in.next();
                }
                if (!used) return assigned;
                if (out) out[used] = '\0';
                if (!suppressed) ++assigned;
                break;
            }
            default:
                return assigned;
        }
    }
    return assigned;
}

SHIM_SYSV int api_vsscanf(const char* input, const char* format, SysVVaTag* tag) {
    if (!input || !format) return EOF;
    return scan_core(input, format, tag);
}

SHIM_SYSV int api_vfscanf(void* handle, const char* format, SysVVaTag* tag) {
    // Rare path: slurp the whole stream then scan.
    auto* file = static_cast<ShimFILE*>(handle);
    if (!file || !format) return EOF;
    std::string content;
    char chunk[4096];
    for (;;) {
        size_t got = api_fread(chunk, 1, sizeof(chunk), file);
        if (!got) break;
        content.append(chunk, got);
    }
    return scan_core(content.c_str(), format, tag);
}

// -------------------------------------------------------- android log sink
void (*g_log_sink)(int priority, const char* tag, const char* text) = nullptr;

SHIM_SYSV int api_log_vprint(int priority, const char* tag, const char* format, SysVVaTag* tag_list) {
    if (!format) return -1;
    std::string text = format_string(format, tag_list);
    if (g_log_sink) g_log_sink(priority, tag, text.c_str());
    else {
        std::string line = tag ? std::string("[") + tag + "] " : "";
        line += text;
        line += "\n";
        _write(2, line.data(), static_cast<unsigned>(line.size()));
        OutputDebugStringA(line.c_str());
    }
    return 1;
}

} // namespace

SHIM_SYSV int api___android_log_vprint(int priority, const char* tag, const char* format,
                                       SysVVaTag* tag_list) {
    return api_log_vprint(priority, tag, format, tag_list);
}

void set_android_log_sink(void (*sink)(int, const char*, const char*)) {
    g_log_sink = sink;
}

void add_stdio_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"fopen", (void*)api_fopen}, {"fdopen", (void*)api_fdopen},
        {"freopen", (void*)api_freopen}, {"freopen64", (void*)api_freopen},
        {"fclose", (void*)api_fclose}, {"fflush", (void*)api_fflush},
        {"fread", (void*)api_fread}, {"fwrite", (void*)api_fwrite},
        {"fgets", (void*)api_fgets}, {"fgetc", (void*)api_fgetc},
        {"getc", (void*)api_fgetc}, {"ungetc", (void*)api_ungetc},
        {"fputc", (void*)api_fputc}, {"putc", (void*)api_fputc},
        {"fputs", (void*)api_fputs}, {"puts", (void*)api_puts},
        {"fseek", (void*)api_fseek}, {"fseeko", (void*)api_fseek},
        {"ftell", (void*)api_ftell}, {"ftello", (void*)api_ftell},
        {"rewind", (void*)api_rewind},
        {"feof", (void*)api_feof}, {"ferror", (void*)api_ferror},
        {"clearerr", (void*)api_clearerr}, {"fileno", (void*)api_fileno},
        {"setvbuf", (void*)api_setvbuf},
        {"remove", (void*)api_remove}, {"tmpfile", (void*)api_tmpfile},
        {"perror", (void*)api_perror},
        {"vfprintf", (void*)api_vfprintf}, {"vprintf", (void*)api_vprintf},
        {"vsnprintf", (void*)api_vsnprintf}, {"vsprintf", (void*)api_vsprintf},
        {"snprintf", (void*)api_snprintf},
        {"vasprintf", (void*)api_vasprintf},
        {"vsscanf", (void*)api_vsscanf}, {"vfscanf", (void*)api_vfscanf},
        {"__vsnprintf_chk", (void*)api_vsnprintf_chk},
        {"__vsprintf_chk", (void*)api_vsprintf_chk},
        {"__android_log_vprint", (void*)api___android_log_vprint},
        // data symbols: publish addresses of the pointer variables (and the
        // __sF array itself) so guest loads resolve to the FILE pointers.
        {"stdin", (void*)&g_stdin_ptr},
        {"stdout", (void*)&g_stdout_ptr},
        {"stderr", (void*)&g_stderr_ptr},
        {"__sF", (void*)&g_sF[0]},
    });
}

} // namespace shim::win32

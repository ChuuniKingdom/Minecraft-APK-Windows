#include <libc_shim.h>
#include "abi.h"
#include "dev_random.h"
#include "path_rewrite.h"
#include "pipe_trace.h"
#include "socket_io.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <windows.h>
#include <winioctl.h>

namespace shim::win32 {
namespace {

struct bionic_timespec {
    int64_t tv_sec;
    int64_t tv_nsec;
};

// Exact Android x86_64 struct stat layout (not the LLP64 Windows stat layout).
struct bionic_stat {
    uint64_t st_dev;
    uint64_t st_ino;
    uint64_t st_nlink;
    uint32_t st_mode;
    uint32_t st_uid;
    uint32_t st_gid;
    uint32_t pad0;
    uint64_t st_rdev;
    int64_t st_size;
    int64_t st_blksize;
    int64_t st_blocks;
    bionic_timespec st_atim;
    bionic_timespec st_mtim;
    bionic_timespec st_ctim;
    int64_t reserved[3];
};
static_assert(sizeof(bionic_stat) == 144, "Android x86_64 stat ABI changed");

std::wstring utf8_to_wide(const char* text) {
    if (!text) return {};
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, result.data(), size);
    return result;
}

// A guest path first goes through the client's redirection table (see
// path_rewrite.h) and only then becomes a Windows path. Without the
// redirection "/proc/cpuinfo" would be looked up as "C:\proc\cpuinfo" and the
// guest's cpuinfo parser would fail and abort the game.
std::wstring path_to_wide(const char* path) {
    if (!path) return {};
    const std::string rewritten = rewrite_path(path);
    return utf8_to_wide(rewritten.c_str());
}

// LYRA 2026-12-01: a diagnostic trace for the guest's file access.
//
// The guest's EventsSDK opens a SQLite database through this open(). When
// that open fails, the guest only reports SQLite's error code ("unable to
// open database file"), which does not say which path was used - and the
// path is the only thing that matters here, because SQLite does not create
// the directory that holds the database.
//
// The trace is off unless MCPELAUNCHER_TRACE_OPEN is set, because the guest
// opens a lot of files. The value "all" traces every call, any other value
// traces only the failures and the database files.
bool trace_enabled() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_TRACE_OPEN");
        return value != nullptr && value[0] != '\0';
    }();
    return enabled;
}

bool trace_everything() {
    static const bool every = []() {
        const char* value = getenv("MCPELAUNCHER_TRACE_OPEN");
        return value != nullptr && strcmp(value, "all") == 0;
    }();
    return every;
}

// Prints the guest's path next to the host path it was rewritten to, so the
// redirection table can be checked against what the guest actually asked for.
//
// Only failures and database files are printed by default: the guest opens
// hundreds of files per second and a trace of all of them would slow the
// startup down enough to change the behaviour that is being measured.
void trace_path(const char* what, const char* path, int result) {
    if (!trace_enabled()) return;
    const std::string host = path ? rewrite_path(path) : std::string();
    const bool database = host.find(".db") != std::string::npos;
    if (result >= 0 && !database && !trace_everything()) return;
    fprintf(stderr, "[%s] guest='%s' host='%s' rc=%d errno=%d\n", what,
            path ? path : "(null)", host.c_str(), result,
            result < 0 ? errno : 0);
    fflush(stderr);
}

void copy_stat(const struct _stat64& source, bionic_stat* target) {
    *target = {};
    target->st_dev = source.st_dev;
    target->st_ino = source.st_ino;
    target->st_nlink = source.st_nlink;
    target->st_mode = source.st_mode;
    target->st_uid = source.st_uid;
    target->st_gid = source.st_gid;
    target->st_rdev = source.st_rdev;
    target->st_size = source.st_size;
    target->st_blksize = 4096;
    target->st_blocks = (source.st_size + 511) / 512;
    target->st_atim = {source.st_atime, 0};
    target->st_mtim = {source.st_mtime, 0};
    target->st_ctim = {source.st_ctime, 0};
}

// ARGENT 2026-12-03: the stat of the guest's random device.
//
// The device is a character device without a size, exactly like
// /dev/urandom on Linux.  The guest's libc++ checks the mode, so the mode
// has to carry S_IFCHR (0020000) and the permissions of the device (0666).
void copy_random_device_stat(bionic_stat* target) {
    *target = {};
    target->st_dev = 1;
    target->st_ino = 1;
    target->st_nlink = 1;
    target->st_mode = 0020000 | 0666;
    target->st_rdev = 0x0103;  // makedev(1, 3): the random device
    target->st_blksize = 1024;
    target->st_blocks = 0;
    target->st_size = 0;
    const int64_t now = static_cast<int64_t>(time(nullptr));
    target->st_atim = {now, 0};
    target->st_mtim = {now, 0};
    target->st_ctim = {now, 0};
}

// A failing host call has to leave the guest's errno cell with the guest's
// numbering.
//
// The shim's `errno` is the guest's cell (see guest_errno_cell.h), while a
// failing CRT call writes the *host's* errno slot, which the guest never
// sees. Without this the guest keeps reading whatever value it happened to
// hold before: SQLite, for example, checks for ENOENT after a failed stat,
// and a stale value makes it treat a missing database file as a hard I/O
// error (SQLITE_CANTOPEN) instead of creating it.
//
// The host's value is read immediately after the failing call, before any
// other host call can overwrite it.
void errno_from_host() { errno = guest_errno::from_host(guest_errno::host_errno()); }

SHIM_SYSV int api_open(const char* path, int android_flags, int mode) {
    // LYRA 2026-12-01: unconditional entry trace.
    //
    // The trace below only prints for a failure or a database file, so an
    // early return (an empty path) stayed invisible. The guest's SQLite
    // database open is the case that matters here: the guest aborts with an
    // uncaught Xal::Exception when it fails, and nothing in the log said
    // which entry point was used.
    {
        const char* value = getenv("MCPELAUNCHER_TRACE_OPEN");
        if (value != nullptr && value[0] != '\0') {
            fprintf(stderr, "[open] guest='%s' flags=0x%x O_CREAT=%d\n",
                    path ? path : "(null)", android_flags,
                    (android_flags & 0x40) ? 1 : 0);
            fflush(stderr);
        }
    }
    // ARGENT 2026-12-03: the guest's random device.
    //
    // The guest's libc++ builds std::random_device from the device path as
    // its token, and the constructor throws when the open fails.  An
    // exception that nobody catches ends the guest with SIGABRT (exit code
    // 134), which is how the Xbox Live sign-in died with "random_device
    // failed to open /dev/urandom: No such file or directory".
    //
    // /dev/random is answered the same way: it is the blocking variant of
    // the same device, and a guest that asks for it must not abort either.
    if (dev_random::is_random_device_path(path)) {
        int fd = dev_random::open_random_device();
        trace_path("open", path, fd);
        return fd;
    }
    // ARGENT 2026-12-04: the rest of the guest's /dev area.  /dev/null is
    // referenced by libmaesdk and by bionic's libc_init_common; a literal
    // open would go looking for a file called "dev\null" next to the
    // executable (or worse, create one).  /dev/zero has no reference in this
    // guest but is answered anyway (see dev_random.h).
    if (dev_random::is_null_device_path(path)) {
        int fd = dev_random::open_null_device();
        trace_path("open", path, fd);
        return fd;
    }
    if (dev_random::is_zero_device_path(path)) {
        int fd = dev_random::open_zero_device();
        trace_path("open", path, fd);
        return fd;
    }
    int flags = _O_BINARY | _O_NOINHERIT;
    switch (android_flags & 3) {
        case 0: flags |= _O_RDONLY; break;
        case 1: flags |= _O_WRONLY; break;
        case 2: flags |= _O_RDWR; break;
        default: errno = EINVAL; return -1;
    }
    if (android_flags & 0x40) flags |= _O_CREAT;
    if (android_flags & 0x80) flags |= _O_EXCL;
    if (android_flags & 0x200) flags |= _O_TRUNC;
    if (android_flags & 0x400) flags |= _O_APPEND;
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    int fd = _wopen(wide.c_str(), flags, mode);
    if (fd < 0) errno_from_host();
    trace_path("open", path, fd);
    if (fd >= 0) {
        // ALPHA (Stage 5): remember the guest's own view of the flags so that
        // fcntl(F_GETFL) can report Linux values back.
        note_guest_fd_flags(fd, android_flags);
    }
    return fd;
}

SHIM_SYSV int api_close(int fd) {
    // ALPHA (Stage 5): drop the tracked status flags before the descriptor
    // number can be handed out again.
    forget_guest_fd_flags(fd);
    // ARGENT 2026-12-02: the opt-in pipe tracer forgets the descriptor too,
    // because the number can be reused for a different kind of handle.
    pipe_trace_close(fd);
    // ARGENT 2026-12-03: the virtual devices are forgotten as well,
    // because the descriptor number can be handed out again afterwards.
    if (dev_random::is_virtual_device(fd)) dev_random::forget_device(fd);
    return _close(fd);
}

SHIM_SYSV intptr_t api_read(int fd, void* data, size_t size) {
    if (size > 0x7ffff000) size = 0x7ffff000;
    // ARGENT 2026-12-02: the guest call site has to be captured here, inside
    // the shim function: a helper's return address would point into the shim.
    const void* caller = SHIM_CALLER_ADDRESS();
    intptr_t result;
    switch (dev_random::device_kind(fd)) {
        case dev_random::DeviceKind::Random:
            // The device has no content: every read returns fresh entropy.
            result = dev_random::fill_random(data, size);
            break;
        case dev_random::DeviceKind::Zero:
            // ARGENT 2026-12-04: /dev/zero reads are an endless run of zero
            // bytes.
            result = dev_random::fill_zero(data, size);
            break;
        case dev_random::DeviceKind::Null:
            // /dev/null reads report end of file, like Linux's does (the
            // host "NUL" device would report the same thing, but the read
            // goes through this hook for every registered kind).
            result = 0;
            break;
        default:
            result = _read(fd, data, static_cast<unsigned>(size));
            // ARGENT (2026-12-04): a socket is not a file.  ReadFile() on a
            // Winsock socket fails with ERROR_INVALID_HANDLE, so a guest that
            // reads its UDP socket with read() - which is what the multiplayer
            // transport does - never sees a byte.  A failed read on a socket is
            // the only case that needs the socket layer, so the check stays off
            // the hot path for the guest's file reads.
            if (result < 0 && guest_fd_is_socket(fd))
                result = guest_socket_read(fd, data, size);
            break;
    }
    pipe_trace_io("read", fd, size, result, caller);
    return result;
}

SHIM_SYSV intptr_t api_write(int fd, const void* data, size_t size) {
    if (size > 0x7ffff000) size = 0x7ffff000;
    // ARGENT 2026-12-02: the guest call site has to be captured here, inside
    // the shim function: a helper's return address would point into the shim.
    const void* caller = SHIM_CALLER_ADDRESS();
    // ARGENT (2026-12-04): the mirror image of the read() case above - a
    // write() on a socket has to go out as send().
    intptr_t result = _write(fd, data, static_cast<unsigned>(size));
    if (result < 0 && guest_fd_is_socket(fd))
        result = guest_socket_write(fd, data, size);
    pipe_trace_io("write", fd, size, result, caller);
    return result;
}

SHIM_SYSV int64_t api_lseek(int fd, int64_t offset, int whence) {
    // ARGENT 2026-12-03: the virtual devices have no position.  Linux accepts
    // a seek on /dev/urandom and ignores it, and the guest's libc++ seeks
    // to the start of the device before it reads.
    if (dev_random::is_virtual_device(fd)) return 0;
    return _lseeki64(fd, offset, whence);
}

SHIM_SYSV int api_stat(const char* path, bionic_stat* output) {
    // ARGENT 2026-12-03: the virtual devices have no file behind them, but
    // the guest is allowed to stat them.
    if (dev_random::is_virtual_device_path(path)) {
        copy_random_device_stat(output);
        return 0;
    }
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    struct _stat64 value {};
    int result = _wstat64(wide.c_str(), &value);
    if (result != 0) errno_from_host();
    trace_path("stat", path, result);
    if (!result) copy_stat(value, output);
    return result;
}

SHIM_SYSV int api_fstat(int fd, bionic_stat* output) {
    // ARGENT 2026-12-03: the virtual devices report themselves as character
    // devices, exactly like their Linux counterparts do.
    if (dev_random::is_virtual_device(fd)) {
        copy_random_device_stat(output);
        return 0;
    }
    struct _stat64 value {};
    int result = _fstat64(fd, &value);
    if (result != 0) errno_from_host();
    if (!result) copy_stat(value, output);
    return result;
}

SHIM_SYSV int api_unlink(const char* path) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    int result = _wunlink(wide.c_str());
    if (result != 0) errno_from_host();
    trace_path("unlink", path, result);
    return result;
}

SHIM_SYSV int api_mkdir(const char* path, int) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    int result = _wmkdir(wide.c_str());
    if (result != 0) errno_from_host();
    trace_path("mkdir", path, result);
    return result;
}

// ---------------------------------------------------------------------------
// ALPHA (Stage 5): the POSIX file calls that libc++_shared.so and
// libminecraftpe.so import but the base shim did not cover.
//
// Windows has neither POSIX permission bits nor a symlink-friendly API, so
// the mapping is: mode -> read-only attribute, symlinks -> reparse points.
// ---------------------------------------------------------------------------

// Resolves the path behind a descriptor (needed by fchmod).
bool path_of_fd(int fd, std::wstring& out) {
    intptr_t handle = _get_osfhandle(fd);
    if (handle == -1)
        return false;
    HANDLE file = reinterpret_cast<HANDLE>(handle);
    DWORD needed = GetFinalPathNameByHandleW(file, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (needed == 0)
        return false;
    std::wstring buffer(needed, L'\0');
    DWORD written = GetFinalPathNameByHandleW(file, buffer.data(), needed,
                                               FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (written == 0 || written >= needed)
        return false;
    buffer.resize(written);
    // Strip the "\\?\" prefix so the result is a normal drive path.
    if (buffer.size() > 4 && buffer.compare(0, 4, L"\\\\?\\") == 0)
        buffer.erase(0, 4);
    out = buffer;
    return true;
}

// Windows only knows the read-only attribute.
int set_readonly(const std::wstring& path, bool read_only) {
    DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        errno = ENOENT;
        return -1;
    }
    if (read_only)
        attributes |= FILE_ATTRIBUTE_READONLY;
    else
        attributes &= ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY);
    if (!SetFileAttributesW(path.c_str(), attributes)) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_fchmod(int fd, int mode) {
    std::wstring path;
    if (!path_of_fd(fd, path)) {
        errno = EBADF;
        return -1;
    }
    return set_readonly(path, (mode & 0200) == 0);
}

SHIM_SYSV int api_fchmodat(int dirfd, const char* path, int mode, int flags) {
    (void)dirfd;
    (void)flags;
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    return set_readonly(wide, (mode & 0200) == 0);
}

SHIM_SYSV int api_openat(int dirfd, const char* path, int android_flags, int mode) {
    // Windows cannot resolve a directory-relative path from a descriptor, so
    // relative paths fall back to the process working directory.
    (void)dirfd;
    return api_open(path, android_flags, mode);
}

SHIM_SYSV int api_unlinkat(int dirfd, const char* path, int flags) {
    (void)dirfd;
    (void)flags;
    return api_unlink(path);
}

SHIM_SYSV int api_truncate(const char* path, int64_t length) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    HANDLE file = CreateFileW(wide.c_str(), GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        errno = ENOENT;
        return -1;
    }
    LARGE_INTEGER end;
    end.QuadPart = length;
    bool ok = SetFilePointerEx(file, end, nullptr, FILE_BEGIN) && SetEndOfFile(file);
    CloseHandle(file);
    if (!ok) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_symlink(const char* target, const char* linkpath) {
    std::wstring wide_target = path_to_wide(target);
    std::wstring wide_link = path_to_wide(linkpath);
    if (wide_target.empty() || wide_link.empty()) {
        errno = EINVAL;
        return -1;
    }
    DWORD flags = SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
    if (CreateSymbolicLinkW(wide_link.c_str(), wide_target.c_str(), flags))
        return 0;
    // Retry as a directory link when the target is a directory.
    if (CreateSymbolicLinkW(wide_link.c_str(), wide_target.c_str(), flags | SYMBOLIC_LINK_FLAG_DIRECTORY))
        return 0;
    errno = EACCES;
    return -1;
}

SHIM_SYSV int api_link(const char* oldpath, const char* newpath) {
    std::wstring wide_old = path_to_wide(oldpath);
    std::wstring wide_new = path_to_wide(newpath);
    if (wide_old.empty() || wide_new.empty()) {
        errno = EINVAL;
        return -1;
    }
    if (CreateHardLinkW(wide_new.c_str(), wide_old.c_str(), nullptr))
        return 0;
    errno = EEXIST;
    return -1;
}

SHIM_SYSV int api_readlink(const char* path, char* buffer, size_t size) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    if (!buffer) {
        errno = EINVAL;
        return -1;
    }
    HANDLE file = CreateFileW(wide.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        errno = ENOENT;
        return -1;
    }
    std::vector<unsigned char> data(16 * 1024);
    DWORD returned = 0;
    bool ok = DeviceIoControl(file, FSCTL_GET_REPARSE_POINT, nullptr, 0, data.data(),
                               static_cast<DWORD>(data.size()), &returned, nullptr);
    CloseHandle(file);
    if (!ok || returned < 8) {
        errno = EINVAL;
        return -1;
    }
    // clang's MinGW headers expose the generic GUID reparse structure but
    // omit the older named symlink/mount-point structures. Decode the stable
    // on-disk layout directly so this remains compatible with MSVC headers.
    uint32_t tag = 0;
    memcpy(&tag, data.data(), sizeof(tag));
    size_t path_buffer_offset = 0;
    if (tag == IO_REPARSE_TAG_SYMLINK) {
        path_buffer_offset = 20;  // Flags + PathBuffer
    } else if (tag == IO_REPARSE_TAG_MOUNT_POINT) {
        path_buffer_offset = 16;  // PathBuffer
    } else {
        errno = EINVAL;
        return -1;
    }

    uint16_t substitute_name_offset = 0;
    uint16_t substitute_name_length = 0;
    memcpy(&substitute_name_offset, data.data() + 8, sizeof(substitute_name_offset));
    memcpy(&substitute_name_length, data.data() + 10, sizeof(substitute_name_length));
    if ((substitute_name_length % sizeof(wchar_t)) != 0) {
        errno = EINVAL;
        return -1;
    }
    size_t name_offset = path_buffer_offset + substitute_name_offset;
    if (name_offset > returned || substitute_name_length > returned - name_offset) {
        errno = EINVAL;
        return -1;
    }

    std::wstring name;
    name.resize(substitute_name_length / sizeof(wchar_t));
    if (!name.empty()) {
        memcpy(name.data(), data.data() + name_offset, substitute_name_length);
    }
    std::string text;
    if (!name.empty()) {
        int needed = WideCharToMultiByte(CP_UTF8, 0, name.c_str(), static_cast<int>(name.size()),
                                         nullptr, 0, nullptr, nullptr);
        if (needed > 0) {
            text.resize(static_cast<size_t>(needed));
            WideCharToMultiByte(CP_UTF8, 0, name.c_str(), static_cast<int>(name.size()),
                                text.data(), needed, nullptr, nullptr);
        }
    }
    size_t copy = text.size() < size ? text.size() : size;
    memcpy(buffer, text.data(), copy);
    if (copy < size)
        buffer[copy] = '\0';
    return static_cast<int>(copy);
}

SHIM_SYSV void* api_realpath(const char* path, char* resolved) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return nullptr;
    }
    DWORD needed = GetFullPathNameW(wide.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        errno = ENOENT;
        return nullptr;
    }
    std::wstring full(needed, L'\0');
    DWORD written = GetFullPathNameW(wide.c_str(), needed, full.data(), nullptr);
    if (written == 0) {
        errno = ENOENT;
        return nullptr;
    }
    full.resize(written);
    int bytes = WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        errno = ENOENT;
        return nullptr;
    }
    std::string text(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, full.c_str(), -1, text.data(), bytes, nullptr, nullptr);
    text.resize(static_cast<size_t>(bytes - 1));
    if (resolved) {
        memcpy(resolved, text.c_str(), text.size() + 1);
        return resolved;
    }
    char* out = static_cast<char*>(malloc(text.size() + 1));
    if (!out) {
        errno = ENOMEM;
        return nullptr;
    }
    memcpy(out, text.c_str(), text.size() + 1);
    return out;
}

// bionic's struct statvfs (x86_64): 11 eight-byte members.
struct bionic_statvfs {
    uint64_t f_bsize;
    uint64_t f_frsize;
    uint64_t f_blocks;
    uint64_t f_bfree;
    uint64_t f_bavail;
    uint64_t f_files;
    uint64_t f_ffree;
    uint64_t f_favail;
    uint64_t f_fsid;
    uint64_t f_flag;
    uint64_t f_namemax;
};
static_assert(sizeof(bionic_statvfs) == 88, "statvfs ABI changed");

SHIM_SYSV int api_statvfs(const char* path, void* output) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    auto* out = static_cast<bionic_statvfs*>(output);
    if (!out) {
        errno = EINVAL;
        return -1;
    }
    ULARGE_INTEGER available, total, free_bytes;
    if (!GetDiskFreeSpaceExW(wide.c_str(), &available, &total, &free_bytes)) {
        errno = ENOENT;
        return -1;
    }
    *out = {};
    out->f_bsize = 4096;
    out->f_frsize = 4096;
    out->f_blocks = total.QuadPart / 4096;
    out->f_bfree = free_bytes.QuadPart / 4096;
    out->f_bavail = available.QuadPart / 4096;
    out->f_namemax = 255;
    return 0;
}

SHIM_SYSV long api_pathconf(const char* path, int name) {
    (void)path;
    switch (name) {
    case 1: return 127;          // _PC_LINK_MAX
    case 4: return 255;          // _PC_NAME_MAX
    case 5: return 32767;        // _PC_PATH_MAX
    case 9: return 64;           // _PC_FILESIZEBITS
    case 17: return 2147483647;  // _PC_SSIZE_MAX
    default:
        errno = EINVAL;
        return -1;
    }
}

SHIM_SYSV int64_t api_sendfile(int out_fd, int in_fd, int64_t* offset, size_t count) {
    if (count == 0)
        return 0;
    std::vector<char> buffer(count);
    if (offset)
        _lseeki64(in_fd, *offset, SEEK_SET);
    int64_t total = 0;
    while (static_cast<size_t>(total) < count) {
        int got = _read(in_fd, buffer.data(), static_cast<unsigned>(count - static_cast<size_t>(total)));
        if (got <= 0)
            break;
        int written = 0;
        while (written < got) {
            int put = _write(out_fd, buffer.data() + written, static_cast<unsigned>(got - written));
            if (put <= 0)
                return total;
            written += put;
        }
        total += got;
    }
    if (offset)
        *offset += total;
    return total;
}

// Unix epoch (seconds) -> Windows FILETIME (100ns units since 1601).
FILETIME unix_to_filetime(int64_t seconds, int64_t sub_100ns) {
    FILETIME result;
    ULARGE_INTEGER value;
    value.QuadPart = (static_cast<ULONGLONG>(seconds + 11644473600LL) * 10000000ULL) +
                     static_cast<ULONGLONG>(sub_100ns);
    result.dwLowDateTime = value.LowPart;
    result.dwHighDateTime = value.HighPart;
    return result;
}

int set_times(const char* path, int64_t access_seconds, int64_t access_sub,
              int64_t write_seconds, int64_t write_sub, bool sub_is_nanoseconds) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) {
        errno = EINVAL;
        return -1;
    }
    int64_t access_units = sub_is_nanoseconds ? access_sub / 100 : access_sub * 10000;
    int64_t write_units = sub_is_nanoseconds ? write_sub / 100 : write_sub * 10000;
    FILETIME access = unix_to_filetime(access_seconds, access_units);
    FILETIME write = unix_to_filetime(write_seconds, write_units);
    FILETIME creation = write;
    HANDLE file = CreateFileW(wide.c_str(), FILE_WRITE_ATTRIBUTES,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        errno = ENOENT;
        return -1;
    }
    bool ok = SetFileTime(file, &creation, &access, &write);
    CloseHandle(file);
    if (!ok) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_utimes(const char* path, const void* times) {
    // times is { tv_sec, tv_usec } x2 in the guest's 64-bit long layout, or
    // null for "now".
    SYSTEMTIME now;
    GetSystemTime(&now);
    FILETIME current;
    SystemTimeToFileTime(&now, &current);
    ULARGE_INTEGER value;
    value.LowPart = current.dwLowDateTime;
    value.HighPart = current.dwHighDateTime;
    int64_t seconds = static_cast<int64_t>(value.QuadPart / 10000000ULL) - 11644473600LL;
    if (!times)
        return set_times(path, seconds, 0, seconds, 0, false);
    auto* values = static_cast<const long long*>(times);
    return set_times(path, values[0], values[1], values[2], values[3], false);
}

SHIM_SYSV int api_utimensat(int dirfd, const char* path, const void* times, int flags) {
    // times is { tv_sec, tv_nsec } x2.
    (void)dirfd;
    (void)flags;
    SYSTEMTIME now;
    GetSystemTime(&now);
    FILETIME current;
    SystemTimeToFileTime(&now, &current);
    ULARGE_INTEGER value;
    value.LowPart = current.dwLowDateTime;
    value.HighPart = current.dwHighDateTime;
    int64_t seconds = static_cast<int64_t>(value.QuadPart / 10000000ULL) - 11644473600LL;
    if (!times)
        return set_times(path, seconds, 0, seconds, 0, true);
    auto* values = static_cast<const long long*>(times);
    return set_times(path, values[0], values[1], values[2], values[3], true);
}

} // namespace

void add_file_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"open", (void*)api_open},
        {"open64", (void*)api_open},
        {"close", (void*)api_close},
        {"read", (void*)api_read},
        {"write", (void*)api_write},
        {"lseek", (void*)api_lseek},
        {"lseek64", (void*)api_lseek},
        {"stat", (void*)api_stat},
        {"stat64", (void*)api_stat},
        {"lstat", (void*)api_stat},
        {"lstat64", (void*)api_stat},
        {"fstat", (void*)api_fstat},
        {"fstat64", (void*)api_fstat},
        {"unlink", (void*)api_unlink},
        {"mkdir", (void*)api_mkdir},
        // ALPHA (Stage 5): closure gap, see the block comment above.
        {"openat", (void*)api_openat},
        {"unlinkat", (void*)api_unlinkat},
        {"fchmod", (void*)api_fchmod},
        {"fchmodat", (void*)api_fchmodat},
        {"readlink", (void*)api_readlink},
        {"realpath", (void*)api_realpath},
        {"symlink", (void*)api_symlink},
        {"link", (void*)api_link},
        {"truncate", (void*)api_truncate},
        {"statvfs", (void*)api_statvfs},
        {"pathconf", (void*)api_pathconf},
        {"sendfile", (void*)api_sendfile},
        {"utimes", (void*)api_utimes},
        {"utimensat", (void*)api_utimensat},
    });
}

} // namespace shim::win32

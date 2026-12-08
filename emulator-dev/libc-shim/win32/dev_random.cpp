#include "dev_random.h"

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <map>
#include <mutex>
#include <windows.h>
// bcrypt.h needs the base Windows types (LONG, ULONG, PUCHAR), so it comes
// after windows.h.
#include <bcrypt.h>

#pragma comment(lib, "bcrypt.lib")

namespace shim::win32::dev_random {
namespace {

// The descriptors that belong to the virtual devices, with their kind.
//
// A std::map is enough: the guest opens the devices a handful of times and
// the map is only touched on open, read, stat and close.
std::mutex g_mutex;
std::map<int, DeviceKind> g_descriptors;

bool matches(const char* path, const char* name) {
    return path != nullptr && std::strcmp(path, name) == 0;
}

// Opens the Windows "NUL" device and registers it under the given kind.
//
// NUL is a character device, so the CRT's _fstat64() reports S_IFCHR for it -
// which is what the guest expects from a /dev entry.  The operations that
// NUL does not behave like the Linux device (reads on urandom/zero) are
// answered by the shim's read hooks.
int open_virtual_device(DeviceKind kind) {
    int fd = _open("NUL", _O_RDWR | _O_BINARY);
    if (fd < 0) {
        errno = EIO;
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_descriptors.emplace(fd, kind);
    }
    return fd;
}

}  // namespace

bool is_random_device_path(const char* path) {
    // /dev/random is the blocking variant of the same device.  The guest
    // only ever asks for /dev/urandom, but answering /dev/random the same
    // way keeps a guest that asks for it from aborting as well.
    // /dev/srandom and /dev/hwrng are carried as strings by
    // libminecraftpe.so; they are aliases of the same entropy source.
    return matches(path, "/dev/urandom") || matches(path, "/dev/random") ||
           matches(path, "/dev/srandom") || matches(path, "/dev/hwrng");
}

bool is_null_device_path(const char* path) { return matches(path, "/dev/null"); }

bool is_zero_device_path(const char* path) { return matches(path, "/dev/zero"); }

bool is_virtual_device_path(const char* path) {
    return is_random_device_path(path) || is_null_device_path(path) ||
           is_zero_device_path(path);
}

int open_random_device() { return open_virtual_device(DeviceKind::Random); }

int open_null_device() { return open_virtual_device(DeviceKind::Null); }

int open_zero_device() { return open_virtual_device(DeviceKind::Zero); }

DeviceKind device_kind(int fd) {
    if (fd < 0) return DeviceKind::None;
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto found = g_descriptors.find(fd);
    return found != g_descriptors.end() ? found->second : DeviceKind::None;
}

bool is_virtual_device(int fd) { return device_kind(fd) != DeviceKind::None; }

bool is_random_device(int fd) { return device_kind(fd) == DeviceKind::Random; }

void forget_device(int fd) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_descriptors.erase(fd);
}

void forget_random_device(int fd) { forget_device(fd); }

int fill_random(void* buffer, size_t size) {
    if (size == 0) return 0;
    if (buffer == nullptr) {
        errno = EFAULT;
        return -1;
    }
    if (BCryptGenRandom(nullptr, static_cast<unsigned char*>(buffer),
                        static_cast<unsigned long>(size),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        errno = EIO;
        return -1;
    }
    return static_cast<int>(size);
}

int fill_zero(void* buffer, size_t size) {
    if (size == 0) return 0;
    if (buffer == nullptr) {
        errno = EFAULT;
        return -1;
    }
    std::memset(buffer, 0, size);
    return static_cast<int>(size);
}

}  // namespace shim::win32::dev_random

#include "dev_random.h"

#include <cerrno>
#include <cstddef>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <mutex>
#include <set>
#include <windows.h>
// bcrypt.h needs the base Windows types (LONG, ULONG, PUCHAR), so it comes
// after windows.h.
#include <bcrypt.h>

#pragma comment(lib, "bcrypt.lib")

namespace shim::win32::dev_random {
namespace {

// The descriptors that belong to the virtual device.
//
// A std::set is enough: the guest opens the device a handful of times and
// the set is only touched on open, read, stat and close.
std::mutex g_mutex;
std::set<int> g_descriptors;

bool matches(const char* path, const char* name) {
    return path != nullptr && std::strcmp(path, name) == 0;
}

}  // namespace

bool is_random_device_path(const char* path) {
    // /dev/random is the blocking variant of the same device.  The guest
    // only ever asks for /dev/urandom, but answering /dev/random the same
    // way keeps a guest that asks for it from aborting as well.
    return matches(path, "/dev/urandom") || matches(path, "/dev/random");
}

int open_random_device() {
    // The Windows "NUL" device is a character device, so the CRT's
    // _fstat64() reports S_IFCHR for it - which is what the guest expects
    // from /dev/urandom.  The reads are answered by the shim, because a
    // read from NUL reports end of file.
    int fd = _open("NUL", _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        errno = EIO;
        return -1;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_descriptors.insert(fd);
    }
    return fd;
}

bool is_random_device(int fd) {
    if (fd < 0) return false;
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_descriptors.find(fd) != g_descriptors.end();
}

void forget_random_device(int fd) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_descriptors.erase(fd);
}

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

}  // namespace shim::win32::dev_random

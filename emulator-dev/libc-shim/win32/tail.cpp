// SIGMA: small fixed-argument closure gaps with no stdio or guest-varargs coupling.
#include "abi.h"
#include "guest_tcb.h"
#include "wait_trace.h"

#include <cerrno>
#include <cstdint>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>

namespace shim::win32 {
namespace {

SHIM_SYSV int api_fsync(int fd) {
    return _commit(fd);
}

SHIM_SYSV int api_fchown(int fd, uint32_t uid, uint32_t gid) {
    (void)uid;
    (void)gid;
    // Windows has no POSIX uid/gid owner to assign. Accept the request only for
    // a valid guest descriptor; silently accepting an invalid fd would hide bugs.
    // _fstat64 also handles console descriptors for which _get_osfhandle may
    // legitimately report that no kernel file handle exists.
    struct _stat64 info = {};
    return _fstat64(fd, &info);
}

SHIM_SYSV uint32_t api_sleep(uint32_t seconds) {
    wait_trace wt("sleep");
    uint64_t remaining = static_cast<uint64_t>(seconds) * 1000;
    while (remaining) {
        // Do not narrow a large guest unsigned value before the multiplication.
        constexpr uint64_t chunk_limit = 0x7fffffff;
        const DWORD chunk = static_cast<DWORD>(remaining > chunk_limit ? chunk_limit : remaining);
        Sleep(chunk);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        remaining -= chunk;
    }
    return 0; // Windows does not deliver POSIX signals that interrupt Sleep.
}

} // namespace

void add_tail_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"fsync", (void*)api_fsync},
        {"fchown", (void*)api_fchown},
        {"sleep", (void*)api_sleep},
    });
}

} // namespace shim::win32

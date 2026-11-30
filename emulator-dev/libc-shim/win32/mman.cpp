// GAMMA (Stage 4): sys/mman.h over VirtualAlloc/MapViewOfFile.
// bionic x86_64 constants (Linux asm-generic): PROT_READ 1, PROT_WRITE 2,
// PROT_EXEC 4; MAP_SHARED 1, MAP_PRIVATE 2, MAP_FIXED 0x10, MAP_ANONYMOUS 0x20.
#include "abi.h"

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <windows.h>
#include <io.h>

namespace shim::win32 {
namespace {

constexpr int kProtRead = 1;
constexpr int kProtWrite = 2;
constexpr int kProtExec = 4;
constexpr int kMapShared = 0x01;
constexpr int kMapFixed = 0x10;
constexpr int kMapAnonymous = 0x20;

constexpr size_t kPageSize = 4096; // bionic x86_64

DWORD protection_of(int prot) {
    switch (prot & (kProtRead | kProtWrite | kProtExec)) {
        case kProtExec: return PAGE_EXECUTE;
        case kProtExec | kProtRead: return PAGE_EXECUTE_READ;
        case kProtExec | kProtRead | kProtWrite: return PAGE_EXECUTE_READWRITE;
        case kProtRead: return PAGE_READONLY;
        case kProtRead | kProtWrite:
        case kProtWrite: return PAGE_READWRITE;
        default: return PAGE_NOACCESS;
    }
}

bool round_up(size_t value, size_t& out) {
    if (value > SIZE_MAX - (kPageSize - 1)) return false;
    out = (value + kPageSize - 1) & ~size_t(kPageSize - 1);
    return true;
}

SHIM_SYSV void* api_mmap(void* addr, uint64_t length, int prot, int flags, int fd, int64_t offset) {
    if (!length) { errno = EINVAL; return reinterpret_cast<void*>(-1); }
    size_t size;
    if (!round_up(static_cast<size_t>(length), size)) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
    DWORD protection = protection_of(prot);

    if (flags & kMapAnonymous) {
        DWORD type = MEM_RESERVE | MEM_COMMIT;
        void* result = VirtualAlloc(addr, size, type, protection);
        if (!result) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
        return result;
    }

    // File mapping. CRT fd -> Windows handle.
    HANDLE handle = reinterpret_cast<HANDLE>(_get_osfhandle(fd));
    if (handle == INVALID_HANDLE_VALUE) { errno = EBADF; return reinterpret_cast<void*>(-1); }
    HANDLE mapping = CreateFileMappingW(handle, nullptr, protection, 0, 0, nullptr);
    if (!mapping) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
    // MapViewOfFile offsets must be allocation-granularity (64K) aligned: map
    // from the aligned offset and slide the returned pointer.
    int64_t map_offset = offset & ~int64_t(0xFFFF);
    int64_t slide = offset - map_offset;
    SIZE_T view_size = size + static_cast<SIZE_T>(slide);
    void* view = MapViewOfFileEx(mapping, (flags & kMapShared) ? FILE_MAP_ALL_ACCESS : FILE_MAP_COPY,
                                 static_cast<DWORD>(uint64_t(map_offset) >> 32),
                                 static_cast<DWORD>(uint64_t(map_offset) & 0xffffffff),
                                 view_size, addr);
    CloseHandle(mapping);
    if (!view) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
    return static_cast<char*>(view) + slide;
}

SHIM_SYSV int api_munmap(void* addr, uint64_t) {
    if (!addr) { errno = EINVAL; return -1; }
    // Try both release paths; only one can own the range.
    if (UnmapViewOfFile(addr)) return 0;
    if (VirtualFree(addr, 0, MEM_RELEASE)) return 0;
    errno = EINVAL;
    return -1;
}

SHIM_SYSV int api_mprotect(void* addr, uint64_t length, int prot) {
    if (!addr || !length) { errno = EINVAL; return -1; }
    DWORD old = 0;
    size_t size;
    round_up(static_cast<size_t>(length), size);
    if (!VirtualProtect(addr, size, protection_of(prot), &old)) { errno = ENOMEM; return -1; }
    return 0;
}

SHIM_SYSV int api_madvise(void*, uint64_t, int) {
    return 0; // MADV_DONTNEED etc. have no Windows equivalent worth faking
}

SHIM_SYSV void* api_mremap(void* old_address, uint64_t old_size, uint64_t new_size,
                           int flags, void* new_address) {
    // Linux mremap semantics: grow by moving when allowed.
    (void)new_address;
    void* moved = api_mmap(nullptr, new_size, kProtRead | kProtWrite, kMapAnonymous, -1, 0);
    if (moved == reinterpret_cast<void*>(-1)) return moved;
    size_t copy = old_size < new_size ? static_cast<size_t>(old_size) : static_cast<size_t>(new_size);
    memcpy(moved, old_address, copy);
    api_munmap(old_address, old_size);
    if (!(flags & 1)) { // MREMAP_MAYMOVE not requested: unmap the copy again
        api_munmap(moved, new_size);
        errno = ENOMEM;
        return reinterpret_cast<void*>(-1);
    }
    return moved;
}

} // namespace

void add_mman_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"mmap", (void*)api_mmap},
        {"mmap64", (void*)api_mmap},
        {"munmap", (void*)api_munmap},
        {"mprotect", (void*)api_mprotect},
        {"madvise", (void*)api_madvise},
        {"mremap", (void*)api_mremap},
    });
}

} // namespace shim::win32

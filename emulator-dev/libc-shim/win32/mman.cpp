// GAMMA (Stage 4): sys/mman.h over VirtualAlloc/MapViewOfFile.
// bionic x86_64 constants (Linux asm-generic): PROT_READ 1, PROT_WRITE 2,
// PROT_EXEC 4; MAP_SHARED 1, MAP_PRIVATE 2, MAP_FIXED 0x10, MAP_ANONYMOUS 0x20.
#include "abi.h"

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>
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

// ---------------------------------------------------------------------------
// ARGENT 905 (2026-12-13, issue #47): munmap used to ignore the length: when
// UnmapViewOfFile failed it fell through to VirtualFree(addr, 0, MEM_RELEASE),
// which releases the ENTIRE reservation the address sits at the base of.  The
// guest's mimalloc munmaps aligned over-allocation head/tail trims and slices
// of big reservations (disassembled: the 1GB-chunk free loop calls munmap with
// esi=0x40000000); the first such call destroyed the live middle of the
// region, and the next segment-header write crashed
// (libMallocRedirect.so+0x14155, 5/6 crash dumps of 2026-12-13, write AV to
// segment_base+0x10 right after the aligned OS-alloc returned).
//
// Linux semantics instead: munmap(addr, len) unmaps exactly the page range
// [addr, addr+len) and the rest of the mapping stays live.  To honor that on
// Windows, api_mmap registers every fresh VirtualAlloc region it hands out;
// api_munmap MEM_DECOMMITs only the requested sub-range (reserved-but-never-
// committed pages need nothing) and MEM_RELEASEs the reservation once the
// union of the freed sub-ranges covers it.  Addresses the registry does not
// own keep the legacy behavior (file views first, then whole-range
// VirtualFree), so file mappings behave exactly as before.
// ---------------------------------------------------------------------------

struct OsRegion {
    void* base;                                    // VirtualAlloc's return
    size_t span;                                   // 4KB-rounded mmap length
    std::vector<std::pair<size_t, size_t>> freed;  // byte ranges unmapped so far
};

std::mutex& region_mutex() { static std::mutex m; return m; }
std::vector<OsRegion>& region_list() { static std::vector<OsRegion> v; return v; }

void register_region(void* base, size_t span) {
    std::lock_guard<std::mutex> lock(region_mutex());
    region_list().push_back(OsRegion{base, span, {}});
}

// Decommit the committed pages of [lo, hi).  Pages that are reserved but were
// never committed need no work: they hold no commit charge and are already
// inaccessible, which is the state munmap leaves them in.  Windows has no
// partial reservation release, so the reservation itself is kept until every
// byte of it has been munmapped (tracked by the freed list).
bool decommit_range(uintptr_t lo, uintptr_t hi) {
    uintptr_t p = lo;
    while (p < hi) {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQuery(reinterpret_cast<void*>(p), &mbi, sizeof(mbi))) return false;
        if (!mbi.RegionSize) return false;
        uintptr_t q = p + mbi.RegionSize;
        if (q > hi) q = hi;
        if (mbi.State == MEM_COMMIT &&
            !VirtualFree(reinterpret_cast<void*>(p), q - p, MEM_DECOMMIT)) {
            return false;
        }
        p = q;
    }
    return true;
}

SHIM_SYSV void* api_mmap(void* addr, uint64_t length, int prot, int flags, int fd, int64_t offset) {
    if (!length) { errno = EINVAL; return reinterpret_cast<void*>(-1); }
    size_t size;
    if (!round_up(static_cast<size_t>(length), size)) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
    DWORD protection = protection_of(prot);

    if (flags & kMapAnonymous) {
        // Linux semantics: a PROT_NONE anonymous mapping only reserves address
        // space and costs no commit charge. V8's process-wide pointer
        // compression cage is exactly such a multi-GB PROT_NONE reservation
        // (later mprotect'ed to RW as it is used); committing it up front
        // makes VirtualAlloc hit the system commit limit and V8 aborts with
        // "Failed to reserve virtual memory for process-wide V8 pointer
        // compression cage".
        const bool reserve_only = (protection == PAGE_NOACCESS);
        const DWORD type = reserve_only ? DWORD(MEM_RESERVE) : DWORD(MEM_RESERVE | MEM_COMMIT);
        // V8 wants the cage base 4GB-aligned. For large reservations with no
        // hint, walk a 4GB grid so the returned base satisfies the alignment.
        if (size >= (size_t(4) << 30) && !addr) {
            const uint64_t align = uint64_t(4) << 30;
            for (uint64_t cand = align; cand < (uint64_t(1) << 47); cand += align) {
                void* r = VirtualAlloc(reinterpret_cast<void*>(cand), size, type, protection);
                if (r) { register_region(r, size); return r; }
            }
            errno = ENOMEM;
            return reinterpret_cast<void*>(-1);
        }
        void* result = VirtualAlloc(addr, size, type, protection);
        if (!result && addr) {
            if (flags & kMapFixed) {
                // MAP_FIXED over an already-reserved range (e.g. the guest
                // committing inside its own PROT_NONE reservation): commit
                // the existing reservation in place instead of failing.
                if (VirtualAlloc(addr, size, MEM_COMMIT, protection)) return addr;
            } else {
                // Without MAP_FIXED, addr is only a hint.
                result = VirtualAlloc(nullptr, size, type, protection);
            }
        }
        if (!result) { errno = ENOMEM; return reinterpret_cast<void*>(-1); }
        register_region(result, size);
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

SHIM_SYSV int api_munmap(void* addr, uint64_t length) {
    if (!addr || !length) { errno = EINVAL; return -1; }
    // Linux requires a page-aligned addr; the guest honors that.
    if (reinterpret_cast<uintptr_t>(addr) & (kPageSize - 1)) { errno = EINVAL; return -1; }
    size_t size;
    if (!round_up(static_cast<size_t>(length), size)) { errno = EINVAL; return -1; }

    const uintptr_t start = reinterpret_cast<uintptr_t>(addr);
    const uintptr_t stop = start + size;

    std::lock_guard<std::mutex> lock(region_mutex());
    bool handled = false;
    for (size_t i = 0; i < region_list().size();) {
        OsRegion& r = region_list()[i];
        const uintptr_t base = reinterpret_cast<uintptr_t>(r.base);
        const uintptr_t rend = base + r.span;
        if (start >= rend || stop <= base) { ++i; continue; }
        const uintptr_t lo = start < base ? base : start;
        const uintptr_t hi = stop > rend ? rend : stop;
        handled = true;
        if (lo == base && hi == rend) {
            // The free covers the whole region: release the reservation.
            if (!VirtualFree(r.base, 0, MEM_RELEASE)) { errno = EINVAL; return -1; }
            region_list().erase(region_list().begin() + i);
            continue; // do not ++i: the erase shifted the next element down
        }
        if (!decommit_range(lo, hi)) { errno = EINVAL; return -1; }
        // Merge [lo,hi) into the freed list, then release the reservation
        // once the freed union covers the span (Linux: fully unmapped).
        auto& freed = r.freed;
        const size_t lo_off = lo - base;
        const size_t hi_off = hi - base;
        bool bridged = false;
        for (auto& p : freed) {
            if (lo_off <= p.second && hi_off >= p.first) {
                p.first = p.first < lo_off ? p.first : lo_off;
                p.second = p.second > hi_off ? p.second : hi_off;
                bridged = true;
                break;
            }
        }
        if (!bridged) freed.push_back({lo_off, hi_off});
        for (size_t a = 0; a < freed.size(); ++a) {
            for (size_t b = a + 1; b < freed.size();) {
                if (freed[a].first <= freed[b].second && freed[a].second >= freed[b].first) {
                    freed[a].first = freed[a].first < freed[b].first ? freed[a].first : freed[b].first;
                    freed[a].second = freed[a].second > freed[b].second ? freed[a].second : freed[b].second;
                    freed.erase(freed.begin() + b);
                } else {
                    ++b;
                }
            }
        }
        size_t total = 0;
        for (auto& p : freed) total += p.second - p.first;
        if (total >= r.span) {
            if (!VirtualFree(r.base, 0, MEM_RELEASE)) { errno = EINVAL; return -1; }
            region_list().erase(region_list().begin() + i);
            continue;
        }
        ++i;
    }
    if (handled) return 0;
    // Not ours: file mapping views first, then whole-range release (legacy;
    // this is the pre-905 behavior for addresses api_mmap did not hand out).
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
    DWORD want = protection_of(prot);
    if (!VirtualProtect(addr, size, want, &old)) {
        // Range may be reserved-but-not-committed (see api_mmap): commit it.
        if (!VirtualAlloc(addr, size, MEM_COMMIT, want)) { errno = ENOMEM; return -1; }
    }
    return 0;
}

SHIM_SYSV int api_madvise(void*, uint64_t, int) {
    return 0; // MADV_DONTNEED etc. have no Windows equivalent worth faking
}

// ARGENT (2026-12-09, issue #47): game 1.26.70.3 imports mlock as a strong
// undefined symbol, so dlopen of libminecraftpe.so fails until it resolves.
// POSIX mlock pins pages against swap; the Windows counterpart is
// VirtualLock on the same process address space the guest's mmap hands out.
// Linux reports the working-set lock limit as ENOMEM, which matches
// VirtualLock's failure mode closely enough for the guest's use.
SHIM_SYSV int api_mlock(void* addr, uint64_t length) {
    if (!addr || !length) { errno = EINVAL; return -1; }
    size_t size;
    if (!round_up(static_cast<size_t>(length), size)) { errno = ENOMEM; return -1; }
    if (!VirtualLock(addr, size)) {
        errno = ENOMEM; // working-set quota exceeded (Linux: lock limit)
        return -1;
    }
    return 0;
}

SHIM_SYSV int api_munlock(void* addr, uint64_t length) {
    if (!addr || !length) { errno = EINVAL; return -1; }
    size_t size;
    if (!round_up(static_cast<size_t>(length), size)) { errno = ENOMEM; return -1; }
    if (!VirtualUnlock(addr, size)) {
        errno = ENOMEM;
        return -1;
    }
    return 0;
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
        {"mlock", (void*)api_mlock},
        {"munlock", (void*)api_munlock},
    });
}

} // namespace shim::win32

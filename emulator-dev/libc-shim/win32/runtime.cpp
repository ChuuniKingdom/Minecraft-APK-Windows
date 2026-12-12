#include <libc_shim.h>
#include "abi.h"
#include "errno_shim.h"

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <pthread.h>
#include <stdexcept>
#include <windows.h>

namespace shim {
std::vector<std::pair<std::string, std::string>> rewrite_filesystem_access;

void handle_runtime_error(const char* format, ...) {
    char message[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    throw std::runtime_error(message);
}

namespace win32 {

// ARGENT (2026-12-10, run 13): strncpy into a NULL destination.
// With MCPELAUNCHER_CHECKHEAP=1 the 17:35 boot died inside the host
// ucrtbase strncpy zero-fill (rep stosb at ucrtbase+0xedd79, rcx=0)
// instead of the residual 0xC0000374 - the quarantine changes what a
// stale read observes (0xDD instead of RtlHeap freelist bytes), and a
// garbage size derived from such a read fails its allocation, whose NULL
// result then became a strncpy destination. The shim binds guest strncpy
// straight to the host CRT, so that crash landed in ucrtbase unobserved.
// Report the entry caller (guest PC - same capture convention as the
// api_* allocators; resolve against the notifylldb bases in the run log)
// and skip the copy: the game keeps running long enough for the
// quarantine sampler to name the real use-after-free.
bool shim_strncpy_null_report(const void* caller, const void* src, size_t n) {
    static std::atomic<unsigned long long> hits {0};
    const unsigned long long hit = ++hits;
    if (hit <= 8 || (hit % 1000) == 0) {
        std::fprintf(stderr,
                     "[shim-strncpy] NULL-DST src=%p size=%llu caller=0x%llx tid=%lu (n=%llu)\n",
                     src, (unsigned long long) n,
                     (unsigned long long)(uintptr_t) caller, GetCurrentThreadId(),
                     (unsigned long long) hit);
    }
    return true;
}

// ARGENT (2026-12-10, run 13 post-mortem): the 0xedd79 stub is memset's
// tail, not strncpy's - objdump labels it "<strncpy+0x180>" only because
// strncpy is the nearest preceding symbol; its jne callers sit inside
// memset (0xede7c) and the function before memchr (0xee050). The checkheap
// runs died at memset(dst=NULL, val, count>0), so the trap moves here and
// covers the same entry points as the strncpy one.
bool shim_memset_null_report(const void* caller, int value, size_t n) {
    static std::atomic<unsigned long long> hits {0};
    const unsigned long long hit = ++hits;
    if (hit <= 8 || (hit % 1000) == 0) {
        std::fprintf(stderr,
                     "[shim-memset] NULL-DST value=0x%02x size=%llu caller=0x%llx tid=%lu (n=%llu)\n",
                     (unsigned)(unsigned char) value, (unsigned long long) n,
                     (unsigned long long)(uintptr_t) caller, GetCurrentThreadId(),
                     (unsigned long long) hit);
    }
    return true;
}

namespace {

// ---------------------------------------------------------------------------
// ARGENT (2026-12-09, issue #47 residual): double-free tripwire.
//
// The HeapValidate ownership guard below passes a pointer the CRT heap
// freed earlier: a freed block stays structurally valid until neighbouring
// allocations reuse its metadata, so HeapValidate keeps returning TRUE and
// std::free on such a block fast-fails the whole process with
// STATUS_HEAP_CORRUPTION (0xC0000374) - the residual worker-thread crash
// the 1.26.70.3 boot runs still hit. This table remembers the CRT-path
// frees:
//   * api_free / api_realloc: a hit is a double free -> log
//     "[shim-double-free]" and skip (leak) instead of corrupting the heap
//   * api_malloc / api_calloc / api_realloc: the result is re-recorded LIVE
//     so the legitimate free of the allocation is not flagged
// Mimalloc-owned blocks are deliberately NOT recorded: their double frees
// are already intercepted (free_routed returns false for unknown pointers,
// then the crt_heap_owns guard skips them), while recording them would
// false-positive as soon as mimalloc hands the same address out again
// through its own internal free lists without an api_malloc round trip.
// Static storage + a spinlock: no allocation inside the allocator entry
// points (a malloc inside malloc is a recursion hazard). Inserts are
// best-effort: with the table full the rotating victim slot replaces older
// entries (detection degrades to the recent window; the overwrite can also
// punch a gap in another entry's probe chain, which just shortens that
// chain's search). Known blind spots: frees made by shim-internal code
// (std::free callers audited self-consistent in stage 3) and mimalloc
// double frees that mimalloc itself mishandles.
// ARGENT (2026-12-13, "latest version is very slow"): the table was one
// 4096-slot array behind ONE spinlock. Every api_malloc/calloc/realloc does
// trap_forget + trap_insert and every api_free does trap_state +
// trap_insert under that lock, and the never-seen free stream (~8.6k/s in a
// 45s boot A/B) keeps it saturated, so every op walked up to 16 probes
// while holding the single lock -- a cross-core cache-line ping-pong on
// every allocator call, worst exactly during the HTTP churn phases where
// the user-visible tick collapse happens. Shard it: 64 independent
// 1024-slot tables, each with its own spinlock and victim cursor. A
// pointer maps to exactly one shard, so the probe semantics (<=16 probes,
// linear walk, flag-tagged entries, rotating-victim eviction) are
// unchanged; unrelated threads now contend 1/64th as often, and each
// shard's 8KB working set stays L1-resident instead of bouncing one 32KB
// table across cores. Total capacity 16x, which also delays saturation of
// the never-seen FREED-entry churn by the same factor.
static constexpr unsigned kTrapSlotsPerShard = 1024;  // power of two
static constexpr unsigned kTrapSlotBits = 10;         // log2(kTrapSlotsPerShard)
static constexpr unsigned kTrapShards = 64;           // power of two
struct TrapShard {
    void* table[kTrapSlotsPerShard];
    size_t size[kTrapSlotsPerShard];                // requested size incl. canary
    unsigned long long hdr[kTrapSlotsPerShard][2];  // [ptr-16..ptr) at alloc
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    std::atomic<unsigned> victim {0};
};
static TrapShard g_trapShards[kTrapShards];

// ARGENT (2026-12-10, issue #47 residual): the low two bits of a table entry
// carry state instead of being pointer padding (x64 malloc returns 8-aligned
// pointers, so the bits are free):
//   bit0 FREED - the CRT path released this block; a later api_free /
//                api_realloc of it is a genuine double free
//   bit1 LIVE  - the block is live and tracked from its allocation
//                (api_malloc / api_calloc / api_realloc insert it, both
//                configs). With MCPELAUNCHER_CHECKHEAP=1 a live block also
//                carries a 32-byte tail canary verified on free -- that is
//                the same bit (kFlagCanaried == kFlagLive); the canary
//                meaning only applies while the check heap is on.
// Every insert carries a flag: a present entry with flag 0 no longer occurs.
static constexpr uintptr_t kFlagFreed = 0x1;
static constexpr uintptr_t kFlagCanaried = 0x2;
static constexpr uintptr_t kFlagLive = kFlagCanaried;
static constexpr uintptr_t kFlagMask = 0x3;

static inline unsigned trapHash32(const void* ptr) {
    uintptr_t v = reinterpret_cast<uintptr_t>(ptr) >> 4;
    v *= 0x9E3779B97F4A7C15ull;
    return static_cast<unsigned>(v >> 32);
}
static inline TrapShard& trapShard(const void* ptr) {
    return g_trapShards[(trapHash32(ptr) >> kTrapSlotBits) & (kTrapShards - 1)];
}
static inline unsigned trapSlot(const void* ptr, unsigned probe) {
    return (trapHash32(ptr) + probe) & (kTrapSlotsPerShard - 1);
}

// Forget ptr (it became a live allocation again) - any state.
static void trap_forget(const void* ptr) {
    if (!ptr) return;
    TrapShard& shard = trapShard(ptr);
    while (shard.lock.test_and_set(std::memory_order_acquire)) {}
    for (unsigned probe = 0; probe < 16; ++probe) {
        void*& slot = shard.table[trapSlot(ptr, probe)];
        if ((reinterpret_cast<uintptr_t>(slot) & ~kFlagMask) ==
            reinterpret_cast<uintptr_t>(ptr)) {
            slot = nullptr;
            break;
        }
        if (!slot) break;
    }
    shard.lock.clear(std::memory_order_release);
}

// Look up ptr. Returns true when an entry exists and stores its state flags
// (kFlagMask bits) in *flags. Absent pointers yield false; a present entry
// with flag 0 (check heap off) reads as "freed, unknown" at the call sites,
// matching the pre-flag semantics.
static bool trap_state(const void* ptr, uintptr_t* flags) {
    if (!ptr) return false;
    bool found = false;
    uintptr_t state = 0;
    TrapShard& shard = trapShard(ptr);
    while (shard.lock.test_and_set(std::memory_order_acquire)) {}
    for (unsigned probe = 0; probe < 16; ++probe) {
        const void* cur = shard.table[trapSlot(ptr, probe)];
        if ((reinterpret_cast<uintptr_t>(cur) & ~kFlagMask) ==
            reinterpret_cast<uintptr_t>(ptr)) {
            found = true;
            state = reinterpret_cast<uintptr_t>(cur) & kFlagMask;
            break;
        }
        if (!cur) break;
    }
    shard.lock.clear(std::memory_order_release);
    *flags = state;
    return found;
}

static void trap_insert(const void* ptr, uintptr_t flags) {
    if (!ptr) return;
    const void* tagged =
        reinterpret_cast<const void*>(reinterpret_cast<uintptr_t>(ptr) | flags);
    TrapShard& shard = trapShard(ptr);
    while (shard.lock.test_and_set(std::memory_order_acquire)) {}
    bool present = false;
    void** freeSlot = nullptr;
    for (unsigned probe = 0; probe < 16; ++probe) {
        void*& slot = shard.table[trapSlot(ptr, probe)];
        if ((reinterpret_cast<uintptr_t>(slot) & ~kFlagMask) ==
            reinterpret_cast<uintptr_t>(ptr)) {
            present = true;
            break;
        }
        if (!slot && !freeSlot) freeSlot = &slot;
    }
    if (!present) {
        if (!freeSlot) {
            const unsigned victim =
                shard.victim.fetch_add(1, std::memory_order_relaxed) &
                (kTrapSlotsPerShard - 1);
            freeSlot = &shard.table[victim];
        }
        *freeSlot = const_cast<void*>(tagged);
    }
    shard.lock.clear(std::memory_order_release);
}

// ARGENT (2026-12-10, run 16): the CRT-heap header walk is not trustable.
// A guest free of a corrupted block reached quarantine_push, whose _msize
// ran RtlSizeHeap on the block; the header walk computed a null pointer and
// faulted at ntdll+0x53809 (movzwl 0x24(%r9),%r9d, r9=0) -- inside the
// observation tool, before it could report anything. From now on the shim
// records, at allocation time, the requested size and the 16 bytes in
// front of the block (the CRT header); every later decision about the
// block uses those recordings and _msize is reserved for fresh blocks
// (canary_fill) where the walk is safe by construction. The header
// snapshot doubles as the sensor: diffing it at free time catches writes
// into the header, which the tail canary cannot see.
// (size and header arrays now live inside TrapShard, one per shard)

// Contiguous readable byte count at `address` (crash_trace.cpp keeps its
// own copy; the shim links no such helper, so this is the local one).
static size_t hdrReadable(const void* address) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) == 0) return 0;
    if (info.State != MEM_COMMIT) return 0;
    if ((info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return 0;
    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    const uintptr_t regionEnd = start + info.RegionSize;
    if (start >= regionEnd) return 0;
    return static_cast<size_t>(regionEnd - start);
}

// Record size + header snapshot for ptr. Called right after trap_insert on
// a fresh allocation; a lost race with eviction just skips the record (the
// block then reads as unrecorded and takes the safe paths below).
static void trap_record_alloc(const void* ptr, size_t total) {
    if (!ptr) return;
    unsigned long long h0 = 0, h1 = 0;
    const auto* hdr = reinterpret_cast<const unsigned long long*>(
        reinterpret_cast<uintptr_t>(ptr) - 16);
    if (hdrReadable(reinterpret_cast<const void*>(hdr)) >= 16) {
        h0 = hdr[0];
        h1 = hdr[1];
    }
    TrapShard& shard = trapShard(ptr);
    while (shard.lock.test_and_set(std::memory_order_acquire)) {}
    for (unsigned probe = 0; probe < 16; ++probe) {
        const unsigned idx = trapSlot(ptr, probe);
        if ((reinterpret_cast<uintptr_t>(shard.table[idx]) & ~kFlagMask) ==
            reinterpret_cast<uintptr_t>(ptr)) {
            shard.size[idx] = total;
            shard.hdr[idx][0] = h0;
            shard.hdr[idx][1] = h1;
            break;
        }
        if (!shard.table[idx]) break;
    }
    shard.lock.clear(std::memory_order_release);
}

// Recorded size + header for ptr; false when the block has no recording
// (allocated outside the check heap, or the record was evicted). Callers
// must treat "false" as cannot-verify and take the plain CRT path.
static bool trap_lookup_size(const void* ptr, size_t* total,
                             unsigned long long hdr[2]) {
    if (!ptr) return false;
    bool found = false;
    size_t size = 0;
    unsigned long long h[2] = {0, 0};
    TrapShard& shard = trapShard(ptr);
    while (shard.lock.test_and_set(std::memory_order_acquire)) {}
    for (unsigned probe = 0; probe < 16; ++probe) {
        const unsigned idx = trapSlot(ptr, probe);
        if ((reinterpret_cast<uintptr_t>(shard.table[idx]) & ~kFlagMask) ==
            reinterpret_cast<uintptr_t>(ptr)) {
            found = true;
            size = shard.size[idx];
            h[0] = shard.hdr[idx][0];
            h[1] = shard.hdr[idx][1];
            break;
        }
        if (!shard.table[idx]) break;
    }
    shard.lock.clear(std::memory_order_release);
    if (found) {
        *total = size;
        hdr[0] = h[0];
        hdr[1] = h[1];
    }
    return found && size != 0;
}

// Recent-free ring for the double-free report (see shim_double_free_log):
// every completed free records who freed what on which thread, so a trap
// hit can show the first half of the pair. kind distinguishes frees from
// realloc-moves: a realloc that returns a different pointer freed the old
// block WITHOUT an api_free call, and a later free of the stale pointer is
// the signature of the realloc-move invalidation class.
static constexpr unsigned kTrapLogSize = 32;
struct TrapLogEntry { const void* ptr; uintptr_t caller; unsigned long tid; const char* kind; };
static TrapLogEntry g_trapLog[kTrapLogSize];
static unsigned g_trapLogIdx = 0;
// Own lock (was the shared trap-table spinlock): the ring is a different
// data structure hit once per completed free, and keeping it under the
// table's per-shard locks would couple frees of unrelated pointers.
static std::atomic_flag g_trapLogLock = ATOMIC_FLAG_INIT;

static void trap_log_free(const void* ptr, const void* caller, const char* kind) {
    while (g_trapLogLock.test_and_set(std::memory_order_acquire)) {}
    TrapLogEntry& e = g_trapLog[g_trapLogIdx];
    g_trapLogIdx = (g_trapLogIdx + 1) % kTrapLogSize;
    e.ptr = ptr;
    e.caller = reinterpret_cast<uintptr_t>(caller);
    e.tid = GetCurrentThreadId();
    e.kind = kind;
    g_trapLogLock.clear(std::memory_order_release);
}

static void shim_double_free_log(const char* kind, const void* ptr,
                                 const void* caller) {
    static std::atomic<unsigned long long> hits {0};
    const unsigned long long n = ++hits;
    // Always report double frees - this is the exact signature the residual
    // 0xC0000374 hunt (issue #47) needs in crash reports. Milestone-capped
    // like the other counters (first 8 + every 1000th) so a systematic
    // storm stays readable. caller is the guest PC that reached the api_*
    // entry point (same mechanism as the sysv dl wrappers: the guest PLT
    // calls this shim directly, so the return address is the guest caller).
    // Resolve it offline against the module load bases in the run log
    // ("mcpelauncher_linker_notifylldb <path> <base>").
    if (n <= 8 || (n % 1000) == 0) {
        std::fprintf(stderr,
                     "[shim-double-free] %s ptr=%p caller=0x%llx tid=%lu skipped (n=%llu)\n",
                     kind, ptr, (unsigned long long)(uintptr_t) caller,
                     GetCurrentThreadId(), (unsigned long long) n);
    }
    // For the first 4 hits dump the recent-free ring: the first free of
    // this pointer (caller + thread) is the half of the pair the trap
    // cannot name, and the ring shows what happened in between (same
    // thread = destructor ran twice; different thread = cross-thread
    // double free).
    if (n <= 4) {
        while (g_trapLogLock.test_and_set(std::memory_order_acquire)) {}
        std::fprintf(stderr, "[shim-double-free] recent frees (oldest first):\n");
        for (unsigned i = 0; i < kTrapLogSize; ++i) {
            const TrapLogEntry& e = g_trapLog[(g_trapLogIdx + i) % kTrapLogSize];
            if (e.ptr) {
                std::fprintf(stderr,
                             "  [shim-double-free] %s ptr=%p caller=0x%llx tid=%lu\n",
                             e.kind ? e.kind : "free", e.ptr,
                             (unsigned long long) e.caller, e.tid);
            }
        }
        g_trapLogLock.clear(std::memory_order_release);
    }
}

// ---------------------------------------------------------------------------
// ARGENT (2026-12-10, issue #47 residual): checked heap (MCPELAUNCHER_CHECKHEAP=1).
//
// PageHeap via IFEO needs admin rights this environment does not have, so the
// check runs inside the shim instead. Design constraints that shaped it:
//   * the returned pointer is NOT offset: host code (jnivm bridges, launcher
//     internals) may release a guest block through the CRT's own free(), and
//     an offset pointer would turn that previously-benign path into heap
//     corruption. Only the REQUEST grows, by kCanaryBytes.
//   * the tail canary detects class (c) (an overflow writing past a guest
//     block) when the block is freed or realloc'd; _msize locates the tail
//     without a header because the request is size+32.
//   * the FREED flag makes the double-free tripwire precise: a CRT-freed
//     block stays flagged until an api_* allocator hands the address out
//     again, so address reuse by shim-internal std::malloc in between no
//     longer manufactures false "[shim-double-free]" lines (the blind spot
//     the 2026-12-09 23:58 run showed: 53 hits, zero provable pairs).
// Off by default: without the env var the flag bits stay 0 and every path
// below is byte-identical to the previous build.
static constexpr size_t kCanaryBytes = 32;
static const unsigned char kCanaryPattern[kCanaryBytes] = {
    0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7,
    0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7,
    0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7, 0xC7};

static bool checkheap_enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_CHECKHEAP");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

// Fill the tail of a canaried block. size_hint is the request the caller
// made; _msize locates the real tail (the CRT rounds nothing here - it
// returns exactly what was requested), so both fresh allocations and
// realloc results can share this path.
static void canary_fill(void* ptr) {
    const size_t n = _msize(ptr);
    if (n < kCanaryBytes) return;  // only possible for requests < 32B; the
                                   // caller always adds kCanaryBytes
    std::memcpy(reinterpret_cast<char*>(ptr) + n - kCanaryBytes, kCanaryPattern,
                kCanaryBytes);
}

static void canary_check(const void* ptr, const void* caller) {
    // ARGENT (2026-12-10, run 16): the tail offset comes from the
    // allocation-time record. _msize here would run RtlSizeHeap over a
    // possibly-corrupted header (the run-16 fault); a block without a
    // record has no canary we wrote, so there is nothing to check.
    size_t n = 0;
    unsigned long long hdr[2] = {0, 0};
    if (!trap_lookup_size(ptr, &n, hdr)) return;
    if (n < kCanaryBytes) return;
    if (std::memcmp(reinterpret_cast<const char*>(ptr) + n - kCanaryBytes,
                    kCanaryPattern, kCanaryBytes) == 0)
        return;
    static std::atomic<unsigned long long> corrupt {0};
    const unsigned long long hit = ++corrupt;
    // Always report - this is the observation the residual 0xC0000374 hunt
    // needs (milestone-capped like the other counters so a storm stays
    // readable: first 8 then every 1000th).
    if (hit <= 8 || (hit % 1000) == 0) {
        std::fprintf(stderr,
                     "[shim-canary] TAIL-CORRUPT ptr=%p size=%llu caller=0x%llx tid=%lu (n=%llu)\n",
                     ptr, (unsigned long long) n,
                     (unsigned long long)(uintptr_t) caller, GetCurrentThreadId(),
                     (unsigned long long) hit);
    }
}

static void canary_remove(const void* ptr) {
    // The tail is about to leave our custody (std::free / realloc move):
    // scrub it so a stale canary can never be mistaken for a live one after
    // the CRT reuses the address for a non-canaried block.
    // ARGENT (2026-12-10, run 16): recorded size, not _msize (no RtlSizeHeap
    // walk over a corrupted header).
    size_t n = 0;
    unsigned long long hdr[2] = {0, 0};
    if (!trap_lookup_size(ptr, &n, hdr)) return;
    if (n < kCanaryBytes) return;
    std::memset(const_cast<char*>(reinterpret_cast<const char*>(ptr) + n - kCanaryBytes),
                0, kCanaryBytes);
}

// ---------------------------------------------------------------------------
// ARGENT (2026-12-10, run 12 conclusion): quarantine for use-after-free.
//
// The checked-heap run (t=1.8s worker 0xC0000374, HttpClient header churn)
// produced ZERO tail-corrupt and ZERO precise double-free lines, which
// clears classes (a) and (c) through the api_* entry points and leaves a
// WRITE-AFTER-FREE as the only remaining suspect: after std::free the block
// is RtlHeap's to scribble (freelist pointers), a stale guest write there
// corrupts heap metadata, and the next RtlHeap operation on any thread
// fast-fails 0xC0000374. This quarantine keeps released CRT blocks out of
// RtlHeap's hands for a bounded window:
//   * on free: poison the whole block with 0xDD (no RtlHeap freelist
//     pointers can be written into it - it is still RtlHeap-allocated) and
//     park it in a ring instead of calling std::free
//   * when the ring overflows, the oldest block is verified against the
//     poison and only then actually freed; changed bytes = a UAF write
//     during the window, reported with offsets and the freeing caller
//   * RtlHeap cannot hand a quarantined address out again (it is not freed
//     yet), so UAF reads observe 0xDD and double frees still hit the trap
//     table first
// Known limits: (1) host-side std::free of a quarantined block would free
// it out from under the ring, making the ring's own pop a double free -
// the same ambiguous cross-ownership path that predates this change, now
// with rarer traffic (foreign skips were 8 total in run 11); (2) the
// window only covers the ring's occupancy - an older UAF still escapes;
// (3) memory: bounded by kQuarantineMaxBytes, the game's transient blocks
// pass through quickly at the cost of +64MB peak.
static constexpr unsigned kQuarantineMaxEntries = 2048;
static constexpr size_t kQuarantineMaxBytes = 64u * 1024 * 1024;
struct QuarantineEntry {
    void* ptr;
    size_t size;
    uintptr_t caller;
    unsigned long tid;
};
static QuarantineEntry g_quarantine[kQuarantineMaxEntries];
static unsigned g_quarantineHead = 0;   // oldest
static unsigned g_quarantineCount = 0;
static size_t g_quarantineBytes = 0;
static std::atomic_flag g_quarantineLock = ATOMIC_FLAG_INIT;
static std::atomic<unsigned long long> g_uafHits {0};

// Verify one parked block against the 0xDD poison and report any byte that
// changed since the free. Scanning policy: small blocks fully, large ones
// head+tail only (a full scan of multi-MB response buffers per pop would
// dominate the run).
// Verify one parked block against the 0xDD poison and report any byte that
// changed since the free. Scanning policy: blocks up to fullLimit fully,
// larger ones head+tail only (a full scan of multi-MB response buffers per
// pop would dominate the run). kind is stamped into the report so a hit
// found by the api_malloc sampler ("sampled") can be told apart from one
// found when the ring dropped the block ("evict").
static void quarantine_scan_report(const QuarantineEntry& e, const char* kind,
                                   size_t fullLimit) {
    const unsigned char* bytes =
        static_cast<const unsigned char*>(e.ptr);
    auto changed = [&](size_t offset) {
        return bytes[offset] != 0xDD;
    };
    size_t firstChanged = e.size;
    size_t reported[8];
    unsigned reportedCount = 0;
    auto scan = [&](size_t from, size_t to) {
        for (size_t i = from; i < to; ++i) {
            if (changed(i)) {
                if (firstChanged == e.size) firstChanged = i;
                if (reportedCount < 8) reported[reportedCount++] = i;
            }
        }
    };
    constexpr size_t kHeadProbe = 64;
    if (e.size <= fullLimit) {
        scan(0, e.size);
    } else {
        scan(0, kHeadProbe);
        if (e.size > kHeadProbe + kCanaryBytes)
            scan(e.size - kCanaryBytes, e.size);
    }
    const unsigned long long hit = ++g_uafHits;
    if (firstChanged != e.size &&
        (hit <= 8 || (hit % 1000) == 0)) {
        std::fprintf(stderr,
                     "[shim-uaf] WRITE-AFTER-FREE(%s) ptr=%p size=%llu freed-by=0x%llx freed-tid=%lu "
                     "first-change=+%llu at=[",
                     kind, e.ptr, (unsigned long long) e.size,
                     (unsigned long long) e.caller, e.tid,
                     (unsigned long long) firstChanged);
        for (unsigned i = 0; i < reportedCount; ++i)
            std::fprintf(stderr, "%s+%llu", i ? "," : "",
                         (unsigned long long) reported[i]);
        std::fprintf(stderr, "] now-tid=%lu (n=%llu)\n", GetCurrentThreadId(),
                     (unsigned long long) hit);
    }
}

static void quarantine_verify_and_free(const QuarantineEntry& e) {
    quarantine_scan_report(e, "evict", 64 * 1024);
    // ARGENT (2026-12-10, run 19): with the unrecorded skip frees now
    // leaked, this is the only RtlFreeHeap call left on the checkheap
    // path. An eviction that raises STATUS_HEAP_CORRUPTION must be
    // attributable, so name every evicted block; the crash excdata's block
    // address is matched against these lines offline.
    std::fprintf(stderr, "[shim-heap] EVICT ptr=%p n=%llu tid=%lu owner=%lu\n",
                 e.ptr, (unsigned long long) e.size, GetCurrentThreadId(),
                 (unsigned long) e.tid);
    std::free(e.ptr);
}

// Park ptr in the ring; when full, verify-and-free the oldest. caller is
// the guest PC that reached the api_* entry (same capture convention as
// the trap ring - captured at the api_* frame, not inside this helper).
static void quarantine_push(void* ptr, const void* caller) {
    // Null and unrecorded blocks can neither be poisoned nor verified: a
    // null would crash in the fill (_msize(NULL) is UB and returned
    // SIZE_MAX in run 15), and _msize on any block with a corrupted CRT
    // header runs RtlSizeHeap over that header -- the run-16 fault
    // (ntdll+0x53809, movzwl 0x24(%r9) with the walk computing r9=0) died
    // inside the observation tool itself. From run 17 on, sizes come from
    // the allocation-time record (trap_record_alloc); blocks without a
    // record take the plain CRT free, and their pointer is logged so the
    // block that kills RtlHeap later is still named in the log.
    if (!ptr) return;
    size_t n = 0;
    unsigned long long hdr[2] = {0, 0};
    if (!trap_lookup_size(ptr, &n, hdr)) {
        static std::atomic<unsigned long long> skips {0};
        const unsigned long long s = ++skips;
        // ARGENT (2026-12-10, run 18): HeapValidate said the CRT heap owns
        // this block (the foreign guard passed), but run 17 saw >=40000 of
        // these frees and then mimalloc itself raised 0xC0000374 -- if
        // HeapValidate false-positives on mimalloc arena blocks, our
        // std::free here is corrupting the guest allocator's heap. The
        // region identity decides it: a genuine CRT block sits in a heap
        // segment (its own committed region); a mimalloc arena is plain
        // MEM_PRIVATE with no heap header. Log state/type/protect and the
        // allocation base for every reported skip.
        MEMORY_BASIC_INFORMATION mbi;
        char region[96] = "(vq-failed)";
        if (VirtualQuery(ptr, &mbi, sizeof(mbi)) != 0) {
            const char* type = mbi.Type == MEM_IMAGE    ? "image"
                               : mbi.Type == MEM_MAPPED ? "mapped"
                               : mbi.Type == MEM_PRIVATE ? "private"
                                                         : "other";
            char prot[8] = "?";
            switch (mbi.Protect & ~(PAGE_GUARD | PAGE_NOCACHE |
                                    PAGE_WRITECOMBINE)) {
            case PAGE_READONLY:          std::strcpy(prot, "r");     break;
            case PAGE_READWRITE:         std::strcpy(prot, "rw");    break;
            case PAGE_WRITECOPY:         std::strcpy(prot, "wc");    break;
            case PAGE_EXECUTE_READ:      std::strcpy(prot, "rx");    break;
            case PAGE_EXECUTE_READWRITE: std::strcpy(prot, "rwx");   break;
            default:                     std::strcpy(prot, "mix");   break;
            }
            std::snprintf(region, sizeof(region),
                          "ab=0x%llx type=%s prot=%s",
                          (unsigned long long)(uintptr_t) mbi.AllocationBase,
                          type, prot);
        }
        if (s <= 8 || (s % 10000) == 0) {
            std::fprintf(stderr,
                         "[shim-heap] QUARANTINE-SKIP unrecorded ptr=%p "
                         "caller=0x%llx tid=%lu %s (n=%llu)\n",
                         ptr, (unsigned long long)(uintptr_t) caller,
                         GetCurrentThreadId(), region, (unsigned long long) s);
        }
        // ARGENT (2026-12-10, run 19): stop freeing unrecorded blocks.
        // (Run 20 correction: HeapValidate does NOT accept freed entries --
        // a cleanly freed entry validates FALSE, so the sequential
        // double-free story was wrong; the real mechanism is the race
        // window, see api_free. Either way the free here was the raising
        // RtlFreeHeap.) Since the run-20 fix, never-seen blocks leak in
        // api_free before reaching quarantine_push, so this branch is
        // defensive only. Every recorded block's canary and header sensor
        // stayed silent across runs 12-18. Leak: the allocator that
        // produced the block is the only party that can release it
        // correctly (same doctrine as the foreign guard above). Since the
        // run-20 fix the default config leaks never-seen blocks in api_free
        // too, so this branch only fires on a coding regression.
        return;
    }
    // Header sensor: the 16 bytes in front of the block were snapshotted
    // when the block was allocated. A change means something wrote into
    // the CRT header -- the corruption class the tail canary cannot see
    // and the one that killed run 16. Neighbor bookkeeping moves flag bits
    // legitimately (prev-free bit on adjacent free), so the report shows
    // both snapshots and the analysis tells structured churn from wild
    // writes. Milestone-capped like the other counters.
    {
        unsigned long long now0 = 0, now1 = 0;
        const auto* hp = reinterpret_cast<const unsigned long long*>(
            reinterpret_cast<uintptr_t>(ptr) - 16);
        if (hdrReadable(reinterpret_cast<const void*>(hp)) >= 16) {
            now0 = hp[0];
            now1 = hp[1];
        }
        if ((hdr[0] || hdr[1]) && (now0 != hdr[0] || now1 != hdr[1])) {
            static std::atomic<unsigned long long> hdrHits {0};
            const unsigned long long hit = ++hdrHits;
            if (hit <= 8 || (hit % 1000) == 0) {
                std::fprintf(stderr,
                             "[shim-canary] HDR-CHANGED ptr=%p "
                             "was=%016llx,%016llx now=%016llx,%016llx "
                             "caller=0x%llx tid=%lu (n=%llu)\n",
                             ptr, hdr[0], hdr[1], now0, now1,
                             (unsigned long long)(uintptr_t) caller,
                             GetCurrentThreadId(), (unsigned long long) hit);
            }
        }
    }
    std::memset(ptr, 0xDD, n);
    while (g_quarantineLock.test_and_set(std::memory_order_acquire)) {}
    if (g_quarantineCount == kQuarantineMaxEntries ||
        (g_quarantineBytes + n > kQuarantineMaxBytes && g_quarantineCount > 0)) {
        // Drop enough oldest entries to fit (usually exactly one).
        do {
            QuarantineEntry oldest = g_quarantine[g_quarantineHead];
            g_quarantine[g_quarantineHead] = QuarantineEntry {};
            g_quarantineHead = (g_quarantineHead + 1) % kQuarantineMaxEntries;
            --g_quarantineCount;
            g_quarantineBytes -= oldest.size;
            g_quarantineLock.clear(std::memory_order_release);
            quarantine_verify_and_free(oldest);   // outside the lock
            while (g_quarantineLock.test_and_set(std::memory_order_acquire)) {}
        } while (g_quarantineCount > 0 &&
                 (g_quarantineCount == kQuarantineMaxEntries ||
                  g_quarantineBytes + n > kQuarantineMaxBytes));
    }
    QuarantineEntry& slot =
        g_quarantine[(g_quarantineHead + g_quarantineCount) %
                     kQuarantineMaxEntries];
    slot = QuarantineEntry {ptr, n, reinterpret_cast<uintptr_t>(caller),
                            GetCurrentThreadId()};
    ++g_quarantineCount;
    g_quarantineBytes += n;
    g_quarantineLock.clear(std::memory_order_release);
}

// Sampled sweep (ARGENT 2026-12-10, run 13): eviction only verifies under
// ring pressure, which a short crash window may never reach - the 17:35
// run died 2s in with the ring nowhere near full. api_malloc calls this
// every 64th allocation to verify a few parked entries without freeing
// them, so a use-after-free write is reported during short runs too. The
// cursor walks the ring so successive samples cover different entries.
// The scan runs under the quarantine lock so a concurrent eviction cannot
// free a block mid-scan (a freed block picks up RtlHeap freelist bytes and
// would read as a phantom UAF). Full scan only up to 4KB per entry to keep
// the lock hold short; larger entries get the head+tail probe.
static void quarantine_sample_verify() {
    QuarantineEntry snapshot[3];
    unsigned found = 0;
    static unsigned cursor = 0;
    while (g_quarantineLock.test_and_set(std::memory_order_acquire)) {}
    if (g_quarantineCount > 0) {
        for (unsigned k = 0; k < 3; ++k) {
            const unsigned offset = cursor % g_quarantineCount;
            cursor = (cursor + 1) % kQuarantineMaxEntries;
            snapshot[found++] =
                g_quarantine[(g_quarantineHead + offset) % kQuarantineMaxEntries];
        }
        for (unsigned k = 0; k < found; ++k)
            quarantine_scan_report(snapshot[k], "sampled", 4 * 1024);
    }
    g_quarantineLock.clear(std::memory_order_release);
}

// Flush the whole ring (called where a hard exit would otherwise orphan
// quarantined blocks; also the fallback path when the check heap is off).
static void quarantine_flush_all() {
    while (g_quarantineLock.test_and_set(std::memory_order_acquire)) {}
    while (g_quarantineCount > 0) {
        QuarantineEntry oldest = g_quarantine[g_quarantineHead];
        g_quarantine[g_quarantineHead] = QuarantineEntry {};
        g_quarantineHead = (g_quarantineHead + 1) % kQuarantineMaxEntries;
        --g_quarantineCount;
        g_quarantineBytes -= oldest.size;
        g_quarantineLock.clear(std::memory_order_release);
        quarantine_verify_and_free(oldest);
        while (g_quarantineLock.test_and_set(std::memory_order_acquire)) {}
    }
    g_quarantineLock.clear(std::memory_order_release);
}

SHIM_SYSV void* api_malloc(size_t size) {
    if (checkheap_enabled()) {
        // Sample the quarantine ring (see quarantine_sample_verify): the
        // eviction path alone never verifies during a short crash window.
        static std::atomic<unsigned long long> tick {0};
        if ((tick.fetch_add(1, std::memory_order_relaxed) & 63) == 0)
            quarantine_sample_verify();
    }
    void* result = checkheap_enabled()
                       ? (size <= SIZE_MAX - kCanaryBytes
                              ? std::malloc(size + kCanaryBytes)
                              : nullptr)
                       : std::malloc(size);
    if (result && checkheap_enabled()) {
        trap_forget(result);
        canary_fill(result);
        trap_insert(result, kFlagCanaried);
        trap_record_alloc(result, size + kCanaryBytes);
        return result;
    }
    if (result) {
        // ARGENT (2026-12-10, run 20 fix): track the allocation LIVE in the
        // default config too. api_free's never-seen guard below leaks
        // cross-boundary blocks (host-allocated, freed by the guest); a
        // first-time free of OUR block must not fall into that guard.
        trap_forget(result);
        trap_insert(result, kFlagLive);
    }
    return result;
}
SHIM_SYSV void* api_calloc(size_t count, size_t size) {
    void* result = checkheap_enabled()
                       ? (size <= SIZE_MAX - kCanaryBytes
                              ? std::calloc(count, size + kCanaryBytes)
                              : nullptr)
                       : std::calloc(count, size);
    if (result && checkheap_enabled()) {
        trap_forget(result);
        canary_fill(result);  // calloc zeroed the whole request incl. tail
        trap_insert(result, kFlagCanaried);
        trap_record_alloc(result, count * size + kCanaryBytes);
        return result;
    }
    if (result) {
        trap_forget(result);
        trap_insert(result, kFlagLive);  // alloc-side tracking (default config)
    }
    return result;
}
// ARGENT (2026-12-09, issue #47 stage 3): the guest's allocator interposer
// (libMallocRedirect.so, mimalloc-based) frees pointers it does not own
// through its dlsym(RTLD_NEXT, "free") fallback, which resolves to this
// shim's free. If that fallback ever carries a pointer the CRT heap does
// not own (its own arena blocks when its ownership check misfires, or a
// foreign mmap region), std::free on it fast-fails the whole process with
// STATUS_HEAP_CORRUPTION (0xC0000374). HeapValidate is the documented
// ownership test: a block the CRT heap would accept passes through
// unchanged, anything else is leaked instead of corrupting the heap.
// Leaking is the only safe outcome here - the allocator that produced the
// block is the only party that could release it correctly.
static bool crt_heap_owns(const void* ptr) {
    static HANDLE crtHeap = reinterpret_cast<HANDLE>(_get_heap_handle());
    // ARGENT (2026-12-10, run 19): name the CRT heap once so a heap-failure
    // record's handle field (crash excdata) can be attributed offline.
    static const bool crtLogged = [] {
        std::fprintf(stderr, "[shim-heap] CRT-HEAP handle=%p\n",
                     reinterpret_cast<void*>(_get_heap_handle()));
        return true;
    }();
    (void) crtLogged;
    return HeapValidate(crtHeap, 0, ptr) != 0;
}

SHIM_SYSV void* api_realloc(void* ptr, size_t size) {
    uintptr_t state = 0;
    const bool known = ptr && trap_state(ptr, &state);
    if (known && (state & kFlagFreed)) {
        // FREED: a stale pointer (bit1 is the live state, both configs).
        shim_double_free_log("realloc", ptr, __builtin_return_address(0));
        return nullptr;
    }
    const bool was_canaried = checkheap_enabled() && known;
    if (ptr && was_canaried) canary_check(ptr, __builtin_return_address(0));
    if (ptr && realloc_routed(&ptr, size)) return ptr;
    if (ptr && !crt_heap_owns(ptr)) return nullptr;
    if (was_canaried) {
        // Release our tail claim on the old block before it changes hands,
        // and forget its state: the realloc result is a fresh story.
        canary_remove(ptr);
        trap_forget(ptr);
    }
    size_t recordedN = 0;
    unsigned long long hdrSnap[2] = {0, 0};
    const bool hasRecord = ptr && trap_lookup_size(ptr, &recordedN, hdrSnap);
    if (checkheap_enabled() && ptr && hasRecord) {
        // Rebuild realloc as malloc+copy+quarantine: a plain std::realloc
        // frees the old block straight into RtlHeap, which would make a
        // stale-pointer write there invisible to the quarantine. The old
        // block's canary (if any) was scrubbed above, so the copy never
        // carries canary bytes into the new guest area.
        //
        // ARGENT (2026-12-10, run 16): the old size comes from the
        // allocation-time record, not _msize -- a corrupted header must
        // never drive an RtlSizeHeap walk here (ntdll+0x53809 fault).
        // Unrecorded blocks take the plain realloc path below.
        const size_t oldN = recordedN;
        const size_t request = size <= SIZE_MAX - kCanaryBytes
                                   ? size + kCanaryBytes
                                   : 0;
        void* fresh = request ? std::malloc(request) : nullptr;
        if (!fresh) return nullptr;
        std::memcpy(fresh, ptr, oldN < size ? oldN : size);
        quarantine_push(ptr, __builtin_return_address(0));  // reports itself when evicted
        trap_log_free(ptr, __builtin_return_address(0), "realloc-move");
        trap_insert(ptr, was_canaried ? kFlagFreed : 0);
        canary_fill(fresh);
        trap_forget(fresh);
        trap_insert(fresh, kFlagCanaried);
        return fresh;
    }
    void* result = nullptr;
    if (was_canaried) {
        result = (size <= SIZE_MAX - kCanaryBytes)
                     ? std::realloc(ptr, size + kCanaryBytes)
                     : nullptr;
    } else {
        // ARGENT (2026-12-10, run 19): an unrecorded realloc can free the
        // old block through RtlHeap on its move path. Name every one so a
        // crash excdata block address can be attributed. The run-20 fix
        // keeps the plain std::realloc here (14 calls per 120s window,
        // gated by crt_heap_owns above): the cross-boundary leak in api_free
        // cannot cover realloc -- the old block's size is unknown, so the
        // copy a leak-safe rebuild would need is unwritable, and the guest
        // expects its data to survive the call.
        if (ptr && !hasRecord) {
            std::fprintf(stderr,
                         "[shim-heap] REALLOC-PLAIN ptr=%p size=%llu tid=%lu\n",
                         ptr, (unsigned long long) size, GetCurrentThreadId());
        }
        result = std::realloc(ptr, size);
    }
    if (result) {
        // The old block is gone. If it moved, every held copy of the old
        // pointer is now stale: record both halves so a later free of the
        // old pointer can be traced back to this realloc.
        if (result != ptr) {
            trap_log_free(ptr, __builtin_return_address(0), "realloc-move");
            if (!was_canaried) trap_forget(ptr);  // clear the live-tracking entry
            trap_insert(ptr, kFlagFreed);
        }
        if (was_canaried) {
            canary_fill(result);
            trap_forget(result);
            trap_insert(result, kFlagCanaried);
        } else {
            trap_forget(result);
            trap_insert(result, kFlagLive);  // the new block is live
        }
    }
    return result;
}
SHIM_SYSV void api_free(void* ptr) {
    // ARGENT (2026-12-10, run 15): free(NULL) is a no-op by contract, and
    // the guest throws one from its exception path (libminecraftpe operator
    // delete during unwinding). Without checkheap std::free(NULL) returned
    // harmlessly; with checkheap the pointer reached quarantine_push, whose
    // _msize(NULL) is UB -- it came back SIZE_MAX and the 0xDD poison fill
    // ran as memset(NULL, 0xDD, SIZE_MAX): the run-12/13/14 ucrtbase
    // +0xedd79 rep-stosb AV, rdi=0 rax=rdx=0xdd rcx=r8=SIZE_MAX. Return
    // before the trap table too, so a null free can never be recorded as a
    // double-free event.
    if (!ptr) return;
    uintptr_t state = 0;
    const bool known = trap_state(ptr, &state);
    if (known && (state & kFlagFreed)) {
        // FREED: a repeat free (bit1 is the live state, both configs).
        shim_double_free_log("free", ptr, __builtin_return_address(0));
        return;
    }
    const bool was_canaried = checkheap_enabled() && known;
    if (was_canaried) canary_check(ptr, __builtin_return_address(0));
    if (ptr && free_routed(ptr)) {
        if (was_canaried) trap_forget(ptr);  // cannot happen (canaried blocks
                                             // are plain malloc results);
                                             // belt and braces
        trap_log_free(ptr, __builtin_return_address(0), "free");
        return;
    }
    if (ptr && !known) {
        // ARGENT (2026-12-10, runs 20-23 fix): never-seen blocks are no
        // longer freed from the guest path -- in either config. The run-20
        // excdata proved the residual class-2 raise (0xC0000374) is a
        // cross-path double free: the block was released once OUTSIDE
        // api_free (host-side) while the guest's api_free was still inside
        // its HeapValidate -> std::free window; a cleanly freed entry
        // validates FALSE (heapstate-test), so only the race window can
        // reach the raise. Three release strategies all died on this class
        // (size 1744): immediate free (run 20, ~2min), park + validate-gated
        // evict (run 22, ~5-10s: the host's free during the park let the CRT
        // recycle the address, and the evict released the recycled block,
        // whose owner's own later free raised), park + header-snapshot evict
        // (run 23, ~10-38s: a same-size recycle produces an IDENTICAL
        // header, so the snapshot cannot distinguish the original from its
        // replacement). Every free of a never-seen block risks freeing a
        // block that is double-owned or recycled; the only safe guest-side
        // policy is to release nothing. Cost: the CRT heap grows ~400MB per
        // 120s window (run 21 leaked this stream and survived the full
        // window) -- bounded sessions instead of a dead process. The root
        // cause (which host path double-owns the 1744 class) is the next
        // stage; FOREIGN-LEAK's caller PC names the guest free sites.
        static std::atomic<unsigned long long> foreignLeaks {0};
        const unsigned long long n = ++foreignLeaks;
        // First 8 then every 1000th (milestone pattern): the caller is a
        // guest return address and names the cross-boundary free site for
        // the follow-up hunt, without flooding the log.
        if (n <= 8 || (n % 1000) == 0) {
            std::fprintf(stderr,
                         "[shim-free] FOREIGN-LEAK ptr=%p caller=0x%llx tid=%lu (n=%llu)\n",
                         ptr,
                         (unsigned long long) reinterpret_cast<uintptr_t>(
                             __builtin_return_address(0)),
                         GetCurrentThreadId(), (unsigned long long) n);
        }
        // A repeat free of the same address trips the double-free wire
        // above (the freed marker).
        trap_insert(ptr, kFlagFreed);
        return;
    }
    if (ptr && !crt_heap_owns(ptr)) {
        static std::atomic<unsigned long long> skipped {0};
        const unsigned long long n = ++skipped;
        static const bool trace = [] {
            const char* value = std::getenv("MCPELAUNCHER_SHIM_FREE_TRACE");
            return value && *value && std::strcmp(value, "0") != 0;
        }();
        // First 8 and then every 10000th skip print (milestone pattern, cf.
        // the crash-trace counters): enough to size the leak without
        // flooding a run where the guest allocator's ownership check is
        // systematically broken.
        if (trace && (n <= 8 || (n % 10000) == 0)) {
            std::fprintf(stderr,
                         "[shim-free] foreign ptr=%p skipped (n=%llu)\n",
                         ptr, (unsigned long long) n);
        }
        return;
    }
    if (was_canaried) canary_remove(ptr);
    trap_forget(ptr);  // clear the live-tracking entry before re-recording
    if (checkheap_enabled()) {
        quarantine_push(ptr, __builtin_return_address(0));
    } else {
        std::free(ptr);
    }
    trap_log_free(ptr, __builtin_return_address(0), "free");
    trap_insert(ptr, kFlagFreed);
}
SHIM_SYSV void* api_memcpy(void* dst, const void* src, size_t size) { return std::memcpy(dst, src, size); }
SHIM_SYSV void* api_memmove(void* dst, const void* src, size_t size) { return std::memmove(dst, src, size); }
SHIM_SYSV void* api_memset(void* dst, int value, size_t size) {
    if (!dst && size) {
        shim_memset_null_report(__builtin_return_address(0), value, size);
        return dst;  // no destination: skip the fill, keep the caller alive
    }
    return std::memset(dst, value, size);
}
SHIM_SYSV int api_memcmp(const void* a, const void* b, size_t size) { return std::memcmp(a, b, size); }
SHIM_SYSV size_t api_strlen(const char* text) { return std::strlen(text); }
SHIM_SYSV int api_strcmp(const char* a, const char* b) { return std::strcmp(a, b); }
SHIM_SYSV int api_strncmp(const char* a, const char* b, size_t size) { return std::strncmp(a, b, size); }
SHIM_SYSV char* api_strcpy(char* dst, const char* src) { return std::strcpy(dst, src); }
SHIM_SYSV char* api_strncpy(char* dst, const char* src, size_t size) {
    if (!dst && size) {
        shim_strncpy_null_report(__builtin_return_address(0), src, size);
        return dst;  // no destination: skip the copy, keep the caller alive
    }
    return std::strncpy(dst, src, size);
}
SHIM_SYSV char* api_strcat(char* dst, const char* src) { return std::strcat(dst, src); }
SHIM_SYSV char* api_strchr(const char* text, int c) { return const_cast<char*>(std::strchr(text, c)); }
SHIM_SYSV char* api_strrchr(const char* text, int c) { return const_cast<char*>(std::strrchr(text, c)); }
SHIM_SYSV char* api_strstr(const char* text, const char* needle) { return const_cast<char*>(std::strstr(text, needle)); }
// ARGENT (2026-12-04): opt-in guest-side errno observation (issue #11,
// Gap 2, risk 3).  The guest reaches the cell only through the "__errno"
// symbol, so counting the calls that arrive here observes exactly the
// criterion the issue asks for: which values the guest sees.  Default is
// off and the default path is one predictable branch - byte-identical
// behaviour, same opt-in pattern as MCPELAUNCHER_NET_TRACE.
bool errno_trace_enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_ERRNO_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

void errno_trace_tally(const char* label, unsigned long long calls,
                       const std::atomic<unsigned long long>* slots,
                       unsigned slot_count) {
    std::fprintf(stderr, "[errno-trace] %s calls=%llu values:", label,
                 (unsigned long long)calls);
    for (unsigned i = 0; i < slot_count; i++) {
        unsigned long long count = slots[i].load(std::memory_order_relaxed);
        if (count) std::fprintf(stderr, " %u:%llu", i, (unsigned long long)count);
    }
    std::fprintf(stderr, "\n");
}

// Values 0..141 cover every Linux number the translation table knows
// (max 131); anything else clamps into the last slot.
constexpr unsigned kErrnoTraceSlots = 143;

void errno_trace_tick(int value) {
    static struct ErrnoTrace {
        std::atomic<unsigned long long> calls{0};
        std::atomic<unsigned long long> slots[kErrnoTraceSlots]{};
    } trace;
    unsigned long long n =
        trace.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    unsigned idx = (value >= 0 && value < (int)kErrnoTraceSlots)
                       ? (unsigned)value
                       : kErrnoTraceSlots - 1;
    trace.slots[idx].fetch_add(1, std::memory_order_relaxed);
    if (n <= 64) {
        std::fprintf(stderr, "[errno-trace] call %llu cell=%d\n",
                     (unsigned long long)n, value);
    }
    if (n >= 4096 && (n & (n - 1)) == 0) {
        errno_trace_tally("progress", n, trace.slots, kErrnoTraceSlots);
    }
    static const bool final_registered = [] {
        std::atexit([] {
            errno_trace_tally("final", trace.calls.load(std::memory_order_relaxed),
                              trace.slots, kErrnoTraceSlots);
        });
        return true;
    }();
    (void)final_registered;
}

SHIM_SYSV int* api_errno() {
    if (errno_trace_enabled()) errno_trace_tick(*guest_errno::cell());
    return guest_errno::cell();
}
SHIM_SYSV int api_getpid() { return static_cast<int>(GetCurrentProcessId()); }
SHIM_SYSV int api_gettid() { return static_cast<int>(GetCurrentThreadId()); }

// Bionic's numeric sysconf IDs are stable and do not match MinGW's IDs.
SHIM_SYSV int64_t api_sysconf(int id) {
    switch (id) {
        case 0x0006: return 100; // _SC_CLK_TCK
        case 0x000b: return 2048; // _SC_OPEN_MAX (CRT default)
        case 0x0027: // _SC_PAGESIZE
        case 0x0028: { // _SC_PAGE_SIZE
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return info.dwPageSize;
        }
        case 0x004b: return PTHREAD_KEYS_MAX; // _SC_THREAD_KEYS_MAX
        case 0x0060: // _SC_NPROCESSORS_CONF
        case 0x0061: { // _SC_NPROCESSORS_ONLN
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return info.dwNumberOfProcessors;
        }
        case 0x0062: { // _SC_PHYS_PAGES
            MEMORYSTATUSEX status {sizeof(status)};
            if (!GlobalMemoryStatusEx(&status)) return -1;
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return static_cast<int64_t>(status.ullTotalPhys / info.dwPageSize);
        }
        case 0x0064: return 1; // _SC_MONOTONIC_CLOCK
        default: errno = EINVAL; return -1;
    }
}

} // namespace
} // namespace win32

std::vector<shimmed_symbol> get_shimmed_symbols() {
    using namespace win32;
    std::vector<shimmed_symbol> result {
        {"malloc", (void*)api_malloc}, {"calloc", (void*)api_calloc}, {"realloc", (void*)api_realloc}, {"free", (void*)api_free},
        {"memcpy", (void*)api_memcpy}, {"memmove", (void*)api_memmove}, {"memset", (void*)api_memset}, {"memcmp", (void*)api_memcmp},
        {"strlen", (void*)api_strlen}, {"strcmp", (void*)api_strcmp}, {"strncmp", (void*)api_strncmp},
        {"strcpy", (void*)api_strcpy}, {"strncpy", (void*)api_strncpy}, {"strcat", (void*)api_strcat},
        {"strchr", (void*)api_strchr}, {"strrchr", (void*)api_strrchr}, {"strstr", (void*)api_strstr},
        {"__errno", (void*)api_errno}, {"getpid", (void*)api_getpid}, {"gettid", (void*)api_gettid}, {"sysconf", (void*)api_sysconf},
    };
    add_thread_symbols(result);
    // T5d9a: the guest's %fs-based thread-local state. Registering this also
    // arms the vectored handler that re-installs the FS base after Windows
    // drops it on a context switch.
    add_guest_tls_symbols(result);
    add_sync_symbols(result);
    add_time_symbols(result);
    add_file_symbols(result);
    add_math_symbols(result);
    add_misc_symbols(result);
    // HELIX: __system_property_read / __system_property_foreach. libpairipcore.so
    // imports them, and without them the host cannot load that library at all.
    add_sysprop_symbols(result);
    add_fortify_symbols(result);
    add_stdio_symbols(result);
    add_process_stdio_symbols(result);
    add_pthread_extra_symbols(result);
    add_mman_symbols(result);
    add_dirent_symbols(result);
    add_net_symbols(result);
    add_extras_symbols(result);
    add_locale_symbols(result);
    add_wide_symbols(result);
    add_zlib_symbols(result);
    // Registered last on purpose: MinecraftUtils::getLibCSymbols() stores the
    // symbols in an unordered_map, so a later entry wins. epoll_wait must
    // therefore override the poll-shy stand-in from add_extras_symbols().
    add_syscalls_symbols(result);
    add_tail_symbols(result);
    return result;
}
} // namespace shim

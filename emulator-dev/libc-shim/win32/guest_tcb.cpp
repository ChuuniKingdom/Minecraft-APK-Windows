#include "guest_tcb.h"

#include "abi.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
// <intrin.h> pulls in <cpuid.h>, which defines the __cpuid_count macro.
#include <intrin.h>
// The thread layer is winpthreads (see threads.cpp); the normal TCB install
// path publishes its pthread_t into TLS slot 1 (TLS_SLOT_THREAD_ID).
#include <pthread.h>
#include <windows.h>

namespace shim::win32 {
namespace guest_tcb {

// The exported __stack_chk_guard. The guest reads it as an ordinary global,
// so it has to be a plain uintptr_t and not an atomic. ensure_stack_guard()
// keeps it equal to the guard that every TCB carries in slot 5, so the guest's
// global and the guest's TLS slot always agree.
//
// The value is written before the first TCB is published, and the guest only
// reads it after the shim's static initialisers have run.
uintptr_t g_stack_guard_value = 0;

namespace {

// bionic's struct bionic_tcb { void* raw_slots_storage[10]; } -- the thread
// pointer points at slot 0 and every slot is eight bytes wide. A little room
// past slot 9 is kept so that a guest reading one slot too many still lands
// inside a mapped page instead of faulting for a different reason.
constexpr size_t kTcbBytes = 128;

// The number of leading instruction bytes that are scanned for a segment
// override prefix.
constexpr size_t kPrefixScanLength = 6;

// The state the shim keeps for one thread. It is a plain structure with
// constant-initialised members, so the vectored handler can read it while an
// exception is in flight without touching a TLS initialisation guard.
//
//   tcb                the guest TCB that is published into the FS base
//   original_fs_base   the FS base the thread had before the shim published
//                      its TCB, captured on the first install
//   original_captured  true once original_fs_base holds a captured value, so
//                      a captured zero is not confused with "not captured"
//
// The original value is the thread-creation value of a stock thread, which on
// Windows x64 is 0: the loader manages PE TLS through the TEB's
// ThreadLocalStoragePointer array at %gs:0x58 and never touches the FS base.
//
// The shim's own thread-locals are reached through the same %gs:0x58 array
// (the native TLS model), not through %fs, so publishing the guest TCB as the
// FS base cannot corrupt them.
struct ThreadState {
    void* tcb;
    uintptr_t original_fs_base;
    bool original_captured;
};

// The calling thread's state. Constant-initialised on purpose: the vectored
// handler reads it while an exception is in flight, so it must not need a TLS
// initialisation guard.
thread_local ThreadState t_state = {nullptr, 0, false};

// The process-wide stack guard, copied into every thread's TLS slot.
//
// It is computed on first use and stored in an atomic, so the value is
// installed exactly once and never changes afterwards: every thread reads the
// same non-zero number, without locking and without a
// static-initialisation-order hazard. A TCB allocated before this
// translation unit's initialisers ran therefore still carries a non-zero
// canary in slot 5.
//
// An atomic is used instead of a function-local static on purpose: the
// vectored handler can allocate a TCB while an exception is in flight, and a
// function-local static would drag the compiler's guard variable (and the
// lock behind it) into that path.
//
// The address that the shim exports as the guest's __stack_chk_guard data
// symbol is g_stack_guard_value above, which holds the same number, so the
// guest's global and the TLS slot always agree.
std::atomic<uintptr_t> g_stack_guard{0};

PVOID g_veh = nullptr;

// Diagnostics for the repair path. Both counters are touched from the
// vectored handler, so they are atomic. Neither of them performs any I/O,
// which the handler must not do after the repair write.
std::atomic<uint64_t> g_repair_count{0};
std::atomic<uint64_t> g_reverify_count{0};

// rdfsbase rax
uintptr_t read_fs_base() {
    uint64_t value = 0;
    __asm__ volatile("rdfsbase %0" : "=a"(value) : : "memory");
    return static_cast<uintptr_t>(value);
}

// wrfsbase rax
void write_fs_base(uintptr_t value) {
    __asm__ volatile("wrfsbase %0" : : "a"(static_cast<uint64_t>(value)) : "memory");
}

// True when the instruction at `code` carries an FS segment override. The
// guest emits `64 48 8b 0c 25 ...` (FS prefix, then REX), but obfuscated
// code may put the override after the REX byte, so the whole prefix run is
// scanned. A GS override means the access is not ours to repair.
//
// `available` is the number of bytes that may be read at `code`; the vectored
// handler must never fault while it inspects the faulting instruction.
bool has_fs_segment_override(const uint8_t* code, size_t available) {
    if (!code || available == 0) return false;
    const size_t limit = available < kPrefixScanLength ? available : kPrefixScanLength;
    for (size_t i = 0; i < limit; ++i) {
        const uint8_t byte = code[i];
        if (byte == 0x64) return true;   // FS override
        if (byte == 0x65) return false;  // GS override
        switch (byte) {
            case 0x2E:  // CS override
            case 0x36:  // SS override
            case 0x3E:  // DS override
            case 0x26:  // ES override
            case 0x66:  // operand size
            case 0x67:  // address size
            case 0xF0:  // lock
            case 0xF2:  // repne
            case 0xF3:  // rep
                continue;
            default:
                if ((byte & 0xF0) == 0x40) continue;  // REX
                return false;                        // opcode
        }
    }
    return false;
}

// The number of bytes that can be read at `address` inside the committed
// region that contains it. The vectored handler reads the faulting
// instruction to look for the segment override prefix, and that read must
// not fault: an instruction that ends exactly at a page boundary would take
// the process down inside the handler.
size_t readable_prefix(const void* address, size_t wanted) {
    // Fast path: the only caller passes the faulting instruction's address,
    // and the CPU raised the *data* fault only AFTER fetching that
    // instruction in full, so the page holding it is mapped and readable.
    // (Execute faults never reach here: fs_repair_handler rejects them.) When the whole
    // scan window stays inside that page, the bytes are readable without
    // asking the OS; only a window that crosses into the next page (an
    // instruction ending within `wanted` bytes of the boundary) falls back to
    // the VirtualQuery below.
    //
    // This handler runs once per TLS storm fault. A VirtualQuery here is a
    // kernel transition per fault, and NIMBUS's storm localisation
    // (2026-12-01, fault sites all `mov rax, qword ptr fs:[0x28]`) flagged
    // in-VEH syscalls as a possible amplifier of the storm; the client's
    // crash reporter drops its own copy of this syscall the same way.
    const uintptr_t scan_start = reinterpret_cast<uintptr_t>(address);
    if ((scan_start & 0xFFF) <= 0x1000 - wanted) return wanted;
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) != sizeof(info)) return 0;
    if (info.State != MEM_COMMIT) return 0;
    if (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return 0;
    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    const uintptr_t region_end =
            reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
    if (start >= region_end) return 0;
    const size_t available = static_cast<size_t>(region_end - start);
    return available < wanted ? available : wanted;
}

uintptr_t compute_stack_guard() {
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    uintptr_t value = static_cast<uintptr_t>(counter.QuadPart);
    value ^= static_cast<uintptr_t>(GetCurrentProcessId()) << 32;
    // The address of a static object is fixed for the lifetime of the
    // process (ASLR picks the base once at load time), so this term is the
    // same for every thread that computes the guard.
    static const int anchor = 0;
    value ^= reinterpret_cast<uintptr_t>(&anchor);
    value |= 1;  // never zero
    return value;
}

// Returns the process-wide stack guard, computing it on first use. The
// comparison-and-swap makes sure that every thread ends up with the same
// value: bionic copies its global __stack_chk_guard into each thread's TLS
// slot, so the guard has to be process-wide, stable and non-zero.
//
// The guard is deliberately not computed in a static initialiser. The order
// of static initialisers across translation units is unspecified, so a TCB
// that was allocated before this translation unit's initialisers ran would
// carry a zero canary in slot 5. The guest then compares its non-zero saved
// guard against that zero slot and aborts in __stack_chk_fail. Computing on
// first use removes the ordering hazard completely.
uintptr_t ensure_stack_guard() {
    uintptr_t value = g_stack_guard.load(std::memory_order_acquire);
    if (value == 0) {
        const uintptr_t computed = compute_stack_guard();
        uintptr_t expected = 0;
        if (g_stack_guard.compare_exchange_strong(expected, computed,
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_acquire)) {
            value = computed;
        } else {
            // Another thread installed a value first: that one is the
            // process-wide guard and this thread has to use it.
            value = expected;
        }
    }
    // The exported global holds the same number. The thread that won the
    // comparison-and-swap and a thread that lost it both write the same
    // value here, so the plain store needs no lock. It happens before the
    // caller fills slot 5, so the guest's global and its TLS slot agree.
    g_stack_guard_value = value;
    return value;
}

// The TCB is allocated with VirtualAlloc rather than malloc so that the
// vectored handler can create one on demand without touching the CRT heap
// lock while an exception is in flight.
//
// thread_id_value fills TLS_SLOT_THREAD_ID (slot 1). In real bionic that slot
// holds what pthread_self() returns: the thread's own descriptor pointer.
// Guest code uses it as a per-thread identity -- the new 1.26.70.3
// libMallocRedirect.so caches it inside its pthread_specific block (offset
// 0xb20) and compares it against %fs:0x8 to detect the same thread, so a zero
// slot makes every thread look like the null thread and its init then builds
// garbage pointers from that value (measured: the follow-up dereference
// faulted at 0xffffffffffffffff). The normal install path passes the
// winpthreads pthread_t, which is stable, unique per thread and exactly what
// the shim's pthread_self() hands the guest, so both access paths agree. The
// vectored handler passes 0: ::pthread_self() may allocate for a thread it
// has not seen, and this file keeps the CRT heap lock out of the handler.
// The fallback then uses the TCB address itself, which is also stable,
// non-zero and unique per thread (the emergency path only runs on threads
// that never went through install_for_current_thread).
void* allocate_tcb(uintptr_t thread_id_value) {
    void* block = VirtualAlloc(nullptr, kTcbBytes, MEM_COMMIT | MEM_RESERVE,
                                PAGE_READWRITE);
    if (!block) return nullptr;
    ZeroMemory(block, kTcbBytes);
    auto* slots = static_cast<uintptr_t*>(block);
    // TLS_SLOT_SELF points at the TCB itself so that %fs:0 yields the thread
    // pointer, exactly like bionic's __init_tcb().
    slots[kSlotSelf] = reinterpret_cast<uintptr_t>(block);
    // TLS_SLOT_THREAD_ID: see the function comment above.
    slots[kSlotThreadId] =
        thread_id_value ? thread_id_value : reinterpret_cast<uintptr_t>(block);
    // The guard is fetched before the TCB is published, so slot 5 is never
    // zero and never differs between two threads.
    slots[kSlotStackGuard] = ensure_stack_guard();
    return block;
}

// Windows commits a thread's stack lazily: the kernel commits a page only
// when the guard page just below it is touched. The guest's constructor chain
// uses frames of up to 0x4C548 bytes (ORION's census of libminecraftpe.so)
// and contains no stack probing, so one frame can step over the guard page
// into reserved-but-uncommitted memory. The next push then faults with RSP
// itself inside uncommitted memory, and the kernel cannot build the exception
// record on that thread's stack, so the exception is never delivered: no
// vectored handler, no unhandled filter, exit 139.
//
// SetThreadStackGuarantee commits an extra region below the stack so that the
// overflow area is usable and the fault becomes deliverable.
//
// The size that is asked for is derived from the thread's own reserved stack:
// the landing zone has to fit below the committed stack and the overflow area
// has to fit below the landing zone, so the usable descent is
// min(guarantee, reserve - guarantee), which is maximised at
// guarantee = reserve / 2. A fixed value is only right for a 1 MiB reserve,
// which is what the port's own PE asks for by default. The guest's threads get
// 8 MiB and the port can be built with a larger reserve, and in both cases a
// fixed value leaves most of the reserve unused.
//
// The API's ceiling is the whole reserve, not half of it (measured: 960 KiB is
// accepted against a 1 MiB reserve while 1024 KiB is rejected, and 62 MiB is
// accepted against a 64 MiB reserve while 64 MiB is rejected), so the request
// is scaled down until one is accepted.
//
// The guarantee is only ever grown. Windows itself does not shrink an
// established guarantee (measured 2026-11-30 on an 8 MiB winpthreads stack: a
// later, smaller SetThreadStackGuarantee call leaves the guard page where the
// larger request put it, and the parameter comes back holding the *previous*
// size), but the shim keeps its own record so it never even issues a smaller
// request in the first place.
constexpr ULONG kDefaultStackGuarantee = 512 * 1024;
constexpr ULONG kMinStackGuarantee = 128 * 1024;

thread_local ULONG g_stack_guarantee = 0;
// The reserve the shim knows for this thread. The shim creates the guest
// threads itself and knows exactly how large it made their stacks; 0 means
// "not known here", and the thread's own reservation is measured then.
thread_local ULONG g_stack_reserve = 0;

// ARGENT 2026-12-03: opt-in trace of the stack guarantee (issue #10).
//
//   MCPELAUNCHER_STACK_GUARANTEE_TRACE=1
//     [stack-guarantee] granted tid=1234 reserve=8388608 target=4194304 granted=4194304
//
// The trace is what tells a derivation that did not happen apart from a
// derivation that happened to produce the old fixed number.
static bool stack_guarantee_trace_enabled() {
    static const bool enabled = []() {
        const char* value = getenv("MCPELAUNCHER_STACK_GUARANTEE_TRACE");
        return value && value[0] && strcmp(value, "0") != 0;
    }();
    return enabled;
}

static void trace_stack_guarantee(const char* what, ULONG reserve, ULONG target, ULONG granted) {
    if (!stack_guarantee_trace_enabled()) return;
    fprintf(stderr, "[stack-guarantee] %s tid=%lu reserve=%lu target=%lu granted=%lu\n",
            what, (unsigned long)GetCurrentThreadId(), (unsigned long)reserve,
            (unsigned long)target, (unsigned long)granted);
    fflush(stderr);
}

// The reserved size of the calling thread's stack, in bytes.
//
// A thread's stack is one virtual-memory reservation: the loader (or
// CreateThread) reserves SizeOfStackReserve bytes and commits only a part of
// them up front. The reservation's low end is the AllocationBase of the
// region the stack lives in and its high end is the stack's high limit, so
// the reserve is the distance between the two.
static size_t measure_stack_reserve() {
    MEMORY_BASIC_INFORMATION mbi;
    // The address of a local is inside the calling thread's stack.
    volatile char probe = 0;
    if (VirtualQuery(const_cast<char*>(&probe), &mbi, sizeof(mbi)) == 0) return 0;
    const uintptr_t base = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
    if (base == 0) return 0;

#if defined(_WIN32_WINNT) && _WIN32_WINNT >= 0x0602
    uintptr_t low = 0;
    uintptr_t high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    if (high > base) return static_cast<size_t>(high - base);
#endif

    // Without the stack-limit API the reservation is measured by adding up
    // the regions that share the stack's AllocationBase: the reserved part at
    // the bottom and the committed part at the top are separate regions.
    size_t total = 0;
    uintptr_t address = base;
    for (int guard = 0; guard < 8; ++guard) {
        if (VirtualQuery(reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) == 0) break;
        if (reinterpret_cast<uintptr_t>(mbi.AllocationBase) != base) break;
        total += mbi.RegionSize;
        address += mbi.RegionSize;
    }
    return total;
}

// The PE header's SizeOfStackReserve for the running image, in bytes: the
// reserve the loader asked for, which is the same number the main thread ends
// up with. It is only consulted when the running thread's own reservation
// cannot be measured.
static size_t pe_stack_reserve() {
#ifdef _WIN64
    HMODULE image = GetModuleHandle(nullptr);
    if (!image) return 0;
    const auto* base = reinterpret_cast<const uint8_t*>(image);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    return nt->OptionalHeader.SizeOfStackReserve;
#else
    return 0;
#endif
}

static ULONG internal_current_stack_reserve() {
    if (g_stack_reserve != 0) return g_stack_reserve;
    size_t reserve = measure_stack_reserve();
    if (reserve == 0) reserve = pe_stack_reserve();
    if (reserve > 0xffffffffull) reserve = 0xffffffffull;
    return static_cast<ULONG>(reserve);
}

static ULONG internal_target_stack_guarantee() {
    const ULONG reserve = internal_current_stack_reserve();
    if (reserve == 0) {
        // The reserve is not known: the conservative default is kept.
        return kDefaultStackGuarantee;
    }
    // Half of the reserve is the optimum. The floor below is a preference for
    // the descending fallback and not a requirement, so a reserve that is too
    // small for it still gets half of what it has.
    ULONG target = reserve / 2u;
    if (target == 0) target = 1;
    return target;
}

ULONG request_stack_guarantee(ULONG desired) {
    if (desired == 0) return g_stack_guarantee;
    if (g_stack_guarantee >= desired) return g_stack_guarantee;
    // The descending fallback stops at the floor, but never below the request
    // it started from: a thread with a tiny reserve would otherwise ask for a
    // size the operating system can never accept.
    const ULONG floor = desired < kMinStackGuarantee ? desired : kMinStackGuarantee;
    for (ULONG size = desired; size >= floor && size != 0; size /= 2) {
        // Never ask for less than this thread already has.
        if (size <= g_stack_guarantee) break;
        ULONG guarantee = size;
        if (SetThreadStackGuarantee(&guarantee)) {
            // On success the parameter holds the previous guarantee size; the
            // new one is what was asked for.
            g_stack_guarantee = size;
            trace_stack_guarantee("granted", internal_current_stack_reserve(), size, size);
            return size;
        }
    }
    trace_stack_guarantee("failed", internal_current_stack_reserve(), desired, g_stack_guarantee);
    return g_stack_guarantee;
}

// Re-arms the FS base of a thread whose FS base was dropped by a context
// switch, or whose guest code published a wrong TCB. The faulting instruction
// is left alone: with the FS base restored it re-executes and reads the right
// TCB slot, so the guest never notices.
//
// The fault address is deliberately not used to decide. With the FS base at
// zero, a guest access like `mov %fs:-8,%rax` faults at 0xfffffffffffffff8
// and `mov %fs:(%rbx),%rax` faults at whatever %rbx holds, so any address is
// possible. The tests that identify a repairable fault are the segment
// override prefix of the faulting instruction and what the FS base holds
// relative to the TCB this thread published (see below).
LONG CALLBACK fs_repair_handler(EXCEPTION_POINTERS* info) {
    if (!info || !info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD* record = info->ExceptionRecord;
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (record->NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    // An access violation whose access type is 8 is an *execute* fault: the
    // CPU was fetching an instruction at ExceptionAddress and never got
    // there, so there is no instruction to inspect and the page is not
    // readable. That is never a TLS data access, so it is not repairable --
    // and reading the bytes would fault inside this handler (issue #40).
    if (record->ExceptionInformation[0] == 8) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const auto* code = static_cast<const uint8_t*>(record->ExceptionAddress);
    // Reading the instruction bytes must not fault inside the handler.
    // readable_prefix() is only valid here because the data fault above
    // implies the instruction was fetched, so its page is mapped.
    if (!has_fs_segment_override(code, readable_prefix(code, kPrefixScanLength))) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    // The FS base decides the repair:
    //
    //   - zero: the base was dropped (the common case, ARGUS's 1665-1740/s
    //     storm); repair to the TCB this thread published.
    //   - equal to the published TCB: the base is intact, so the fault is a
    //     real guest problem (an offset past the end of the TCB, for
    //     example) and repairing would only make the handler loop on the
    //     same instruction.
    //   - set to something else: guest state published a wrong TCB through
    //     arch_prctl(ARCH_SET_FS, ...). The 2026-12-13 real-machine runs of
    //     v1.1.4/v1.1.5 (issues #47/#50/#51) died exactly here: dozens of
    //     repaired drop-faults in libMallocRedirect's %fs:[0x8] thread-id
    //     reads, then an unrepaired fault once the guest state had been
    //     corrupted far enough to publish a base that is neither zero nor
    //     the published TCB -- every later TLS access then faults with a
    //     base the old rule declined. The shim knows the correct TCB, so
    //     re-arm it: either the thread recovers, or the same instruction
    //     faults again against the published base and the decline above
    //     takes over.
    const uintptr_t fs_now = read_fs_base();
    void* tcb = t_state.tcb;
    if (tcb == nullptr) {
        // The thread never published a TCB here. A set base we did not
        // record is not ours to replace, so leave it alone.
        if (fs_now != 0) return EXCEPTION_CONTINUE_SEARCH;
    } else if (fs_now == reinterpret_cast<uintptr_t>(tcb)) {
        return EXCEPTION_CONTINUE_SEARCH;
    } else if (fs_now != 0) {
        // Bounded trace of the foreign-base repair: if real runs show this
        // firing, the guest publishes wrong TCBs and the deeper corruption
        // behind it (issue #47's heap story) is the thing to chase. Printed
        // before the repair write, which stays the handler's last action.
        static std::atomic<unsigned> g_foreign_base_reports{0};
        const unsigned seen = g_foreign_base_reports.fetch_add(1, std::memory_order_relaxed);
        if (seen < 8) {
            fprintf(stderr,
                    "[guest-tcb] fs base repair: foreign base 0x%llx replaced with published tcb %p (tid=%lu, %u/8)\n",
                    (unsigned long long) fs_now, tcb,
                    (unsigned long) GetCurrentThreadId(), seen + 1);
            fflush(stderr);
        }
    }
    if (!tcb) {
        // The thread has no TCB yet. Allocate one rather than letting the
        // guest crash: a guest thread that was not started through
        // pthread_create would otherwise fault here for good.
        //
        // The stack guarantee is requested here as well, because this path
        // runs on a thread the shim has never seen before and that thread
        // may not have gone through install_for_current_thread(). It is
        // requested before the repair write below, which has to stay the
        // handler's last action.
        //
        // The size is derived from the thread's own reserved stack (#10).
        request_stack_guarantee(internal_target_stack_guarantee());
        // Thread id 0: allocate_tcb falls back to the TCB address for slot 1
        // (::pthread_self() may allocate, and the handler must not touch the
        // CRT heap while an exception is in flight).
        tcb = allocate_tcb(0);
        if (!tcb) return EXCEPTION_CONTINUE_SEARCH;
        t_state.tcb = tcb;
        // The FS base was already zero when the handler was entered, so that
        // is the original value for this thread.
        t_state.original_fs_base = 0;
        t_state.original_captured = true;
    }
    const auto tcb_address = reinterpret_cast<uintptr_t>(tcb);
    g_repair_count.fetch_add(1, std::memory_order_relaxed);
    write_fs_base(tcb_address);
    // The kernel can drop the FS base again between this write and the
    // re-execution of the faulting instruction, so the write is verified.
    // RDFSBASE is a register-only read: it cannot block and it cannot yield
    // the thread, so it does not reopen the "no I/O after the repair write"
    // hole. When the value did not stick, the write is repeated and the
    // write stays the last action of the handler.
    if (read_fs_base() != tcb_address) {
        g_reverify_count.fetch_add(1, std::memory_order_relaxed);
        write_fs_base(tcb_address);
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

}  // namespace

uint32_t ensure_stack_guarantee(uint32_t desired_bytes) {
    return request_stack_guarantee(static_cast<ULONG>(desired_bytes));
}

// ARGENT 2026-12-03 (issue #10): the reserved size of the calling thread's
// stack, and the guarantee that is derived from it.
//
// The value the shim recorded for the thread wins when it is known - the shim
// creates the guest threads itself and knows exactly how large it made their
// stacks - and the running thread's own reservation is measured otherwise.
// Returns 0 when the size cannot be determined at all.
uint32_t current_stack_reserve() {
    return internal_current_stack_reserve();
}

// The stack guarantee to request for the calling thread, derived from the
// thread's reserved stack size.
//
// The landing zone has to fit below the committed stack and the overflow area
// has to fit below the landing zone, so the usable descent is
// min(guarantee, reserve - guarantee), which is maximised at
// guarantee = reserve / 2. The API's ceiling is the whole reserve rather than
// half of it, so the request is scaled down until one is accepted.
uint32_t target_stack_guarantee() {
    return internal_target_stack_guarantee();
}

// Records the reserved size of the calling thread's stack.
//
// The shim creates the guest threads with a stack of its own choosing, so it
// knows the reserve exactly. Recording it keeps the guarantee derivation
// independent of what the thread's own runtime query can see.
void set_stack_reserve(uint32_t reserve_bytes) {
    g_stack_reserve = static_cast<ULONG>(reserve_bytes);
}

// ---------------------------------------------------------------------------
// The canary-load patch (the storm's instruction-level fix).
//
// Every stack-protector load in the guest reads TLS slot 5 through %fs:
//
//     64 48 8B 04 25 28 00 00 00    mov rax, qword ptr fs:[0x28]
//
// Windows drops the user FS base on every scheduling event, so each of these
// loads becomes an access violation that the vectored handler repairs --
// ARGUS measured a steady 1665-1740 faults/second across a run. CINDER's
// byte-level scan of libminecraftpe.so found 519,038 canary loads and zero
// canary stores, and the guard is process-wide (bionic seeds every TCB's
// slot 5 from one master value, which the shim already holds in
// g_stack_guard_value). A load therefore does not need the FS base at all:
// redirected to one RIP-relative variable it returns the same value.
//
//     48 8B 05 xx xx xx xx 90       mov rax, qword ptr [rip+disp32]; nop
//
// The 9-byte instruction shrinks to 8 bytes plus a one-byte nop, so the
// rewrite stays inside the original footprint and no following instruction
// moves. The variable lives in a page allocated next to the image so that
// every site in the image reaches it with the disp32 of the RIP-relative
// form. Anything that does not match the exact 9-byte encoding (32-bit
// loads, obfuscated prefixes) is left untouched and keeps going through the
// vectored repair handler.
namespace {

constexpr int64_t kDisp32Min = -(int64_t)0x7FFFFFFF;
constexpr int64_t kDisp32Max = (int64_t)0x7FFFFFFF;

// Allocates one RW page as close to `base` as the allocator grants, walking
// outward in allocation-granularity (64 KiB) steps. Returns null when no
// page within the disp32 reach of the whole range [base, base+size) could be
// reserved (the caller then skips the patch; the repair handler stays).
uint8_t* allocate_guard_page_near(uint8_t* base, size_t size) {
    const SIZE_T kGran = 64 * 1024;
    // The farthest site from a page placed after the image is `base` itself;
    // from a page placed before it, `base + size - 1`. A page that leaves
    // more than the disp32 reach cannot serve the whole range.
    const uint64_t max_after = (uint64_t)kDisp32Max - 1;
    const uint64_t max_before = (uint64_t)kDisp32Max - 1;
    if ((uint64_t)size > max_after) return nullptr;

    uint8_t* after_start = reinterpret_cast<uint8_t*>(
            (reinterpret_cast<uintptr_t>(base) + size + kGran - 1) & ~(uintptr_t)(kGran - 1));
    for (uint64_t i = 0; i < max_after / kGran; ++i) {
        uint8_t* candidate = after_start + i * kGran;
        if ((uint64_t)(candidate - base) > max_after) break;
        void* page = VirtualAlloc(candidate, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (page) return static_cast<uint8_t*>(page);
    }
    uint8_t* before_start = reinterpret_cast<uint8_t*>(
            reinterpret_cast<uintptr_t>(base) & ~(uintptr_t)(kGran - 1));
    for (uint64_t i = 1; i < max_before / kGran; ++i) {
        uint8_t* candidate = before_start - i * kGran;
        if ((uint64_t)(base + size - candidate) > max_before) break;
        void* page = VirtualAlloc(candidate, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (page) return static_cast<uint8_t*>(page);
    }
    return nullptr;
}

// True when the bytes at `p` are exactly a 64-bit stack-protector load:
// FS prefix, REX.W (optionally .R for r8-r15), 8B /r with mod=00 rm=100
// (SIB follows), SIB 0x25 (disp32, no index), and the disp32 is 0x28 --
// bionic's TLS_SLOT_STACK_GUARD offset.
bool is_fs_canary_load(const uint8_t* p) {
    if (p[0] != 0x64) return false;                       // FS prefix
    if ((p[1] & 0xF8) != 0x48) return false;              // REX.W, any B/X/R
    if (p[2] != 0x8B) return false;                       // MOV r64, r/m64
    if ((p[3] & 0xC7) != 0x04) return false;              // mod=00, rm=100
    if (p[4] != 0x25) return false;                       // SIB: base=101, index=none
    if (p[5] != 0x28 || p[6] != 0x00 || p[7] != 0x00 || p[8] != 0x00) return false;
    return true;
}

// Makes the page(s) holding [start, start+len) writable for the duration of
// one scope. Executable guest pages are mapped PAGE_EXECUTE_READ on Windows,
// so a patch writes under a temporary protection change and restores it.
struct WritableScope {
    bool ok;
    WritableScope(void* start, size_t len) : ok(false) {
        uint8_t* first_page = reinterpret_cast<uint8_t*>(
                reinterpret_cast<uintptr_t>(start) & ~(uintptr_t)0xFFF);
        uint8_t* last_byte = reinterpret_cast<uint8_t*>(start) + len - 1;
        region = first_page;
        region_len = static_cast<size_t>(last_byte - first_page) + 1;
        ok = VirtualProtect(region, region_len, PAGE_EXECUTE_READWRITE, &old_protect) != 0;
    }
    ~WritableScope() {
        if (ok) {
            DWORD ignored = 0;
            VirtualProtect(region, region_len, old_protect, &ignored);
        }
    }
    uint8_t* region;
    size_t region_len;
    DWORD old_protect;
};

}  // namespace

size_t patch_fs_canary_reads(void* base, size_t size) {
    char disabled[2] = {0, 0};
    if (GetEnvironmentVariableA("MCPELAUNCHER_FS_CANARY_PATCH", disabled, sizeof(disabled)) == 1 &&
        disabled[0] == '0') {
        fprintf(stderr, "[guest-tcb] fs canary patch disabled by MCPELAUNCHER_FS_CANARY_PATCH=0\n");
        return 0;
    }
    auto* start = static_cast<uint8_t*>(base);
    if (!start || size < 9) return 0;

    // One variable page per image. The guard is filled before the first
    // patched instruction can run: the scan below happens in the loading
    // thread, and guest code only executes patched loads afterwards.
    uint8_t* page = allocate_guard_page_near(start, size);
    if (!page) {
        fprintf(stderr, "[guest-tcb] fs canary patch: no page within disp32 reach of %p+%zx, skipping\n",
                start, size);
        return 0;
    }
    *reinterpret_cast<uintptr_t*>(page) = g_stack_guard_value;

    // Collect the sites first: the scan is read-only, and patching grouped
    // per page keeps the protection transitions to one per page pair.
    std::vector<uint8_t*> sites;
    const uint8_t* scan_end = start + size - 9;
    for (uint8_t* p = start; p <= scan_end; ++p) {
        // The first byte filter keeps the hot loop cheap on a 400+ MiB scan.
        if (p[0] != 0x64 || p[2] != 0x8B) continue;
        if (is_fs_canary_load(p)) sites.push_back(p);
    }
    if (sites.empty()) {
        VirtualFree(page, 0, MEM_RELEASE);
        return 0;
    }

    // Patch: shift the 8-byte RIP-relative form over the 9-byte FS form and
    // park a nop in the freed byte.
    size_t patched = 0;
    size_t i = 0;
    while (i < sites.size()) {
        uint8_t* site = sites[i];
        uint8_t* page_start = reinterpret_cast<uint8_t*>(
                reinterpret_cast<uintptr_t>(site) & ~(uintptr_t)0xFFF);
        // One instruction can cross into the next page; cover both.
        size_t span = (site + 9 > page_start + 0x1000) ? 0x2000 : 0x1000;
        WritableScope scope(page_start, span);
        if (!scope.ok) {
            fprintf(stderr, "[guest-tcb] fs canary patch: VirtualProtect failed at %p, leaving site to the repair handler\n",
                    (void*)site);
            ++i;
            continue;
        }
        for (; i < sites.size(); ++i) {
            uint8_t* s = sites[i];
            if (s + 9 > page_start + span) break;  // not fully covered by this scope
            const int64_t disp = static_cast<int64_t>(
                    reinterpret_cast<uintptr_t>(page) - (reinterpret_cast<uintptr_t>(s) + 7));
            if (disp < kDisp32Min || disp > kDisp32Max) continue;
            // Keep REX and the reg field; drop the FS prefix, turn the
            // absolute-SIB form into the RIP-relative form. The 9-byte
            // instruction becomes a 7-byte load plus two one-byte nops.
            s[0] = s[1];                 // REX.W[.R] moves forward
            s[1] = s[2];                 // 8B stays
            s[2] = static_cast<uint8_t>((s[3] & 0x38) | 0x05);  // mod=00, rm=101
            s[3] = static_cast<uint8_t>(disp & 0xFF);
            s[4] = static_cast<uint8_t>((disp >> 8) & 0xFF);
            s[5] = static_cast<uint8_t>((disp >> 16) & 0xFF);
            s[6] = static_cast<uint8_t>((disp >> 24) & 0xFF);
            s[7] = 0x90;                 // the two freed bytes
            s[8] = 0x90;
            ++patched;
        }
    }
    FlushInstructionCache(GetCurrentProcess(), start, size);

    // Self-check: nothing that matched the original pattern may remain.
    size_t remaining = 0;
    for (uint8_t* p = start; p <= scan_end; ++p) {
        if (p[0] != 0x64 || p[2] != 0x8B) continue;
        if (is_fs_canary_load(p)) ++remaining;
    }
    fprintf(stderr, "[guest-tcb] fs canary patch: %zu/%zu loads redirected in %p+%zx (variable @ %p), %zu left for the repair handler\n",
            patched, sites.size(), start, size, (void*)page, remaining);
    return patched;
}

bool fsgsbase_supported() {
    int regs[4] = {0, 0, 0, 0};
    // CPUID.(EAX=7, ECX=0):EBX[0] is the FSGSBASE bit. Do not look at
    // CPUID.0x80000001:EBX[0] -- that is a different bit and reports a false
    // negative on some CPUs.
    // __cpuid_count is a macro that expands to inline asm, so it works the
    // same way with and without -fms-extensions. The __cpuidex intrinsic is
    // not available on this GNU-hosted target.
    __cpuid_count(7, 0, regs[0], regs[1], regs[2], regs[3]);
    return (regs[1] & (1 << 0)) != 0;
}

bool start_repair_handler() {
    if (g_veh) return true;
    if (!fsgsbase_supported()) return false;
    g_veh = AddVectoredExceptionHandler(1, fs_repair_handler);
    return g_veh != nullptr;
}

bool move_repair_handler_last() {
    if (!g_veh) return start_repair_handler();
    RemoveVectoredExceptionHandler(g_veh);
    g_veh = AddVectoredExceptionHandler(1, fs_repair_handler);
    return g_veh != nullptr;
}

bool install_for_current_thread() {
    if (!fsgsbase_supported()) return false;
    void* tcb = t_state.tcb;
    if (!tcb) {
        // The guest's frames are deep and Windows commits a thread's stack
        // lazily, so make the overflow area usable before the guest runs. This
        // has to happen before the FS base write below, because the write is
        // the handler's last action.
        //
        // The size is derived from the thread's own reserved stack (#10).
        request_stack_guarantee(internal_target_stack_guarantee());
        // The shim is about to publish its own TCB for the first time on
        // this thread, so the FS base the thread was created with is
        // captured now, before the write below.
        if (!t_state.original_captured) {
            t_state.original_fs_base = read_fs_base();
            t_state.original_captured = true;
        }
        // Slot 1 gets the winpthreads pthread_t (see allocate_tcb). This runs
        // outside any exception, so calling into winpthreads here is safe.
        tcb = allocate_tcb(reinterpret_cast<uintptr_t>(::pthread_self()));
        if (!tcb) return false;
        t_state.tcb = tcb;
    }
    write_fs_base(reinterpret_cast<uintptr_t>(tcb));
    return true;
}

void* current() {
    return t_state.tcb;
}

uintptr_t stack_guard() {
    return ensure_stack_guard();
}

uintptr_t original_fs_base() {
    return t_state.original_fs_base;
}

bool original_fs_base_captured() {
    return t_state.original_captured;
}

uintptr_t fs_base() {
    return read_fs_base();
}

// How many times the vectored handler re-armed the FS base.
uint64_t repair_count() {
    return g_repair_count.load(std::memory_order_relaxed);
}

// How many times the first repair write did not stick and had to be repeated.
uint64_t reverify_count() {
    return g_reverify_count.load(std::memory_order_relaxed);
}

void set_fs_base(void* address) {
    if (!t_state.original_captured) {
        // The guest is publishing its own TCB. The FS base the thread had
        // before that is the original one.
        t_state.original_fs_base = read_fs_base();
        t_state.original_captured = true;
    }
    t_state.tcb = address;
    if (address) write_fs_base(reinterpret_cast<uintptr_t>(address));
}

// bionic's __get_tls() reads %fs:0 on x86_64, and TLS_SLOT_SELF points at
// the TCB itself, so the published TCB address is the thread pointer.
//
// The ported bionic's libc_init_dynamic() reads __get_tls()[TLS_SLOT_STACK_GUARD]
// to seed its own global __stack_chk_guard. A thread that has no TCB yet would
// hand that code a null pointer, so the TCB is created on demand here.
SHIM_SYSV void* api_get_tls() {    void* tcb = guest_tcb::current();
    if (!tcb) {
        guest_tcb::install_for_current_thread();
        tcb = guest_tcb::current();
    }
    return tcb;
}

// Linux's arch_prctl codes for x86_64.
constexpr int kArchSetFs = 0x1002;
constexpr int kArchGetFs = 0x1003;

SHIM_SYSV int api_arch_prctl(int code, unsigned long address) {
    switch (code) {
        case kArchSetFs:
            guest_tcb::set_fs_base(reinterpret_cast<void*>(address));
            return 0;
        case kArchGetFs: {
            unsigned long value = static_cast<unsigned long>(guest_tcb::fs_base());
            if (!address) return -22;  // -EINVAL
            *reinterpret_cast<unsigned long*>(address) = value;
            return 0;
        }
        default:
            return -22;  // -EINVAL
    }
}

// The guest's stack guard is read from the TLS slot and compared against the
// copy the guest saved on its own stack, so any stable non-zero value works.
// It is shared by every thread, like bionic's global __stack_chk_guard.
namespace {

struct Bootstrap {
    Bootstrap() {
        // The guard is computed on first use, so this only warms it up; it
        // never assigns the atomic, which keeps the value unique to the
        // thread that wins the comparison-and-swap.
        ensure_stack_guard();
        start_repair_handler();
        // The main thread runs the guest's .init_array constructors, which is
        // where the stack protector first touches %fs.
        install_for_current_thread();
    }
};

Bootstrap g_bootstrap;

}  // namespace
}  // namespace guest_tcb

void add_guest_tls_symbols(std::vector<shimmed_symbol>& list) {
    // The repair handler has to be in place before any guest code runs, even
    // if the static bootstrap was ordered differently.
    guest_tcb::start_repair_handler();
    add_emutls_symbols(list);
    // The exported guard has to hold its final value before the guest can
    // read it, so the value is computed here rather than on the first TCB.
    guest_tcb::stack_guard();
    // The guest's stack protector compares the value it saved on the stack
    // against the value in TLS slot 5. The ported bionic seeds its own global
    // __stack_chk_guard from that slot (libc_init_dynamic.cpp), but the guest
    // can also import the global directly. Exporting the shim's own guard
    // makes both sides agree: the same non-zero value that every TCB carries
    // in slot 5. Without this the guest could see the ported bionic's global,
    // which is zero until libc_init_dynamic runs.
    list.insert(list.end(), {
        {"__get_tls", (void*)guest_tcb::api_get_tls},
        {"arch_prctl", (void*)guest_tcb::api_arch_prctl},
        {"__stack_chk_guard", (void*)&guest_tcb::g_stack_guard_value},
    });
}

}  // namespace shim::win32

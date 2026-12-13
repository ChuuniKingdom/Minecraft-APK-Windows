// VOLTA2 2026-12-01: crash diagnostics for the Windows guest run.
//
// The guest's signal handling is a stub: libc-shim's api_sigaction returns 0
// without recording the handler, so a guest SIGSEGV is never delivered to the
// guest's own crash handler. The whole process dies with 0xC0000005 and
// prints nothing at all, which makes the crash impossible to localise.
//
// This vectored exception handler reports the faulting address and the state
// of the guest's thread-local storage. It only reports: the exception is
// passed on unchanged, so the exit code stays 0xC0000005 and the run
// harness verdict is unaffected.
//
// COST. The guest's %fs accesses fault once per thread deschedule, because
// Windows x64 does not preserve FS.base across a context switch (measured on
// this machine: the base survives non-blocking calls and Sleep(0), and is
// dropped by a preemption or by any blocking wait). The shim's repair
// handler fixes each of them, so a busy guest produces hundreds of these
// exceptions per minute. A backtrace per exception is therefore far too
// expensive -- with a full backtrace the diagnostics themselves delayed the
// guest's startup enough to break the activity command 11 handshake.
//
// So the default is one short line per crash, and the expensive detail
// (module names, backtrace) is only produced when MCPELAUNCHER_CRASH_TRACE is
// set to "full". The number of printed lines is capped so that a storm
// cannot drown the log.
//
// The handler is installed from a static initializer so that no other client
// source file has to be touched.

#include <windows.h>

#include <tlhelp32.h>

// DbgHelp is used for one thing only: walking the stack of the *faulting*
// context (see below). The header provides the types; the library itself is
// loaded at run time, so the binary gains no new import.
#include <dbghelp.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <process.h>
#include <utility>
#include <vector>

// The shim's guest thread control block. Its repair handler is supposed to
// re-arm the FS base whenever Windows drops it; the counters say whether it
// ran at all.
#include "../../libc-shim/win32/guest_tcb.h"

// §826 (issue #40): the last-N JNI dispatch ring. jnivm records every
// dispatched method; on an execute fault we dump the recent ones so the
// report says WHICH guest call the corrupted dispatch landed in. The ring
// is lock-free and snapshot-safe from a VEH.
#include <jnivm/dispatchring.h>

// §875 (peer -8d) / §876 (ARGENT): in-process guest module resolution for
// the crash handler. Guest .so mappings are VirtualAlloc'd and invisible to
// GetModuleHandleExW; this walks the linker's soinfo list with readability
// guards, no locks and no allocation, so it is callable from the VEH.
#include <mcpelauncher/linker.h>

// ARGENT 905: declares crashtrace::dumpAllThreadsNow, implemented at the
// bottom of this file for the stuck-request watchdog of lib_http_client.cpp.
#include "crash_trace_dump.h"

namespace {

constexpr ULONG kMaxFrames = 64;

// How many crashes are reported before the rest are only counted.
constexpr unsigned kMaxReportedCrashes = 64;

// The cap can be raised for a terminal-crash hunt without editing and
// rebuilding this file: set MCPELAUNCHER_CRASH_MAX to the wanted number.
// Unset, empty or 0 keeps the default.
//
// The reason this knob exists: the guest's TLS faults are repairable and
// happen hundreds of times per run, while the *fatal* crash often happens
// after them. With the default cap the fatal crash is therefore the one
// that is NOT printed -- the log ends with "[crash] further crashes are
// counted only" and the terminal fault site stays unknown.
unsigned maxReportedCrashes() {
    static const unsigned value = [] {
        const char *env = getenv("MCPELAUNCHER_CRASH_MAX");
        if (env == nullptr || *env == '\0') return kMaxReportedCrashes;
        char *end = nullptr;
        const unsigned long parsed = strtoul(env, &end, 10);
        if (end == env || parsed == 0) return kMaxReportedCrashes;
        return static_cast<unsigned>(parsed);
    }();
    return value;
}

// Quiet mode: MCPELAUNCHER_CRASH_QUIET=repairable suppresses the repairable
// TLS faults, which are counted instead of printed.
//
// The reason this exists: the repairable faults are hundreds of lines per run
// and printing them costs the guest real time. Measured 2026-12-01, raising
// the report cap to 100000 changed what the run measured -- the guest then
// died while compiling shader #12 instead of after the CoHTML step, and the
// fatal fault it exposed was a different one. The reporter was perturbing the
// thing it was measuring. With the repairable faults suppressed, the log
// stays short, the timing is not disturbed, and the fatal crash is still
// printed because it does not consume the report budget.
bool quietRepairableFaults() {
    static const bool value = [] {
        const char *env = getenv("MCPELAUNCHER_CRASH_QUIET");
        return env != nullptr && strcmp(env, "repairable") == 0;
    }();
    return value;
}

unsigned g_reported = 0;
unsigned g_suppressed = 0;
unsigned g_quiet_repairable = 0;
bool g_full = false;
bool g_fullChecked = false;

// ARGENT 2026-12-13 (issues #47/#50/#51): set by the unhandled-exception
// filter (see unhandledFilter below) before it re-enters crashTraceVeh for
// the fault that is about to kill the process. Both print suppressions --
// the quiet mode and the report budget -- key off it, because the reports
// exist to bound the noise of *recoverable* faults: on the real-machine
// v1.1.4/v1.1.5 runs the budget ran out on repaired TLS faults and the one
// fault that actually killed the process was never printed at all, which
// left the terminal crash shape invisible in every shipped run.
std::atomic<bool> g_force_report{false};

// ARGENT 905: structural faults (far non-FS data AVs) print past the report
// budget, bounded by their own counter so a fault loop cannot flood the log.
constexpr unsigned kMaxStructuralReports = 16;
unsigned g_structural_reports = 0;

// Which thread faults, and where.
//
// The repairable TLS faults are a tight fault loop: the guest touches its
// thread-local storage, the FS base is 0, the fault is repaired, and the
// guest immediately touches it again.  That loop is the only candidate for
// the "the client spins on 100% CPU while the progress bar is frozen"
// symptom, so the summary has to name the thread that faults and the guest
// address it faults at -- the watchdog dump says which threads burn CPU, and
// this says whether the same thread is the one faulting.
//
// The vectored handler must not take a lock (a fault can arrive while the
// thread holds one), so this is a small lock-free table: the thread id is
// hashed into it and every slot keeps its own count.
constexpr size_t kFaultTableSize = 64;
std::atomic<uint64_t> g_fault_tids[kFaultTableSize];
std::atomic<uint64_t> g_fault_counts[kFaultTableSize];
std::atomic<uint64_t> g_fault_last_rip{0};
std::atomic<uint64_t> g_fault_last_tid{0};

// Which guest addresses are hammered.
//
// The per-thread table above says who faults, but not where: one address per
// thread is not enough to tell "the thread walks through many functions and
// each entry faults" (the storm spreading over the whole binary) from "the
// thread sits in one function and faults there over and over" (a retry loop
// that never gets past its prologue).  Those two have different fixes, so
// the addresses themselves are counted.
constexpr size_t kRipTableSize = 64;
std::atomic<uint64_t> g_fault_rip_slots[kRipTableSize];
std::atomic<uint64_t> g_fault_rip_counts[kRipTableSize];

void noteRepairableFault(DWORD tid, uintptr_t rip) {
    const size_t slot = static_cast<size_t>(tid) % kFaultTableSize;
    g_fault_tids[slot].store(tid, std::memory_order_relaxed);
    g_fault_counts[slot].fetch_add(1, std::memory_order_relaxed);
    g_fault_last_tid.store(tid, std::memory_order_relaxed);
    g_fault_last_rip.store(rip, std::memory_order_relaxed);
    if (rip != 0) {
        const size_t rip_slot = (static_cast<size_t>(rip) >> 4) % kRipTableSize;
        g_fault_rip_slots[rip_slot].store(rip, std::memory_order_relaxed);
        g_fault_rip_counts[rip_slot].fetch_add(1, std::memory_order_relaxed);
    }
}

// One line with the counters that the quiet mode hides.
//
// The quiet mode counts the repairable TLS faults instead of printing them,
// so a run that has no fatal crash prints nothing about them at all: the
// acceptance harness can only see the printed lines, and the quiet counter
// is not in them. The number it reports is then a lower bound ("at least
// one fault happened"), which is exactly the number that cannot be compared
// between builds.
//
// This line is printed in the three places where a total can be read:
//   * when the watchdog dumps the threads (the run is still alive there),
//   * when the quiet counter reaches a milestone (10, 100, ...),
//   * when the process exits normally.
//
// It is not printed when the harness kills the client at the end of a run --
// there is no exit handler then -- which is why the watchdog dump and the
// milestones exist.
//
// The elapsed time and the fault rate since the previous milestone are part of
// the line, because a total without a timestamp cannot be turned into a rate:
// the milestone totals alone (10, 100, 1000, 10000) look like "the storm
// fired ten thousand times in the whole run" when they are only the last
// power of ten that was reached. The rate is what says whether the storm is
// the thread's whole budget or a rounding error.
double summaryElapsedSeconds() {
    static const std::chrono::steady_clock::time_point start =
            std::chrono::steady_clock::now();
    const std::chrono::duration<double> delta =
            std::chrono::steady_clock::now() - start;
    return delta.count();
}

void printCrashSummary(const char *reason) {
    static unsigned last_milestone_faults = 0;
    static double last_milestone_time = 0.0;
    const double now = summaryElapsedSeconds();
    const unsigned faults = g_quiet_repairable;
    const double span = now - last_milestone_time;
    const unsigned delta = faults - last_milestone_faults;
    const double rate = span > 0.0 ? (double) delta / span : 0.0;
    if (std::strcmp(reason, "quiet-milestone") == 0) {
        last_milestone_faults = faults;
        last_milestone_time = now;
    }
    fprintf(stderr,
            "[crash-summary] reason=%s t=%.1fs tls_faults=%u repairs=%llu "
            "reverify=%llu reported=%u suppressed=%u rate=%.0f/s",
            reason,
            now,
            faults,
            (unsigned long long) shim::win32::guest_tcb::repair_count(),
            (unsigned long long) shim::win32::guest_tcb::reverify_count(),
            g_reported,
            g_suppressed,
            rate);
    // The threads that faulted the most, and the last faulting address (a
    // guest address: the guest libraries are mapped by the linker, so it is
    // resolved against the linker's load log).
    std::vector<std::pair<unsigned long long, unsigned long long>> byCount;
    for (size_t i = 0; i < kFaultTableSize; ++i) {
        const unsigned long long count =
                g_fault_counts[i].load(std::memory_order_relaxed);
        if (count == 0) continue;
        byCount.emplace_back(count,
                             g_fault_tids[i].load(std::memory_order_relaxed));
    }
    std::sort(byCount.begin(), byCount.end(),
              [](const std::pair<unsigned long long, unsigned long long> &a,
                 const std::pair<unsigned long long, unsigned long long> &b) {
                  return a.first > b.first;
              });
    for (size_t k = 0; k < byCount.size() && k < 3; ++k) {
        fprintf(stderr, " | fault_tid=%llu faults=%llu",
                byCount[k].second, byCount[k].first);
    }
    fprintf(stderr, " | last_fault_tid=%llu last_fault_rip=0x%llx",
            (unsigned long long) g_fault_last_tid.load(std::memory_order_relaxed),
            (unsigned long long) g_fault_last_rip.load(std::memory_order_relaxed));
    // The guest addresses that are hammered the most.  A guest address is
    // resolved against the linker's load log to find the module and offset.
    std::vector<std::pair<unsigned long long, unsigned long long>> byRip;
    for (size_t i = 0; i < kRipTableSize; ++i) {
        const unsigned long long count =
                g_fault_rip_counts[i].load(std::memory_order_relaxed);
        if (count == 0) continue;
        byRip.emplace_back(count,
                           g_fault_rip_slots[i].load(std::memory_order_relaxed));
    }
    std::sort(byRip.begin(), byRip.end(),
              [](const std::pair<unsigned long long, unsigned long long> &a,
                 const std::pair<unsigned long long, unsigned long long> &b) {
                  return a.first > b.first;
              });
    for (size_t k = 0; k < byRip.size() && k < 5; ++k) {
        fprintf(stderr, " | fault_rip=0x%llx x%llu",
                byRip[k].second, byRip[k].first);
    }
    fprintf(stderr, "\n");
    fflush(stderr);
}

bool fullTraceEnabled() {
    if (!g_fullChecked) {
        g_fullChecked = true;
        const char *value = getenv("MCPELAUNCHER_CRASH_TRACE");
        g_full = value != nullptr && strcmp(value, "full") == 0;
    }
    return g_full;
}

// rdfsbase rax -- the FS base of the calling thread.
uintptr_t readFsBase() {
    uint64_t value = 0;
    __asm__ volatile("rdfsbase %0" : "=a"(value) : : "memory");
    return static_cast<uintptr_t>(value);
}

const char *exceptionName(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
            return "EXCEPTION_ACCESS_VIOLATION";
        case EXCEPTION_STACK_OVERFLOW:
            return "EXCEPTION_STACK_OVERFLOW";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            return "EXCEPTION_INT_DIVIDE_BY_ZERO";
        case EXCEPTION_ILLEGAL_INSTRUCTION:
            return "EXCEPTION_ILLEGAL_INSTRUCTION";
        case EXCEPTION_PRIV_INSTRUCTION:
            return "EXCEPTION_PRIV_INSTRUCTION";
        case EXCEPTION_IN_PAGE_ERROR:
            return "EXCEPTION_IN_PAGE_ERROR";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
            return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
        case EXCEPTION_FLT_INVALID_OPERATION:
            return "EXCEPTION_FLT_INVALID_OPERATION";
        case EXCEPTION_DATATYPE_MISALIGNMENT:
            return "EXCEPTION_DATATYPE_MISALIGNMENT";
        // 0x20474343 spells " GCC" (mingw DW2 unwinder): the guest throws and
        // catches C++ exceptions through it, and the run continues past each
        // one (measured issue #47 run 11: three raises on the main thread,
        // boot proceeds to the PlayFab sign-in and the main loop). Tagged so
        // a field log is not misread as a fatal crash.
        case 0x20474343:
            return "GUEST_CXX_EH_0x20474343";
        default:
            return "EXCEPTION_OTHER";
    }
}

// The number of bytes at `address` that may be read without faulting. The
// handler must never fault while it inspects the faulting instruction.
size_t readablePrefix(const void *address) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) == 0) return 0;
    if (info.State != MEM_COMMIT) return 0;
    if ((info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return 0;
    const uintptr_t start = reinterpret_cast<uintptr_t>(address);
    const uintptr_t regionEnd = start + info.RegionSize;
    if (start >= regionEnd) return 0;
    return static_cast<size_t>(regionEnd - start);
}

// The memory state of an address, as a short token.
//
// "commit"  - the page is committed and readable
// "reserve" - the page is reserved but never committed
// "free"    - the address is not part of any allocation
// "guard"   - the page is committed but has a guard/no-access protection
//
// This tells apart "the loader never mapped this page" from "something
// decommitted it again", which the crash address alone cannot show.
const char *memoryState(const void *address) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) == 0) return "unknown";
    if (info.State == MEM_FREE) return "free";
    if (info.State == MEM_RESERVE) return "reserve";
    if ((info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return "guard";
    if (info.State == MEM_COMMIT) return "commit";
    return "other";
}

// ARGENT §875 (issue #40): page protection of `address` as a short token.
// The discriminator the v1.0.10 field report was missing: a caller ret in
// committed memory could be real code (the page is PAGE_EXECUTE_*) or just a
// data/garbage word that happens to look like an address (non-executable
// page - the faulting instruction was then a jmp/tail-call and [RSP] held
// leftover stack data, not a return address).
static void protectionToken(const void *address, char *out, size_t outsz) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) == 0) { snprintf(out, outsz, "?"); return; }
    if (info.State != MEM_COMMIT) { snprintf(out, outsz, "-"); return; }
    const DWORD p = info.Protect & ~(PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE | PAGE_TARGETS_INVALID);
    const bool guard = (info.Protect & PAGE_GUARD) != 0;
    const char *base;
    switch (p) {
    case PAGE_NOACCESS: base = "na"; break;
    case PAGE_READONLY: base = "r"; break;
    case PAGE_READWRITE: base = "rw"; break;
    case PAGE_WRITECOPY: base = "wc"; break;
    case PAGE_EXECUTE: base = "x"; break;
    case PAGE_EXECUTE_READ: base = "rx"; break;
    case PAGE_EXECUTE_READWRITE: base = "rwx"; break;
    case PAGE_EXECUTE_WRITECOPY: base = "xwc"; break;
    default: base = "?"; break;
    }
    snprintf(out, outsz, "%s%s", guard ? "g" : "", base);
}

// ARGENT §875: AllocationBase of the region holding `address` (0 when not
// committed/reserved). Chain words that share one AllocationBase come from
// one reservation; for guest runtime-mmap'd code pages this groups stack
// words into per-allocation frames without needing the linker's module list.
static uintptr_t allocationBaseOf(const void *address) {
    MEMORY_BASIC_INFORMATION info;
    if (VirtualQuery(address, &info, sizeof(info)) == 0) return 0;
    if (info.State == MEM_FREE) return 0;
    return reinterpret_cast<uintptr_t>(info.AllocationBase);
}

// True when the instruction at `code` carries an FS segment override. This is
// the same rule the shim's repair handler uses (guest_tcb.cpp): the guest
// emits an FS prefix for its TLS accesses, and an FS access with the FS base
// missing is exactly the fault the handler repairs.
bool hasFsSegmentOverride(const uint8_t *code, size_t available) {
    const size_t limit = available < 16 ? available : 16;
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

// §826: shared core of formatAddress()/formatAddressShort(). Resolves the
// module that contains `addr` (Windows loader modules only - guest libraries
// are mapped by the linker, not the loader) into `name` and its base into
// *outModule. Returns false when `addr` is not inside any loader module.
static bool moduleForAddress(uintptr_t addr, HMODULE *outModule,
                             char *name, size_t namesz) {
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(addr), &module)) {
        if (GetModuleFileNameA(module, name, static_cast<DWORD>(namesz)) != 0) {
            *outModule = module;
            return true;
        }
    }
    return false;
}

// Writes "<module>+0x<offset>" when the address belongs to a module the
// Windows loader knows, otherwise "<no module>". Guest libraries are mapped
// by the linker, not by the loader, so they show up as "<no module>" and are
// resolved from the linker's load-base lines.
void formatAddress(uintptr_t addr, char *buffer, size_t size) {
    HMODULE module = nullptr;
    char name[MAX_PATH] = {0};
    if (moduleForAddress(addr, &module, name, sizeof(name))) {
        snprintf(buffer, size, "%s+0x%llx", name,
                 (unsigned long long) (addr - reinterpret_cast<uintptr_t>(module)));
        return;
    }
    snprintf(buffer, size, "<no module>");
}

// ARGENT §876 (issue #40): guest-library fallback for the short module
// token. Guest .so mappings are VirtualAlloc'd, invisible to
// GetModuleHandleExW - the linker's soinfo walk (§875) resolves them
// in-process, so a field report no longer needs the offline notifylldb
// step. Prints "guest:<soname>+0x<offset>".
static bool formatGuestModule(uintptr_t addr, char *buffer, size_t size) {
    size_t base = 0, gsize = 0;
    const char *gname = nullptr;
    if (linker_find_guest_module_at(addr, &base, &gsize, &gname) &&
        gname != nullptr) {
        snprintf(buffer, size, "guest:%s+0x%llx", gname,
                 (unsigned long long) (addr - base));
        return true;
    }
    return false;
}

// Prints an address and the module it belongs to.
void describeAddress(uintptr_t addr) {
    char description[320] = {0};
    formatAddress(addr, description, sizeof(description));
    fprintf(stderr, "0x%llx  %s\n", (unsigned long long) addr, description);
}

// ARGENT 2026-12-04 (issue #40): the short form of formatAddress() for the
// default one-line crash output. formatAddress() prints the full module path,
// which wraps a user-pasted one-line report and buries the fields that
// follow; a crash report from the field arrives as exactly that one line
// (issue #40 came in as a bare rip with no way to map it), so the module
// name and offset have to be part of it. Guest libraries are mapped by the
// linker, not by the loader, so they still show up as "<no module>" and are
// resolved offline from the linker's load-base lines.
void formatAddressShort(uintptr_t addr, char *buffer, size_t size) {
    HMODULE module = nullptr;
    char name[MAX_PATH] = {0};
    if (moduleForAddress(addr, &module, name, sizeof(name))) {
        const char *base = strrchr(name, '\\');
        if (base == nullptr) base = strrchr(name, '/');
        base = base != nullptr ? base + 1 : name;
        snprintf(buffer, size, "%s+0x%llx", base,
                 (unsigned long long) (addr - reinterpret_cast<uintptr_t>(module)));
        return;
    }
    if (formatGuestModule(addr, buffer, size)) return;
    snprintf(buffer, size, "<no module>");
}

// --- the stack of the faulting context ------------------------------------
//
// RtlCaptureStackBackTrace() walks the stack of whoever calls it. Inside the
// vectored exception handler that is the *reporter*, not the thread that
// faulted, so the frames it returns say nothing about the fault. The
// exception record carries the faulting context, and DbgHelp's StackWalk64()
// walks a stack when it is handed that context.
//
// DbgHelp is loaded at run time and only for the full trace, so the default
// path -- the one the team measures with -- is untouched and the binary keeps
// no new import. All three unwind callbacks are passed as NULL, which lets
// DbgHelp use its own ones: that way the calling convention of the callbacks
// is DbgHelp's business and not ours.
//
// Guest libraries are mapped by the linker, not by the loader, so they have
// neither unwind data nor a module name: their frames cannot be unwound and
// are printed as raw addresses. The guest side is covered by the raw stack
// dump below, which is resolved offline against the linker's own load log.

// Prints the stack of a captured context, one line per frame.
//
// `thread` is the handle of the thread the context belongs to. It is only
// used by DbgHelp to look the frame's thread up, but passing the wrong one
// makes the walk read the wrong stack.
void describeStack(const CONTEXT *context, HANDLE thread, const char *tag) {
    if (context == nullptr) {
        fprintf(stderr, "%s (no context)\n", tag);
        return;
    }
    if (thread == nullptr) thread = GetCurrentThread();
    using StackWalk64Fn = decltype(&StackWalk64);
    using SymInitializeFn = decltype(&SymInitialize);
    static HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
    static StackWalk64Fn walk =
        dbghelp == nullptr
            ? nullptr
            : reinterpret_cast<StackWalk64Fn>(
                  GetProcAddress(dbghelp, "StackWalk64"));
    static SymInitializeFn symInitialize =
        dbghelp == nullptr
            ? nullptr
            : reinterpret_cast<SymInitializeFn>(
                  GetProcAddress(dbghelp, "SymInitialize"));

    if (walk == nullptr) {
        fprintf(stderr, "%s(no stack walk available)\n", tag);
        return;
    }
    // DbgHelp's own unwind callbacks need the module list of the process,
    // which SymInitialize builds. No symbol image is loaded (the last
    // argument is false), so this stays cheap.
    if (symInitialize != nullptr)
        symInitialize(GetCurrentProcess(), nullptr, FALSE);

    STACKFRAME64 frame = {};
    frame.AddrPC.Offset = context->Rip;
    frame.AddrStack.Offset = context->Rsp;
    frame.AddrFrame.Offset = context->Rbp;

    CONTEXT walkContext = *context;
    walkContext.ContextFlags = CONTEXT_FULL;

    int printed = 0;
    for (int i = 0; i < static_cast<int>(kMaxFrames); ++i) {
        if (!walk(IMAGE_FILE_MACHINE_AMD64, GetCurrentProcess(), thread,
                  &frame, &walkContext, nullptr, nullptr, nullptr, nullptr))
            break;
        if (frame.AddrPC.Offset == 0) break;
        fprintf(stderr, "%s  #%d ", tag, printed);
        describeAddress(static_cast<uintptr_t>(frame.AddrPC.Offset));
        ++printed;
    }
    if (printed == 0)
        fprintf(stderr, "%s(the frame has no unwind data)\n", tag);
}

// The guest's own stack, as raw words. The guest libraries are not known to
// the Windows loader, so their frames cannot be named here; the raw words
// are printed instead and are resolved offline against the linker's load log
// ("mcpelauncher_linker_notifylldb <path> <base>").
void dumpRawStack(const CONTEXT *context, const char *tag, int words) {
    if (context == nullptr) return;
    const uintptr_t rsp = context->Rsp;
    fprintf(stderr, "%sraw stack at rsp=0x%llx:\n", tag,
            (unsigned long long) rsp);
    for (int i = 0; i < words; ++i) {
        const uintptr_t address = rsp + static_cast<uintptr_t>(i) * sizeof(uint64_t);
        if (readablePrefix(reinterpret_cast<const void *>(address)) <
            sizeof(uint64_t))
            break;
        uint64_t value = 0;
        memcpy(&value, reinterpret_cast<const void *>(address), sizeof(value));
        // A host address is named here; a guest address is not, because the
        // loader does not know the guest libraries -- those are resolved
        // offline against the linker's load log.
        char description[320] = {0};
        if (value >= 0x7ff000000000ull)
            formatAddress(static_cast<uintptr_t>(value), description,
                          sizeof(description));
        fprintf(stderr, "%s  sp+0x%03x 0x%016llx %s\n", tag, i * 8,
                (unsigned long long) value, description);
    }
}

LONG CALLBACK crashTraceVeh(EXCEPTION_POINTERS *info) {
    if (info == nullptr || info->ExceptionRecord == nullptr)
        return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD *record = info->ExceptionRecord;
    const CONTEXT *context = info->ContextRecord;

    // The guest keeps its thread-local state in the FS segment. A guest
    // access to %fs faults when Windows dropped the FS base, and the shim's
    // guest_tcb repair handler is supposed to re-arm it. Report the state of
    // that mechanism so a declined repair can be told apart from a handler
    // that never ran.
    //
    // The repair counters are read here, before the shim's own handler runs:
    // this handler was registered later, and vectored handlers run in reverse
    // registration order, so this one goes first.
    const bool verbose = fullTraceEnabled();

    // The bytes of the faulting instruction. Reading them must not fault
    // inside the handler, so the readable length is checked first.
    const auto *code = static_cast<const uint8_t *>(record->ExceptionAddress);
    // An access violation whose access type is 8 is an *execute* fault: the
    // CPU was fetching an instruction at ExceptionAddress and never got
    // there, so the page holding it is not mapped and there is no instruction
    // to read. The fetch data-fault reasoning below does not apply, and
    // reading even one byte would fault inside this handler -- the nested
    // exception then reports *this* frame and hides the real one (issue #40).
    const bool executeFault =
        record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
        record->NumberParameters >= 1 &&
        record->ExceptionInformation[0] == 8;
    // ARGENT issue #47 stage 3: a heap-corruption fastfail (0xC0000374) is
    // raised by ntdll's RtlReportCriticalFailure, whose rcx/rdx carry the
    // failure code and the offending block. The same register/ret-chain
    // dump that serves execute faults identifies which allocator boundary
    // the corrupted free crossed, so share it.
    // ARGENT (2026-12-10, issue #47 run 14): a near-null *data* fault joins
    // the deep dump. The checkheap runs die at memset(dst=NULL, ...) inside
    // ucrtbase (its rep-stosb tail, +0xedd79) carrying only the one-line
    // report: the caller that passed the null dst shows up only in the
    // register set and the [RSP]/ret-chain this block prints (at the stub
    // the windows-abi args are still in rcx/rdx/r8, the rep-stosb working
    // regs in rdi/rcx/rax). Quiet repairable faults return above, so this
    // cannot flood; the report budget still bounds it. Execute faults and
    // 0xC0000374 keep their existing meaning.
    const uintptr_t faultAddressEarly =
        record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
                record->NumberParameters >= 2
            ? static_cast<uintptr_t>(record->ExceptionInformation[1])
            : 0;
    bool deepDump =
        executeFault || record->ExceptionCode == 0xC0000374 ||
        (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
         faultAddressEarly < 0x10000);
    // Fast path for the readable check: the CPU raised a *data* fault only
    // AFTER fetching this instruction in full, so the page holding
    // ExceptionAddress is mapped and readable. While the 16-byte scan window
    // of hasFsSegmentOverride stays inside that page, the VirtualQuery in
    // readablePrefix is not needed -- one kernel transition per TLS storm
    // fault less (the shim's repair handler in guest_tcb.cpp drops its own
    // copy of that syscall the same way). Only a window crossing the page
    // boundary still pays for the query. Execute faults skip the scan
    // entirely: there is no fetched instruction to inspect.
    const uintptr_t codePageOffset = reinterpret_cast<uintptr_t>(code) & 0xFFF;
    const size_t readable =
        executeFault ? 0
        : codePageOffset <= 0x1000 - 16 ? 16
                                        : readablePrefix(record->ExceptionAddress);
    const bool fs_override =
        !executeFault && hasFsSegmentOverride(code, readable);

    // Classify the fault the way the shim's repair handler does: a guest TLS
    // access whose FS base was lost is repaired and the guest continues, so
    // it is not the terminal blocker. Everything else is.
    const bool repairable = record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
                            fs_override && readFsBase() == 0;

    // ARGENT 905 (2026-12-13, issues #47/#50/#51): a far *data* fault with no
    // FS override is a structural memory fault - the guest writing through a
    // pointer into memory that is no longer mapped/committed. That is the
    // v1.1.6 crash shape (write AV to segment_base+0x10 after the munmap
    // over-release), and it fell through every filter: not an execute fault,
    // not near-null, not repairable - so once a TLS storm had consumed the
    // report budget it was silently counted and the run died with no line for
    // the actual death. Print these past the budget, with a cap of their own
    // so a loop of them still cannot flood the log.
    const bool structuralFault =
        record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
        !executeFault && !fs_override && faultAddressEarly >= 0x10000;
    if (structuralFault) deepDump = true;

    // Quiet mode: the repairable faults are counted instead of printed. They
    // are hundreds of lines per run and printing them slows the guest down
    // enough to change what the run measures.
    //
    // A suppressed fault must not consume the report budget: the budget
    // exists to bound the log, and the whole point of this mode is that the
    // fatal crash -- the one fault worth printing -- is never the one the
    // budget runs out on.
    if (repairable) {
        noteRepairableFault(GetCurrentThreadId(),
                            reinterpret_cast<uintptr_t>(record->ExceptionAddress));
    }

    if (repairable && quietRepairableFaults() && !g_force_report.load(std::memory_order_relaxed)) {
        ++g_quiet_repairable;
        if (g_quiet_repairable == 1) {
            fprintf(stderr,
                    "[crash] repairable TLS faults are counted only "
                    "(MCPELAUNCHER_CRASH_QUIET=repairable)\n");
            fflush(stderr);
        }
        // A milestone total, so that a run without the watchdog still shows
        // how many faults were hidden. See printCrashSummary().
        //
        // The powers of ten give the first few orders of magnitude; after
        // that every 10,000 faults, so that the rate printed with the
        // milestone stays a measurement of the run rather than a total that
        // has to be guessed at from the last power of ten.
        const unsigned milestones = g_quiet_repairable;
        if (milestones == 10 || milestones == 100 || milestones == 1000 ||
            (milestones % 10000) == 0) {
            printCrashSummary("quiet-milestone");
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    const unsigned report = g_reported++;
    if (report >= maxReportedCrashes() && !g_force_report.load(std::memory_order_relaxed)) {
        // Structural faults bypass the budget: they are the terminal shape the
        // budget exists to protect. kMaxStructuralReports bounds a genuine
        // fault loop of them; 16 full dumps cost a few ms each and only ever
        // fire on a run that is already dying.
        if (!(structuralFault && g_structural_reports++ < kMaxStructuralReports)) {
            ++g_suppressed;
            if (g_suppressed == 1) {
                fprintf(stderr, "[crash] further crashes are counted only\n");
            }
            return EXCEPTION_CONTINUE_SEARCH;
        }
    }

    // ExceptionInformation[0] is the access type (0 = read, 1 = write,
    // 8 = execute) and ExceptionInformation[1] the faulting address. Without
    // the access type a fault whose address equals the instruction pointer
    // cannot be told apart from a data fault.
    const unsigned accessType =
        record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
                record->NumberParameters >= 2
            ? (unsigned) record->ExceptionInformation[0]
            : 0;

    const uintptr_t faultAddress =
        record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
                record->NumberParameters >= 2
            ? static_cast<uintptr_t>(record->ExceptionInformation[1])
            : 0;

    // The module+offset of the rip: without it a rip from a field report is
    // only a raw number -- issue #40 arrived that way and could not be
    // resolved without the run's full log. The fault address gets the same
    // treatment when it is far from null (a near-null fault address has no
    // module; that case is the classic null-pointer dereference). Two
    // GetModuleHandleExW calls on a once-per-crash path are noise.
    char ripMod[128];
    formatAddressShort(reinterpret_cast<uintptr_t>(context ? context->Rip : 0),
                       ripMod, sizeof(ripMod));
    char faultMod[128] = "";
    const bool faultFar = faultAddress >= 0x10000;
    if (faultFar)
        formatAddressShort(faultAddress, faultMod, sizeof(faultMod));

    fprintf(stderr,
            "[crash] %s code=0x%08lx tid=%lu rip=0x%llx fault=0x%llx "
            "fs_base=0x%llx tcb=%p repairs=%llu reverify=%llu "
            "acc=%u fs_ovr=%d tls_faults=%u mem=%s ripmod=%s%s%s\n",
            exceptionName(record->ExceptionCode),
            (unsigned long) record->ExceptionCode,
            (unsigned long) GetCurrentThreadId(),
            (unsigned long long) (context ? context->Rip : 0),
            (unsigned long long) faultAddress,
            (unsigned long long) readFsBase(),
            shim::win32::guest_tcb::current(),
            (unsigned long long) shim::win32::guest_tcb::repair_count(),
            (unsigned long long) shim::win32::guest_tcb::reverify_count(),
            accessType,
            fs_override ? 1 : 0,
            g_quiet_repairable,
            memoryState(reinterpret_cast<const void *>(faultAddress)),
            ripMod,
            faultFar ? " fmod=" : "",
            faultFar ? faultMod : "");
    // ARGENT issue #47 stage 3: non-AV codes carry their own parameters --
    // the 0xC0000374 fastfail's ExceptionInformation names the heap failure
    // class and the offending block, which the AV-only fault= field drops.
    if (record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION &&
        record->NumberParameters >= 1) {
        fprintf(stderr, "[crash] excinfo=%u:",
                (unsigned) record->NumberParameters);
        for (unsigned i = 0; i < record->NumberParameters && i < 4; ++i)
            fprintf(stderr, " [%u]=0x%llx", i,
                    (unsigned long long) record->ExceptionInformation[i]);
        fprintf(stderr, "\n");
        // ARGENT (2026-12-10, run 19): RtlpLogHeapFailure parks the failure
        // record in ntdll data and stores its address as the single
        // ExceptionInformation parameter (run 18: excinfo=1 with one pointer
        // into ntdll's data section). The record names the failure class,
        // the heap handle and the offending block address -- exactly the
        // fields the destroyed stack cannot carry. The memory is committed
        // ntdll data, safe to read once readablePrefix passes; dump the
        // first qwords raw and decode offline against the shim's CRT-HEAP
        // handle line and the PROBE/EVICT block log.
        if (record->NumberParameters >= 1) {
            const void* failure = reinterpret_cast<const void*>(
                static_cast<uintptr_t>(record->ExceptionInformation[0]));
            if (failure && readablePrefix(failure) >= 64) {
                const unsigned long long* q =
                    static_cast<const unsigned long long*>(failure);
                fprintf(stderr, "[crash] excdata:");
                for (unsigned i = 0; i < 8; ++i)
                    fprintf(stderr, " %016llx", q[i]);
                fprintf(stderr, "\n");
            }
        }
    }
    fflush(stderr);

    // §826 (issue #40): execute faults get two extra default-mode lines that
    // make the next field report self-locating.
    //
    // 1. The CALLER. An execute fault at a garbage address means an indirect
    //    call/jmp through a corrupted pointer; the return address at [RSP]
    //    belongs to the code that made that call and is almost always a
    //    valid, module-resolvable site. Guarded with readablePrefix: RSP can
    //    itself point anywhere by the time of the fault.
    // 2. The last-N JNI dispatches (jnivm ring). Shows which guest native
    //    dispatch the faulting call belongs to, e.g. the captured-JNIEnv
    //    use-after-detach chain from the HTTP worker.
    if (deepDump) {
        // ARGENT issue #47 stage 2: an indirect call through a dispatch
        // struct (libminecraftpe's operator delete: rax = *obj;
        // call *0x18(%rax)) faults at rip=0 when the called entry is null.
        // The registers plus the struct the call went through are the only
        // way to tell "the whole struct is zero" (reloc application failed)
        // from "one entry was zeroed at runtime" (init-order or patch bug).
        if (context) {
            fprintf(stderr,
                    "[crash] regs rax=0x%llx rbx=0x%llx rcx=0x%llx rdx=0x%llx "
                    "rdi=0x%llx rsi=0x%llx r8=0x%llx r9=0x%llx\n",
                    (unsigned long long) context->Rax,
                    (unsigned long long) context->Rbx,
                    (unsigned long long) context->Rcx,
                    (unsigned long long) context->Rdx,
                    (unsigned long long) context->Rdi,
                    (unsigned long long) context->Rsi,
                    (unsigned long long) context->R8,
                    (unsigned long long) context->R9);
            const uintptr_t rax = context->Rax;
            if (rax >= 0x10000 &&
                readablePrefix(reinterpret_cast<const void *>(rax)) >= 8) {
                fprintf(stderr, "[crash] [rax]=");
                for (size_t i = 0; i < 8; ++i) {
                    const uintptr_t slot = rax + i * 8;
                    if (readablePrefix(reinterpret_cast<const void *>(slot)) < 8)
                        break;
                    fprintf(stderr, " +0x%zx:0x%llx", i * 8,
                            (unsigned long long) *reinterpret_cast<
                                const uintptr_t *>(slot));
                }
                fprintf(stderr, "\n");
            }
        }
        const uintptr_t rsp = context ? context->Rsp : 0;
        const size_t rspReadable =
            rsp ? readablePrefix(reinterpret_cast<const void *>(rsp)) : 0;
        // ARGENT issue #47 stage-2 probe: for a null dispatch call from
        // guest code, dump (a) the running instruction bytes just before
        // the return site (catches a load-time rewrite vs the static file
        // -- run 4 faulted with rax=0 and a heap rdi, impossible for the
        // static `leaq slot,%rdi; movq (%rdi),%rax; call *0x18(%rax)`
        // shape), (b) the dispatch object's first words, and (c) for the
        // known libminecraftpe operator-delete shape, the static slot and
        // its target table. All guarded; VEH-safe (no allocation, no
        // locks, VirtualQuery only).
        if (rspReadable >= 8) {
            const uintptr_t probeRet =
                *reinterpret_cast<const uintptr_t *>(rsp);
            size_t rbase = 0, rsize = 0;
            const char *rname = nullptr;
            if (probeRet >= 0x10000 &&
                linker_find_guest_module_at(probeRet, &rbase, &rsize,
                                            &rname) &&
                rname != nullptr) {
                const uintptr_t callAt = probeRet - 16;
                if (readablePrefix(reinterpret_cast<const void *>(callAt)) >=
                    16) {
                    fprintf(stderr, "[crash] code@ret-16=");
                    const unsigned char *p =
                        reinterpret_cast<const unsigned char *>(callAt);
                    for (size_t i = 0; i < 20; ++i)
                        fprintf(stderr, "%02x", p[i]);
                    fprintf(stderr, "\n");
                }
                fprintf(stderr, "[crash] [rdi]=");
                const uintptr_t rdi = context ? context->Rdi : 0;
                if (rdi >= 0x10000) {
                    for (size_t i = 0; i < 4; ++i) {
                        const uintptr_t slotAddr = rdi + i * 8;
                        if (readablePrefix(reinterpret_cast<const void *>(
                                slotAddr)) < 8)
                            break;
                        fprintf(stderr, " +0x%zx:0x%llx", i * 8,
                                (unsigned long long) *reinterpret_cast<
                                    const uintptr_t *>(slotAddr));
                    }
                } else {
                    fprintf(stderr, " (near-null)");
                }
                fprintf(stderr, "\n");
                // The issue-#47 operator-delete statics (offsets from the
                // 1.26.70.3 payload; no-op for any other module).
                if (strstr(rname, "libminecraftpe.so") != nullptr) {
                    const uintptr_t objSlot = rbase + 0x18792288;
                    const uintptr_t table = rbase + 0x186ddfb0;
                    if (readablePrefix(reinterpret_cast<const void *>(objSlot)) >=
                        8) {
                        fprintf(stderr,
                                "[crash] objslot(+0x18792288)=0x%llx\n",
                                (unsigned long long) *reinterpret_cast<
                                    const uintptr_t *>(objSlot));
                    }
                    fprintf(stderr, "[crash] table(+0x186ddfb0)=");
                    for (size_t i = 0; i < 6; ++i) {
                        const uintptr_t slotAddr = table + i * 8;
                        if (readablePrefix(reinterpret_cast<const void *>(
                                slotAddr)) < 8)
                            break;
                        fprintf(stderr, " [%zu]=0x%llx", i,
                                (unsigned long long) *reinterpret_cast<
                                    const uintptr_t *>(slotAddr));
                    }
                    fprintf(stderr, "\n");
                    // The malloc-family JUMP_SLOT block of .got.plt
                    // (malloc=0x186f6700, free=0x186f6708, ...). Run 5
                    // proved free's slot is 0 at the fatal call although
                    // load-time relocation bound it (no §873 stub line for
                    // "free", file value is the lazy PLT stub) -- so
                    // something rewrote it to 0 after relocation. The
                    // family pattern (only malloc/free zeroed vs whole
                    // block) tells whether the patcher is mimalloc's
                    // constructor or a generic GOT wipe.
                    fprintf(stderr, "[crash] gotplt(+0x186f6700)=");
                    for (size_t i = 0; i < 8; ++i) {
                        const uintptr_t slotAddr = rbase + 0x186f6700 + i * 8;
                        if (readablePrefix(reinterpret_cast<const void *>(
                                slotAddr)) < 8)
                            break;
                        fprintf(stderr, " [%zu]=0x%llx", i,
                                (unsigned long long) *reinterpret_cast<
                                    const uintptr_t *>(slotAddr));
                    }
                    fprintf(stderr, "\n");
                }
            }
        }
        if (rspReadable >= 8) {
            const uintptr_t ret =
                *reinterpret_cast<const uintptr_t *>(rsp);
            if (ret >= 0x10000) {
                char retMod[128];
                char retProt[8];
                formatAddressShort(ret, retMod, sizeof(retMod));
                protectionToken(reinterpret_cast<const void *>(ret), retProt,
                                sizeof(retProt));
                fprintf(stderr,
                        "[crash] caller ret=0x%llx retmod=%s mem=%s prot=%s ab=0x%llx\n",
                        (unsigned long long) ret, retMod,
                        memoryState(reinterpret_cast<const void *>(ret)), retProt,
                        (unsigned long long) allocationBaseOf(
                            reinterpret_cast<const void *>(ret)));
            } else {
                fprintf(stderr, "[crash] caller ret=0x%llx (near-null)\n",
                        (unsigned long long) ret);
            }
        } else {
            fprintf(stderr, "[crash] caller ret unreadable (rsp=0x%llx mem=%s)\n",
                    (unsigned long long) rsp,
                    memoryState(reinterpret_cast<const void *>(rsp)));
        }
        // ARGENT §875 (-7a request, -63 §872 proposal): scan several stack
        // words beyond [RSP]. If the faulting instruction was a jmp /
        // tail-call, [RSP] is NOT a return address but leftover stack data;
        // deeper words then still hold real frames. prot= tells executable
        // pages (generated/anonymous code, e.g. a guest lib's runtime
        // mmap(PROT_EXEC)) apart from data words. All reads guarded,
        // VEH-safe (no allocation, no locks, VirtualQuery only).
        {
            const uintptr_t retWord =
                rspReadable >= 8
                    ? *reinterpret_cast<const uintptr_t *>(rsp)
                    : 0;
            const uintptr_t retAb =
                retWord >= 0x10000
                    ? allocationBaseOf(reinterpret_cast<const void *>(retWord))
                    : 0;
            fprintf(stderr, "[crash] ret-chain=");
            for (size_t i = 0; i < 8; ++i) {
                const uintptr_t slot = rsp + i * 8;
                if (readablePrefix(reinterpret_cast<const void *>(slot)) < 8) {
                    fprintf(stderr, "%s+0x%zx:unreadable(%s)", i ? " " : "",
                            i * 8,
                            memoryState(reinterpret_cast<const void *>(slot)));
                    continue;
                }
                const uintptr_t w =
                    *reinterpret_cast<const uintptr_t *>(slot);
                if (w < 0x10000) {
                    fprintf(stderr, "%s+0x%zx:0x%llx(near-null)", i ? " " : "",
                            i * 8, (unsigned long long) w);
                    continue;
                }
                char prot[8];
                protectionToken(reinterpret_cast<const void *>(w), prot,
                                sizeof(prot));
                const uintptr_t ab =
                    allocationBaseOf(reinterpret_cast<const void *>(w));
                fprintf(stderr, "%s+0x%zx:0x%llx(%s/%s,%s0x%llx)",
                        i ? " " : "", i * 8, (unsigned long long) w,
                        memoryState(reinterpret_cast<const void *>(w)), prot,
                        ab == retAb && ab ? "ab*=" : "ab=",
                        (unsigned long long) ab);
                char gmod[96];
                gmod[0] = '\0';
                if (formatGuestModule(w, gmod, sizeof(gmod)))
                    fprintf(stderr, ",%s", gmod);
            }
            fprintf(stderr, "\n");
        }
        // ARGENT §880 (dc §878 proposal 3, merged with -7a's exec-anon
        // census): enumerate anonymous executable private regions. If the
        // caller page is slid runtime-generated code (guest mmap(PROT_EXEC)
        // emulation or a guest lib's own VirtualAlloc, e.g. pairipcore), it
        // shows up here; module-backed regions are skipped. Runs only for
        // call-to-null execute faults (rare) - never on the TLS repair
        // storms. Bounded: first 8 blocks, one VirtualQuery per region, no
        // allocation, VEH-safe (8d's assessment).
        if (context && context->Rip && context->Rip < 0x10000) {
            fprintf(stderr, "[crash] exec-anon=");
            const uintptr_t retAddr =
                rspReadable >= 8
                    ? *reinterpret_cast<const uintptr_t *>(rsp)
                    : 0;
            size_t found = 0;
            SYSTEM_INFO si;
            GetSystemInfo(&si);
            uintptr_t probe = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress);
            const uintptr_t maxAddr = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress);
            MEMORY_BASIC_INFORMATION mb;
            while (probe < maxAddr && found < 8) {
                if (VirtualQuery(reinterpret_cast<const void *>(probe), &mb, sizeof(mb)) == 0) break;
                const uintptr_t regionEnd = probe + mb.RegionSize;
                if (mb.State == MEM_COMMIT && mb.Type == MEM_PRIVATE &&
                    (mb.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
                                   PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0 &&
                    (mb.Protect & PAGE_GUARD) == 0) {
                    ++found;
                    const char *prot;
                    switch (mb.Protect & ~(PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE)) {
                    case PAGE_EXECUTE: prot = "x"; break;
                    case PAGE_EXECUTE_READ: prot = "rx"; break;
                    case PAGE_EXECUTE_READWRITE: prot = "rwx"; break;
                    case PAGE_EXECUTE_WRITECOPY: prot = "xwc"; break;
                    default: prot = "?"; break;
                    }
                    fprintf(stderr, "%s0x%llx+0x%llx(%s%s)", found > 1 ? " " : "",
                            (unsigned long long) probe,
                            (unsigned long long) mb.RegionSize, prot,
                            (retAddr >= reinterpret_cast<uintptr_t>(mb.AllocationBase) &&
                             retAddr < regionEnd && mb.AllocationBase != 0) ? ",ret*" : "");
                }
                probe = regionEnd;
            }
            if (found == 0) fprintf(stderr, "(none)");
            fprintf(stderr, "\n");
        }
        {
            char ring[512];
            size_t n = jnivm_dispatch_ring_recent(ring, sizeof(ring), 8);
            if (n > 0)
                fprintf(stderr, "[crash] jni-recent=%s\n", ring);
            else
                fprintf(stderr, "[crash] jni-recent=(empty)\n");
        }
        fflush(stderr);
    }

    if (!verbose) return EXCEPTION_CONTINUE_SEARCH;

    // The bytes of the faulting instruction: an FS override prefix (0x64)
    // identifies a guest TLS access.
    {
        if (executeFault) {
            // The fetch never happened; there are no bytes to show.
            fprintf(stderr, "[crash] instruction bytes: (fetch fault, not read)\n");
        } else {
            fprintf(stderr, "[crash] instruction bytes:");
            const size_t count = readable < 12 ? readable : 12;
            for (size_t i = 0; i < count; ++i)
                fprintf(stderr, " %02x", code[i]);
            fprintf(stderr, "\n");
        }
    }
    // The stack of the thread that faulted -- not the stack of the reporter,
    // which is what RtlCaptureStackBackTrace() would have returned here.
    fprintf(stderr, "[crash] faulting ip:\n");
    describeAddress(static_cast<uintptr_t>(context ? context->Rip : 0));
    fprintf(stderr, "[crash] faulting stack:\n");
    describeStack(context, nullptr, "[crash] ");
    dumpRawStack(context, "[crash] ", 64);
    fflush(stderr);
    // Report only. The process still dies with the original exception, so the
    // exit code and the harness verdict do not change.
    return EXCEPTION_CONTINUE_SEARCH;
}

// ARGENT 2026-12-13 (issues #47/#50/#51): the last handler in the chain. When
// every vectored handler and every frame-based handler declines the fault,
// this filter runs just before the process dies -- and the fault that killed
// the run is exactly the one the report budget had long since exhausted. It
// re-enters crashTraceVeh with g_force_report set so the full dump (registers,
// ret-chain, jni-recent, GOT/PLT state) is printed past both suppressions,
// then summarises. The process still dies with the original exception, so the
// exit code and the harness verdict do not change.
LONG WINAPI unhandledFilter(EXCEPTION_POINTERS *info) {
    g_force_report.store(true, std::memory_order_relaxed);
    crashTraceVeh(info);
    printCrashSummary("unhandled");
    fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}

struct CrashTraceInstaller {
    CrashTraceInstaller() {
        AddVectoredExceptionHandler(1, crashTraceVeh);
        // The totals at a normal exit. The harness kills the client at the
        // end of a run, so this does not always run -- the watchdog dump and
        // the quiet milestones are the other two places. See
        // printCrashSummary().
        atexit([]() { printCrashSummary("exit"); });
        // The fatal-fault dump. A previous filter would be replaced, so
        // save-and-chain is not needed: the client ships without one, and a
        // debugger gets the exception before user-mode filters anyway.
        SetUnhandledExceptionFilter(unhandledFilter);
    }
};

// --- watchdog -------------------------------------------------------------
//
// A run that hangs tells nothing about itself: the log simply stops. This
// dumps the state of every thread after a given number of seconds, so the
// place where the guest is stuck can be found. It is off unless
// MCPELAUNCHER_CRASH_WATCHDOG is set to a number of seconds.
//
// Three things are measured, because a hang has more than one shape:
//
//   * where each thread is (its instruction pointer),
//   * how much CPU each thread burns between two samples -- this separates a
//     thread that waits from a thread that spins, which the instruction
//     pointer alone cannot tell apart (a zero-timeout wait in ntdll looks
//     exactly like a blocked wait while it is actually a busy loop),
//   * the stack of the threads that matter.
//
// The instruction pointer of each thread is the important part. The guest
// libraries are mapped by the linker, so their addresses are resolved
// offline against the linker's own load log (see argus-workspace/tools).

// The state of one thread, taken while it is suspended.
struct ThreadSample {
    DWORD tid = 0;
    HANDLE handle = nullptr;
    CONTEXT context = {};
    double cpu = 0.0;  // seconds of CPU time, as of the last sample
    bool valid = false;
};

double fileTimeToSeconds(const FILETIME &value) {
    ULARGE_INTEGER ticks;
    ticks.LowPart = value.dwLowDateTime;
    ticks.HighPart = value.dwHighDateTime;
    // A FILETIME is a count of 100 nanosecond intervals.
    return static_cast<double>(ticks.QuadPart) / 10000000.0;
}

// Takes one sample of every thread: the instruction pointer, the stack
// pointer and the CPU time so far.
void sampleThreads(std::vector<ThreadSample> *threads) {
    for (auto &sample : *threads) {
        if (sample.handle == nullptr) continue;
        if (SuspendThread(sample.handle) == static_cast<DWORD>(-1)) continue;
        CONTEXT context = {};
        context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        const bool ok = GetThreadContext(sample.handle, &context) != 0;
        FILETIME creation = {}, exit = {}, kernel = {}, user = {};
        const bool times =
            GetThreadTimes(sample.handle, &creation, &exit, &kernel, &user) != 0;
        ResumeThread(sample.handle);
        if (!ok) continue;
        sample.context = context;
        sample.valid = true;
        if (times)
            sample.cpu = fileTimeToSeconds(user) + fileTimeToSeconds(kernel);
    }
}

void dumpAllThreads(unsigned elapsedSec) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        fprintf(stderr, "[watchdog] (no thread snapshot)\n");
        return;
    }
    const DWORD self = GetCurrentThreadId();
    THREADENTRY32 entry = {};
    entry.dwSize = sizeof(entry);
    std::vector<ThreadSample> threads;
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID != GetCurrentProcessId()) continue;
            if (entry.th32ThreadID == self) continue;
            ThreadSample sample;
            sample.tid = entry.th32ThreadID;
            sample.handle = OpenThread(THREAD_SUSPEND_RESUME |
                                           THREAD_GET_CONTEXT |
                                           THREAD_QUERY_INFORMATION,
                                       FALSE, entry.th32ThreadID);
            threads.push_back(sample);
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);

    // Two samples a few seconds apart: the difference of the CPU times is
    // what the thread burned in between, and that is what tells a busy loop
    // apart from a real wait.
    sampleThreads(&threads);
    Sleep(3000);
    std::vector<double> firstCpu(threads.size(), 0.0);
    for (size_t i = 0; i < threads.size(); ++i) firstCpu[i] = threads[i].cpu;
    sampleThreads(&threads);

    fprintf(stderr, "[watchdog] %d threads, cpu over 3s:\n",
            (int) threads.size());
    for (size_t i = 0; i < threads.size(); ++i) {
        ThreadSample &sample = threads[i];
        if (!sample.valid) continue;
        const double delta = sample.cpu - firstCpu[i];
        fprintf(stderr, "[watchdog] tid=%lu rip=0x%llx cpu=%.2fs ",
                (unsigned long) sample.tid,
                (unsigned long long) sample.context.Rip, delta);
        describeAddress(static_cast<uintptr_t>(sample.context.Rip));
    }
    fflush(stderr);

    // The stacks of the threads that burn CPU, and of one thread per
    // distinct instruction pointer. The guest frames cannot be unwound (the
    // guest libraries have no unwind data the loader knows), so the raw
    // stack words are printed as well; they are resolved offline against
    // the linker's load log.
    std::vector<size_t> interesting;
    for (size_t i = 0; i < threads.size(); ++i) {
        if (!threads[i].valid) continue;
        if (threads[i].cpu - firstCpu[i] >= 0.2) interesting.push_back(i);
    }
    std::vector<DWORD64> seenRip;
    for (size_t i = 0; i < threads.size() && interesting.size() < 8; ++i) {
        if (!threads[i].valid) continue;
        bool known = false;
        for (DWORD64 rip : seenRip) {
            if (rip == threads[i].context.Rip) {
                known = true;
                break;
            }
        }
        if (known) continue;
        seenRip.push_back(threads[i].context.Rip);
        interesting.push_back(i);
    }
    for (size_t index : interesting) {
        ThreadSample &sample = threads[index];
        fprintf(stderr, "[watchdog] --- tid=%lu rip=0x%llx ---\n",
                (unsigned long) sample.tid,
                (unsigned long long) sample.context.Rip);
        describeStack(&sample.context, sample.handle, "[watchdog] ");
        dumpRawStack(&sample.context, "[watchdog] ", 48);
        fflush(stderr);
    }

    for (auto &sample : threads) {
        if (sample.handle != nullptr) CloseHandle(sample.handle);
    }
    // One machine-readable line for the CPU distribution, so that a consumer
    // of the log does not have to parse the per-thread lines above. The
    // question the line answers is "which thread is spinning, and where":
    // a thread that waits burns no CPU, a thread that spins burns all of it.
    {
        std::vector<size_t> byCpu;
        for (size_t i = 0; i < threads.size(); ++i) {
            if (threads[i].valid) byCpu.push_back(i);
        }
        std::sort(byCpu.begin(), byCpu.end(), [&](size_t a, size_t b) {
            return (threads[a].cpu - firstCpu[a]) > (threads[b].cpu - firstCpu[b]);
        });
        fprintf(stderr, "[watchdog-summary] elapsed=%u threads=%zu", elapsedSec,
                threads.size());
        for (size_t k = 0; k < byCpu.size() && k < 3; ++k) {
            const size_t i = byCpu[k];
            fprintf(stderr, " | tid=%lu rip=0x%llx cpu=%.2fs",
                    (unsigned long) threads[i].tid,
                    (unsigned long long) threads[i].context.Rip,
                    threads[i].cpu - firstCpu[i]);
        }
        fprintf(stderr, "\n");
        fflush(stderr);
    }

    // The totals of the faults the quiet mode hid. See printCrashSummary().
    printCrashSummary("watchdog");
    fflush(stderr);
}

void watchdogThread() {
    const char *env = getenv("MCPELAUNCHER_CRASH_WATCHDOG");
    if (env == nullptr || *env == '\0') return;
    const unsigned seconds = static_cast<unsigned>(strtoul(env, nullptr, 10));
    if (seconds == 0) return;
    // The dump repeats instead of happening once. Two reasons:
    //
    //   * A run that the harness kills at the end never reaches atexit(), so
    //     the last number of the run is the one printed just before the
    //     kill. With a single dump that number is from the first period.
    //   * The repeated totals turn the hidden TLS fault count into a rate:
    //     the difference between two consecutive dumps is the number of
    //     faults in that period, which is what says whether the storm
    //     bursts at startup or runs at a constant rate.
    for (unsigned elapsed = seconds;; elapsed += seconds) {
        Sleep(seconds * 1000);
        fprintf(stderr, "[watchdog] %u seconds elapsed, dumping the threads\n",
                elapsed);
        fflush(stderr);
        dumpAllThreads(elapsed);
        fflush(stderr);
    }
}

CrashTraceInstaller g_crashTraceInstaller;

struct WatchdogInstaller {
    WatchdogInstaller() {
        if (getenv("MCPELAUNCHER_CRASH_WATCHDOG") == nullptr) return;
        // Detached: the watchdog must not keep the process alive.
        _beginthreadex(nullptr, 0, [](void *) -> unsigned {
            watchdogThread();
            return 0;
        }, nullptr, 0, nullptr);
    }
};

WatchdogInstaller g_watchdogInstaller;

}  // namespace

// ARGENT 905 (2026-12-13): external entry point for the stuck-request
// watchdog of lib_http_client.cpp (see crash_trace_dump.h).  Lives outside
// the anonymous namespace so the HTTP code can link against it; everything
// it calls is the same machinery the crash watchdog prints with.
void crashtrace::dumpAllThreadsNow(const char *why) {
    fprintf(stderr, "[http-stuck] %s - thread dump follows\n", why);
    fflush(stderr);
    dumpAllThreads(0);
    fflush(stderr);
}

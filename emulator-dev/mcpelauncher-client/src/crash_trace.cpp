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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// The shim's guest thread control block. Its repair handler is supposed to
// re-arm the FS base whenever Windows drops it; the counters say whether it
// ran at all.
#include "../../libc-shim/win32/guest_tcb.h"

namespace {

constexpr ULONG kMaxFrames = 64;

// How many crashes are reported before the rest are only counted.
constexpr unsigned kMaxReportedCrashes = 64;

unsigned g_reported = 0;
unsigned g_suppressed = 0;
bool g_full = false;
bool g_fullChecked = false;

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
        default:
            return "EXCEPTION_OTHER";
    }
}

// Prints "<module>+0x<offset>" when the address belongs to a module the
// Windows loader knows, otherwise just the raw address. Guest libraries are
// mapped by the linker, not by the loader, so they show up as "<no module>"
// and are resolved from the linker's load-base lines.
void describeAddress(uintptr_t addr) {
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(addr), &module)) {
        char name[MAX_PATH] = {0};
        if (GetModuleFileNameA(module, name, sizeof(name) - 1) != 0) {
            fprintf(stderr, "0x%llx  %s+0x%llx\n",
                    (unsigned long long) addr, name,
                    (unsigned long long) (addr - reinterpret_cast<uintptr_t>(module)));
            return;
        }
    }
    fprintf(stderr, "0x%llx  <no module>\n", (unsigned long long) addr);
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
    const unsigned report = g_reported++;
    const bool verbose = fullTraceEnabled();
    if (report >= kMaxReportedCrashes) {
        ++g_suppressed;
        if (g_suppressed == 1) {
            fprintf(stderr, "[crash] further crashes are counted only\n");
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    fprintf(stderr,
            "[crash] %s code=0x%08lx tid=%lu rip=0x%llx fault=0x%llx "
            "fs_base=0x%llx tcb=%p repairs=%llu reverify=%llu\n",
            exceptionName(record->ExceptionCode),
            (unsigned long) record->ExceptionCode,
            (unsigned long) GetCurrentThreadId(),
            (unsigned long long) (context ? context->Rip : 0),
            (unsigned long long) (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
                                          record->NumberParameters >= 2
                                      ? record->ExceptionInformation[1]
                                      : 0),
            (unsigned long long) readFsBase(),
            shim::win32::guest_tcb::current(),
            (unsigned long long) shim::win32::guest_tcb::repair_count(),
            (unsigned long long) shim::win32::guest_tcb::reverify_count());
    fflush(stderr);

    if (!verbose) return EXCEPTION_CONTINUE_SEARCH;

    // The bytes of the faulting instruction: an FS override prefix (0x64)
    // identifies a guest TLS access.
    {
        const auto *code = static_cast<const uint8_t *>(record->ExceptionAddress);
        fprintf(stderr, "[crash] instruction bytes:");
        for (int i = 0; i < 12; ++i)
            fprintf(stderr, " %02x", code[i]);
        fprintf(stderr, "\n");
    }
    fprintf(stderr, "[crash] backtrace:\n");
    void *frames[kMaxFrames];
    USHORT captured = RtlCaptureStackBackTrace(0, kMaxFrames, frames, nullptr);
    for (USHORT i = 0; i < captured; ++i) {
        fprintf(stderr, "[crash]   #%u ", (unsigned) i);
        describeAddress(reinterpret_cast<uintptr_t>(frames[i]));
    }
    fflush(stderr);
    // Report only. The process still dies with the original exception, so the
    // exit code and the harness verdict do not change.
    return EXCEPTION_CONTINUE_SEARCH;
}

struct CrashTraceInstaller {
    CrashTraceInstaller() {
        AddVectoredExceptionHandler(1, crashTraceVeh);
    }
};

CrashTraceInstaller g_crashTraceInstaller;

}  // namespace

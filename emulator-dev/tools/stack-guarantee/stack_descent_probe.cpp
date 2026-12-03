// ARGENT 2026-12-03: stack-descent probe for issue #10.
//
// Reproduces the rule the shim now follows, on the main thread, with the
// product's 64 MiB PE stack reserve:
//
//   usable descent = min(guarantee, reserve - guarantee)
//                   -> maximised at guarantee = reserve / 2
//
// Arm "fixed"  : the old behaviour, a hard-coded 512 KiB guarantee.
// Arm "derived": the new behaviour, reserve / 2.
//
// The failure the shim guards against is reproduced exactly:
//
//   * Windows commits a thread's stack lazily. One page is committed when the
//     guard page just below the stack is touched.
//   * The guest's constructor chain uses frames of up to 0x4C548 bytes
//     (312,648) and contains no stack probing, so one frame can step over the
//     guard page into reserved-but-uncommitted memory.
//   * The kernel builds the exception record on the faulting thread's own
//     stack. When the stack pointer itself is inside uncommitted memory there
//     is nowhere to put that record, so the fault is never delivered: no
//     vectored handler, no unhandled filter, the process dies (exit 139).
//   * SetThreadStackGuarantee commits a band below the stack so that the
//     overflow area is usable and the fault becomes deliverable.
//
// The probe installs a vectored handler that counts the access violations and
// continues, exactly like the shim's repair handler. The two outcomes are
// then distinguishable:
//
//   exit 0 and handler_count > 0  -> the fault was DELIVERABLE (the frame
//                                    stayed inside the guarantee band)
//   exit 0xC0000005, no handler   -> UNDELIVERABLE (the frame reached past
//                                    the band into reserved memory)
//
// usage: stack-descent-probe <fixed|derived> <frame-bytes>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

static volatile LONG g_av_count = 0;
static volatile char g_sink = 0;

static LONG CALLBACK handler(EXCEPTION_POINTERS* info) {
    if (info && info->ExceptionRecord &&
        info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        InterlockedIncrement(&g_av_count);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

// One deep frame, touched the way the guest touches it.
//
// The stack pointer is moved down by the whole frame size in a single step,
// with no stack probing -- that is what the guest's constructor chain does
// (the shim's comment records that the guest "contains no stack probing").
// A compiler-generated alloca would probe every page on the way down and
// commit it, which is exactly what the guest does NOT do, so the move is
// done in inline assembly instead.
//
// The frame is then touched shallow-end first (still inside the committed
// region, so the guard page moves down by one page and the fault that
// follows is deliverable) and deep-end second (past the guard page).
__attribute__((noinline)) static void deep_frame(size_t frame_bytes) {
    volatile char* frame = nullptr;
    __asm__ volatile("subq %[n], %%rsp\n\t"
                     "movq %%rsp, %[f]\n\t"
                     : [f] "=&r"(frame)
                     : [n] "r"(frame_bytes)
                     : "rsp", "memory");
    frame[frame_bytes - 8] = 0x5A;  // shallow end: inside the committed region
    frame[0] = 0xA5;                // deep end: past the guard page
    g_sink = frame[0];
    __asm__ volatile("addq %[n], %%rsp\n\t"
                     :
                     : [n] "r"(frame_bytes)
                     : "rsp", "memory");
}

// The reserved size of the calling thread's stack, measured the same way the
// shim measures it.
static size_t measure_reserve() {
    MEMORY_BASIC_INFORMATION mbi;
    volatile char probe = 0;
    if (VirtualQuery(const_cast<char*>(&probe), &mbi, sizeof(mbi)) == 0) return 0;
    const uintptr_t base = reinterpret_cast<uintptr_t>(mbi.AllocationBase);
    uintptr_t low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    if (high <= base) return 0;
    return static_cast<size_t>(high - base);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <fixed|derived> <frame-bytes>\n", argv[0]);
        return 2;
    }
    const bool derived = strcmp(argv[1], "derived") == 0;
    const size_t frame = strtoull(argv[2], nullptr, 10);

    const size_t reserve = measure_reserve();
    const ULONG request = derived ? static_cast<ULONG>(reserve / 2) : 512u * 1024u;

    ULONG granted = request;
    const BOOL ok = SetThreadStackGuarantee(&granted);
    const ULONG effective = ok ? request : 0;

    AddVectoredExceptionHandler(1, handler);

    printf("arm=%s reserve=%llu requested=%lu api_ok=%d effective=%lu frame=%llu\n",
           derived ? "derived" : "fixed", (unsigned long long)reserve, (unsigned long)request,
           ok ? 1 : 0, (unsigned long)effective, (unsigned long long)frame);
    fflush(stdout);

    deep_frame(frame);

    printf("SURVIVED frame=%llu delivered_avs=%ld\n", (unsigned long long)frame,
           (long)g_av_count);
    fflush(stdout);
    return 0;
}

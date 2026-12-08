// ARGENT - second probe: when exactly does Windows drop the FS base, and is
// there an opt-in that makes it survive?
//
// E1  no switch at all
// E2  SwitchToThread (a context switch, the thread stays runnable)
// E3  Sleep(0)
// E4  Sleep(60) (the thread blocks and is woken again)
// E5  a blocking Win32 call (CreateEvent)
// E6  a handled exception (integer divide by zero), VEH does not touch FS
// E7  SetThreadInformation() with the info classes 19..30, to find an opt-in
// E8  after a successful opt-in: does the FS base survive Sleep(60) now?

#include <windows.h>

#include <cstdint>
#include <cstdio>

static uintptr_t g_tcb = 0;
static int g_mode = 0;

static void read_fs_base(uint64_t* out) {
    __asm__ volatile("rdfsbase %0" : "=a"(*out) : : "memory");
}

static void write_fs_base(uint64_t value) {
    __asm__ volatile("wrfsbase %0" : : "a"(value) : "memory");
}

static LONG CALLBACK veh(EXCEPTION_POINTERS* info) {
    if (info == nullptr || info->ExceptionRecord == nullptr)
        return EXCEPTION_CONTINUE_SEARCH;
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_INT_DIVIDE_BY_ZERO)
        return EXCEPTION_CONTINUE_SEARCH;
    printf("[veh] divide by zero, continuing\n");
    fflush(stdout);
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void report(const char* tag) {
    uint64_t fs = 0;
    read_fs_base(&fs);
    printf("%-28s fs_base=0x%llx  %s\n", tag, (unsigned long long)fs,
           fs == g_tcb ? "STUCK" : "LOST");
    fflush(stdout);
}

static HANDLE g_other = nullptr;
static DWORD WINAPI other_thread(LPVOID) {
    while (true) Sleep(20);
    return 0;
}

int main() {
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE,
                               PAGE_READWRITE);
    memset(page, 0xAB, 4096);
    g_tcb = reinterpret_cast<uintptr_t>(page);
    AddVectoredExceptionHandler(1, veh);
    g_other = CreateThread(nullptr, 0, other_thread, nullptr, 0, nullptr);

    write_fs_base(g_tcb);
    report("E1 after write (no switch)");

    write_fs_base(g_tcb);
    SwitchToThread();
    report("E2 after SwitchToThread");

    write_fs_base(g_tcb);
    Sleep(0);
    report("E3 after Sleep(0)");

    write_fs_base(g_tcb);
    Sleep(60);
    report("E4 after Sleep(60)");

    write_fs_base(g_tcb);
    HANDLE h = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CloseHandle(h);
    report("E5 after CreateEvent");

    write_fs_base(g_tcb);
    volatile int zero = 0;
    volatile int q = 1 / zero;
    (void)q;
    report("E6 after handled exception");

    // E7: look for a thread opt-in.
    for (int cls = 19; cls <= 30; ++cls) {
        DWORD enable = 1;
        SetLastError(0);
        BOOL ok = SetThreadInformation(GetCurrentThread(),
                                       static_cast<THREAD_INFORMATION_CLASS>(cls),
                                       &enable, sizeof(enable));
        DWORD err = GetLastError();
        if (ok || err != ERROR_INVALID_PARAMETER) {
            printf("E7 SetThreadInformation(class=%d) ok=%d err=%lu\n", cls,
                   (int)ok, (unsigned long)err);
        }
    }
    fflush(stdout);

    // E8: with whatever is enabled by default, does the FS base survive now?
    write_fs_base(g_tcb);
    Sleep(60);
    report("E8 after Sleep(60) [opt-in]");

    // E9: a fresh thread: does its FS base survive a context switch?
    return 0;
}

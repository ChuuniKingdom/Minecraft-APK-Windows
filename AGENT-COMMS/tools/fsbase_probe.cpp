// ARGENT - standalone probe of the Windows x64 FS-base mechanism.
//
// Question: when a vectored exception handler writes the FS base with
// WRFSBASE and then returns EXCEPTION_CONTINUE_EXECUTION, does the write
// survive?  The port's guest_tcb.cpp repair handler assumes it does.
//
// Three measurements:
//   T1  WRFSBASE write, read back immediately.
//   T2  WRFSBASE write, then a context switch (Sleep), then read back.
//   T3  FS base 0, a real "mov rax, fs:[0x28]" access faults, the VEH
//       writes the FS base and continues the exception.  Does the faulting
//       instruction then run, or does it fault again (the storm)?
//   T4  Same, but the VEH emulates the instruction instead of repairing the
//       FS base.
//
// Compile: c++.exe -O2 -static -o fsbase_test.exe fsbase_test.cpp

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

static uintptr_t g_tcb = 0;
static int g_faults = 0;
static int g_mode = 0;  // 0 = repair with WRFSBASE, 1 = emulate the access
static uint64_t g_sink = 0;

static void read_fs_base(uint64_t* out) {
    __asm__ volatile("rdfsbase %0" : "=a"(*out) : : "memory");
}

static void write_fs_base(uint64_t value) {
    __asm__ volatile("wrfsbase %0" : : "a"(value) : "memory");
}

static LONG CALLBACK veh(EXCEPTION_POINTERS* info) {
    if (info == nullptr || info->ExceptionRecord == nullptr)
        return EXCEPTION_CONTINUE_SEARCH;
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION)
        return EXCEPTION_CONTINUE_SEARCH;
    ++g_faults;
    uint64_t fs = 0;
    read_fs_base(&fs);
    const unsigned char* code =
        static_cast<const unsigned char*>(info->ExceptionRecord->ExceptionAddress);
    printf("[veh] fault #%d fs_base=0x%llx bytes=%02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
           g_faults, (unsigned long long)fs, code[0], code[1], code[2], code[3],
           code[4], code[5], code[6], code[7], code[8]);
    fflush(stdout);
    if (g_faults > 3) {
        printf("[veh] too many faults, giving up (the storm is real)\n");
        fflush(stdout);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (g_mode == 0) {
        write_fs_base(g_tcb);
        uint64_t after = 0;
        read_fs_base(&after);
        printf("[veh] after wrfsbase(0x%llx): fs_base=0x%llx\n",
               (unsigned long long)g_tcb, (unsigned long long)after);
        fflush(stdout);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    // Emulate "mov rax, qword ptr fs:[0x28]": value from the TCB, RIP past
    // the 9-byte instruction.
    uint64_t value = 0;
    memcpy(&value, reinterpret_cast<const void*>(g_tcb + 0x28), sizeof(value));
    info->ContextRecord->Rax = value;
    info->ContextRecord->Rip += 9;
    printf("[veh] emulated the access: rax=0x%llx rip=0x%llx\n",
           (unsigned long long)value, (unsigned long long)info->ContextRecord->Rip);
    fflush(stdout);
    return EXCEPTION_CONTINUE_EXECUTION;
}

__declspec(noinline) static void fs_read_28(uint64_t* out) {
    __asm__ volatile("movq %%fs:0x28, %0" : "=r"(*out) : : "memory");
}

int main() {
    // The TCB page.  Slot 5 (offset 0x28) holds a recognisable value.
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE,
                               PAGE_READWRITE);
    if (page == nullptr) {
        printf("VirtualAlloc failed\n");
        return 1;
    }
    memset(page, 0xAB, 4096);
    g_tcb = reinterpret_cast<uintptr_t>(page);
    uint64_t marker = 0x1122334455667788ull;
    memcpy(reinterpret_cast<void*>(g_tcb + 0x28), &marker, sizeof(marker));

    AddVectoredExceptionHandler(1, veh);

    // T1: does the write stick at all?
    write_fs_base(g_tcb);
    uint64_t fs = 0;
    read_fs_base(&fs);
    printf("T1 wrfsbase(0x%llx) -> rdfsbase = 0x%llx  %s\n",
           (unsigned long long)g_tcb, (unsigned long long)fs,
           fs == g_tcb ? "STUCK" : "LOST");
    fflush(stdout);

    // T2: does it survive a context switch?
    Sleep(60);
    read_fs_base(&fs);
    printf("T2 after Sleep(60)      -> rdfsbase = 0x%llx  %s\n",
           (unsigned long long)fs, fs == g_tcb ? "STUCK" : "LOST");
    fflush(stdout);

    // T3: the storm test with the repair.
    g_mode = 0;
    g_faults = 0;
    write_fs_base(0);
    read_fs_base(&fs);
    printf("T3 start: fs_base=0x%llx\n", (unsigned long long)fs);
    fflush(stdout);
    uint64_t value = 0;
    fs_read_28(&value);
    printf("T3 end:   value=0x%llx faults=%d  %s\n", (unsigned long long)value,
           g_faults, g_faults == 1 ? "REPAIR WORKED" : "REPAIR WAS LOST");
    fflush(stdout);

    // T4: the same access, but the handler emulates it.
    g_mode = 1;
    g_faults = 0;
    write_fs_base(0);
    value = 0;
    fs_read_28(&value);
    printf("T4 end:   value=0x%llx faults=%d  %s\n", (unsigned long long)value,
           g_faults, g_faults == 1 ? "EMULATION WORKED" : "EMULATION FAILED");
    fflush(stdout);

    // T5: after the emulation, what is the FS base?  It is still 0, so the
    // next FS access faults again: emulation breaks the loop but does not
    // repair the base.
    read_fs_base(&fs);
    printf("T5 fs_base after the emulated access = 0x%llx\n",
           (unsigned long long)fs);
    fflush(stdout);
    return 0;
}

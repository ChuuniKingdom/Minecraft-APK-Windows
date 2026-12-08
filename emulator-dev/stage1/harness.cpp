// MCEmulator Stage 1 - Windows harness that loads an Android ELF .so
// through the mcpelauncher ELF linker (ported to Windows in winport/),
// via the REAL loader path: dlopen -> ElfReader -> mmap -> relocate,
// exactly like a dlopen of libminecraftpe.so will later in the runtime.
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>
#include <shellapi.h>

// Windows argv is ANSI (CP932 on this system); the winport file layer speaks
// UTF-8. Convert the path through the wide command line so Japanese directory
// names survive the UTF-8 -> UTF-16 -> Win32 round trip.
static std::string utf8_from_wide(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

static const char* dlerr_or_none() {
    char* e = linker::dlerror();
    return e ? e : "(none)";
}

// test.so is a genuine Linux ELF: its code uses the System V AMD64 ABI
// (integer args in rdi/rsi/rdx), while this Windows executable calls with
// the Win64 ABI (rcx/rdx/r8). clang's sysv_abi attribute makes the compiler
// emit a proper cross-ABI call - exactly the bridge the real runtime will
// use when host-side code enters Android code.
#if defined(__x86_64__)
#define SYSV_ABI __attribute__((sysv_abi))
#else
#define SYSV_ABI
#endif

int main() {
    int wargc = 0;
    wchar_t** wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    std::string soPath = (wargv && wargc > 1) ? utf8_from_wide(wargv[1]) : std::string("test.so");
    if (wargv) LocalFree(wargv);
    for (auto& c : soPath) if (c == '\\') c = '/';

    printf("[harness] linker::init()\n");
    linker::init();

    printf("[harness] dlopen(\"%s\", RTLD_NOW)\n", soPath.c_str());
    void* h = linker::dlopen(soPath.c_str(), RTLD_NOW);
    if (!h) {
        printf("[harness] FAIL: dlopen returned null (dlerror: %s)\n", dlerr_or_none());
        return 2;
    }
    printf("[harness] loaded, base = 0x%zx\n", linker::get_library_base(h));

    auto add3 = (int (SYSV_ABI*)(int, int, int)) linker::dlsym(h, "add3");
    if (!add3) {
        printf("[harness] FAIL: dlsym(add3) null (dlerror: %s)\n", dlerr_or_none());
        return 3;
    }
    int r = add3(20, 22, 20);
    printf("[harness] add3(20,22,20) = %d (expected 62)\n", r);

    auto mul2 = (int (SYSV_ABI*)(int)) linker::dlsym(h, "mul2");
    int m = mul2 ? mul2(-21) : 0;
    printf("[harness] mul2(-21) = %d (expected -42)\n", m);

    auto bump = (int (SYSV_ABI*)(void)) linker::dlsym(h, "bump");
    int b1 = -1, b2 = -1;
    if (bump) {
        b1 = bump();
        b2 = bump();
        printf("[harness] bump() = %d then %d (expected 10, 13 - .data works)\n", b1, b2);
    } else {
        printf("[harness] bump not found\n");
    }

    auto cz = (int (SYSV_ABI*)(void)) linker::dlsym(h, "check_zeroes");
    int z = cz ? cz() : 0;
    if (cz) {
        printf("[harness] check_zeroes() = %d (expected 1 - .bss works)\n", z);
    } else {
        printf("[harness] check_zeroes not found\n");
    }

    bool ok = (r == 62) && (m == -42) && bump && (b1 == 10) && (b2 == 13) && cz && (z == 1);
    printf("[harness] %s\n", ok ? "STAGE1_SONAR_OK" : "STAGE1_SONAR_WRONG");
    return ok ? 0 : 1;
}

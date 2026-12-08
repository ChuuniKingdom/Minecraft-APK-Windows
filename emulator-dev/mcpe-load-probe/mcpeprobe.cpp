// Stage 5 core lane (ALPHA): dry-run loader for the real Minecraft ELFs.
//
// Boots the exact production stack the stage4 sonar proved (linker::init ->
// virtual libc.so -> MinecraftUtils::setupHybris -> loadLibM), then registers
// the client-lane stub virtual libraries (libfmod/libEGL/libandroid) and
// dlopens the REAL Android ELFs from android-root in dependency order:
//
//   libc++_shared.so -> libPlayFabMultiplayer.so -> libHttpClient.Android.so
//   -> libmaesdk.so -> libminecraftpe.so
//
// libfmod.so stays a stub (stubFMod): the real FMOD library spawns audio
// threads in its constructors, which belongs to the client integration step,
// not a symbol-resolution dry run. JNI_OnLoad is only dlsym'd, never called.
//
// Verdict lines for the build script:
//   MCPE_LOAD_OK / MCPE_LOAD_FAIL
//   [MCPE] step <name>: ok base=0x... | FAIL <dlerror>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#endif
#include <mcpelauncher/linker.h>
#include <mcpelauncher/minecraft_utils.h>
#include <mcpelauncher/hybris_utils.h>
#include <minecraft/imported/android_symbols.h>
#include <minecraft/imported/egl_symbols.h>
#include <minecraft/imported/glesv2_symbols.h>
#include <libc_shim.h>

#include <cstdio>
#include <string>
#include <unordered_map>
#include <windows.h>
#include <shellapi.h> // CommandLineToArgvW (T81bd 2026-11-29)

#if defined(__x86_64__)
#define SYSV_ABI __attribute__((sysv_abi))
#else
#define SYSV_ABI
#endif

static std::string utf8_from_wide(const wchar_t* text) {
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return result;
}

static const char* linker_error() {
    const char* error = linker::dlerror();
    return error ? error : "(none)";
}

// Guest-called stub for the libEGL.so / libandroid.so placeholder tables
// (the client lane replaces these with fake_egl / SmartStub).
static void* guest_stub() SYSV_ABI {
    return nullptr;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count != 2) {
        std::fprintf(stderr, "usage: mcpeprobe.exe <android-root>/game/lib/x86_64\n");
        return 2;
    }
    std::string libdir = utf8_from_wide(arguments[1]);
    LocalFree(arguments);
    for (char& c : libdir) if (c == '\\') c = '/';
    while (libdir.size() > 1 && libdir.back() == '/') libdir.pop_back();

    // 1. Linker + virtual libc.so (production path, as in stage4).
    linker::init();
    std::unordered_map<std::string, void*> symbols;
    for (const auto& symbol : shim::get_shimmed_symbols()) symbols[symbol.name] = symbol.value;
    std::printf("[MCPE] publishing %zu SysV-bridged libc symbols\n", symbols.size());
    if (!linker::load_library("libc.so", symbols)) {
        std::printf("[MCPE] step libc-register: FAIL could not register virtual libc.so\n");
        std::printf("MCPE_LOAD_FAIL\n");
        return 3;
    }

    // 2. Production Hybris setup: mod API + liblog + guest bridge + libz +
    //    libdl + libGLESv2 + libOpenSLES + libGLESv1_CM + empty libstdc++.
    MinecraftUtils::setupHybris();
    std::printf("[MCPE] setupHybris complete\n");

    // 3. libm.so (SysV shim map) and the fmod stub table.
    if (!MinecraftUtils::loadLibM()) {
        std::printf("[MCPE] step libm-register: FAIL loadLibM returned null\n");
        std::printf("MCPE_LOAD_FAIL\n");
        return 7;
    }
    MinecraftUtils::stubFMod();
    std::printf("[MCPE] libm.so registered; libfmod.so = stub table\n");

    // 4. Client-lane placeholder tables for libEGL.so / libandroid.so /
    //    libGLESv2.so. setupHybris deliberately leaves libGLESv2 to the
    //    client (upstream calls setupGLES2Symbols with a real GL resolver);
    //    the dry run stubs it so the DT_NEEDED graph resolves.
    HybrisUtils::stubSymbols("libEGL.so", egl_symbols, (void*)guest_stub);
    HybrisUtils::stubSymbols("libandroid.so", android_symbols, (void*)guest_stub);
    HybrisUtils::stubSymbols("libGLESv2.so", glesv2_symbols, (void*)guest_stub);
    std::printf("[MCPE] libEGL.so / libandroid.so / libGLESv2.so stub tables registered\n");

    // 5. The real ELFs, dependency order. RTLD_LAZY keeps function (PLT)
    //    relocations deferred so one dlopen reports everything that blocks
    //    the load itself (DT_NEEDED graph, data relocations, constructors);
    //    fall back to RTLD_NOW if the port refuses the flag.
    struct LoadStep { const char* name; bool real_path; };
    const LoadStep steps[] = {
        {"libc++_shared.so", true},
        {"libPlayFabMultiplayer.so", true},
        {"libHttpClient.Android.so", true},
        {"libmaesdk.so", true},
        {"libminecraftpe.so", true},
    };
    void* mcpe = nullptr;
    for (const auto& step : steps) {
        std::string path = libdir + "/" + step.name;
        void* handle = linker::dlopen(path.c_str(), RTLD_LAZY);
        if (!handle) {
            std::string lazy_error = linker_error();
            std::printf("[MCPE] step %s: RTLD_LAZY failed (%s), retrying RTLD_NOW\n",
                        step.name, lazy_error.c_str());
            handle = linker::dlopen(path.c_str(), RTLD_NOW);
            if (!handle) {
                std::printf("[MCPE] step %s: FAIL %s\n", step.name, linker_error());
                std::printf("MCPE_LOAD_FAIL\n");
                return 5;
            }
        }
        uintptr_t base = linker::get_library_base(handle);
        std::printf("[MCPE] step %s: ok base=0x%zx\n", step.name, base);
        if (std::string(step.name) == "libminecraftpe.so") mcpe = handle;
    }

    // 6. Presence checks only - JNI_OnLoad belongs to the client stage.
    if (!mcpe) {
        std::printf("MCPE_LOAD_FAIL\n");
        return 6;
    }
    void* jni_on_load = linker::dlsym(mcpe, "JNI_OnLoad");
    void* mcpe_java_com = linker::dlsym(mcpe, "Java_com_mojang_minecraftpe_MainActivity_nativeOnCreate");
    std::printf("[MCPE] exports JNI_OnLoad=%p nativeOnCreate=%p\n", jni_on_load, mcpe_java_com);

    std::printf("MCPE_LOAD_OK\n");
    return 0;
}

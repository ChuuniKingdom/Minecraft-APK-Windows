// Stage 4 sonar: the full host log path for a real Android guest, running
// through the complete core stack (mcpelauncher-core + logger + file-util +
// libc-shim + linker + jnivm in one binary).
//
//   test.so (guest ELF) calls the variadic __android_log_print /
//   __android_log_write / mcpelauncher_log. The variadic entries resolve
//   from the virtual libraries (liblog.so, libmcpelauncher_mod.so) to the
//   guest bridge ELF's SysV forwarders (bridge.so), which re-enter the
//   host's non-variadic SysV shims (MceSysV_android_log_vprint /
//   MceSysV_vlog). MceSysVFormat walks the guest va_list tag and hands the
//   formatted string to the host logger. The build script greps the output
//   for the exact formatted payloads.
//
// This exercises the production path Minecraft itself uses:
// MinecraftUtils::setupHybris -> setupApi (mod API) -> hookAndroidLog
// (liblog + guest bridge load/injection).
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#endif
#include <mcpelauncher/linker.h>
#include <mcpelauncher/minecraft_utils.h>
#include <libc_shim.h>
#include <log.h>

#include <cstdio>
#include <string>
#include <unordered_map>
#include <windows.h>
#include <shellapi.h>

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

int main() {
    // Crash-proof diagnostics: a faulting guest call must not swallow the
    // step log.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count != 2) {
        std::fprintf(stderr, "usage: stage4.exe test.so\n");
        return 2;
    }
    std::string library_path = utf8_from_wide(arguments[1]);
    LocalFree(arguments);
    for (char& c : library_path) if (c == '\\') c = '/';

    // Run from the build directory: hookAndroidLog falls back to the bare
    // name "bridge.so" if findDataFile throws, and dlopen resolves relative
    // names against the CWD. The build dir holds bridge.so and test.so.
    {
        auto slash = library_path.find_last_of('/');
        std::string dir = (slash == std::string::npos) ? std::string(".")
                                                       : library_path.substr(0, slash);
        int wlen = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
        if (wlen > 0) {
            std::wstring wdir(static_cast<size_t>(wlen), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &wdir[0], wlen);
            SetCurrentDirectoryW(wdir.c_str());
        }
    }

    // 1. Linker + libc shim (proven in stages 1-2).
    linker::init();
    std::unordered_map<std::string, void*> symbols;
    for (const auto& symbol : shim::get_shimmed_symbols()) symbols[symbol.name] = symbol.value;
    std::printf("[stage4] publishing %zu SysV-bridged libc symbols\n", symbols.size());
    if (!linker::load_library("libc.so", symbols)) {
        std::fprintf(stderr, "[stage4] could not register virtual libc.so\n");
        return 3;
    }

    // 2. Production setup: mod API virtual library, liblog virtual library,
    //    then the guest SysV bridge ELF (hookAndroidLog loads bridge.so and
    //    relocates its variadic forwarders over the virtual lib tables).
    //    setupHybris also registers libz.so from the SysV shims (libz_shim);
    //    loadLibM registers libm.so the same way - both must succeed before
    //    a guest can load (libminecraftpe.so DT_NEEDEDs libm.so, and
    //    libmaesdk/libPlayFab DT_NEEDED libz.so).
    MinecraftUtils::setupHybris();
    std::printf("[stage4] setupHybris complete (mod API + liblog + SysV bridge + libz)\n");
    void* libm = nullptr;
    try {
        libm = MinecraftUtils::loadLibM();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[stage4] loadLibM threw: %s\n", error.what());
        return 7;
    }
    std::printf("[stage4] libm.so virtual library: %p\n", libm);
    if (!libm) {
        std::fprintf(stderr, "[stage4] loadLibM failed\n");
        return 7;
    }

    // 3. The bridge's forwarders must be reachable on the bridge handle.
    //    Note: the ported linker honors RTLD_NOLOAD for virtual libraries
    //    but not for real-file ELFs, so re-open with RTLD_NOW (returns the
    //    already-loaded handle).
    std::string bridge_path = library_path;
    {
        auto slash = bridge_path.find_last_of('/');
        bridge_path = (slash == std::string::npos)
            ? std::string("bridge.so")
            : bridge_path.substr(0, slash + 1) + "bridge.so";
    }
    void* bridge = linker::dlopen(bridge_path.c_str(), RTLD_NOW);
    if (!bridge) {
        std::fprintf(stderr, "[stage4] bridge not loaded by hookAndroidLog: %s\n", linker_error());
        return 4;
    }
    const void* fwd_print = linker::dlsym(bridge, "__android_log_print");
    const void* fwd_assert = linker::dlsym(bridge, "__android_log_assert");
    const void* fwd_log = linker::dlsym(bridge, "mcpelauncher_log");
    std::printf("[stage4] bridge forwarders print=%p assert=%p log=%p\n",
                fwd_print, fwd_assert, fwd_log);
    if (!fwd_print || !fwd_assert || !fwd_log) {
        std::fprintf(stderr, "[stage4] missing bridge forwarder export\n");
        return 4;
    }

    // 4. Load the guest probe and run both log calls. Everything the guest
    //    logs lands in the host logger (stdout) with the SysV-formatted
    //    payloads the build script greps for.
    void* library = linker::dlopen(library_path.c_str(), RTLD_NOW);
    if (!library) {
        std::fprintf(stderr, "[stage4] dlopen failed: %s\n", linker_error());
        return 5;
    }
    std::printf("[stage4] loaded Android ELF at 0x%zx\n", linker::get_library_base(library));

    auto log_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "log_probe"));
    auto log_probe_overflow = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "log_probe_overflow"));
    auto zlib_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "zlib_probe"));
    auto math_probe = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "math_probe"));
    if (!log_probe || !log_probe_overflow || !zlib_probe || !math_probe) {
        std::fprintf(stderr, "[stage4] missing probe export: %s\n", linker_error());
        return 6;
    }
    int probe_result = log_probe();
    int overflow_result = log_probe_overflow();
    int zlib_result = zlib_probe();
    int math_result = math_probe();
    std::printf("[stage4] log_probe=%d log_probe_overflow=%d zlib_probe=%d math_probe=%d (expected 0 0 0 0)\n",
                probe_result, overflow_result, zlib_result, math_result);

    // 5. Host logger sanity (file-util/logger are linked into this binary):
    //    a host-side call must format through the host varargs path too.
    Log::info("stage4", "host logger line %d", 7);

    bool ok = probe_result == 0 && overflow_result == 0 && zlib_result == 0 && math_result == 0;
    std::printf("%s\n", ok ? "STAGE4A_SONAR_OK" : "STAGE4A_SONAR_WRONG");
    return ok ? 0 : 1;
}

// Stage 2B: a real Android ELF exercising the Windows libc-shim:
// memory, UTF-8 files, sysconf, threads/mutex/sem, cond, rwlock, once, TLS, clocks.
#include <mcpelauncher/linker.h>
#include <libc_shim.h>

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
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments || count != 3) {
        std::fprintf(stderr, "usage: stage2.exe test.so probe-data.txt\n");
        return 2;
    }
    std::string library_path = utf8_from_wide(arguments[1]);
    std::string data_path = utf8_from_wide(arguments[2]);
    LocalFree(arguments);
    for (char& c : library_path) if (c == '\\') c = '/';
    for (char& c : data_path) if (c == '\\') c = '/';

    linker::init();
    std::unordered_map<std::string, void*> symbols;
    for (const auto& symbol : shim::get_shimmed_symbols()) symbols[symbol.name] = symbol.value;
    std::printf("[stage2] publishing %zu SysV-bridged libc symbols\n", symbols.size());
    if (!linker::load_library("libc.so", symbols)) {
        std::fprintf(stderr, "[stage2] could not register virtual libc.so\n");
        return 3;
    }

    void* library = linker::dlopen(library_path.c_str(), RTLD_NOW);
    if (!library) {
        std::fprintf(stderr, "[stage2] dlopen failed: %s\n", linker_error());
        return 4;
    }
    std::printf("[stage2] loaded Android ELF at 0x%zx\n", linker::get_library_base(library));

    auto memory = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "memory_probe"));
    auto sysconf = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "sysconf_probe"));
    auto threads = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "thread_probe"));
    auto file = reinterpret_cast<int (SYSV_ABI*)(const char*, long)>(linker::dlsym(library, "file_probe"));
    auto sync = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "sync_probe"));
    auto once = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "once_probe"));
    auto tls = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "tls_probe"));
    auto time = reinterpret_cast<int (SYSV_ABI*)()>(linker::dlsym(library, "time_probe"));
    if (!memory || !sysconf || !threads || !file || !sync || !once || !tls || !time) {
        std::fprintf(stderr, "[stage2] missing probe export: %s\n", linker_error());
        return 5;
    }

    int memory_result = memory();
    int sysconf_result = sysconf();
    int file_result = file(data_path.c_str(), 15);
    std::printf("[stage2] memory=%d sysconf=%d utf8-file=%d\n",
                memory_result, sysconf_result, file_result);
    std::printf("[stage2] running two guest threads with mutex + semaphore ...\n");
    int thread_result = threads();
    int sync_result = sync();
    int once_result = once();
    int tls_result = tls();
    int timing_result = time();
    std::printf("[stage2] threads=%d cond/rwlock=%d once=%d tls=%d time=%d (all zero means success)\n",
                thread_result, sync_result, once_result, tls_result, timing_result);

    bool ok = memory_result == 0 && sysconf_result == 0 && file_result == 0 && thread_result == 0
              && sync_result == 0 && once_result == 0 && tls_result == 0 && timing_result == 0;
    std::printf("%s\n", ok ? "STAGE2B_SONAR_OK" : "STAGE2B_SONAR_WRONG");
    return ok ? 0 : 1;
}

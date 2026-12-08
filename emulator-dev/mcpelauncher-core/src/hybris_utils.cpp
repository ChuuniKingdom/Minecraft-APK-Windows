#include <mcpelauncher/hybris_utils.h>
#include <mcpelauncher/path_helper.h>
#include <log.h>
#include <dlfcn.h>
#include <mcpelauncher/linker.h>
#include <libc_shim.h>
#ifdef _WIN32
#include <windows.h>
#endif

const char* HybrisUtils::TAG = "LinkerUtils";


bool HybrisUtils::loadLibrary(std::string path) {
    void* handle = linker::dlopen(PathHelper::findDataFile("libs/hybris/" + path).c_str(), 0);
    if (handle == nullptr) {
        Log::error(TAG, "Failed to load hybris library %s: %s", path.c_str(), linker::dlerror());
        return false;
    }
    return true;
}

void* HybrisUtils::loadLibraryOS(const char *name, std::string const &path, const char** symbols, std::unordered_map<std::string, void*> syms) {
#ifdef _WIN32
    // Windows port: publish SysV shims for the requested OS library. The
    // shim table (libc-shim/win32/*) now covers libm (GAMMA's math.cpp) and
    // libz (T81bd's libz_shim.cpp), so every guest-callable pointer keeps
    // __attribute__((sysv_abi)) and the guest's Linux ABI is preserved.
    // Raw Win64 GetProcAddress results must never be published (same reason
    // the JNI and log layers use SysV shims). Names without shims (e.g. most
    // of libfmod - callers use stubFMod for that) are simply not registered;
    // a guest reference to one of them then fails loudly at relocation.
    (void)path;
    const std::vector<shim::shimmed_symbol> shimTable = shim::get_shimmed_symbols();
    std::unordered_map<std::string, void*> resolved(std::move(syms));
    int requested = 0;
    for (int i = 0; symbols && symbols[i]; ++i) {
        requested++;
        for (const auto& s : shimTable) {
            if (s.name == symbols[i]) {
                resolved[symbols[i]] = s.value;
                break;
            }
        }
    }
    if (resolved.empty()) {
        Log::warn(TAG, "OS library %s (%s): no SysV shims available - load skipped", name, path.c_str());
        return nullptr;
    }
    Log::info(TAG, "Registered virtual OS library %s from SysV shims (%zu of %d requested symbols)",
              name, resolved.size(), requested);
    return linker::load_library(name, resolved);
#else
    void* handle = dlopen(path.c_str(), RTLD_LAZY);
    if (handle == nullptr) {
        Log::error(TAG, "Failed to load OS library %s", path.c_str());
        return nullptr;
    }
    Log::trace(TAG, "Loaded OS library %s", path.c_str());
    int i = 0;
    while (true) {
        const char* sym = symbols[i];
        if (sym == nullptr)
            break;
        void* ptr = dlsym(handle, sym);
        if (ptr)
            syms[sym] = ptr;
        i++;
    }
    linker::load_library(name, syms);
    return handle;
#endif
}

void HybrisUtils::stubSymbols(const char *name, const char** symbols, void* stubfunc) {
    int i = 0;
    std::unordered_map<std::string, void*> syms;
    while (true) {
        const char* sym = symbols[i];
        if (sym == nullptr)
            break;
        syms[sym] = stubfunc;
        i++;
    }
    linker::load_library(name, syms);
}
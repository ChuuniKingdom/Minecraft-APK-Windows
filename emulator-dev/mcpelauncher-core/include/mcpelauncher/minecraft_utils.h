#pragma once

#include <mcpelauncher/path_helper.h>
#include <unordered_map>
#include <mcpelauncher/linker.h>

#ifdef _WIN32
// The callback is registered by guest code (mcpelauncher_preinithook2) and
// later called from the host - it is a SysV function pointer.
#define MCE_GUEST_ABI __attribute__((sysv_abi))
#else
#define MCE_GUEST_ABI
#endif

class MinecraftUtils {
private:
    static void setupApi();

    struct HookEntry {
        void* value;
        void* user;
        void (MCE_GUEST_ABI *callback)(void*, void*);
    };

    static std::unordered_map<std::string, HookEntry> preinitHooks;

public:
    static std::unordered_map<std::string, void*> getApi();

    static void workaroundLocaleBug();

    static std::unordered_map<std::string, void*> getLibCSymbols();
    static void* loadLibM();

    static void setupHybris();

    static void* loadMinecraftLib(void* showMousePointerCallback = nullptr, void* hideMousePointerCallback = nullptr, void* fullscreenCallback = nullptr, void* closeCallback = nullptr, std::vector<mcpelauncher_hook_t> hooks = {});

    static void* loadFMod();
    static void stubFMod();

    static const char* getLibraryAbi();

    static size_t getLibraryBase(void* handle);

    static void setupGLES2Symbols(void* (*resolver)(const char*));
};

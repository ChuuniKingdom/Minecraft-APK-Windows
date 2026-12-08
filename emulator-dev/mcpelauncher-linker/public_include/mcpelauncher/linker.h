#pragma once

#include <unordered_map>
#include <string>
#include <dlfcn.h>
#ifndef __BEGIN_DECLS
#define __BEGIN_DECLS extern "C" {
#endif
#ifndef __END_DECLS
#define __END_DECLS }
#endif
#ifndef __INTRODUCED_IN
#define __INTRODUCED_IN(...)
#endif

#ifdef __APPLE__
typedef off_t off64_t;
#endif
#include "../bionic/libc/include/android/dlext.h"

extern "C" {
    void* __loader_dlopen(const char* filename, int flags, const void* caller_addr);
    void* __loader_dlsym(void* handle, const char* symbol, const void* caller_addr);
    int __loader_dladdr(const void* addr, Dl_info* info);
    int __loader_dlclose(void* handle);
    char* __loader_dlerror();
    int __loader_dl_iterate_phdr(int (*cb)(struct dl_phdr_info* info, size_t size, void* data), void* data);
    void __loader_android_update_LD_LIBRARY_PATH(const char* ld_library_path);
    void* __loader_android_dlopen_ext(const char* filename,
                           int flags,
                           const android_dlextinfo* extinfo,
                           const void* caller_addr);
}

namespace linker {

    inline void *dlopen(const char* filename, int flags) {
        return __loader_dlopen(filename, flags, nullptr);
    }

    inline void *dlopen_ext(const char* filename, int flags, const android_dlextinfo* extinfo) {
        return __loader_android_dlopen_ext(filename, flags, extinfo, nullptr);
    }

    inline void *dlsym(void *handle, const char *symbol) {
        return __loader_dlsym(handle, symbol, nullptr);
    }

    inline int dladdr(const void* addr, Dl_info* info) {
        return __loader_dladdr(addr, info);
    }

    inline int dlclose(void* handle) {
        return __loader_dlclose(handle);
    }

    inline char *dlerror() {
        return __loader_dlerror();
    }

    inline int dl_iterate_phdr(int (*cb)(struct dl_phdr_info* info, size_t size, void *data), void *data) {
        return __loader_dl_iterate_phdr(cb, data);
    }

    inline void update_LD_LIBRARY_PATH(const char *ld_library_path) {
        __loader_android_update_LD_LIBRARY_PATH(ld_library_path);
    }

    void init();

    /// Called for every guest image right before the image's constructors run,
    /// once per executable segment: (segment base, segment size).
    ///
    /// The Windows port uses it to redirect the guest's stack-protector loads
    /// away from the TLS slot that the host cannot keep alive (see
    /// libc-shim's guest_tcb.cpp and issue #14).  The redirect has to happen
    /// before ANY code of the image runs: an image that is dlopen()ed later
    /// (the guest loads libMediaDecoders_Android.so that way) would otherwise
    /// keep reading the guard through a slot that the host has not published
    /// for its thread, and the guest's saved guard and the guard it compares
    /// against would disagree -> __stack_chk_fail ("canary smashed").
    using ImagePrepareCallback = size_t (*)(void *base, size_t size);

    /// Registers the callback.  Passing nullptr disables it again.
    void set_image_prepare_callback(ImagePrepareCallback callback);

    void *load_library(const char *name, const std::unordered_map<std::string, void*> &symbols);
    int unload_library(void *);

    void relocate(void *handle, const std::unordered_map<std::string, void *> &symbols);

    size_t get_library_base(void *handle);

    void get_library_code_region(void *handle, size_t &base, size_t &size);

    int dlclose_unlocked(void* handle);

}

// issue #40 diagnostics: resolve an arbitrary address to a guest library
// mapped by the custom linker (host module enumeration cannot see these
// mappings, so crash-time rip/ret inside guest code reports "<no module>"
// and cannot be told apart from heap data). VEH-safe by contract — pure
// reads only: no locks, no allocation, bounded traversal with readability
// guards (see mcpelauncher-linker/src/linker.cpp). Returns 1 when addr
// falls inside a mapped library; *outBase is its load base, *outName its
// soname (nullptr when unreadable at crash time).
extern "C" int linker_find_guest_module_at(size_t addr, size_t* outBase, size_t* outSize, const char** outName);

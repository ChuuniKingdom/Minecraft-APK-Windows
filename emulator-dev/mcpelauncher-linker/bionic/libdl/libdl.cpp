/*
 * Copyright (C) 2007 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <dlfcn.h>
#include <link.h>
#include <stdlib.h>
#include <android/dlext.h>
#include <unordered_map>
#include <string>

// These functions are exported by the loader
// TODO(dimitry): replace these with reference to libc.so

extern "C" {

__attribute__((__weak__, visibility("default")))
void __loader_android_get_LD_LIBRARY_PATH(char* buffer, size_t buffer_size);

__attribute__((__weak__, visibility("default")))
void* __loader_dlopen(const char* filename, int flags, const void* caller_addr);

__attribute__((__weak__, visibility("default")))
char* __loader_dlerror();

__attribute__((__weak__, visibility("default")))
void* __loader_dlsym(void* handle, const char* symbol, const void* caller_addr);

__attribute__((__weak__, visibility("default")))
void* __loader_dlvsym(void* handle,
                      const char* symbol,
                      const char* version,
                      const void* caller_addr);

__attribute__((__weak__, visibility("default")))
int __loader_dladdr(const void* addr, Dl_info* info);

__attribute__((__weak__, visibility("default")))
int __loader_dlclose(void* handle);

#if defined(__arm__)
__attribute__((__weak__, visibility("default")))
_Unwind_Ptr __loader_dl_unwind_find_exidx(_Unwind_Ptr pc, int* pcount);
#endif

__attribute__((__weak__, visibility("default")))
int __loader_dl_iterate_phdr(int (*cb)(struct dl_phdr_info* info, size_t size, void* data),
                             void* data);

__attribute__((__weak__, visibility("default")))
void __loader_android_get_LD_LIBRARY_PATH(char* buffer, size_t buffer_size);

__attribute__((__weak__, visibility("default")))
void __loader_android_update_LD_LIBRARY_PATH(const char* ld_library_path);

__attribute__((__weak__, visibility("default")))
void* __loader_android_dlopen_ext(const char* filename,
                                  int flag,
                                  const android_dlextinfo* extinfo,
                                  const void* caller_addr);

__attribute__((__weak__, visibility("default")))
int __loader_android_get_application_target_sdk_version();

// Proxy calls to bionic loader
__attribute__((__weak__))
void android_get_LD_LIBRARY_PATH(char* buffer, size_t buffer_size) {
  __loader_android_get_LD_LIBRARY_PATH(buffer, buffer_size);
}

} // extern "C"

namespace linker::libdl {

__attribute__((__weak__))
void* dlopen(const char* filename, int flag) {
  const void* caller_addr = __builtin_return_address(0);
  return __loader_dlopen(filename, flag, caller_addr);
}

__attribute__((__weak__))
char* dlerror() {
  return __loader_dlerror();
}

__attribute__((__weak__))
void* dlsym(void* handle, const char* symbol) {
  const void* caller_addr = __builtin_return_address(0);
  return __loader_dlsym(handle, symbol, caller_addr);
}

__attribute__((__weak__))
void* dlvsym(void* handle, const char* symbol, const char* version) {
  const void* caller_addr = __builtin_return_address(0);
  return __loader_dlvsym(handle, symbol, version, caller_addr);
}

__attribute__((__weak__))
int dladdr(const void* addr, Dl_info* info) {
  return __loader_dladdr(addr, info);
}

__attribute__((__weak__))
int dlclose(void* handle) {
  return __loader_dlclose(handle);
}

#if defined(__arm__)
__attribute__((__weak__))
_Unwind_Ptr dl_unwind_find_exidx(_Unwind_Ptr pc, int* pcount) {
  return __loader_dl_unwind_find_exidx(pc, pcount);
}
#endif

/*
 * This needs to be defined as weak because it is also defined in libc.a.
 * Without this, static executables will have a multiple definition error.
 */
__attribute__((__weak__))
int dl_iterate_phdr(int (*cb)(struct dl_phdr_info* info, size_t size, void* data), void* data) {
  return __loader_dl_iterate_phdr(cb, data);
}

__attribute__((__weak__))
void* android_dlopen_ext(const char* filename, int flag, const android_dlextinfo* extinfo) {
  const void* caller_addr = __builtin_return_address(0);
  return __loader_android_dlopen_ext(filename, flag, extinfo, caller_addr);
}

__attribute__((__weak__))
int android_get_application_target_sdk_version() {
  return __loader_android_get_application_target_sdk_version();
}

#if defined(__arm__)
// An arm32 unwinding table has an R_ARM_NONE relocation to
// __aeabi_unwind_cpp_pr0. This shared library will never invoke the unwinder,
// so it doesn't actually need the routine. Define a dummy version here,
// because the real version calls libc functions (e.g. memcpy, abort), which
// would create a dependency cycle with libc.so.
__attribute__((visibility("hidden")))
void __aeabi_unwind_cpp_pr0() {
  __builtin_trap();
}
#endif

#if defined(_WIN32)
// Guest ELF code calls these with the SysV ABI while the linker's own
// functions above are host (Win64). Publish SysV forwarders instead of the
// raw host pointers - this virtual libdl.so is registered FIRST (from
// linker::init) and therefore shadows both libc.so's dl* shims and any
// later registration for every dl symbol a guest imports (ALPHA, Stage 5).
// dl_iterate_phdr stays a stub: the host iterator would invoke the guest's
// SysV callback through a Win64 call, and nothing on the boot path needs
// phdr iteration (backtraces lose module names only).
static void* __attribute__((sysv_abi)) sysv_dlopen(const char* filename, int flag) {
    // Guest PLT callers jump straight into these wrappers, so the return
    // address here is the guest caller's PC. Calling the 2-arg dlsym()/dlopen()
    // wrappers below would capture THIS frame's host return address instead,
    // which find_containing_library cannot map back to a soinfo - silently
    // breaking RTLD_NEXT and caller-namespace selection for every guest
    // dl* call. Pass the guest caller through to the loader directly.
    return __loader_dlopen(filename, flag, __builtin_return_address(0));
}
static char* __attribute__((sysv_abi)) sysv_dlerror() {
    return dlerror();
}
static void* __attribute__((sysv_abi)) sysv_dlsym(void* handle, const char* symbol) {
    return __loader_dlsym(handle, symbol, __builtin_return_address(0));
}
static void* __attribute__((sysv_abi)) sysv_dlvsym(void* handle, const char* symbol, const char* version) {
    return __loader_dlvsym(handle, symbol, version, __builtin_return_address(0));
}
static int __attribute__((sysv_abi)) sysv_dladdr(const void* addr, Dl_info* info) {
    // Qualified on purpose: Dl_info is a global-scope class type, so an
    // unqualified CALL here performs ADL over the global namespace and also
    // finds the winport dlfcn.h extern "C" dladdr - ambiguous with this
    // namespace's member.
    return linker::libdl::dladdr(addr, info);
}
static int __attribute__((sysv_abi)) sysv_dlclose(void* handle) {
    return dlclose(handle);
}
static int __attribute__((sysv_abi)) sysv_dl_iterate_phdr(void* callback, void* data) {
    (void)callback; (void)data;
    return 0;
}
static void* __attribute__((sysv_abi)) sysv_android_dlopen_ext(const char* filename, int flag,
                                                               const android_dlextinfo* extinfo) {
    // Qualified for the same ADL reason as sysv_dladdr: android_dlextinfo is
    // global-scope and drags include/android/dlext.h's extern "C"
    // android_dlopen_ext into an unqualified call's candidate set.
    return linker::libdl::android_dlopen_ext(filename, flag, extinfo);
}
static int __attribute__((sysv_abi)) sysv_android_get_application_target_sdk_version() {
    return android_get_application_target_sdk_version();
}
#endif

std::unordered_map<std::string, void *> get_dl_symbols() {
#if defined(_WIN32)
    return {
        {"dlopen", (void *) sysv_dlopen},
        {"dlerror", (void *) sysv_dlerror},
        {"dlsym", (void *) sysv_dlsym},
        {"dlvsym", (void *) sysv_dlvsym},
        {"dladdr", (void *) sysv_dladdr},
        {"dlclose", (void *) sysv_dlclose},
        {"dl_iterate_phdr", (void *) sysv_dl_iterate_phdr},
        {"android_dlopen_ext", (void *) sysv_android_dlopen_ext},
        {"android_get_application_target_sdk_version", (void *) sysv_android_get_application_target_sdk_version},
    };
#else
    return {
        {"dlopen", (void *) dlopen},
        {"dlerror", (void *) dlerror},
        {"dlsym", (void *) dlsym},
        {"dlvsym", (void *) dlvsym},
        {"dladdr", (void *) dladdr},
        {"dlclose", (void *) dlclose},
#if defined(__arm__)
        {"dl_unwind_find_exidx", (void *) dl_unwind_find_exidx},
#endif
        {"dl_iterate_phdr", (void *) dl_iterate_phdr},
        {"android_dlopen_ext", (void *) android_dlopen_ext},
        {"android_get_application_target_sdk_version", (void *) android_get_application_target_sdk_version},
#if defined(__arm__)
        {"__aeabi_unwind_cpp_pr0", (void *) __aeabi_unwind_cpp_pr0},
#endif
    };
#endif
}

}
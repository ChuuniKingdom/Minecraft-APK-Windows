// dlfcn.h for the Windows build of the mcpelauncher ELF linker.
// glibc provides this on Linux; mingw-w64 has none. The implementations come
// from the linker library itself (bionic/libdl/libdl.cpp + src/linker.cpp).
#pragma once

#if defined(_WIN32)

#include <stddef.h>

#define RTLD_LAZY     1
#define RTLD_NOW      2
#define RTLD_NOLOAD   4
#define RTLD_NODELETE 8
#define RTLD_GLOBAL   0x00100
#define RTLD_LOCAL    0

#define RTLD_DEFAULT  ((void*)0)
#define RTLD_NEXT     ((void*)-1l)

struct dl_phdr_info;

typedef struct {
    const char* dli_fname;
    void*       dli_fbase;
    const char* dli_sname;
    void*       dli_saddr;
} Dl_info;

#ifdef __cplusplus
extern "C" {
#endif

int   dlclose(void* handle);
char* dlerror(void);
void* dlopen(const char* filename, int flags);
void* dlsym(void* handle, const char* symbol);
int   dladdr(const void* addr, Dl_info* info);
int   dl_iterate_phdr(int (*callback)(struct dl_phdr_info* info, size_t size, void* data), void* data);

#ifdef __cplusplus
}
#endif

#endif // _WIN32

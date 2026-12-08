// Minimal dlfcn.h for the Windows build of the stage1 harness.
// The real implementations live in the ELF linker itself (linker:: namespace);
// the harness needs the Dl_info type referenced by linker.h declarations plus
// the RTLD_* flag constants (values mirror bionic; do_dlopen validates them).
#pragma once

typedef struct {
    const char* dli_fname;
    void*       dli_fbase;
    const char* dli_sname;
    void*       dli_saddr;
} Dl_info;

#define RTLD_LAZY     1
#define RTLD_NOW      2
#define RTLD_NOLOAD   4
#define RTLD_NODELETE 8
#define RTLD_GLOBAL   0x00100
#define RTLD_LOCAL    0

#define RTLD_DEFAULT  ((void*)0)
#define RTLD_NEXT     ((void*)-1l)

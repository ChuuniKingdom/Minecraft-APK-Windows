// sys/resource.h for the Windows build of the mcpelauncher ELF linker.
// Included by private/bionic_fdsan.h, whose FdTable/FdEntry declarations
// compile without any of it; types are provided so the header is complete.
#pragma once

typedef unsigned long long rlim_t;

#define RLIM_INFINITY ((rlim_t)-1)

struct rlimit {
    rlim_t rlim_cur;
    rlim_t rlim_max;
};

// Linux x86_64 value; informational only - nothing calls getrlimit here.
#define RLIMIT_NOFILE 7

#include <libc_shim.h>
#include "abi.h"
#include "errno_shim.h"

#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <stdexcept>
#include <windows.h>

namespace shim {
std::vector<std::pair<std::string, std::string>> rewrite_filesystem_access;

void handle_runtime_error(const char* format, ...) {
    char message[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    throw std::runtime_error(message);
}

namespace win32 {
namespace {

SHIM_SYSV void* api_malloc(size_t size) { return std::malloc(size); }
SHIM_SYSV void* api_calloc(size_t count, size_t size) { return std::calloc(count, size); }
SHIM_SYSV void* api_realloc(void* ptr, size_t size) {
    if (ptr && realloc_routed(&ptr, size)) return ptr;
    return std::realloc(ptr, size);
}
SHIM_SYSV void api_free(void* ptr) {
    if (ptr && free_routed(ptr)) return;
    std::free(ptr);
}
SHIM_SYSV void* api_memcpy(void* dst, const void* src, size_t size) { return std::memcpy(dst, src, size); }
SHIM_SYSV void* api_memmove(void* dst, const void* src, size_t size) { return std::memmove(dst, src, size); }
SHIM_SYSV void* api_memset(void* dst, int value, size_t size) { return std::memset(dst, value, size); }
SHIM_SYSV int api_memcmp(const void* a, const void* b, size_t size) { return std::memcmp(a, b, size); }
SHIM_SYSV size_t api_strlen(const char* text) { return std::strlen(text); }
SHIM_SYSV int api_strcmp(const char* a, const char* b) { return std::strcmp(a, b); }
SHIM_SYSV int api_strncmp(const char* a, const char* b, size_t size) { return std::strncmp(a, b, size); }
SHIM_SYSV char* api_strcpy(char* dst, const char* src) { return std::strcpy(dst, src); }
SHIM_SYSV char* api_strncpy(char* dst, const char* src, size_t size) { return std::strncpy(dst, src, size); }
SHIM_SYSV char* api_strcat(char* dst, const char* src) { return std::strcat(dst, src); }
SHIM_SYSV char* api_strchr(const char* text, int c) { return const_cast<char*>(std::strchr(text, c)); }
SHIM_SYSV char* api_strrchr(const char* text, int c) { return const_cast<char*>(std::strrchr(text, c)); }
SHIM_SYSV char* api_strstr(const char* text, const char* needle) { return const_cast<char*>(std::strstr(text, needle)); }
SHIM_SYSV int* api_errno() { return guest_errno::cell(); }
SHIM_SYSV int api_getpid() { return static_cast<int>(GetCurrentProcessId()); }
SHIM_SYSV int api_gettid() { return static_cast<int>(GetCurrentThreadId()); }

// Bionic's numeric sysconf IDs are stable and do not match MinGW's IDs.
SHIM_SYSV int64_t api_sysconf(int id) {
    switch (id) {
        case 0x0006: return 100; // _SC_CLK_TCK
        case 0x000b: return 2048; // _SC_OPEN_MAX (CRT default)
        case 0x0027: // _SC_PAGESIZE
        case 0x0028: { // _SC_PAGE_SIZE
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return info.dwPageSize;
        }
        case 0x004b: return PTHREAD_KEYS_MAX; // _SC_THREAD_KEYS_MAX
        case 0x0060: // _SC_NPROCESSORS_CONF
        case 0x0061: { // _SC_NPROCESSORS_ONLN
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return info.dwNumberOfProcessors;
        }
        case 0x0062: { // _SC_PHYS_PAGES
            MEMORYSTATUSEX status {sizeof(status)};
            if (!GlobalMemoryStatusEx(&status)) return -1;
            SYSTEM_INFO info;
            GetSystemInfo(&info);
            return static_cast<int64_t>(status.ullTotalPhys / info.dwPageSize);
        }
        case 0x0064: return 1; // _SC_MONOTONIC_CLOCK
        default: errno = EINVAL; return -1;
    }
}

} // namespace
} // namespace win32

std::vector<shimmed_symbol> get_shimmed_symbols() {
    using namespace win32;
    std::vector<shimmed_symbol> result {
        {"malloc", (void*)api_malloc}, {"calloc", (void*)api_calloc}, {"realloc", (void*)api_realloc}, {"free", (void*)api_free},
        {"memcpy", (void*)api_memcpy}, {"memmove", (void*)api_memmove}, {"memset", (void*)api_memset}, {"memcmp", (void*)api_memcmp},
        {"strlen", (void*)api_strlen}, {"strcmp", (void*)api_strcmp}, {"strncmp", (void*)api_strncmp},
        {"strcpy", (void*)api_strcpy}, {"strncpy", (void*)api_strncpy}, {"strcat", (void*)api_strcat},
        {"strchr", (void*)api_strchr}, {"strrchr", (void*)api_strrchr}, {"strstr", (void*)api_strstr},
        {"__errno", (void*)api_errno}, {"getpid", (void*)api_getpid}, {"gettid", (void*)api_gettid}, {"sysconf", (void*)api_sysconf},
    };
    add_thread_symbols(result);
    // T5d9a: the guest's %fs-based thread-local state. Registering this also
    // arms the vectored handler that re-installs the FS base after Windows
    // drops it on a context switch.
    add_guest_tls_symbols(result);
    add_sync_symbols(result);
    add_time_symbols(result);
    add_file_symbols(result);
    add_math_symbols(result);
    add_misc_symbols(result);
    // HELIX: __system_property_read / __system_property_foreach. libpairipcore.so
    // imports them, and without them the host cannot load that library at all.
    add_sysprop_symbols(result);
    add_fortify_symbols(result);
    add_stdio_symbols(result);
    add_process_stdio_symbols(result);
    add_pthread_extra_symbols(result);
    add_mman_symbols(result);
    add_dirent_symbols(result);
    add_net_symbols(result);
    add_extras_symbols(result);
    add_locale_symbols(result);
    add_wide_symbols(result);
    add_zlib_symbols(result);
    // Registered last on purpose: MinecraftUtils::getLibCSymbols() stores the
    // symbols in an unordered_map, so a later entry wins. epoll_wait must
    // therefore override the poll-shy stand-in from add_extras_symbols().
    add_syscalls_symbols(result);
    add_tail_symbols(result);
    return result;
}
} // namespace shim

#include <libc_shim.h>
#include "abi.h"
#include "errno_shim.h"

#include <atomic>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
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
// ARGENT (2026-12-09, issue #47 stage 3): the guest's allocator interposer
// (libMallocRedirect.so, mimalloc-based) frees pointers it does not own
// through its dlsym(RTLD_NEXT, "free") fallback, which resolves to this
// shim's free. If that fallback ever carries a pointer the CRT heap does
// not own (its own arena blocks when its ownership check misfires, or a
// foreign mmap region), std::free on it fast-fails the whole process with
// STATUS_HEAP_CORRUPTION (0xC0000374). HeapValidate is the documented
// ownership test: a block the CRT heap would accept passes through
// unchanged, anything else is leaked instead of corrupting the heap.
// Leaking is the only safe outcome here - the allocator that produced the
// block is the only party that could release it correctly.
static bool crt_heap_owns(const void* ptr) {
    static HANDLE crtHeap = reinterpret_cast<HANDLE>(_get_heap_handle());
    return HeapValidate(crtHeap, 0, ptr) != 0;
}

SHIM_SYSV void* api_realloc(void* ptr, size_t size) {
    if (ptr && realloc_routed(&ptr, size)) return ptr;
    if (ptr && !crt_heap_owns(ptr)) return nullptr;
    return std::realloc(ptr, size);
}
SHIM_SYSV void api_free(void* ptr) {
    if (ptr && free_routed(ptr)) return;
    if (ptr && !crt_heap_owns(ptr)) {
        static std::atomic<unsigned long long> skipped {0};
        const unsigned long long n = ++skipped;
        static const bool trace = [] {
            const char* value = std::getenv("MCPELAUNCHER_SHIM_FREE_TRACE");
            return value && *value && std::strcmp(value, "0") != 0;
        }();
        // First 8 and then every 10000th skip print (milestone pattern, cf.
        // the crash-trace counters): enough to size the leak without
        // flooding a run where the guest allocator's ownership check is
        // systematically broken.
        if (trace && (n <= 8 || (n % 10000) == 0)) {
            std::fprintf(stderr,
                         "[shim-free] foreign ptr=%p skipped (n=%llu)\n",
                         ptr, (unsigned long long) n);
        }
        return;
    }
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
// ARGENT (2026-12-04): opt-in guest-side errno observation (issue #11,
// Gap 2, risk 3).  The guest reaches the cell only through the "__errno"
// symbol, so counting the calls that arrive here observes exactly the
// criterion the issue asks for: which values the guest sees.  Default is
// off and the default path is one predictable branch - byte-identical
// behaviour, same opt-in pattern as MCPELAUNCHER_NET_TRACE.
bool errno_trace_enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_ERRNO_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

void errno_trace_tally(const char* label, unsigned long long calls,
                       const std::atomic<unsigned long long>* slots,
                       unsigned slot_count) {
    std::fprintf(stderr, "[errno-trace] %s calls=%llu values:", label,
                 (unsigned long long)calls);
    for (unsigned i = 0; i < slot_count; i++) {
        unsigned long long count = slots[i].load(std::memory_order_relaxed);
        if (count) std::fprintf(stderr, " %u:%llu", i, (unsigned long long)count);
    }
    std::fprintf(stderr, "\n");
}

// Values 0..141 cover every Linux number the translation table knows
// (max 131); anything else clamps into the last slot.
constexpr unsigned kErrnoTraceSlots = 143;

void errno_trace_tick(int value) {
    static struct ErrnoTrace {
        std::atomic<unsigned long long> calls{0};
        std::atomic<unsigned long long> slots[kErrnoTraceSlots]{};
    } trace;
    unsigned long long n =
        trace.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    unsigned idx = (value >= 0 && value < (int)kErrnoTraceSlots)
                       ? (unsigned)value
                       : kErrnoTraceSlots - 1;
    trace.slots[idx].fetch_add(1, std::memory_order_relaxed);
    if (n <= 64) {
        std::fprintf(stderr, "[errno-trace] call %llu cell=%d\n",
                     (unsigned long long)n, value);
    }
    if (n >= 4096 && (n & (n - 1)) == 0) {
        errno_trace_tally("progress", n, trace.slots, kErrnoTraceSlots);
    }
    static const bool final_registered = [] {
        std::atexit([] {
            errno_trace_tally("final", trace.calls.load(std::memory_order_relaxed),
                              trace.slots, kErrnoTraceSlots);
        });
        return true;
    }();
    (void)final_registered;
}

SHIM_SYSV int* api_errno() {
    if (errno_trace_enabled()) errno_trace_tick(*guest_errno::cell());
    return guest_errno::cell();
}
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

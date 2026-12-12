// GAMMA (Stage 4): remaining fixed-argument libc symbols libminecraftpe.so
// imports. Bionic struct layouts are reproduced exactly where the guest
// reads/writes them (tm, rusage, utsname, rlimit, utimbuf, cpu_set_t,
// sigset_t, cmsghdr, mallinfo).
#include "abi.h"
#include "dev_random.h"
#include "errno_shim.h"
#include "guest_futex.h"
#include "guest_msg_abi.h"
#include "guest_tcb.h"
#include "socket_io.h"
#include "syscall_census.h"
#include "wait_trace.h"
#include "path_rewrite.h"

#include <algorithm>
#include <cctype>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <share.h>
#include <fcntl.h>

#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

namespace shim::win32 {
namespace {

// ---------------------------------------------------------------- environ
// The guest's `environ` is a data object (`char** environ`): its relocation
// resolves to a host address A and the guest loads its environ VALUE from
// *A -- so A must be a slot HOLDING the array pointer, not the array itself.
// Registering the array directly made the guest read the array's first entry
// as its environ pointer and walk string bytes as pointers (measured in the
// 1.26.70.3 libMallocRedirect.so, a mimalloc build that scans environ
// directly: garbage compare strings, then the 0xffffffffffffffff dereference
// at +0xd890). The Windows CRT keeps the live slot for us: __p__environ()
// returns the address of the CRT's environ pointer variable, which the CRT
// itself updates when setenv/_putenv reallocate the array -- so pointing the
// guest at that slot stays correct across environment changes for free.
// Note: 'environ' is a macro on MinGW, so we use a different internal name.
extern "C" char*** __p__environ(void);

// ---------------------------------------------------------------- allocator
// Plain malloc/realloc/free stay on the CRT (Stage 2 behavior, _msize works).
// High-alignment allocations use _aligned_malloc and are remembered so a
// later free() of the same pointer routes to _aligned_free.
constexpr unsigned long long kAlignedMagic = 0x4D43454E47494E45ULL; // "MCENGINE"

struct AlignedRecord {
    void* pointer;
    void* base;
    size_t alignment;
};

std::mutex g_aligned_mutex;
std::vector<AlignedRecord> g_aligned;
// ARGENT (2026-12-13, "latest version is very slow"): free_routed runs on
// EVERY api_free/api_realloc and used to take g_aligned_mutex plus a linear
// vector scan even when no aligned allocation ever existed. The atomic count
// lets the common case (no aligned records) return without touching the
// mutex at all; a stale nonzero read just falls through to the locked path.
std::atomic<size_t> g_alignedCount {0};

SHIM_SYSV void* api_memalign(size_t alignment, size_t size) {
    if (alignment <= 16) return std::malloc(size); // x64 CRT malloc is 16-aligned
    void* base = _aligned_malloc(size, alignment);
    if (!base) return nullptr;
    std::lock_guard<std::mutex> lock(g_aligned_mutex);
    g_aligned.push_back({base, base, alignment});
    g_alignedCount.fetch_add(1, std::memory_order_release);
    return base;
}

SHIM_SYSV int api_posix_memalign(void** output, size_t alignment, size_t size) {
    if (!output) return EINVAL;
    if (alignment < sizeof(void*) || (alignment & (alignment - 1))) return EINVAL;
    void* pointer = api_memalign(alignment, size);
    if (!pointer) return ENOMEM;
    *output = pointer;
    return 0;
}

bool take_aligned_record(void* pointer, AlignedRecord* record) {
    if (g_alignedCount.load(std::memory_order_acquire) == 0) return false;
    std::lock_guard<std::mutex> lock(g_aligned_mutex);
    for (size_t i = 0; i < g_aligned.size(); ++i) {
        if (g_aligned[i].pointer == pointer) {
            *record = g_aligned[i];
            g_aligned.erase(g_aligned.begin() + i);
            g_alignedCount.fetch_sub(1, std::memory_order_release);
            return true;
        }
    }
    return false;
}

} // namespace

// Called by the free/realloc wrappers in runtime.cpp so a pointer produced by
// memalign/posix_memalign is released with the matching aligned allocator.
bool free_routed(void* pointer) {
    if (!pointer) return true;
    AlignedRecord record {};
    if (!take_aligned_record(pointer, &record)) return false;
    _aligned_free(record.base);
    return true;
}

bool realloc_routed(void** pointer, size_t size) {
    if (!pointer) return false;
    AlignedRecord record {};
    if (!take_aligned_record(*pointer, &record)) return false;
    void* updated = _aligned_realloc(record.base, size, record.alignment);
    if (updated) {
        std::lock_guard<std::mutex> lock(g_aligned_mutex);
        g_aligned.push_back({updated, updated, record.alignment});
        g_alignedCount.fetch_add(1, std::memory_order_release);
    }
    *pointer = updated;
    return true;
}

namespace {

// ------------------------------------------------------------- utf8 helpers
std::wstring utf8_to_wide(const char* text) {
    if (!text) return {};
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
    if (size <= 0) return {};
    std::wstring result(static_cast<size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, result.data(), size);
    return result;
}

// A guest path first goes through the client's redirection table (see
// path_rewrite.h) and only then becomes a Windows path.
std::wstring path_to_wide(const char* path) {
    if (!path) return {};
    const std::string rewritten = rewrite_path(path);
    return utf8_to_wide(rewritten.c_str());
}

// ------------------------------------------------------------------- string
SHIM_SYSV void* api_memchr(const void* s, int c, size_t n) { return const_cast<void*>(memchr(s, c, n)); }
SHIM_SYSV char* api_strdup(const char* s) { return s ? _strdup(s) : nullptr; }
SHIM_SYSV size_t api_strnlen(const char* s, size_t n) { return strnlen(s, n); }
SHIM_SYSV char* api_strncat(char* d, const char* s, size_t n) { return strncat(d, s, n); }
SHIM_SYSV int api_strcasecmp(const char* a, const char* b) { return _stricmp(a, b); }
SHIM_SYSV int api_strncasecmp(const char* a, const char* b, size_t n) { return _strnicmp(a, b, n); }
SHIM_SYSV size_t api_strcspn(const char* s, const char* reject) { return strcspn(s, reject); }
SHIM_SYSV size_t api_strspn(const char* s, const char* accept) { return strspn(s, accept); }
SHIM_SYSV char* api_strpbrk(const char* s, const char* accept) {
    return const_cast<char*>(strpbrk(s, accept));
}
SHIM_SYSV size_t api_strlcpy(char* dst, const char* src, size_t size) {
    // bionic strlcpy returns strlen(src).
    size_t length = src ? strlen(src) : 0;
    if (dst && size) {
        size_t copy = length < size - 1 ? length : size - 1;
        if (src) memcpy(dst, src, copy);
        dst[copy] = '\0';
    }
    return length;
}
SHIM_SYSV int api_strerror_r(int errnum, char* buffer, size_t length) {
    // bionic returns the buffer (GNU-ish) on success; a null on failure.
    // errnum is a guest (Linux) errno number; the host's message table is
    // numbered the Windows way, so translate before asking the host.
    return strerror_s(buffer, length, guest_errno::to_host(errnum)) == 0 ? 0 : -1;
}
SHIM_SYSV char* api_strerror(int errnum) {
    // Same translation as above: the guest passes its own (Linux) numbers.
    return strerror(guest_errno::to_host(errnum));
}

// ------------------------------------------------------------------ stdlib
SHIM_SYSV int api_atoi(const char* s) { return atoi(s); }
SHIM_SYSV int64_t api_atol(const char* s) { return static_cast<int64_t>(atoll(s)); }
SHIM_SYSV long long api_atoll(const char* s) { return atoll(s); }
SHIM_SYSV double api_atof(const char* s) { return atof(s); }
SHIM_SYSV double api_strtod(const char* s, char** end) { return strtod(s, end); }
SHIM_SYSV float api_strtof(const char* s, char** end) { return strtof(s, end); }
SHIM_SYSV int64_t api_strtol(const char* s, char** end, int base) {
    // Guest long is LP64. Parse and return all 64 bits instead of the Win64
    // CRT's 32-bit long (whose eax return also zero-extends negative values).
    return static_cast<int64_t>(strtoll(s, end, base));
}
SHIM_SYSV long long api_strtoll(const char* s, char** end, int base) { return strtoll(s, end, base); }
SHIM_SYSV uint64_t api_strtoul(const char* s, char** end, int base) {
    return static_cast<uint64_t>(strtoull(s, end, base));
}
SHIM_SYSV unsigned long long api_strtoull(const char* s, char** end, int base) { return strtoull(s, end, base); }

// strtold: guest long double arrives via a string; result goes back in ST(0).
SHIM_SYSV double api_strtold(const char* s, char** end) {
    double value = strtod(s, end);
    __asm__ volatile("fldl %0" : : "m"(value));
    return value;
}

// bionic android_set_abort_message: stores the abort message for crash
// reporting. Informational on the host — record and return.
// Added by T81bd 2026-11-29 (mcpeprobe gate: libc++_shared.so import).
static char g_abort_message[1024];
SHIM_SYSV void api_android_set_abort_message(const char* message) {
    if (message) {
        size_t n = strlen(message);
        if (n >= sizeof(g_abort_message)) n = sizeof(g_abort_message) - 1;
        memcpy(g_abort_message, message, n);
        g_abort_message[n] = '\0';
    } else {
        g_abort_message[0] = '\0';
    }
}

// bionic openlog/closelog/syslog stub: syslog sink not needed for the probe;
// record ident and return success.
static char g_syslog_ident[256];
SHIM_SYSV void api_openlog(const char* ident, int option, int facility) {
    (void)option; (void)facility;
    if (ident) {
        size_t n = strlen(ident);
        if (n >= sizeof(g_syslog_ident)) n = sizeof(g_syslog_ident) - 1;
        memcpy(g_syslog_ident, ident, n);
        g_syslog_ident[n] = '\0';
    }
}
SHIM_SYSV void api_closelog() { g_syslog_ident[0] = '\0'; }
SHIM_SYSV void api_syslog(int, const char*, ...) {}

SHIM_SYSV void api_abort() {
    // The guest usually records why it is aborting with
    // android_set_abort_message() before it calls abort(); print it, or the
    // only sign of the failure is the exit code.
    if (g_abort_message[0]) {
        fprintf(stderr, "[shim] guest abort: %s\n", g_abort_message);
    } else {
        fprintf(stderr, "[shim] guest abort (no message)\n");
    }
    // The guest's stack shows where the abort came from. The frames are
    // guest addresses; the linker prints the load base of every guest
    // library, so they can be resolved against that.
    void* frames[32];
    USHORT captured = RtlCaptureStackBackTrace(0, 32, frames, nullptr);
    fprintf(stderr, "[shim] guest abort backtrace:\n");
    for (USHORT i = 0; i < captured; ++i) {
        fprintf(stderr, "[shim]   #%u 0x%llx\n", static_cast<unsigned>(i),
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i])));
    }
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), 134);
}

// Guest comparators are SysV function pointers; the CRT qsort/bsearch would
// call them through the Win64 ABI, so sort/search here.
using SysVComparator = int (SHIM_SYSV*)(const void*, const void*);

static void sysv_swap(char* a, char* b, size_t size) {
    while (size--) {
        char t = *a; *a++ = *b; *b++ = t;
    }
}

SHIM_SYSV void api_qsort(void* base, size_t count, size_t size, SysVComparator comparator) {
    char* data = static_cast<char*>(base);
    // Insertion sort is sufficient for the small arrays the game sorts at
    // startup; the callback ABI is the part that must be exact.
    for (size_t i = 1; i < count; ++i) {
        for (size_t j = i; j > 0; --j) {
            if (comparator(data + j * size, data + (j - 1) * size) < 0) {
                sysv_swap(data + j * size, data + (j - 1) * size, size);
            } else {
                break;
            }
        }
    }
}

SHIM_SYSV void* api_bsearch(const void* key, const void* base, size_t count, size_t size,
                            SysVComparator comparator) {
    const char* data = static_cast<const char*>(base);
    while (count) {
        size_t middle = count / 2;
        const char* candidate = data + middle * size;
        int order = comparator(key, candidate);
        if (order == 0) return const_cast<char*>(candidate);
        if (order < 0) {
            count = middle;
        } else {
            data = candidate + size;
            count -= middle + 1;
        }
    }
    return nullptr;
}

using SysVAtexitFn = void (SHIM_SYSV*)(void*);
struct GuestExit { SysVAtexitFn fn; void* arg; };
std::vector<GuestExit>& guest_exit_list() {
    static std::vector<GuestExit> list;
    return list;
}

void ensure_exit_registered() {
    static bool registered = []() {
        atexit([]() {
            auto& list = guest_exit_list();
            for (auto it = list.rbegin(); it != list.rend(); ++it) it->fn(it->arg);
            list.clear();
        });
        return true;
    }();
    (void)registered;
}

SHIM_SYSV int api_atexit(void (SHIM_SYSV* fn)()) {
    ensure_exit_registered();
    guest_exit_list().push_back({reinterpret_cast<SysVAtexitFn>(fn), nullptr});
    return 0;
}

// __cxa_* live in bionic's libc.so; libminecraftpe.so imports them for
// exception-based teardown. dso handles are not tracked per-library: the
// guest's shared object never unloads mid-session, so everything defers to
// process exit unless __cxa_finalize(nullptr) tears down early.
SHIM_SYSV int api___cxa_atexit(void (SHIM_SYSV* fn)(void*), void* arg, void* dso) {
    (void)dso;
    ensure_exit_registered();
    guest_exit_list().push_back({fn, arg});
    return 0;
}

SHIM_SYSV void api___cxa_finalize(void* dso) {
    if (!dso) {
        auto& list = guest_exit_list();
        for (auto it = list.rbegin(); it != list.rend(); ++it) it->fn(it->arg);
        list.clear();
    }
}

// thread_local destructors (guest libc++abi -> __cxa_thread_atexit). FLS
// callbacks run at thread exit on Windows regardless of DLL detach, which is
// exactly the bionic contract.
struct ThreadExit { void (SHIM_SYSV* fn)(void*); void* arg; };

DWORD thread_exit_fls_index() {
    static DWORD index = FlsAlloc([](PVOID payload) {
        auto* list = static_cast<std::vector<ThreadExit>*>(payload);
        if (!list) return;
        for (auto it = list->rbegin(); it != list->rend(); ++it) it->fn(it->arg);
        delete list;
    });
    return index;
}

SHIM_SYSV int api___cxa_thread_atexit(void (SHIM_SYSV* fn)(void*), void* arg, void* dso) {
    (void)dso;
    static thread_local std::vector<ThreadExit>* list = nullptr;
    if (!list) {
        list = new std::vector<ThreadExit>();
        FlsSetValue(thread_exit_fls_index(), list);
    }
    list->push_back({fn, arg});
    return 0;
}

// ldiv/lldiv return a 16-byte struct; SysV returns it in RAX:RDX.
struct BionicLdiv { long quot; long rem; };
struct BionicLldiv { long long quot; long long rem; };
SHIM_SYSV BionicLdiv api_ldiv(long a, long b) {
    BionicLdiv out {a / b, a % b};
    return out;
}
SHIM_SYSV BionicLldiv api_lldiv(long long a, long long b) {
    BionicLldiv out {a / b, a % b};
    return out;
}

SHIM_SYSV size_t api_malloc_usable_size(void* pointer) {
    return pointer ? _msize(pointer) : 0;
}

SHIM_SYSV int api_setenv(const char* name, const char* value, int overwrite) {
    if (!name || !value) return -1;
    if (!overwrite && getenv(name)) return 0;
    return _putenv_s(name, value) == 0 ? 0 : -1;
}
SHIM_SYSV int api_unsetenv(const char* name) {
    if (!name) return -1;
    return _putenv_s(name, "") == 0 ? 0 : -1;
}
SHIM_SYSV char* api_getenv(const char* name) { return name ? getenv(name) : nullptr; }
SHIM_SYSV int api_rand() { return rand(); }
SHIM_SYSV void api_srand(unsigned seed) { srand(seed); }

// -------------------------------------------------------------------- time
// Bionic x86_64 struct tm: nine ints, 4 bytes pad, long tm_gmtoff, const char* tm_zone.
struct BionicTm {
    int32_t sec, min, hour, mday, mon, year, wday, yday, isdst;
    int32_t pad;
    int64_t gmtoff;
    const char* zone;
};
static_assert(sizeof(BionicTm) == 56, "bionic tm layout changed");

void tm_to_bionic(const std::tm& host, BionicTm* out) {
    if (!out) return;
    *out = {};
    out->sec = host.tm_sec;
    out->min = host.tm_min;
    out->hour = host.tm_hour;
    out->mday = host.tm_mday;
    out->mon = host.tm_mon;
    out->year = host.tm_year;
    out->wday = host.tm_wday;
    out->yday = host.tm_yday;
    out->isdst = host.tm_isdst;
    // UCRT struct tm has no gmtoff/zone; leave the bionic fields zeroed.
}

void tm_from_bionic(const BionicTm* in, std::tm* out) {
    if (!in) return;
    *out = {};
    out->tm_sec = in->sec;
    out->tm_min = in->min;
    out->tm_hour = in->hour;
    out->tm_mday = in->mday;
    out->tm_mon = in->mon;
    out->tm_year = in->year;
    out->tm_wday = in->wday;
    out->tm_yday = in->yday;
    out->tm_isdst = in->isdst;
    // UCRT struct tm has no gmtoff/zone members.
}

// ARGENT 2026-12-03: an opt-in trace of the guest's calendar conversions, so
// a run log shows which chain the RST signer used:
//   MCPELAUNCHER_TRACE_TIME=1
//     [shim-time] gmtime_r epoch=1786455974 -> 2026-12-02T18:46:14Z
//     [shim-time] mktime  fields=2026-12-02T18:46:14 -> 1786455974
void trace_time(const char* what, int64_t epoch) {
    static const bool enabled = []() {
        const char* value = std::getenv("MCPELAUNCHER_TRACE_TIME");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    if (!enabled) return;
    time_t value = static_cast<time_t>(epoch);
    std::tm host {};
    if (gmtime_s(&host, &value) != 0) return;
    char text[32] = {};
    std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &host);
    std::fprintf(stderr, "[shim-time] %s -> %s (epoch %lld)\n", what, text,
                 static_cast<long long>(epoch));
    std::fflush(stderr);
}

// ARGENT 2026-12-03: the emulated device runs in UTC by default.  Setting
// MCPELAUNCHER_UTC_CALENDAR=0 restores the host-local behaviour, which is the
// A/B switch used to measure that the UTC calendar is what Xbox Live's RST
// check reacts to (arm 19: with UTC the sisu endpoint answers 200, without it
// the same request answers 403 / x-err 2148916277).
bool utc_calendar() {
    static const bool value = []() {
        const char* setting = std::getenv("MCPELAUNCHER_UTC_CALENDAR");
        return !(setting && *setting && std::strcmp(setting, "0") == 0);
    }();
    return value;
}

SHIM_SYSV BionicTm* api_gmtime_r(const int64_t* clock, BionicTm* output) {
    if (!clock || !output) return nullptr;
    time_t value = static_cast<time_t>(*clock);
    std::tm host {};
    if (gmtime_s(&host, &value) != 0) return nullptr;
    tm_to_bionic(host, output);
    trace_time("gmtime_r", value);
    return output;
}
SHIM_SYSV BionicTm* api_gmtime(const int64_t* clock) {
    static thread_local BionicTm result;
    return api_gmtime_r(clock, &result);
}
SHIM_SYSV BionicTm* api_localtime_r(const int64_t* clock, BionicTm* output) {
    if (!clock || !output) return nullptr;
    time_t value = static_cast<time_t>(*clock);
    std::tm host {};
    // The emulated device's timezone is UTC - see api_mktime for why.
    if (utc_calendar()) {
        if (gmtime_s(&host, &value) != 0) return nullptr;
    } else {
        if (localtime_s(&host, &value) != 0) return nullptr;
    }
    tm_to_bionic(host, output);
    return output;
}
SHIM_SYSV BionicTm* api_localtime(const int64_t* clock) {
    static thread_local BionicTm result;
    return api_localtime_r(clock, &result);
}
SHIM_SYSV int64_t api_mktime(BionicTm* input) {
    if (!input) return -1;
    std::tm host {};
    tm_from_bionic(input, &host);
    // ARGENT 2026-12-03: the guest's XAL request signer (libminecraftpe.so)
    // stamps the RST "Signature" header with a Windows FILETIME.  It turns
    // the current epoch into calendar fields with gmtime_r() and turns those
    // fields back into an epoch with mktime().  With a host timezone that is
    // not UTC the two conversions cancel out into "now minus the local
    // offset": on this JST machine the RST was stamped nine hours in the
    // past and Xbox Live answered sisu.xboxlive.com with x-err 2148916277
    // (device token rejected) instead of the MSA redirect.
    //
    // The emulated Android device therefore runs in UTC: localtime_r() hands
    // out UTC fields and mktime() reads the fields back as UTC, so every
    // conversion chain stays self-consistent and yields the true UTC
    // instant the server expects.
    time_t value = utc_calendar() ? _mkgmtime(&host) : mktime(&host);
    if (value == static_cast<time_t>(-1) && host.tm_year != 70) {
        // _mkgmtime() reports failure as -1, which is also a valid epoch.
        value = mktime(&host);
    }
    tm_to_bionic(host, input);
    trace_time("mktime", value);
    return static_cast<int64_t>(value);
}
SHIM_SYSV size_t api_strftime(char* buffer, size_t max, const char* format, const BionicTm* input) {
    if (!buffer || !format || !input) return 0;
    std::tm host {};
    tm_from_bionic(input, &host);
    return strftime(buffer, max, format, &host);
}
SHIM_SYSV clock_t api_clock() {
    // bionic CLOCKS_PER_SEC is 1,000,000; the CRT's is 1000.
    return static_cast<clock_t>(clock()) * 1000;
}
SHIM_SYSV double api_difftime(int64_t a, int64_t b) {
    return difftime(static_cast<time_t>(a), static_cast<time_t>(b));
}
SHIM_SYSV int api_usleep(uint64_t useconds) {
    wait_trace wt("usleep");
    Sleep(static_cast<DWORD>(useconds / 1000));
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    return 0;
}
SHIM_SYSV void api_tzset() {}

// Minimal strptime subset (enough for game config parsing).
SHIM_SYSV char* api_strptime(const char* input, const char* format, BionicTm* output) {
    if (!input || !format || !output) return nullptr;
    const char* p = input;
    const char* f = format;
    while (*f) {
        if (*f == '%') {
            ++f;
            char spec = *f++;
            char* end = nullptr;
            switch (spec) {
                case '%': if (*p++ != '%') return nullptr; break;
                case 'Y': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->year = (int)v - 1900; p = end; break; }
                case 'm': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->mon = (int)v - 1; p = end; break; }
                case 'd': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->mday = (int)v; p = end; break; }
                case 'H': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->hour = (int)v; p = end; break; }
                case 'M': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->min = (int)v; p = end; break; }
                case 'S': { long v = strtol(p, &end, 10); if (end == p) return nullptr; output->sec = (int)v; p = end; break; }
                case 's': { long long v = strtoll(p, &end, 10); if (end == p) return nullptr;
                            time_t t = (time_t)v; std::tm host {};
                            if (gmtime_s(&host, &t) != 0) return nullptr;
                            tm_to_bionic(host, output); p = end; break; }
                case 'n': case 't': while (*p == ' ' || *p == '\t' || *p == '\n') ++p; break;
                default: return nullptr; // unsupported specifier
            }
        } else if (isspace((unsigned char)*f)) {
            while (isspace((unsigned char)*p)) ++p;
            ++f;
        } else {
            if (*p != *f) return nullptr;
            ++p; ++f;
        }
    }
    return const_cast<char*>(p);
}

// ----------------------------------------------------------------- file io
SHIM_SYSV int api_access(const char* path, int mode) {
    // ARGENT 2026-12-03: the guest checks the random device before it opens
    // it.  The emulated /dev entries are always there.
    if (dev_random::is_virtual_device_path(path)) return 0;
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) { errno = EINVAL; return -1; }
    DWORD attributes = GetFileAttributesW(wide.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        // The guest has to see why the lookup failed: a missing file (ENOENT)
        // and a denied one (EACCES) mean different things to the caller.
        DWORD last = GetLastError();
        errno = (last == ERROR_FILE_NOT_FOUND || last == ERROR_PATH_NOT_FOUND) ? ENOENT : EACCES;
        return -1;
    }
    if ((mode & 2) && (attributes & FILE_ATTRIBUTE_READONLY)) { errno = EACCES; return -1; }
    return 0;
}
SHIM_SYSV int api_chdir(const char* path) {
    std::wstring wide = path_to_wide(path);
    return wide.empty() ? -1 : _wchdir(wide.c_str());
}
SHIM_SYSV char* api_getcwd(char* buffer, size_t size) {
    return _getcwd(buffer, static_cast<int>(size));
}
SHIM_SYSV int api_chmod(const char* path, int mode) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) { errno = EINVAL; return -1; }
    DWORD attributes = GetFileAttributesW(wide.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return -1;
    if (mode & 0200) attributes &= ~FILE_ATTRIBUTE_READONLY;
    else attributes |= FILE_ATTRIBUTE_READONLY;
    return SetFileAttributesW(wide.c_str(), attributes) ? 0 : -1;
}
SHIM_SYSV int api_rename(const char* from, const char* to) {
    std::wstring src = path_to_wide(from);
    std::wstring dst = path_to_wide(to);
    if (src.empty() || dst.empty()) { errno = EINVAL; return -1; }
    return MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}
SHIM_SYSV int api_rmdir(const char* path) {
    std::wstring wide = path_to_wide(path);
    return wide.empty() ? -1 : _wrmdir(wide.c_str());
}
SHIM_SYSV int api_ftruncate(int fd, int64_t length) { return _chsize_s(fd, length); }
SHIM_SYSV int api_isatty(int fd) { return _isatty(fd); }
SHIM_SYSV int api_pipe(int fds[2]) { return _pipe(fds, 65536, _O_BINARY); }
SHIM_SYSV int api_getpagesize() { return 4096; }

struct BionicUtimbuf { int64_t actime; int64_t modtime; };
SHIM_SYSV int api_utime(const char* path, const BionicUtimbuf* times) {
    std::wstring wide = path_to_wide(path);
    if (wide.empty()) { errno = EINVAL; return -1; }
    HANDLE handle = CreateFileW(wide.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return -1;
    auto to_filetime = [](int64_t seconds) {
        ULARGE_INTEGER v;
        // seconds since epoch -> FILETIME (100ns since 1601)
        v.QuadPart = (seconds + 11644473600LL) * 10000000LL;
        FILETIME ft;
        ft.dwLowDateTime = v.LowPart;
        ft.dwHighDateTime = v.HighPart;
        return ft;
    };
    int64_t actime = times ? times->actime : time(nullptr);
    int64_t modtime = times ? times->modtime : time(nullptr);
    FILETIME access_time = to_filetime(actime);
    FILETIME write_time = to_filetime(modtime);
    BOOL ok = SetFileTime(handle, nullptr, &access_time, &write_time);
    CloseHandle(handle);
    return ok ? 0 : -1;
}

// ------------------------------------------------------------------ sched
struct BionicRusage {
    int64_t utime_sec, utime_usec;
    int64_t stime_sec, stime_usec;
    int64_t maxrss, ixrss, idrss, isrss, minflt, majflt, nswap;
    int64_t inblock, oublock, msgsnd, msgrcv, nsignals, nvcsw, nivcsw;
};
static_assert(sizeof(BionicRusage) == 144, "bionic rusage layout changed");

SHIM_SYSV int api_getrusage(int who, BionicRusage* output) {
    if (!output) return -1;
    memset(output, 0, sizeof(*output));
    FILETIME create, exit, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user)) {
        auto to_micros = [](const FILETIME& ft) {
            ULARGE_INTEGER v;
            v.LowPart = ft.dwLowDateTime;
            v.HighPart = ft.dwHighDateTime;
            return v.QuadPart / 10; // 100ns -> 1us
        };
        uint64_t user_micros = to_micros(user);
        uint64_t kernel_micros = to_micros(kernel);
        output->utime_sec = user_micros / 1000000;
        output->utime_usec = user_micros % 1000000;
        output->stime_sec = kernel_micros / 1000000;
        output->stime_usec = kernel_micros % 1000000;
    }
    return 0;
}
SHIM_SYSV int api_sched_yield() {
    Sleep(0);
    return 0;
}
SHIM_SYSV int api_sched_get_priority_max(int policy) { return THREAD_PRIORITY_HIGHEST; }
SHIM_SYSV int api_sched_get_priority_min(int policy) { return THREAD_PRIORITY_IDLE; }
SHIM_SYSV int api_sched_setaffinity(int, size_t size, const unsigned long long* mask) {
    if (!mask || size < 8) return -1;
    // Applied to the calling thread; the guest uses this to pin workers.
    return SetThreadAffinityMask(GetCurrentThread(), *mask) ? 0 : -1;
}
SHIM_SYSV int api_sched_getaffinity(int, size_t size, unsigned long long* mask) {
    if (!mask || size < 8) return -1;
    DWORD_PTR process_mask = 0, system_mask = 0;
    if (!GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask)) return -1;
    *mask = process_mask;
    return 8;
}
SHIM_SYSV int api_setpriority(int, int, int priority) {
    static const int map[] = {THREAD_PRIORITY_IDLE, THREAD_PRIORITY_LOWEST,
                              THREAD_PRIORITY_BELOW_NORMAL, THREAD_PRIORITY_NORMAL,
                              THREAD_PRIORITY_ABOVE_NORMAL, THREAD_PRIORITY_HIGHEST,
                              THREAD_PRIORITY_TIME_CRITICAL};
    int index = priority < -2 ? 0 : priority > 4 ? 6 : priority + 2;
    return SetThreadPriority(GetCurrentThread(), map[index]) ? 0 : -1;
}
SHIM_SYSV void api__exit(int code) { ExitProcess(static_cast<UINT>(code)); }

// exit() is bionic's "run the registered atexit/__cxa_atexit handlers, then
// terminate". The handler chain lives in this file (see guest_exit_list()), so
// the implementation has to live here as well.
//
// ALPHA (Stage 5): this replaces the stand-in that extras.cpp used to publish.
// extras.cpp was registered after misc.cpp and the libc symbol table keeps the
// last entry per name, so the stand-in (which only logged) shadowed the real
// _exit() and the guest kept running past its own exit() call.
SHIM_SYSV void api_exit(int code) {
    fprintf(stderr, "[shim] guest exit(%d)\n", code);
    fflush(stderr);
    // __cxa_finalize(nullptr) walks the guest handler chain in reverse order.
    api___cxa_finalize(nullptr);
    fflush(nullptr);
    ExitProcess(static_cast<UINT>(code));
}
// Linux prctl code for PR_SET_NAME.
constexpr int kPrSetName = 15;

SHIM_SYSV int api_prctl(int code, long arg2, long, long, long) {
    // PR_SET_NAME carries the thread name in arg2. bionic's
    // pthread_setname_np ends up here, so this is where the guest's own
    // thread names actually arrive; the wait-trace diagnostic records
    // them (see wait_trace.h).
    if (code == kPrSetName) {
        capture_wait_trace_name(reinterpret_cast<const char*>(arg2));
    }
    return 0;
}

// ----------------------------------------------------------------- signals
// Signals are not deliverable on Windows; record and report success. A raised
// SIGABRT still terminates, which is the only behavior the game relies on.
struct BionicSigset { unsigned long long bits[2]; };
static_assert(sizeof(BionicSigset) == 16, "bionic sigset_t layout changed");

SHIM_SYSV int api_sigemptyset(BionicSigset* set) {
    if (!set) return -1;
    set->bits[0] = set->bits[1] = 0;
    return 0;
}
SHIM_SYSV int api_sigaddset(BionicSigset* set, int signal) {
    if (!set || signal < 1 || signal > 64) return -1;
    set->bits[(signal - 1) / 64] |= 1ULL << ((signal - 1) % 64);
    return 0;
}
SHIM_SYSV int api_sigfillset(BionicSigset* set) {
    if (!set) return -1;
    set->bits[0] = set->bits[1] = ~0ULL;
    return 0;
}
struct BionicSigaction {
    void* handler;
    unsigned long long flags;
    void* restorer;
    BionicSigset mask;
};
SHIM_SYSV int api_sigaction(int, const BionicSigaction* action, BionicSigaction* old_action) {
    if (old_action) memset(old_action, 0, sizeof(*old_action));
    return 0;
}
SHIM_SYSV int api_sigprocmask(int, const BionicSigset*, BionicSigset* old_set) {
    if (old_set) memset(old_set, 0, sizeof(*old_set));
    return 0;
}
SHIM_SYSV void* api_signal(int, void* handler) { return handler; }
SHIM_SYSV int api_raise(int signal) {
    if (signal == 6) api_abort(); // SIGABRT
    return 0;
}

// ------------------------------------------------------- system properties
struct BionicPropertyEntry { const char* name; const char* value; };
static const BionicPropertyEntry kProperties[] = {
    {"ro.build.version.sdk", "30"},
    {"ro.build.version.release", "11"},
    {"ro.build.version.incremental", "eng.mce.20261128"},
    {"ro.build.fingerprint", "MCEngine/mce/mce:11/RQ3A.211001.001/eng.mce:user/dev-keys"},
    {"ro.product.model", "MCEngine"},
    {"ro.product.manufacturer", "MCEngine"},
    {"ro.product.brand", "MCEngine"},
    {"ro.product.device", "mce"},
    {"ro.product.cpu.abi", "x86_64"},
    {"ro.product.cpu.abilist", "x86_64"},
    {"ro.zygote", "zygote64"},
    {"ro.debuggable", "1"},
    {"ro.secure", "0"},
    {"debug.mce.emulator", "1"},
};
SHIM_SYSV int api_system_property_get(const char* name, char* value) {
    if (!name || !value) return 0;
    for (const auto& entry : kProperties) {
        if (strcmp(entry.name, name) == 0) {
            size_t length = strlen(entry.value);
            memcpy(value, entry.value, length + 1);
            return static_cast<int>(length);
        }
    }
    value[0] = '\0';
    return 0;
}

// ------------------------------------------------------------------- libdl
// The final runtime wants these to hit the ported linker. The host side
// installs the real implementations; LoadLibrary is only the fallback.
void* (*g_hook_dlopen)(const char*, int) = nullptr;
void* (*g_hook_dlsym)(void*, const char*) = nullptr;
int (*g_hook_dlclose)(void*) = nullptr;
const char* (*g_hook_dlerror)() = nullptr;
int (*g_hook_dl_iterate_phdr)(void*, void*) = nullptr;

SHIM_SYSV void* api_dlopen(const char* path, int flags) {
    if (g_hook_dlopen) return g_hook_dlopen(path, flags);
    if (!path) return reinterpret_cast<void*>(static_cast<intptr_t>(-1));
    std::wstring wide = utf8_to_wide(path);
    HMODULE module = LoadLibraryW(wide.c_str());
    if (!module) { errno = ENOENT; return nullptr; }
    return reinterpret_cast<void*>(module);
}
SHIM_SYSV void* api_dlsym(void* handle, const char* name) {
    if (g_hook_dlsym) return g_hook_dlsym(handle, name);
    if (!handle || !name) return nullptr;
    void* address = reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle), name));
    if (!address) errno = ENOENT;
    return address;
}
SHIM_SYSV int api_dlclose(void* handle) {
    if (g_hook_dlclose) return g_hook_dlclose(handle);
    return FreeLibrary(reinterpret_cast<HMODULE>(handle)) ? 0 : -1;
}
SHIM_SYSV const char* api_dlerror() {
    if (g_hook_dlerror) return g_hook_dlerror();
    return nullptr;
}
SHIM_SYSV int api_dl_iterate_phdr(void* callback, void* data) {
    if (g_hook_dl_iterate_phdr) return g_hook_dl_iterate_phdr(callback, data);
    return 0;
}

void set_libdl_hooks(void* dlopen, void* dlsym, void* dlclose, void* dlerror,
                     void* dl_iterate_phdr) {
    g_hook_dlopen = reinterpret_cast<void* (*)(const char*, int)>(dlopen);
    g_hook_dlsym = reinterpret_cast<void* (*)(void*, const char*)>(dlsym);
    g_hook_dlclose = reinterpret_cast<int (*)(void*)>(dlclose);
    g_hook_dlerror = reinterpret_cast<const char* (*)()>(dlerror);
    g_hook_dl_iterate_phdr = reinterpret_cast<int (*)(void*, void*)>(dl_iterate_phdr);
}

// -------------------------------------------------------------------- misc
SHIM_SYSV void api_arc4random_buf(void* buffer, size_t size) {
    if (!buffer || !size) return;
    if (BCryptGenRandom(nullptr, static_cast<unsigned char*>(buffer),
                        static_cast<unsigned long>(size),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        // Fallback: process/thread entropy mix.
        unsigned long long state = GetTickCount64() ^ (uintptr_t)buffer;
        auto* bytes = static_cast<unsigned char*>(buffer);
        for (size_t i = 0; i < size; ++i) {
            state = state * 6364136223846793005ULL + 1442695040888963407ULL;
            bytes[i] = static_cast<unsigned char>(state >> 33);
        }
    }
}
SHIM_SYSV int api_getentropy(void* buffer, size_t size) {
    if (!buffer || size > 256) { errno = EIO; return -1; }
    if (BCryptGenRandom(nullptr, static_cast<unsigned char*>(buffer),
                        static_cast<unsigned long>(size),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        errno = EIO;
        return -1;
    }
    return 0;
}
SHIM_SYSV uint64_t api_getauxval(uint64_t type) {
    static unsigned char random_bytes[16] = {};
    switch (type) {
        case 6: return 4096;  // AT_PAGESZ
        case 17: return 100;  // AT_CLKTCK
        case 23: return 0;    // AT_SECURE
        case 25: return reinterpret_cast<uint64_t>(random_bytes); // AT_RANDOM
        default: return 0;
    }
}
SHIM_SYSV int api_gethostname(char* name, size_t length) {
    if (!name || !length) { errno = EINVAL; return -1; }
    DWORD size = static_cast<DWORD>(length < 256 ? length : 255);
    if (!GetComputerNameA(name, &size)) return -1;
    name[size] = '\0';
    return 0;
}
struct BionicRlimit { unsigned long long current, maximum; };
SHIM_SYSV int api_getrlimit(int resource, BionicRlimit* limits) {
    if (!limits) return -1;
    limits->current = 1024;
    limits->maximum = 4096;
    return 0;
}
struct BionicUtsname { char sysname[65]; char nodename[65]; char release[65];
                       char version[65]; char machine[65]; char domainname[65]; };
SHIM_SYSV int api_uname(BionicUtsname* name) {
    if (!name) return -1;
    memset(name, 0, sizeof(*name));
    strncpy(name->sysname, "Linux", sizeof(name->sysname) - 1);
    strncpy(name->nodename, "mce-win", sizeof(name->nodename) - 1);
    strncpy(name->release, "5.15.0-mce", sizeof(name->release) - 1);
    strncpy(name->version, "#1 MCEngine SMP", sizeof(name->version) - 1);
    strncpy(name->machine, "x86_64", sizeof(name->machine) - 1);
    strncpy(name->domainname, "(none)", sizeof(name->domainname) - 1);
    return 0;
}
SHIM_SYSV int api_ioctl(int fd, unsigned long long request, void* argument) {
    // TIOCGWINSZ: give the guest a plausible console size.
    if (request == 0x5413 && argument) {
        unsigned short* winsize = static_cast<unsigned short*>(argument);
        winsize[0] = 40; winsize[1] = 120; winsize[2] = 0; winsize[3] = 0;
        return 0;
    }
    // ARGENT 2026-12-03: RNDGETENTROPY on the random device.
    //
    // The guest's std::random_device::entropy() asks the device how many bits
    // of entropy it can promise.  Linux answers 128 for /dev/urandom, and the
    // guest clamps the answer to 32 (see the disassembly of
    // std::__ndk1::random_device::entropy() in the guest's libc++_shared.so).
    if (request == dev_random::kRndGetEntropy && argument && dev_random::is_random_device(fd)) {
        *static_cast<int*>(argument) = 128;
        return 0;
    }
    // ARGENT 2026-12-04: FIONREAD on a socket.
    //
    // The guest asks how many bytes are waiting on its UDP socket before it
    // reads the datagram - that is the pattern the multiplayer transport
    // uses to pick up the answers to its service probes.  Linux answers the
    // count; ENOTTY made the guest treat the socket as broken.
    if (request == 0x541b && argument) {
        if (guest_fd_is_socket(fd))
            return guest_socket_pending(fd, static_cast<unsigned long*>(argument));
    }
    errno = ENOTTY;
    return -1;
}
SHIM_SYSV int64_t api_syscall(long number, long long a1, long long a2, long long a3,
                              long long a4, long long a5) {
    (void)a4; (void)a5;
    // VOLTA2: the census of the guest's own syscall() traffic.  It answers
    // whether the guest reaches this function at all (gettid has to show up)
    // and which Linux syscalls the port leaves unanswered.
    syscall_census::note(number);
    // LYRA 2026-12-01: gettid/getpid must return the real ids.
    //
    // The guest's libc++ __cxa_guard_acquire identifies the thread that owns
    // a guard variable with syscall(SYS_gettid) (186 on x86_64): it stores
    // the value it got, and when a second thread contends on the same guard
    // it aborts with "detected recursive initialization" if the value it
    // reads back is the owner it stored.  Returning -1 for every syscall
    // made every guard's owner -1, so the second thread to touch a guarded
    // function-local static looked like a recursive initializer and the
    // guest aborted (EXIT=134, SIGABRT) instead of waiting on the guard's
    // condition variable.
    //
    // The guest calls this through syscall@plt, and the win32 build does not
    // register the variadic fakesyscall (LIBC_SHIM_DEFINE_VARIADIC is 0 for
    // _WIN32 && __x86_64__), so this function is the guest's whole syscall()
    // surface.
    switch (number) {
        case 186:  // SYS_gettid
            return static_cast<int64_t>(GetCurrentThreadId());
        case 39:   // SYS_getpid
            return static_cast<int64_t>(GetCurrentProcessId());
        case 318:  // SYS_getrandom (x86_64)
        case 384:  // SYS_getrandom (aarch64)
            // ARGENT 2026-12-03: the guest's libc asks the kernel for random
            // bytes with getrandom(2).  Answering it here keeps the guest's
            // own getentropy() off the /dev/urandom fallback, which aborts
            // when the device cannot be opened.
            {
                void* buffer = reinterpret_cast<void*>(static_cast<uintptr_t>(a1));
                size_t length = static_cast<size_t>(a2);
                if (length == 0) return 0;
                int written = dev_random::fill_random(buffer, length);
                if (written < 0) {
                    errno = EIO;
                    return -1;
                }
                return written;
            }
        case guest_futex::kNrFutex: {
            // VOLTA2: the guest's futex.  The census runs either way; the
            // implementation is opt-in (MCPELAUNCHER_FUTEX=1), so the default
            // behaviour is still ENOSYS below.
            const void* caller = SHIM_FUTEX_CALLER();
            if (guest_futex::implement_enabled()) {
                return guest_futex::dispatch(a1, a2, a3, a4, a5, caller);
            }
            guest_futex::count(a2, caller);
            break;
        }
        default:
            break;
    }
    errno = guest_errno::from_host(ENOSYS);
    return -1;
}
SHIM_SYSV int api_pause() {
    Sleep(INFINITE);
    return -1;
}
SHIM_SYSV void api___assert2(const char* file, int line, const char* function, const char* expression) {
    fprintf(stderr, "[shim] FATAL: assertion %s failed at %s:%d (%s)\n",
            expression ? expression : "?", file ? file : "?", line, function ? function : "?");
    fflush(stderr);
    OutputDebugStringA("MCEngine assert");
    api_abort();
}
SHIM_SYSV int api___register_atfork(void*, void*, void*, void*) { return 0; }

struct BionicMallinfo {
    int32_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost;
};
SHIM_SYSV BionicMallinfo api_mallinfo() {
    BionicMallinfo info {};
    return info;
}
SHIM_SYSV const char* api_setlocale(int, const char*) { return "C.UTF-8"; }

// ------------------------------------------------------------------- wchar
// Bionic wchar_t is 32-bit; Windows is 16-bit. These run over uint32 code
// units, never over the CRT wide-string functions.
SHIM_SYSV size_t api_wcslen(const uint32_t* s) {
    if (!s) return 0;
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}
SHIM_SYSV uint32_t* api_wmemchr(const uint32_t* s, uint32_t c, size_t n) {
    if (!s) return nullptr;
    for (size_t i = 0; i < n; ++i) if (s[i] == c) return const_cast<uint32_t*>(s + i);
    return nullptr;
}
SHIM_SYSV uint32_t* api_wmemcpy(uint32_t* d, const uint32_t* s, size_t n) {
    return static_cast<uint32_t*>(memcpy(d, s, n * 4));
}
SHIM_SYSV int api_wmemcmp(const uint32_t* s1, const uint32_t* s2, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (s1[i] != s2[i]) return s1[i] < s2[i] ? -1 : 1;
    }
    return 0;
}
SHIM_SYSV uint32_t* api_wmemset(uint32_t* d, uint32_t c, size_t n) {
    for (size_t i = 0; i < n; ++i) d[i] = c;
    return d;
}
SHIM_SYSV int api_iswspace(uint32_t c) {
    return (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f' ||
            (c >= 0x2000 && c <= 0x200a) || c == 0x3000) ? 1 : 0;
}
SHIM_SYSV int api_iswalpha(uint32_t c) {
    return ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= 0x00c0 && c <= 0x1fff)) ? 1 : 0;
}
SHIM_SYSV uint32_t api_towlower(uint32_t c) {
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}
SHIM_SYSV uint32_t api_towupper(uint32_t c) {
    return (c >= 'a' && c <= 'z') ? c - 32 : c;
}

size_t utf8_encode(uint32_t code, char* out) {
    if (code < 0x80) { out[0] = (char)code; return 1; }
    if (code < 0x800) { out[0] = (char)(0xC0 | (code >> 6)); out[1] = (char)(0x80 | (code & 0x3F)); return 2; }
    if (code < 0x10000) { out[0] = (char)(0xE0 | (code >> 12)); out[1] = (char)(0x80 | ((code >> 6) & 0x3F)); out[2] = (char)(0x80 | (code & 0x3F)); return 3; }
    out[0] = (char)(0xF0 | (code >> 18)); out[1] = (char)(0x80 | ((code >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((code >> 6) & 0x3F)); out[3] = (char)(0x80 | (code & 0x3F));
    return 4;
}

SHIM_SYSV size_t api_wcsrtombs(char* destination, const uint32_t** source, size_t length, void*) {
    if (!source || !*source) return 0;
    size_t total = 0;
    const uint32_t* p = *source;
    char scratch[4];
    for (; *p; ++p) {
        size_t used = utf8_encode(*p, scratch);
        if (destination) {
            if (total + used > length) return (size_t)-1;
            memcpy(destination + total, scratch, used);
        }
        total += used;
    }
    if (destination) {
        if (total + 1 > length) return (size_t)-1;
        destination[total] = '\0';
        *source = nullptr;
    }
    return total;
}

// -------------------------------------------------------------- sockets aid
SHIM_SYSV const char* api_gai_strerror(int) { return "getaddrinfo failed"; }

// bionic msghdr (x86_64): name ptr, namelen, pad, iov ptr, iovlen, control ptr,
// controllen, flags.  bionic cmsghdr: size_t len, int level, int type.  Next
// header is aligned to size_t (8 on x86_64).  The layouts are shared with the
// recvmsg() implementation in net.cpp (see guest_msg_abi.h).
using BionicMsghdr = GuestMsghdr;
using BionicCmsghdr = GuestCmsghdr;

SHIM_SYSV BionicCmsghdr* api___cmsg_nxthdr(BionicMsghdr* message, BionicCmsghdr* header) {
    if (!message || !header) return nullptr;
    if (header->length < sizeof(BionicCmsghdr)) return nullptr;
    size_t aligned = (header->length + sizeof(size_t) - 1) & ~(sizeof(size_t) - 1);
    auto* next = reinterpret_cast<BionicCmsghdr*>(reinterpret_cast<char*>(header) + aligned);
    char* control = static_cast<char*>(message->control);
    char* end = control + message->control_length;
    if (reinterpret_cast<char*>(next) + sizeof(BionicCmsghdr) > end) return nullptr;
    if (reinterpret_cast<char*>(next) + ((next->length + sizeof(size_t) - 1) & ~(sizeof(size_t) - 1)) > end) return nullptr;
    return next;
}

// ------------------------------------------------------------- ctype table
// glibc-compatible per-character flag byte: 0x01 upper, 0x02 lower, 0x04
// digit, 0x08 space, 0x10 punct, 0x20 control, 0x40 hex. Index 0 is EOF.
struct CtypeTable {
    unsigned char value[257];
    CtypeTable() {
        memset(value, 0, sizeof(value));
        for (int c = 0; c < 256; ++c) {
            unsigned char flags = 0;
            if (c >= 'A' && c <= 'Z') flags |= 0x01 | 0x40;      // upper, hex
            else if (c >= 'a' && c <= 'z') flags |= 0x02 | 0x40; // lower, hex
            else if (c >= '0' && c <= '9') flags |= 0x04 | 0x40; // digit, hex
            if (c == ' ' || (c >= 0x09 && c <= 0x0d)) flags |= 0x08; // space
            else if (c < 0x20 || c == 0x7f) flags |= 0x20;       // control
            if (flags == 0 && c > 0x20 && c < 0x7f) flags |= 0x10; // punct
            value[c + 1] = flags;
        }
    }
};
CtypeTable g_ctype_table;

} // namespace

// Host-side entry for core/client: route libdl through the ported linker.
void set_libc_dl_hooks(void* dlopen, void* dlsym, void* dlclose, void* dlerror,
                       void* dl_iterate_phdr) {
    set_libdl_hooks(dlopen, dlsym, dlclose, dlerror, dl_iterate_phdr);
}

void add_misc_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        // allocator (aligned variants only; malloc/free stay in runtime.cpp)
        {"memalign", (void*)api_memalign},
        {"posix_memalign", (void*)api_posix_memalign},
        {"malloc_usable_size", (void*)api_malloc_usable_size},
        // string
        {"memchr", (void*)api_memchr}, {"strdup", (void*)api_strdup},
        // bionic abort messaging
        {"android_set_abort_message", (void*)api_android_set_abort_message},
        {"openlog", (void*)api_openlog},
        {"closelog", (void*)api_closelog},
        {"syslog", (void*)api_syslog},
        {"strnlen", (void*)api_strnlen}, {"strncat", (void*)api_strncat},
        {"strcasecmp", (void*)api_strcasecmp}, {"strncasecmp", (void*)api_strncasecmp},
        {"strcspn", (void*)api_strcspn}, {"strspn", (void*)api_strspn},
        {"strpbrk", (void*)api_strpbrk}, {"strlcpy", (void*)api_strlcpy},
        {"strerror_r", (void*)api_strerror_r}, {"strerror", (void*)api_strerror},
        // stdlib
        {"atoi", (void*)api_atoi}, {"atol", (void*)api_atol}, {"atoll", (void*)api_atoll},
        {"atof", (void*)api_atof},
        {"strtod", (void*)api_strtod}, {"strtof", (void*)api_strtof},
        {"strtol", (void*)api_strtol}, {"strtoll", (void*)api_strtoll},
        {"strtoul", (void*)api_strtoul}, {"strtoull", (void*)api_strtoull},
        {"strtold", (void*)api_strtold},
        {"abort", (void*)api_abort},
        {"qsort", (void*)api_qsort}, {"bsearch", (void*)api_bsearch},
        {"atexit", (void*)api_atexit},
        {"__cxa_atexit", (void*)api___cxa_atexit},
        {"__cxa_finalize", (void*)api___cxa_finalize},
        {"__cxa_thread_atexit", (void*)api___cxa_thread_atexit},
        {"__cxa_thread_atexit_impl", (void*)api___cxa_thread_atexit},
        {"ldiv", (void*)api_ldiv}, {"lldiv", (void*)api_lldiv},
        {"setenv", (void*)api_setenv}, {"unsetenv", (void*)api_unsetenv},
        {"getenv", (void*)api_getenv},
        // The CRT's own environ-pointer slot: the guest loads its environ
        // value from here, so it always sees the live array (see the comment
        // at the top of this file).
        {"environ", (void*)__p__environ()},
        {"rand", (void*)api_rand}, {"srand", (void*)api_srand},
        // time
        {"gmtime", (void*)api_gmtime}, {"gmtime_r", (void*)api_gmtime_r},
        {"localtime", (void*)api_localtime}, {"localtime_r", (void*)api_localtime_r},
        {"mktime", (void*)api_mktime}, {"strftime", (void*)api_strftime},
        {"clock", (void*)api_clock}, {"difftime", (void*)api_difftime},
        {"usleep", (void*)api_usleep}, {"tzset", (void*)api_tzset},
        {"strptime", (void*)api_strptime},
        // file io
        {"access", (void*)api_access}, {"chdir", (void*)api_chdir},
        {"getcwd", (void*)api_getcwd}, {"chmod", (void*)api_chmod},
        {"rename", (void*)api_rename}, {"rmdir", (void*)api_rmdir},
        {"ftruncate", (void*)api_ftruncate}, {"isatty", (void*)api_isatty},
        {"pipe", (void*)api_pipe}, {"getpagesize", (void*)api_getpagesize},
        {"utime", (void*)api_utime},
        // sched
        {"getrusage", (void*)api_getrusage}, {"sched_yield", (void*)api_sched_yield},
        {"sched_get_priority_max", (void*)api_sched_get_priority_max},
        {"sched_get_priority_min", (void*)api_sched_get_priority_min},
        {"sched_setaffinity", (void*)api_sched_setaffinity},
        {"sched_getaffinity", (void*)api_sched_getaffinity},
        {"setpriority", (void*)api_setpriority},
        {"_exit", (void*)api__exit}, {"exit", (void*)api_exit},
        {"prctl", (void*)api_prctl},
        // signals
        {"sigemptyset", (void*)api_sigemptyset}, {"sigaddset", (void*)api_sigaddset},
        {"sigfillset", (void*)api_sigfillset}, {"sigaction", (void*)api_sigaction},
        {"sigprocmask", (void*)api_sigprocmask}, {"signal", (void*)api_signal},
        {"raise", (void*)api_raise},
        // sysprop
        {"__system_property_get", (void*)api_system_property_get},
        // libdl
        {"dlopen", (void*)api_dlopen}, {"dlsym", (void*)api_dlsym},
        {"dlclose", (void*)api_dlclose}, {"dlerror", (void*)api_dlerror},
        {"dl_iterate_phdr", (void*)api_dl_iterate_phdr},
        // misc
        {"arc4random_buf", (void*)api_arc4random_buf},
        {"getentropy", (void*)api_getentropy}, {"getauxval", (void*)api_getauxval},
        {"gethostname", (void*)api_gethostname}, {"getrlimit", (void*)api_getrlimit},
        {"uname", (void*)api_uname}, {"ioctl", (void*)api_ioctl},
        {"syscall", (void*)api_syscall}, {"pause", (void*)api_pause},
        {"__assert2", (void*)api___assert2},
        {"__register_atfork", (void*)api___register_atfork},
        {"mallinfo", (void*)api_mallinfo}, {"setlocale", (void*)api_setlocale},
        // wchar (bionic 32-bit wchar_t)
        {"wcslen", (void*)api_wcslen}, {"wmemchr", (void*)api_wmemchr},
        {"wmemcpy", (void*)api_wmemcpy}, {"wmemcmp", (void*)api_wmemcmp},
        {"wmemset", (void*)api_wmemset},
        {"iswspace", (void*)api_iswspace}, {"iswalpha", (void*)api_iswalpha},
        {"towlower", (void*)api_towlower}, {"towupper", (void*)api_towupper},
        {"wcsrtombs", (void*)api_wcsrtombs},
        // sockets aid
        {"gai_strerror", (void*)api_gai_strerror},
        {"__cmsg_nxthdr", (void*)api___cmsg_nxthdr},
        // data symbols
        {"_ctype_", (void*)g_ctype_table.value},
    });
}

} // namespace shim::win32

#pragma once

// ARGENT 2026-12-02: opt-in caller trace for the guest's I/O wait APIs.
//
// The guest reaches the shim through its PLT stub, which jumps into the
// native shim function, so the return address that the shim sees is the
// guest's own address (the instruction right after the guest's
// "call poll@plt").  Capturing it names the guest call site, which is what
// identifies a spinning guest loop.
//
// The address has to be taken by the shim function itself: a helper's
// _ReturnAddress() would report the helper's caller, i.e. an address inside
// the shim, so the address is passed in as an argument.
//
//   MCPELAUNCHER_SPIN_TRACE=1
//     [spin-trace] api=poll tid=1234 caller=0x25ce1a8c1a5 calls=1 fds=1 sockets=0
//     [spin-trace] api=poll tid=1234 caller=0x25ce1a8c1a5 calls=10000 ...
//
// The first line per (caller, thread) names the call site, the periodic lines
// give the call rate.  Off by default: with the variable unset the helper
// costs one static bool test.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>
#include <windows.h>

#if defined(_MSC_VER)
#include <intrin.h>
#define SHIM_CALLER_ADDRESS() _ReturnAddress()
#else
#define SHIM_CALLER_ADDRESS() __builtin_return_address(0)
#endif

namespace shim::win32 {

// True when the opt-in caller trace is on.  The shim uses it to decide
// whether it may spend an extra probe on the first descriptor of a set.
inline bool spin_trace_enabled() {
    static const bool on = [] {
        const char* value = getenv("MCPELAUNCHER_SPIN_TRACE");
        return value && *value && strcmp(value, "0") != 0;
    }();
    return on;
}

// Per (call site, thread) counters.  The map is shared by spin_trace_caller()
// and spin_trace_empty() so that the empty-set count belongs to the same call
// site as the call rate.
struct SpinTraceStat {
    unsigned long calls = 0;
    ULONGLONG started = 0;
    // ARGENT 2026-12-02: how often this call site got an *empty* set back.  A
    // guest that waits for a pipe which never becomes readable may treat the
    // empty set as end-of-stream and quit (peer VOLTA2's clean-exit
    // hypothesis), so the count and the time of the last empty set are the
    // evidence for that.
    unsigned long empty = 0;
    ULONGLONG last_empty = 0;
};

inline std::mutex& spin_trace_mutex() {
    static std::mutex* m = new std::mutex();
    return *m;
}

inline std::map<std::pair<const void*, unsigned long>, SpinTraceStat>& spin_trace_stats() {
    static std::map<std::pair<const void*, unsigned long>, SpinTraceStat>* m =
        new std::map<std::pair<const void*, unsigned long>, SpinTraceStat>();
    return *m;
}

// fd0/fd0_kind/fd0_avail describe the first descriptor of the set:
//   fd0_kind: 0 = other, 1 = socket, 2 = pipe, 3 = invalid
//   fd0_avail: bytes waiting in the pipe, -1 when the descriptor is not a pipe
inline void spin_trace_caller(const char* api, const void* caller,
                              unsigned long fds, unsigned long sockets,
                              int fd0 = -1, int fd0_kind = -1, long fd0_avail = -1) {
    if(!spin_trace_enabled())
        return;
    const unsigned long tid = GetCurrentThreadId();
    std::lock_guard<std::mutex> lock(spin_trace_mutex());
    SpinTraceStat& stat = spin_trace_stats()[std::make_pair(caller, tid)];
    if(stat.started == 0)
        stat.started = GetTickCount64();
    ++stat.calls;
    const unsigned long count = stat.calls;
    // The first few calls name the call site, the periodic ones give the
    // rate - a throttled arm shows up as a small rate here.
    if(count <= 3 || (count % 1000) == 0) {
        ULONGLONG elapsed = GetTickCount64() - stat.started;
        double rate = elapsed ? (double)count * 1000.0 / (double)elapsed : 0.0;
        const char* kind = "none";
        switch (fd0_kind) {
        case 0: kind = "other"; break;
        case 1: kind = "socket"; break;
        case 2: kind = "pipe"; break;
        case 3: kind = "invalid"; break;
        default: break;
        }
        std::fprintf(stderr,
                     "[spin-trace] api=%s tid=%lu caller=0x%llx calls=%lu fds=%lu sockets=%lu "
                     "fd0=%d fd0_kind=%s fd0_avail=%ld "
                     "elapsed_ms=%llu rate=%.1f/s\n",
                     api, tid, (unsigned long long)(uintptr_t)caller, count, fds, sockets,
                     fd0, kind, fd0_avail,
                     (unsigned long long)elapsed, rate);
        std::fflush(stderr);
    }
}

// ARGENT 2026-12-02: a wait that returned an *empty* set.
//
// The legacy shim never returns an empty set (every non-socket descriptor is
// reported as ready), so this only fires in the honest-readiness arm - and
// then it is the evidence for the guest's clean exit: a guest that waits for
// a pipe which never becomes readable may read the empty set as
// end-of-stream and quit.
//
// The line is printed for the first few empty sets of a call site and then
// every 1000th, so a spinning guest cannot flood the log.
inline void spin_trace_empty(const char* api, const void* caller, int timeout_ms) {
    if(!spin_trace_enabled())
        return;
    std::lock_guard<std::mutex> lock(spin_trace_mutex());
    SpinTraceStat& stat = spin_trace_stats()[std::make_pair(caller, GetCurrentThreadId())];
    const unsigned long count = ++stat.empty;
    stat.last_empty = GetTickCount64();
    if(count <= 5 || (count % 1000) == 0) {
        std::fprintf(stderr,
                     "[spin-trace] api=%s tid=%lu caller=0x%llx EMPTY sets=%lu "
                     "calls=%lu timeout_ms=%d at_ms=%llu\n",
                     api, GetCurrentThreadId(),
                     (unsigned long long)(uintptr_t)caller, count, stat.calls, timeout_ms,
                     (unsigned long long)stat.last_empty);
        std::fflush(stderr);
    }
}

} // namespace shim::win32

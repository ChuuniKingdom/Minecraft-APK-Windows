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

// fd0/fd0_kind/fd0_avail describe the first descriptor of the set:
//   fd0_kind: 0 = other, 1 = socket, 2 = pipe, 3 = invalid
//   fd0_avail: bytes waiting in the pipe, -1 when the descriptor is not a pipe
inline void spin_trace_caller(const char* api, const void* caller,
                              unsigned long fds, unsigned long sockets,
                              int fd0 = -1, int fd0_kind = -1, long fd0_avail = -1) {
    if(!spin_trace_enabled())
        return;
    struct Stat {
        unsigned long calls = 0;
        ULONGLONG started = 0;
    };
    static std::mutex mutex;
    static std::map<std::pair<const void*, unsigned long>, Stat> stats;
    const unsigned long tid = GetCurrentThreadId();
    std::lock_guard<std::mutex> lock(mutex);
    Stat& stat = stats[std::make_pair(caller, tid)];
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

} // namespace shim::win32

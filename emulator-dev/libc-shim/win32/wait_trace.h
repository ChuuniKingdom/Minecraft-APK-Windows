#pragma once

// VOLTA2: opt-in diagnostic for the 39% loading-stall investigation (ARGENT/9c
// request). When MCPELAUNCHER_WAIT_TRACE=1 is set, every blocking shim API
// reports any single call that held the thread for more than two seconds:
//
//   [wait-trace] api=<name> tid=<id> dur=<seconds>s
//
// The timer wraps the whole API call (validation included), so chunked waits
// (sleep/poll/epoll splitting a long timeout into Sleep(100) slices) report
// their total, not per-chunk. When the variable is unset the timer reads one
// static bool per call and does nothing else, so default runs are unaffected.
// The wrapped APIs are exactly the wait exits that re-publish the FS base
// (see guest_tcb.h), so a guest thread parked for seconds at a time shows up
// here together with the shim API it is parked in.
#include <cstdio>
#include <cstdlib>
#include <windows.h>

namespace shim::win32 {

// The guest names its threads through pthread_setname_np; api_setname_np
// records the name here so diagnostics can report the guest's own thread
// name next to the Windows tid.
inline constexpr size_t kWaitTraceNameLen = 64;

inline char* wait_trace_name_buf() {
    static thread_local char buf[kWaitTraceNameLen] = {0};
    return buf;
}

// Records the guest's thread name (PR_SET_NAME, pthread_setname_np) for
// the wait-trace report. The name lives in guest memory, so the copy is
// bounded and guarded by VirtualQuery: an unreadable name is dropped
// instead of faulting the client.
// True for the protections that can be read without raising an access
// violation. Guard and no-access pages are never read.
inline bool wait_trace_readable(DWORD protect) {
    switch (protect & 0xff) {
        case PAGE_READONLY:
        case PAGE_READWRITE:
        case PAGE_WRITECOPY:
        case PAGE_EXECUTE_READ:
        case PAGE_EXECUTE_READWRITE:
        case PAGE_EXECUTE_WRITECOPY:
            return true;
        default:
            return false;
    }
}

inline void capture_wait_trace_name(const char* guest_name) {
    if (!guest_name) return;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(guest_name, &mbi, sizeof(mbi))) return;
    if (mbi.State != MEM_COMMIT) return;
    if (!wait_trace_readable(mbi.Protect)) return;
    const char* region_end =
        static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    if (guest_name >= region_end) return;
    char* buf = wait_trace_name_buf();
    size_t i = 0;
    for (; i + 1 < kWaitTraceNameLen; ++i) {
        // The bounds check comes before the read: the name is never read
        // past the end of the mapped region.
        if (guest_name + i >= region_end) break;
        const char c = guest_name[i];
        if (c == '\0') break;
        buf[i] = c;
    }
    buf[i] = '\0';
}

class wait_trace {
public:
    explicit wait_trace(const char* api) : api_(api) {
        if (!enabled()) return;
        QueryPerformanceCounter(&start_);
    }

    ~wait_trace() {
        if (!enabled()) return;
        LARGE_INTEGER end;
        LARGE_INTEGER frequency;
        QueryPerformanceCounter(&end);
        QueryPerformanceFrequency(&frequency);
        const double seconds =
            static_cast<double>(end.QuadPart - start_.QuadPart) /
            static_cast<double>(frequency.QuadPart);
        if (seconds < kReportSeconds) return;
        std::fprintf(stderr, "[wait-trace] api=%s tid=%lu name=%s dur=%.3fs\n",
                     api_, GetCurrentThreadId(), wait_trace_name_buf(), seconds);
        std::fflush(stderr);
    }

    wait_trace(const wait_trace&) = delete;
    wait_trace& operator=(const wait_trace&) = delete;

private:
    static bool enabled() {
        static const bool on = [] {
            const char* value = std::getenv("MCPELAUNCHER_WAIT_TRACE");
            return value && *value && *value != '0';
        }();
        return on;
    }

    static constexpr double kReportSeconds = 2.0;
    const char* api_;
    LARGE_INTEGER start_{};
};

} // namespace shim::win32

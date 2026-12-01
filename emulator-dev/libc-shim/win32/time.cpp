#include <libc_shim.h>
#include "abi.h"
#include "guest_tcb.h"
#include "wait_trace.h"

#include <cerrno>
#include <cstdint>
#include <time.h>
#include <windows.h>

namespace shim::win32 {
namespace {

struct guest_timespec {
    int64_t sec;
    int64_t nsec;
};

struct guest_timeval {
    int64_t sec;
    int64_t usec;
};

LARGE_INTEGER qpc_frequency() {
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    return frequency;
}

int64_t unix_epoch_seconds_from_filetime(int64_t filetime_100ns) {
    // FILETIME epoch is 1601-01-01; Unix epoch is 1970-01-01.
    constexpr int64_t epoch_difference_100ns = 116444736000000000LL;
    return (filetime_100ns - epoch_difference_100ns) / 10000000LL;
}

SHIM_SYSV int api_clock_gettime(int clock, guest_timespec* output) {
    if (!output) {
        errno = EFAULT;
        return -1;
    }
    if (clock == 1 || clock == 7) { // MONOTONIC or BOOTTIME
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        LARGE_INTEGER frequency = qpc_frequency();
        output->sec = now.QuadPart / frequency.QuadPart;
        output->nsec = ((now.QuadPart % frequency.QuadPart) * 1000000000LL) / frequency.QuadPart;
        return 0;
    }
    if (clock == 0) { // REALTIME
        FILETIME filetime;
        GetSystemTimePreciseAsFileTime(&filetime);
        int64_t combined = (static_cast<int64_t>(filetime.dwHighDateTime) << 32) | filetime.dwLowDateTime;
        int64_t hundred_ns = combined - 116444736000000000LL;
        output->sec = hundred_ns / 10000000LL;
        output->nsec = (hundred_ns % 10000000LL) * 100LL;
        return 0;
    }
    errno = EINVAL;
    return -1;
}

SHIM_SYSV int api_clock_getres(int clock, guest_timespec* output) {
    if (!output) {
        errno = EFAULT;
        return -1;
    }
    if (clock == 1 || clock == 7) {
        LARGE_INTEGER frequency = qpc_frequency();
        output->sec = 0;
        output->nsec = (1000000000LL + frequency.QuadPart - 1) / frequency.QuadPart;
        return 0;
    }
    if (clock == 0) {
        output->sec = 0;
        output->nsec = 1000; // GetSystemTimePreciseAsFileTime is well below 1 us.
        return 0;
    }
    errno = EINVAL;
    return -1;
}

SHIM_SYSV int api_nanosleep(const guest_timespec* request, guest_timespec* remainder) {
    wait_trace wt("nanosleep");
    if (!request || request->sec < 0 || request->nsec < 0 || request->nsec >= 1000000000LL) {
        errno = EINVAL;
        return -1;
    }
    int64_t total_ns = request->sec * 1000000000LL + request->nsec;
    DWORD milliseconds = static_cast<DWORD>((total_ns + 999999LL) / 1000000LL);
    Sleep(milliseconds == 0 ? 1 : milliseconds);
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    if (remainder) {
        remainder->sec = 0;
        remainder->nsec = 0;
    }
    return 0;
}

SHIM_SYSV int api_gettimeofday(guest_timeval* output, void*) {
    if (!output) return 0; // Android's syscall permits a NULL timeval.
    FILETIME filetime;
    GetSystemTimePreciseAsFileTime(&filetime);
    int64_t combined = (static_cast<int64_t>(filetime.dwHighDateTime) << 32) | filetime.dwLowDateTime;
    int64_t hundred_ns = combined - 116444736000000000LL;
    output->sec = hundred_ns / 10000000LL;
    output->usec = (hundred_ns % 10000000LL) / 10LL;
    return 0;
}

SHIM_SYSV int64_t api_time(int64_t* output) {
    FILETIME filetime;
    GetSystemTimePreciseAsFileTime(&filetime);
    int64_t combined = (static_cast<int64_t>(filetime.dwHighDateTime) << 32) | filetime.dwLowDateTime;
    int64_t now = unix_epoch_seconds_from_filetime(combined);
    if (output) *output = now;
    return now;
}

} // namespace

void add_time_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"clock_gettime", (void*)api_clock_gettime},
        {"clock_getres", (void*)api_clock_getres},
        {"nanosleep", (void*)api_nanosleep},
        {"gettimeofday", (void*)api_gettimeofday},
        {"time", (void*)api_time},
    });
}

} // namespace shim::win32

#pragma once

// VOLTA2 2026-12-02: a census of the guest's own syscall() calls.
//
// The guest reaches the shim's api_syscall() through its PLT stub, so every
// syscall(2) the guest makes lands in one function.  That function answers
// gettid and getpid and returns ENOSYS for everything else, so the census
// answers two questions the team keeps running into:
//
//   * does the guest's syscall path reach the shim at all (the plumbing
//     check - gettid has to show up), and
//   * which Linux syscalls does the guest ask for that this port does not
//     implement (every one of those is a failed call in the guest).
//
//   MCPELAUNCHER_SYSCALL_CENSUS=1
//     [syscall-census] calls=2000 gettid=1200 unknown=800 top: 186=1200 202=40 9=12 ...
//
// Off by default: with the variable unset the census is one static bool test
// per syscall.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace shim::win32::syscall_census {

inline bool enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_SYSCALL_CENSUS");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

inline std::mutex& mutex() {
    static std::mutex* m = new std::mutex();
    return *m;
}

struct State {
    unsigned long long calls = 0;
    unsigned long long answered = 0;
    unsigned long long unknown = 0;
    std::map<long, unsigned long long> per_number;
};

inline State& state() {
    static State* s = new State();
    return *s;
}

// The numbers the shim answers itself.  Everything else is a failed call.
inline bool is_answered(long number) {
    return number == 186 /* gettid */ || number == 39 /* getpid */;
}

// Linux syscall names for the numbers the census has seen often enough to be
// worth naming.  Unknown numbers are printed as the raw number.
inline const char* name(long number) {
    switch (number) {
        case 0: return "read";
        case 1: return "write";
        case 2: return "open";
        case 3: return "close";
        case 5: return "fstat";
        case 9: return "mmap";
        case 10: return "mprotect";
        case 11: return "munmap";
        case 12: return "brk";
        case 13: return "rt_sigaction";
        case 14: return "rt_sigprocmask";
        case 16: return "ioctl";
        case 20: return "writev";
        case 21: return "access";
        case 39: return "getpid";
        case 56: return "clone";
        case 57: return "fork";
        case 59: return "execve";
        case 60: return "exit";
        case 61: return "wait4";
        case 62: return "kill";
        case 63: return "uname";
        case 72: return "fcntl";
        case 79: return "getcwd";
        case 80: return "chdir";
        case 83: return "mkdir";
        case 87: return "unlink";
        case 89: return "readlink";
        case 96: return "gettimeofday";
        case 97: return "getrlimit";
        case 98: return "getrusage";
        case 99: return "sysinfo";
        case 131: return "sigaltstack";
        case 137: return "statfs";
        case 138: return "fstatfs";
        case 158: return "arch_prctl";
        case 186: return "gettid";
        case 202: return "futex";
        case 218: return "set_tid_address";
        case 228: return "clock_gettime";
        case 229: return "clock_getres";
        case 231: return "exit_group";
        case 257: return "openat";
        case 262: return "newfstatat";
        case 270: return "pselect6";
        case 271: return "ppoll";
        case 281: return "epoll_pwait";
        case 285: return "fallocate";
        case 302: return "prlimit64";
        case 318: return "getrandom";
        case 334: return "rseq";
        case 435: return "clone3";
        default: return nullptr;
    }
}

inline void note(long number) {
    if (!enabled()) return;
    std::lock_guard<std::mutex> lock(mutex());
    State& s = state();
    ++s.calls;
    if (is_answered(number)) {
        ++s.answered;
    } else {
        ++s.unknown;
    }
    ++s.per_number[number];
    // The first few distinct numbers name what the guest asks for, the
    // periodic lines give the rate and the standing mix.
    if (s.per_number.size() <= 12 || (s.calls % 2000) == 0) {
        char top[512];
        size_t used = 0;
        // The busiest numbers first.
        std::map<long, unsigned long long> sorted = s.per_number;
        for (const auto& entry : sorted) {
            const char* label = name(entry.first);
            char item[64];
            if (label) {
                std::snprintf(item, sizeof(item), "%s=%llu", label, entry.second);
            } else {
                std::snprintf(item, sizeof(item), "%ld=%llu", entry.first, entry.second);
            }
            const size_t len = std::strlen(item);
            if (used + len + 2 >= sizeof(top)) break;
            if (used) {
                top[used++] = ' ';
                top[used] = '\0';
            }
            std::memcpy(top + used, item, len);
            used += len;
            top[used] = '\0';
        }
        std::fprintf(stderr,
                     "[syscall-census] calls=%llu answered=%llu unknown=%llu distinct=%zu top: %s\n",
                     s.calls, s.answered, s.unknown, s.per_number.size(), top);
        std::fflush(stderr);
    }
}

} // namespace shim::win32::syscall_census

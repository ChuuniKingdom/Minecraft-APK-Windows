#pragma once

// VOLTA2 2026-12-02: the guest's futex surface.
//
// The guest imports `syscall` (libminecraftpe.so and libc++_shared.so both
// list it as an undefined symbol) and calls it with __NR_futex (202) for its
// own thread synchronisation: absl's Mutex / ConditionVariable use the futex
// directly on Linux and Android instead of going through pthread, and the
// port's own pthread emulation is not in that path.
//
// api_syscall() only answers gettid (186) and getpid (39); every other
// number - futex included - returned -ENOSYS.  A guest futex wait therefore
// never blocked: the guest's own lock loop kept running instead of sleeping,
// and the caller could not tell a real wake-up from a failed syscall.
//
// Two switches, both off by default:
//
//   MCPELAUNCHER_FUTEX_TRACE=1   count the futex calls (opt-in diagnostic)
//   MCPELAUNCHER_FUTEX=1         answer the futex ops instead of ENOSYS
//
// With both unset the behaviour is exactly what it was: the call fails with
// ENOSYS.  The census is what tells us whether the guest uses this path at
// all; the implementation is what a "wait" would have to do for the guest's
// locks to behave like Linux locks.
//
// The futex ops that matter for a mutex/condvar user are the wait and the
// wake (with the PRIVATE flag, and the BITSET variants).  REQUEUE is
// approximated by a plain wake on the first address: the guest's threads are
// not re-queued onto a second futex, they are woken and re-check their own
// state word, which is what the Linux protocol asks them to do anyway.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <windows.h>

#if defined(_MSC_VER)
#include <intrin.h>
#define SHIM_FUTEX_CALLER() _ReturnAddress()
#else
#define SHIM_FUTEX_CALLER() __builtin_return_address(0)
#endif

namespace shim::win32::guest_futex {

// Linux futex op codes (x86_64).
inline constexpr long long kNrFutex = 202;
inline constexpr int kFutexWait = 0;
inline constexpr int kFutexWake = 1;
inline constexpr int kFutexRequeue = 3;
inline constexpr int kFutexCmpRequeue = 4;
inline constexpr int kFutexWaitBitset = 9;
inline constexpr int kFutexWakeBitset = 10;
inline constexpr int kFutexPrivateFlag = 128;
inline constexpr int kFutexClockRealtime = 256;

// Linux errno numbers, in the guest's numbering.  The host's numbering
// differs from ETIMEDOUT on (110 vs 138), so the numbers are spelled out.
inline constexpr int kGuestEagain = 11;
inline constexpr int kGuestEinval = 22;
inline constexpr int kGuestEnosys = 38;
inline constexpr int kGuestEtimedout = 110;

inline bool trace_enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_FUTEX_TRACE");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

inline bool implement_enabled() {
    static const bool on = [] {
        const char* value = std::getenv("MCPELAUNCHER_FUTEX");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return on;
}

// The base op, with the PRIVATE flag and the clock flag removed.
inline int base_op(long long op) {
    return static_cast<int>(op & 0x7f);
}

inline const char* op_name(long long op) {
    switch (base_op(op)) {
        case kFutexWait: return (op & kFutexPrivateFlag) ? "wait_private" : "wait";
        case kFutexWake: return (op & kFutexPrivateFlag) ? "wake_private" : "wake";
        case kFutexWaitBitset: return (op & kFutexPrivateFlag) ? "wait_bitset_private" : "wait_bitset";
        case kFutexWakeBitset: return (op & kFutexPrivateFlag) ? "wake_bitset_private" : "wake_bitset";
        case kFutexRequeue: return "requeue";
        case kFutexCmpRequeue: return "cmp_requeue";
        default: return "other";
    }
}

// --- the census -----------------------------------------------------------

struct Census {
    std::atomic<unsigned long long> calls{0};
    std::atomic<unsigned long long> waits{0};
    std::atomic<unsigned long long> wakes{0};
    std::atomic<unsigned long long> other{0};
    std::atomic<unsigned long long> per_op[16]{};
};

inline Census& census() {
    static Census* c = new Census();
    return *c;
}

// Counts one futex call.  The caller address is the guest's own call site
// (the shim function is entered through the guest's PLT stub), so it names
// the guest code that uses the futex.
inline void count(long long op, const void* caller) {
    if (!trace_enabled()) return;
    Census& c = census();
    const unsigned long long total = ++c.calls;
    const int base = base_op(op);
    if (base == kFutexWait || base == kFutexWaitBitset) {
        ++c.waits;
    } else if (base == kFutexWake || base == kFutexWakeBitset) {
        ++c.wakes;
    } else {
        ++c.other;
    }
    if (base >= 0 && base < 16) ++c.per_op[base];
    if (total <= 5 || (total % 1000) == 0) {
        std::fprintf(stderr,
                     "[futex-trace] calls=%llu waits=%llu wakes=%llu other=%llu op=%s "
                     "tid=%lu caller=0x%llx\n",
                     total, c.waits.load(), c.wakes.load(), c.other.load(), op_name(op),
                     GetCurrentThreadId(), (unsigned long long)(uintptr_t)caller);
        std::fflush(stderr);
    }
}

// --- the implementation ---------------------------------------------------

struct AddrState {
    std::mutex mutex;
    std::condition_variable cv;
    // Bumped by every wake, so a waiter can tell a wake from a spurious
    // wake-up of the host's condition variable.
    uint64_t generation = 0;
    int waiters = 0;
    // Wakes that have not been claimed by a waiter yet.  A wake hands out
    // `count` tokens, so exactly the number of threads Linux would wake
    // leave the wait.
    int wake_tokens = 0;
};

inline std::mutex& map_mutex() {
    static std::mutex* m = new std::mutex();
    return *m;
}

inline std::unordered_map<void*, std::shared_ptr<AddrState>>& states() {
    static std::unordered_map<void*, std::shared_ptr<AddrState>>* m =
        new std::unordered_map<void*, std::shared_ptr<AddrState>>();
    return *m;
}

// The guest's memory is the host's memory in this port, but the address may
// still be stale or unmapped, so it is checked before it is read.
inline bool guest_readable(const void* address, size_t length) {
    if (!address) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(address, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const uintptr_t start = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
    const uintptr_t end = start + mbi.RegionSize;
    const uintptr_t addr = reinterpret_cast<uintptr_t>(address);
    if (addr < start || addr + length > end) return false;
    switch (mbi.Protect & 0xff) {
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

inline std::shared_ptr<AddrState> state_for(void* uaddr) {
    std::lock_guard<std::mutex> lock(map_mutex());
    auto& map = states();
    auto it = map.find(uaddr);
    if (it != map.end()) return it->second;
    if (map.size() >= 16384) {
        // The game does not use that many futex addresses; if it ever does,
        // the oldest entries are dropped.  A waiter keeps its state alive
        // through its shared_ptr, so dropping an entry cannot crash it.
        std::fprintf(stderr, "[futex-trace] address table full (%zu), dropping the oldest\n",
                     map.size());
        map.clear();
    }
    auto state = std::make_shared<AddrState>();
    map.emplace(uaddr, state);
    return state;
}

// A wake for an address nobody waits on creates no state: that keeps the
// table small and keeps the wake count honest.
inline std::shared_ptr<AddrState> find_state(void* uaddr) {
    std::lock_guard<std::mutex> lock(map_mutex());
    auto& map = states();
    auto it = map.find(uaddr);
    if (it == map.end()) return nullptr;
    return it->second;
}

// Nanoseconds left until the guest's absolute timeout.  The guest's clock is
// CLOCK_REALTIME for FUTEX_WAIT and for a FUTEX_WAIT_BITSET that carries the
// FUTEX_CLOCK_REALTIME flag, and CLOCK_MONOTONIC otherwise.
inline long long remaining_ns(const struct timespec* timeout, bool realtime) {
    long long now_ns = 0;
    if (realtime) {
        now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     std::chrono::system_clock::now().time_since_epoch())
                     .count();
    } else {
        now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                     std::chrono::steady_clock::now().time_since_epoch())
                     .count();
    }
    const long long target = static_cast<long long>(timeout->tv_sec) * 1000000000LL +
                             static_cast<long long>(timeout->tv_nsec);
    return target - now_ns;
}

inline int do_wait(void* uaddr, long long op, int32_t value,
                   const struct timespec* timeout) {
    if (!guest_readable(uaddr, sizeof(int32_t))) return -kGuestEinval;
    const bool realtime = (op & kFutexClockRealtime) != 0 || base_op(op) == kFutexWait;
    auto state = state_for(uaddr);
    std::unique_lock<std::mutex> lock(state->mutex);
    ++state->waiters;
    int result = 0;
    for (;;) {
        // The value is re-read under the lock on every round: the waker
        // changes the state word before it wakes, so a wake that arrives
        // between the check and the sleep is not lost.
        const int32_t current = *reinterpret_cast<const int32_t*>(uaddr);
        if (current != value) {
            result = 0;
            break;
        }
        const uint64_t generation = state->generation;
        if (timeout) {
            const long long remaining = remaining_ns(timeout, realtime);
            if (remaining <= 0) {
                result = -kGuestEtimedout;
                break;
            }
            const bool woke = state->cv.wait_for(
                lock, std::chrono::nanoseconds(remaining),
                [&] { return state->generation != generation; });
            if (!woke) {
                result = -kGuestEtimedout;
                break;
            }
        } else {
            state->cv.wait(lock, [&] { return state->generation != generation; });
        }
        if (state->wake_tokens > 0) {
            --state->wake_tokens;
            result = 0;
            break;
        }
        // The wake was meant for another waiter: sleep again.
    }
    --state->waiters;
    return result;
}

inline int do_wake(void* uaddr, long long op, int32_t count) {
    (void)op;
    auto state = find_state(uaddr);
    if (!state) return 0;
    int woken = 0;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->waiters > 0 && count > 0) {
            woken = count < state->waiters ? count : state->waiters;
            state->wake_tokens += woken;
        }
        ++state->generation;
    }
    state->cv.notify_all();
    return woken;
}

// The futex call, as the guest's syscall(202, ...) reaches it.
//
//   uaddr  - the futex word
//   op     - the futex operation
//   value  - the expected value (wait) or the number of waiters (wake)
//   timeout- an absolute timespec, or null
//   uaddr2 - the second address (requeue), unused
inline int64_t dispatch(long long uaddr, long long op, long long value,
                         long long timeout, long long uaddr2, const void* caller) {
    (void)uaddr2;
    count(op, caller);
    const int base = base_op(op);
    switch (base) {
        case kFutexWait:
        case kFutexWaitBitset: {
            const struct timespec* ts = reinterpret_cast<const struct timespec*>(timeout);
            if (timeout && !guest_readable(ts, sizeof(*ts))) return -kGuestEinval;
            return do_wait(reinterpret_cast<void*>(uaddr), op,
                           static_cast<int32_t>(value), ts);
        }
        case kFutexWake:
        case kFutexWakeBitset:
            return do_wake(reinterpret_cast<void*>(uaddr), op,
                           static_cast<int32_t>(value));
        case kFutexRequeue:
        case kFutexCmpRequeue:
            // Approximated: the waiters are woken instead of being moved to
            // the second address.
            return do_wake(reinterpret_cast<void*>(uaddr), op,
                           static_cast<int32_t>(value));
        default:
            return -kGuestEnosys;
    }
}

} // namespace shim::win32::guest_futex

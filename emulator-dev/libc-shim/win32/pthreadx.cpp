// GAMMA (Stage 4): pthread/sem additions beyond the Stage 2 basics.
// Layouts follow bionic x86_64: pthread_attr_t 40B, pthread_condattr_t 4B,
// sigset_t 32B (unsigned long __bits[4]), timespec 16B (long = 8B).
#include "abi.h"
#include "bionic-internal.h"
#include "errno_shim.h"
#include "guest_tcb.h"
#include "wait_trace.h"
#include "sync_table.h"

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <time.h>
#include <windows.h>

namespace shim::win32 {
namespace {

// Diagnostics for the thread/stack/mutex investigation. Enabled with the
// environment variable T5D9A_TRACE=1.
bool trace_enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("T5D9A_TRACE");
        return value && *value && *value != '0';
    }();
    return enabled;
}

// bionic pthread_attr_t (x86_64): flags, stack_base, stack_size, guard_size,
// sched_policy, padding.
struct bionic_attr {
    uint32_t flags;
    uint32_t pad0;
    void* stack_base;
    uint64_t stack_size;
    uint64_t guard_size;
    int32_t sched_policy;
    int32_t pad1;
};
static_assert(sizeof(bionic_attr) == 40, "bionic pthread_attr_t must be 40 bytes");

constexpr uint32_t kAttrDetached = 0x00000001; // bionic PTHREAD_ATTR_FLAG_DETACHED
constexpr uint64_t kDefaultStackSize = 8388608; // bionic 64-bit default: 8 MB
constexpr uint64_t kDefaultGuardSize = 4096;

struct bionic_condattr {
    int32_t value; // bit 0: clock is CLOCK_MONOTONIC
};
static_assert(sizeof(bionic_condattr) == 4, "bionic pthread_condattr_t is 4 bytes");

// bionic sigset_t: unsigned long __bits[4] (32 bytes on LP64).
struct bionic_sigset {
    uint64_t bits[4];
};

struct bionic_timespec {
    int64_t tv_sec;  // bionic long
    int64_t tv_nsec; // bionic long
};

struct bionic_sem {
    void* handle;
    int64_t reserved[4];
};

SHIM_SYSV int api_attr_init(bionic_attr* attr) {
    if (!attr) return EINVAL;
    attr->flags = 0;
    attr->pad0 = 0;
    attr->stack_base = nullptr;
    attr->stack_size = kDefaultStackSize;
    attr->guard_size = kDefaultGuardSize;
    attr->sched_policy = 0; // SCHED_OTHER / SCHED_NORMAL
    attr->pad1 = 0;
    return 0;
}

SHIM_SYSV int api_attr_destroy(bionic_attr*) { return 0; }

SHIM_SYSV int api_attr_setdetachstate(bionic_attr* attr, int state) {
    if (!attr) return EINVAL;
    // bionic: PTHREAD_CREATE_JOINABLE = 0, PTHREAD_CREATE_DETACHED = 1.
    if (state == 1) attr->flags |= kAttrDetached;
    else if (state == 0) attr->flags &= ~kAttrDetached;
    else return EINVAL;
    return 0;
}

SHIM_SYSV int api_attr_setstacksize(bionic_attr* attr, uint64_t size) {
    if (!attr || size < 16384) return EINVAL;
    attr->stack_size = size;
    return 0;
}

SHIM_SYSV int api_attr_getstack(bionic_attr* attr, void** base, uint64_t* size) {
    if (!attr || !base || !size) return EINVAL;
    *base = attr->stack_base;
    *size = attr->stack_size;
    return 0;
}

SHIM_SYSV int api_attr_setschedparam(bionic_attr* attr, const void* param) {
    // bionic stores sched_policy; the game only checks success. Accept.
    (void)attr; (void)param;
    return 0;
}

SHIM_SYSV int api_condattr_init(bionic_condattr* attr) {
    if (!attr) return EINVAL;
    attr->value = 0; // CLOCK_REALTIME
    return 0;
}
SHIM_SYSV int api_condattr_destroy(bionic_condattr*) { return 0; }

SHIM_SYSV int api_condattr_setclock(bionic_condattr* attr, int64_t clock_id) {
    if (!attr) return EINVAL;
    // bionic accepts CLOCK_REALTIME (0) and CLOCK_MONOTONIC (1).
    if (clock_id == 1) attr->value |= 1;
    else if (clock_id == 0) attr->value &= ~1;
    else return EINVAL;
    return 0;
}

// The host condition variable comes from the side table in sync_table.h. It
// used to be read out of the guest object at offset 8 and trusted without a
// check, which handed the Windows debug heap's uninitialised fill
// (0xBAADF00D) to libwinpthread.
SHIM_SYSV int api_cond_timedwait(internal::bionic_cond* cond, internal::bionic_mutex* mutex,
                                 const bionic_timespec* abstime) {
    wait_trace wt("cond_timedwait");
    if (!cond || !mutex) return EINVAL;
    auto* host_cond = internal::get_cond(cond);
    auto* host_mutex = internal::get_mutex(mutex);
    if (!host_cond || !host_mutex) return ENOMEM;
    timespec host_ts {};
    if (abstime) {
        // winpthreads pthread_cond_timedwait wants an absolute CLOCK_REALTIME
        // timespec (time_t 8B + long 4B). bionic long tv_sec is already unix
        // seconds, so only nsec needs narrowing.
        host_ts.tv_sec = static_cast<time_t>(abstime->tv_sec);
        host_ts.tv_nsec = static_cast<long>(abstime->tv_nsec);
    } else {
        // Null abstime (some callers): wait "forever" — year 3000.
        host_ts.tv_sec = (time_t)32503680000;
    }
    if (trace_enabled()) {
        timespec real_now {}, mono_now {};
        clock_gettime(CLOCK_REALTIME, &real_now);
        clock_gettime(CLOCK_MONOTONIC, &mono_now);
        std::fprintf(stderr,
                     "[T5d9a] cond_timedwait cond=%p abstime=%lld.%09lld "
                     "realnow=%lld.%09lld monotonicnow=%lld.%09lld\n",
                     static_cast<void*>(cond),
                     static_cast<long long>(abstime ? abstime->tv_sec : 0),
                     static_cast<long long>(abstime ? abstime->tv_nsec : 0),
                     static_cast<long long>(real_now.tv_sec),
                     static_cast<long long>(real_now.tv_nsec),
                     static_cast<long long>(mono_now.tv_sec),
                     static_cast<long long>(mono_now.tv_nsec));
    }
    int result = pthread_cond_timedwait(host_cond, host_mutex, &host_ts);
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    if (result != 0) {
        // The host reports Windows errno numbers, the guest expects Linux
        // ones. The guest's libc++ compares the result against ETIMEDOUT
        // (110 on Linux, 138 on Windows) and throws when it does not match,
        // so an ordinary timeout used to abort the game with
        // "condition_variable timed_wait failed: timed out".
        result = guest_errno::from_host(result);
        // errno is the guest's errno (see api_errno), so it has to carry the
        // guest's number as well.
        errno = result;
    }
    if (trace_enabled()) {
        std::fprintf(stderr, "[T5d9a] cond_timedwait -> %d (errno=%d)\n", result, errno);
    }
    return result;
}

SHIM_SYSV int api_sem_timedwait(bionic_sem* sem, const bionic_timespec* abstime) {
    wait_trace wt("sem_timedwait");
    if (!sem || !sem->handle) { errno = EINVAL; return -1; }
    DWORD timeout_ms = INFINITE;
    if (abstime) {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        int64_t now_100ns = (static_cast<int64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        int64_t now_ms = (now_100ns - 116444736000000000LL) / 10000; // unix ms
        int64_t target_ms = abstime->tv_sec * 1000 + abstime->tv_nsec / 1000000;
        int64_t delta = target_ms - now_ms;
        if (delta <= 0) {
            errno = guest_errno::from_host(ETIMEDOUT);
            return -1;
        }
        timeout_ms = delta > 0x7fffffff ? 0x7fffffff : static_cast<DWORD>(delta);
    }
    for (;;) {
        DWORD result = WaitForSingleObject(static_cast<HANDLE>(sem->handle), timeout_ms);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result == WAIT_OBJECT_0) return 0;
        if (result == WAIT_TIMEOUT) { errno = guest_errno::from_host(ETIMEDOUT); return -1; }
        if (result != WAIT_ABANDONED) { errno = EINVAL; return -1; }
    }
}

SHIM_SYSV int api_getattr_np(uintptr_t thread, bionic_attr* attr) {
    if (!attr) return ENOMEM;
    api_attr_init(attr);
    // The current thread's stack can be measured; other threads get defaults.
    if (thread == static_cast<uintptr_t>(pthread_self())) {
        MEMORY_BASIC_INFORMATION mbi;
        ULONG_PTR local = reinterpret_cast<ULONG_PTR>(&mbi);
        if (VirtualQuery(reinterpret_cast<LPCVOID>(local), &mbi, sizeof(mbi))) {
            attr->stack_base = mbi.AllocationBase;
            attr->stack_size = local - reinterpret_cast<ULONG_PTR>(mbi.AllocationBase);
        }
    }
    return 0;
}

SHIM_SYSV int api_getschedparam(uintptr_t, int* policy, void*) {
    if (policy) *policy = 0; // SCHED_NORMAL
    return 0;
}
SHIM_SYSV int api_setschedparam(uintptr_t, int, const void*) { return 0; }

SHIM_SYSV int api_gettid_np(uintptr_t thread) {
    // winpthreads exposes the native handle; games mostly ask for their own.
    if (thread == static_cast<uintptr_t>(pthread_self())) {
        return GetCurrentThreadId();
    }
    HANDLE handle = pthread_gethandle(static_cast<pthread_t>(thread));
    DWORD tid = GetThreadId(handle);
    return tid ? static_cast<int>(tid) : GetCurrentThreadId();
}

SHIM_SYSV int api_kill(uintptr_t, int signal) {
    // Only signal 0 (existence probe) has defined meaning here.
    (void)signal;
    return 0;
}

SHIM_SYSV int api_setname_np(uintptr_t, const char* name) {
    // Windows thread names are cosmetic; skip SetThreadDescription. The
    // name is still recorded for the wait-trace diagnostic
    // (wait_trace.h), which reports the guest's own thread name next to
    // the Windows tid.
    if (name && *name) {
        capture_wait_trace_name(name);
    }
    return 0;
}

SHIM_SYSV int api_sigmask(int how, const bionic_sigset* set, bionic_sigset* oldset) {
    // Signals are recorded-and-ignored (see misc.cpp); track the mask shallowly.
    static thread_local bionic_sigset t_mask {};
    if (oldset) *oldset = t_mask;
    if (set) {
        switch (how) {
            case 0: // SIG_BLOCK
                for (int i = 0; i < 4; ++i) t_mask.bits[i] |= set->bits[i];
                break;
            case 1: // SIG_SETMASK
                t_mask = *set;
                break;
            case 2: // SIG_UNBLOCK
                for (int i = 0; i < 4; ++i) t_mask.bits[i] &= ~set->bits[i];
                break;
            default:
                return EINVAL;
        }
    }
    return 0;
}

// ALPHA (Stage 5): pthread_mutexattr_gettype.
//
// pthread_mutexattr_init / _destroy / _settype live in threads.cpp (SIGMA):
// bionic's pthread_mutexattr_t is a single `long` (see
// android_bionic/libc/include/bits/pthread_types.h) whose low four bits hold
// the mutex type, so the attribute blob is eight bytes wide and NOT the
// { int __align; unsigned int __attr; } pair that older shim code assumed.
// add_pthread_extra_symbols() runs after add_thread_symbols() and the libc
// symbol table keeps the last entry per name, so re-registering the three
// functions here would shadow the correct ones. Only gettype - which the
// threads.cpp block does not provide - is implemented here, and it reads the
// very same layout the threads.cpp settype writes.
SHIM_SYSV int api_mutexattr_gettype(void* attr, int* type) {
    if (!attr || !type) {
        errno = EINVAL;
        return EINVAL;
    }
    // MUTEXATTR_TYPE_MASK is 0x000f in bionic.
    const long value = *static_cast<const long*>(attr);
    const int masked = static_cast<int>(value & 0xf);
    // bionic rejects anything outside [PTHREAD_MUTEX_NORMAL,
    // PTHREAD_MUTEX_ERRORCHECK].
    if (masked < 0 || masked > 2) {
        errno = EINVAL;
        return EINVAL;
    }
    *type = masked;
    return 0;
}

} // namespace

void add_pthread_extra_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"pthread_attr_init", (void*)api_attr_init},
        {"pthread_attr_destroy", (void*)api_attr_destroy},
        {"pthread_attr_setdetachstate", (void*)api_attr_setdetachstate},
        {"pthread_attr_setstacksize", (void*)api_attr_setstacksize},
        {"pthread_attr_getstack", (void*)api_attr_getstack},
        {"pthread_attr_setschedparam", (void*)api_attr_setschedparam},
        {"pthread_condattr_init", (void*)api_condattr_init},
        {"pthread_condattr_destroy", (void*)api_condattr_destroy},
        {"pthread_condattr_setclock", (void*)api_condattr_setclock},
        {"pthread_cond_timedwait", (void*)api_cond_timedwait},
        {"pthread_getattr_np", (void*)api_getattr_np},
        {"pthread_getschedparam", (void*)api_getschedparam},
        {"pthread_setschedparam", (void*)api_setschedparam},
        {"pthread_gettid_np", (void*)api_gettid_np},
        {"pthread_kill", (void*)api_kill},
        {"pthread_setname_np", (void*)api_setname_np},
        {"pthread_sigmask", (void*)api_sigmask},
        // ALPHA (Stage 5): closure gap, see the block comment above.
        // init/destroy/settype are registered by threads.cpp; only gettype is
        // added here so the correct bionic `long` layout is not shadowed.
        {"pthread_mutexattr_gettype", (void*)api_mutexattr_gettype},
        {"sem_timedwait", (void*)api_sem_timedwait},
    });
}

} // namespace shim::win32

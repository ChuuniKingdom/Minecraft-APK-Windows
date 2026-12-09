#include <libc_shim.h>
#include "abi.h"
#include "bionic-internal.h"
#include "errno_shim.h"
#include "guest_tcb.h"
#include "wait_trace.h"

#include <atomic>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <new>
#include <pthread.h>
#include <unordered_map>
#include <windows.h>
#include <winternl.h>

namespace shim::win32 {

// Diagnostics for the thread/stack/mutex investigation. Enabled with the
// environment variable T5D9A_TRACE=1.
static bool trace_enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("T5D9A_TRACE");
        return value && *value && *value != '0';
    }();
    return enabled;
}

namespace internal {
namespace {

// Bionic's pthread_mutex_t (bionic/libc/include/bits/pthread_types.h) is
// forty bytes with four byte alignment, and bionic's internal mutex struct
// (bionic/libc/bionic/pthread_mutex.cpp) overlays it as
//
//   uint16_t state;       // +0x00
//   uint16_t __pad;       // +0x02
//   atomic_int owner_tid; // +0x04
//   char __reserved[28];  // +0x08
//
// The type of the mutex lives in bits 14..15 of the state word.
//
// The shim used to keep the host mutex inside the guest mutex, at the first
// pointer aligned offset after the state word -- offset +0x04 for a four byte
// aligned guest mutex, which is exactly bionic's owner_tid. Those bytes
// belong to the guest: bionic's pthread_mutex_destroy() stores 0xffffffff
// into owner_tid to make the mutex unusable, and the priority inheritance
// code uses the same word for the owning thread. Once the guest overwrote
// it, the shim handed the garbage to the host's pthread_mutex_lock(), which
// dereferenced it and killed the process (the observed fault address was
// 0xffffffffffffffff).
//
// The host mutex therefore lives in a side table keyed by the guest mutex
// address. The shim never stores its own bookkeeping inside the guest mutex,
// so the two sides can not corrupt each other.

int guest_mutex_type(const bionic_mutex* mutex) {
    return (mutex->data[0] >> kMutexTypeShift) & kMutexTypeMask;
}

// A guest mutex whose state word is 0xffff was destroyed by the guest;
// bionic refuses to use it afterwards.
bool guest_mutex_destroyed(const bionic_mutex* mutex) {
    return (mutex->data[0] & 0xffff) == 0xffff;
}

pthread_mutex_t* create_host_mutex(int type) {
    auto* created = static_cast<pthread_mutex_t*>(std::malloc(sizeof(pthread_mutex_t)));
    if (!created) return nullptr;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    if (type == kMutexTypeRecursive) {
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    } else if (type == kMutexTypeErrorcheck) {
        pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    }
    if (pthread_mutex_init(created, &attr) != 0) {
        pthread_mutexattr_destroy(&attr);
        std::free(created);
        return nullptr;
    }
    pthread_mutexattr_destroy(&attr);
    return created;
}

struct MutexEntry {
    pthread_mutex_t* host = nullptr;
    int type = kMutexTypeNormal;
};

class MutexTable {
public:
    static MutexTable& get() {
        static MutexTable table;
        return table;
    }

    pthread_mutex_t* find(const bionic_mutex* mutex) {
        std::lock_guard<std::mutex> lock(guard_);
        auto it = entries_.find(reinterpret_cast<uintptr_t>(mutex));
        return it == entries_.end() ? nullptr : it->second.host;
    }

    // Inserts the host mutex if the guest mutex has none yet. Returns false
    // when another thread won the race; the caller then destroys its own
    // host mutex.
    bool insert_if_absent(bionic_mutex* mutex, pthread_mutex_t* host, int type) {
        std::lock_guard<std::mutex> lock(guard_);
        auto result = entries_.emplace(reinterpret_cast<uintptr_t>(mutex),
                                       MutexEntry{host, type});
        return result.second;
    }

    // Replaces the host mutex of an already known guest mutex.
    //
    // The guest may re-initialise a mutex that another thread still holds.
    // Destroying the old host mutex in that case would leave the other
    // thread with a dangling handle, and its next unlock would corrupt the
    // heap. A busy host mutex is therefore retired instead of destroyed -
    // the same rule release_mutex() follows. The new host mutex is installed
    // either way, because the guest's pthread_mutex_init() means "this mutex
    // is fresh now".
    //
    // Returns true when the old host mutex was busy and had to be retired.
    bool replace(bionic_mutex* mutex, pthread_mutex_t* host, int type) {
        std::lock_guard<std::mutex> lock(guard_);
        auto it = entries_.find(reinterpret_cast<uintptr_t>(mutex));
        if (it == entries_.end()) {
            entries_.emplace(reinterpret_cast<uintptr_t>(mutex), MutexEntry{host, type});
            return false;
        }
        pthread_mutex_t* old = it->second.host;
        it->second = MutexEntry{host, type};
        if (!old) return false;
        if (pthread_mutex_trylock(old) != 0) {
            // Busy: retire instead of destroy (see above).
            return true;
        }
        pthread_mutex_unlock(old);
        pthread_mutex_destroy(old);
        std::free(old);
        return false;
    }

    // Removes the guest mutex and hands its host mutex to the caller.
    pthread_mutex_t* erase(bionic_mutex* mutex) {
        std::lock_guard<std::mutex> lock(guard_);
        auto it = entries_.find(reinterpret_cast<uintptr_t>(mutex));
        if (it == entries_.end()) return nullptr;
        pthread_mutex_t* host = it->second.host;
        entries_.erase(it);
        return host;
    }

private:
    std::mutex guard_;
    std::unordered_map<uintptr_t, MutexEntry> entries_;
};

} // namespace

pthread_mutex_t* get_mutex(bionic_mutex* mutex) {
    if (!mutex) return nullptr;
    if (auto* found = MutexTable::get().find(mutex)) return found;
    if (guest_mutex_destroyed(mutex)) return nullptr;
    const int type = guest_mutex_type(mutex);
    auto* created = create_host_mutex(type);
    if (!created) return nullptr;
    if (!MutexTable::get().insert_if_absent(mutex, created, type)) {
        // Another thread created the host mutex first.
        pthread_mutex_destroy(created);
        std::free(created);
        return MutexTable::get().find(mutex);
    }
    if (trace_enabled()) {
        std::fprintf(stderr,
                     "[T5d9a] mutex_create guest=%p type=%d host=%p data0=0x%08x\n",
                     static_cast<void*>(mutex), type, static_cast<void*>(created),
                     static_cast<unsigned>(mutex->data[0]));
    }
    return created;
}

void reset_mutex(bionic_mutex* mutex, int type) {
    auto* created = create_host_mutex(type);
    if (!created) return;
    // The guest re-initialised a mutex that another thread may still hold.
    // The old host mutex is then retired instead of destroyed (see
    // MutexTable::replace); the guest still gets a fresh, usable mutex.
    const bool retired_busy = MutexTable::get().replace(mutex, created, type);
    if (trace_enabled()) {
        std::fprintf(stderr, "[T5d9a] mutex_reset guest=%p type=%d host=%p%s\n",
                     static_cast<void*>(mutex), type, static_cast<void*>(created),
                     retired_busy ? " (old host mutex retired: busy)" : "");
    }
}

int release_mutex(bionic_mutex* mutex) {
    pthread_mutex_t* host = MutexTable::get().erase(mutex);
    if (!host) return 0;
    // The guest may destroy a mutex that another thread still holds. The host
    // mutex must not be destroyed in that case: freeing it would leave the
    // other thread with a dangling handle, and its next unlock would corrupt
    // the heap (the symptom is a crash inside libwin48's
    // pthread_mutex_lock). A busy mutex is retired instead of destroyed, and
    // the caller is told that the mutex was busy, like POSIX asks for.
    if (pthread_mutex_trylock(host) != 0) {
        if (trace_enabled()) {
            std::fprintf(stderr, "[T5d9a] mutex_release_busy guest=%p host=%p (retired)\n",
                         static_cast<void*>(mutex), static_cast<void*>(host));
        }
        return EBUSY;
    }
    pthread_mutex_unlock(host);
    if (trace_enabled()) {
        std::fprintf(stderr, "[T5d9a] mutex_release guest=%p host=%p\n",
                     static_cast<void*>(mutex), static_cast<void*>(host));
    }
    int result = pthread_mutex_destroy(host);
    std::free(host);
    return result;
}

} // namespace internal

using internal::bionic_mutex;
using internal::get_mutex;
using internal::release_mutex;
using internal::reset_mutex;

namespace {

using bionic_pthread_t = uintptr_t;
using guest_start_routine = void* (SHIM_SYSV*)(void*);

struct bionic_sem {
    void* handle;
    int64_t reserved[4];
};
static_assert(sizeof(bionic_sem) == 40, "Android x86_64 sem_t ABI changed");

struct thread_start {
    guest_start_routine routine;
    void* argument;
    // The size of the stack the thread was created with, in bytes. The shim
    // knows it exactly, and the stack guarantee is derived from it (#10).
    uint32_t stack_size;
};

// Android x86_64 exposes pthread_mutexattr_t as an eight-byte long. The
// mutex type occupies its low four bits; do not substitute MinGW's attr type.
struct bionic_mutexattr {
    uint64_t value;
};
static_assert(sizeof(bionic_mutexattr) == 8, "bionic pthread_mutexattr_t ABI changed");

// bionic's pthread_attr_t (bionic/libc/include/bits/pthread_types.h):
//
//   uint32_t flags;        // +0x00
//   void*    stack_base;   // +0x08
//   size_t   stack_size;   // +0x10
//   size_t   guard_size;   // +0x18
//   int32_t  sched_policy; // +0x20
//   int32_t  sched_priority;// +0x24
//   char     reserved[16]; // +0x28
struct bionic_pthread_attr {
    uint32_t flags;
    void* stack_base;
    size_t stack_size;
    size_t guard_size;
    int32_t sched_policy;
    int32_t sched_priority;
    char reserved[16];
};
static_assert(sizeof(bionic_pthread_attr) == 56, "bionic pthread_attr_t ABI changed");
static_assert(offsetof(bionic_pthread_attr, stack_size) == 0x10,
              "bionic pthread_attr_t layout changed");

// The host's default thread stack is 1 MiB (CreateThread with a zero stack
// size). The guest's engine uses deep call chains with large frames and
// overflows it: the crash was a `call` pushing its return address below the
// guard page of the thread's stack. Android gives its 64-bit main thread
// 8 MiB, so that is the floor for guest threads as well.
constexpr size_t kGuestStackFloor = 8u << 20;
// A guest request is clamped here, so a broken one cannot ask for an absurd
// reservation.
constexpr size_t kGuestStackLimit = 64u << 20;

// The guest's own stack request is honoured when it is larger than the
// floor; the guest's stack_base is not usable as a host thread stack (the
// ported mmap does not make guest memory executable), so only the size is
// taken over.
size_t choose_stack_size(const void* attr) {
    size_t requested = 0;
    if (attr) {
        const auto* guest = static_cast<const bionic_pthread_attr*>(attr);
        requested = guest->stack_size;
    }
    size_t size = kGuestStackFloor;
    if (requested > size) size = requested;
    if (size > kGuestStackLimit) size = kGuestStackLimit;
    return size;
}

// Diagnostics for the thread/stack investigation. The trace switch itself
// lives above, next to the mutex diagnostics.
//
// The x64 TEB prefix holds StackBase (the high end of the stack) at +0x08 and
// StackLimit (the low end) at +0x10; mingw's _TEB is a stub without them.
struct TebPrefix {
    void* exception_list;
    void* stack_base;
    void* stack_limit;
};

void trace_thread(const char* what, size_t requested, size_t chosen) {
    if (!trace_enabled()) return;
    const auto* teb = reinterpret_cast<const TebPrefix*>(NtCurrentTeb());
    std::fprintf(stderr,
                 "[T5d9a] %s tid=%lu requested=%zu chosen=%zu stack_base=%p "
                 "stack_limit=%p\n",
                 what, static_cast<unsigned long>(GetCurrentThreadId()), requested, chosen,
                 teb->stack_base, teb->stack_limit);
}

// Prints once when the module is loaded, so a missing trace can be told apart
// from a disabled one.
struct ThreadsTraceBootstrap {
    ThreadsTraceBootstrap() {
        if (!trace_enabled()) return;
        const auto* teb = reinterpret_cast<const TebPrefix*>(NtCurrentTeb());
        std::fprintf(stderr, "[T5d9a] shim threads module loaded, main tid=%lu stack_base=%p\n",
                     static_cast<unsigned long>(GetCurrentThreadId()), teb->stack_base);
    }
};
ThreadsTraceBootstrap g_threads_trace_bootstrap;

// winpthreads enters this function with Win64 ABI. It then deliberately enters
// the guest's routine with SysV ABI; passing the guest pointer directly to
// pthread_create would call it with the wrong register assignment.
void* thread_entry(void* raw) {
    thread_start start = *static_cast<thread_start*>(raw);
    delete static_cast<thread_start*>(raw);
    // T5d9a/IRIS 2026-11-30: give this thread a committed stack overflow
    // area.
    //
    // Windows commits a stack page only when the guard page just below it is
    // touched, so a guest frame that steps over the guard page leaves the
    // stack pointer in a reserved-but-uncommitted page. The kernel builds the
    // exception record on that thread's own stack, so such a fault is never
    // delivered and the process dies silently. SetThreadStackGuarantee keeps
    // an extra committed region below the stack for that record. It does not
    // change the stack's size; it only makes the overflow area usable, which
    // is what turns the silent death into a deliverable fault that the shim's
    // vectored handler can repair.
    //
    // The guest's constructor chain needs about 224 KiB (measured by IRIS);
    // 1 MiB leaves comfortable headroom.
    //
    // The request goes through the shim's helper so that it is scaled down
    // when the thread's reserved stack is too small to accept it, and so that
    // it can never shrink a guarantee that was already granted to this thread.
    //
    // The size asked for is derived from the thread's own reserved stack
    // (issue #10): the usable descent is min(guarantee, reserve - guarantee),
    // which is maximised at reserve / 2. The shim created this thread's stack
    // itself, so it records the reserve here and the derivation does not have
    // to guess it. On the default 8 MiB guest stack this asks for 4 MiB
    // instead of the old fixed 1 MiB.
    guest_tcb::set_stack_reserve(start.stack_size);
    guest_tcb::ensure_stack_guarantee(guest_tcb::target_stack_guarantee());
    // The guest thread needs its own bionic TCB: wrfsbase only affects the
    // thread that executes it, so it has to be published from inside the new
    // thread, before any guest code runs on it.
    guest_tcb::install_for_current_thread();
    trace_thread("thread_start", 0, 0);
    return start.routine(start.argument);
}

SHIM_SYSV int api_pthread_create(bionic_pthread_t* thread, const void* attr,
                                 guest_start_routine routine, void* argument) {
    size_t requested = 0;
    if (attr) {
        const auto* guest = static_cast<const bionic_pthread_attr*>(attr);
        requested = guest->stack_size;
    }
    const size_t chosen = choose_stack_size(attr);
    auto* start = new (std::nothrow) thread_start{routine, argument, static_cast<uint32_t>(chosen)};
    if (!start) return ENOMEM;
    pthread_attr_t host_attr;
    pthread_attr_init(&host_attr);
    pthread_attr_setstacksize(&host_attr, chosen);
    int result = ::pthread_create(reinterpret_cast<pthread_t*>(thread), &host_attr,
                                  thread_entry, start);
    pthread_attr_destroy(&host_attr);
    if (result) delete start;
    trace_thread(result ? "pthread_create_failed" : "pthread_create", requested, chosen);
    return result;
}

SHIM_SYSV int api_pthread_join(bionic_pthread_t thread, void** result) {
    wait_trace wt("pthread_join");
    int rc = ::pthread_join(static_cast<pthread_t>(thread), result);
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    return rc;
}

SHIM_SYSV int api_pthread_detach(bionic_pthread_t thread) {
    return ::pthread_detach(static_cast<pthread_t>(thread));
}

// ARGENT (2026-12-09, issue #47): game 1.26.70.3 imports pthread_exit as a
// strong undefined symbol; without a registration dlopen of
// libminecraftpe.so fails. The shim's thread layer is winpthreads (see
// api_pthread_create), so the call forwards to its pthread_exit, which ends
// the calling thread at the OS level after running TSD destructors; the
// value stays retrievable through api_pthread_join.
SHIM_SYSV void api_pthread_exit(void* value) {
    ::pthread_exit(value);
}

SHIM_SYSV bionic_pthread_t api_pthread_self() {
    return static_cast<bionic_pthread_t>(::pthread_self());
}

SHIM_SYSV int api_pthread_equal(bionic_pthread_t a, bionic_pthread_t b) {
    return ::pthread_equal(static_cast<pthread_t>(a), static_cast<pthread_t>(b));
}

SHIM_SYSV int api_mutexattr_init(bionic_mutexattr* attr) {
    if (!attr) return EINVAL;
    attr->value = 0; // PTHREAD_MUTEX_NORMAL
    return 0;
}

SHIM_SYSV int api_mutexattr_destroy(bionic_mutexattr*) {
    return 0;
}

SHIM_SYSV int api_mutexattr_settype(bionic_mutexattr* attr, int type) {
    if (!attr || type < 0 || type > 2) return EINVAL;
    attr->value = (attr->value & ~uint64_t(0xf)) | static_cast<uint32_t>(type);
    return 0;
}

SHIM_SYSV int api_mutex_init(bionic_mutex* mutex, const bionic_mutexattr* attr) {
    if (!mutex) return EINVAL;
    int type = internal::kMutexTypeNormal;
    if (attr) {
        // Bionic keeps the mutex type in the low four bits of the attribute
        // (MUTEXATTR_TYPE_MASK) and encodes 0/1/2 for normal/recursive/
        // errorcheck, the same order the host uses.
        type = static_cast<int>(attr->value & 0xf);
        if (type > internal::kMutexTypeErrorcheck) return EINVAL;
    }
    // Bionic stores the type in bits 14..15 of the mutex' state word and
    // zeroes the rest of the mutex. Only the state word is written here: the
    // remaining bytes belong to bionic's own bookkeeping and the shim has no
    // business touching them.
    mutex->data[0] = static_cast<int32_t>(type) << internal::kMutexTypeShift;
    reset_mutex(mutex, type);
    return 0;
}

SHIM_SYSV int api_mutex_destroy(bionic_mutex* mutex) {
    if (!mutex) return EINVAL;
    // Bionic marks a destroyed mutex by storing 0xffff into the state word,
    // which makes any later use of it fail instead of silently working.
    mutex->data[0] = 0xffff;
    return release_mutex(mutex);
}

SHIM_SYSV int api_mutex_lock(bionic_mutex* mutex) {
    auto* host = get_mutex(mutex);
    // The host reports Windows errno numbers, the guest expects Linux ones.
    return host ? guest_errno::from_host(pthread_mutex_lock(host)) : EINVAL;
}

SHIM_SYSV int api_mutex_trylock(bionic_mutex* mutex) {
    auto* host = get_mutex(mutex);
    return host ? guest_errno::from_host(pthread_mutex_trylock(host)) : EINVAL;
}

SHIM_SYSV int api_mutex_unlock(bionic_mutex* mutex) {
    auto* host = get_mutex(mutex);
    return host ? guest_errno::from_host(pthread_mutex_unlock(host)) : EINVAL;
}

SHIM_SYSV int api_sem_init(bionic_sem* sem, int shared, unsigned value) {
    if (shared) {
        errno = guest_errno::from_host(ENOSYS);
        return -1;
    }
    HANDLE handle = CreateSemaphoreW(nullptr, static_cast<LONG>(value), LONG_MAX, nullptr);
    if (!handle) {
        errno = ENOMEM;
        return -1;
    }
    sem->handle = handle;
    return 0;
}

SHIM_SYSV int api_sem_destroy(bionic_sem* sem) {
    if (!sem->handle || !CloseHandle(static_cast<HANDLE>(sem->handle))) {
        errno = EINVAL;
        return -1;
    }
    sem->handle = nullptr;
    return 0;
}

SHIM_SYSV int api_sem_wait(bionic_sem* sem) {
    wait_trace wt("sem_wait");
    if (!sem->handle) {
        errno = EINVAL;
        return -1;
    }
    for (;;) {
        DWORD result = WaitForSingleObject(static_cast<HANDLE>(sem->handle), INFINITE);
        guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
        if (result == WAIT_OBJECT_0) return 0;
        if (result != WAIT_ABANDONED) {
            errno = EINVAL;
            return -1;
        }
    }
}

SHIM_SYSV int api_sem_trywait(bionic_sem* sem) {
    if (!sem->handle) {
        errno = EINVAL;
        return -1;
    }
    DWORD result = WaitForSingleObject(static_cast<HANDLE>(sem->handle), 0);
    if (result == WAIT_OBJECT_0) return 0;
    errno = result == WAIT_TIMEOUT ? EAGAIN : EINVAL;
    return -1;
}

SHIM_SYSV int api_sem_post(bionic_sem* sem) {
    if (!sem->handle || !ReleaseSemaphore(static_cast<HANDLE>(sem->handle), 1, nullptr)) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}

} // namespace

void add_thread_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"pthread_create", (void*)api_pthread_create},
        {"pthread_join", (void*)api_pthread_join},
        {"pthread_detach", (void*)api_pthread_detach},
        {"pthread_self", (void*)api_pthread_self},
        {"pthread_equal", (void*)api_pthread_equal},
        {"pthread_exit", (void*)api_pthread_exit},
        {"pthread_mutex_init", (void*)api_mutex_init},
        {"pthread_mutex_destroy", (void*)api_mutex_destroy},
        {"pthread_mutexattr_init", (void*)api_mutexattr_init},
        {"pthread_mutexattr_destroy", (void*)api_mutexattr_destroy},
        {"pthread_mutexattr_settype", (void*)api_mutexattr_settype},
        {"pthread_mutex_lock", (void*)api_mutex_lock},
        {"pthread_mutex_trylock", (void*)api_mutex_trylock},
        {"pthread_mutex_unlock", (void*)api_mutex_unlock},
        {"sem_init", (void*)api_sem_init},
        {"sem_destroy", (void*)api_sem_destroy},
        {"sem_wait", (void*)api_sem_wait},
        {"sem_trywait", (void*)api_sem_trywait},
        {"sem_post", (void*)api_sem_post},
    });
}

} // namespace shim::win32

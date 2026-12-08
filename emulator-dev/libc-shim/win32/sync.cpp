#include <libc_shim.h>
#include "abi.h"
#include "bionic-internal.h"
#include "errno_shim.h"
#include "guest_tcb.h"
#include "wait_trace.h"
#include "sync_table.h"

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <time.h>

namespace shim::win32 {
namespace {

// The host condition variables and read/write locks live in a side table
// keyed by the guest object address (sync_table.h). They used to live inside
// the guest object, in the eight bytes at guest + 8, and the shim trusted
// whatever it found there. A guest object that the shim had not written yet
// still held the Windows debug heap's uninitialised fill, 0xBAADF00D, and
// that value was handed to libwinpthread. 0xBAADF00DBAADF00D is not a
// canonical x86-64 address, so libwinpthread's dereference of it raised a
// general protection fault that Windows reports as an access violation with
// the fault address 0xffffffffffffffff.
//
// Bionic's own bytes are the guest's, so the shim leaves them alone apart from
// the zeroing that bionic's own pthread_cond_init() / pthread_rwlock_init()
// perform.
using internal::bionic_cond;
using internal::bionic_rwlock;
using internal::get_cond;
using internal::get_rwlock;
using internal::release_cond;
using internal::release_rwlock;

SHIM_SYSV int api_cond_init(bionic_cond* cond, const void*) {
    if (!cond) return EINVAL;
    // bionic zeroes the condition variable before it uses it. Do the same, so
    // that no stale bytes survive in the guest's object.
    std::memset(cond, 0, sizeof(*cond));
    return get_cond(cond) ? 0 : ENOMEM;
}

SHIM_SYSV int api_cond_destroy(bionic_cond* cond) {
    if (!cond) return EINVAL;
    return release_cond(cond);
}

SHIM_SYSV int api_cond_wait(bionic_cond* cond, internal::bionic_mutex* mutex) {
    wait_trace wt("cond_wait");
    auto* host_cond = get_cond(cond);
    if (!host_cond || !mutex) return EINVAL;
    // The guest hands us its bionic mutex struct; resolve the host winpthreads
    // handle through the mutex side table, exactly like api_mutex_lock.
    auto* host_mutex = internal::get_mutex(mutex);
    if (!host_mutex) return ENOMEM;
    // The host reports Windows errno numbers, the guest expects Linux ones.
    int result = pthread_cond_wait(host_cond, host_mutex);
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    return guest_errno::from_host(result);
}

SHIM_SYSV int api_cond_signal(bionic_cond* cond) {
    auto* host = get_cond(cond);
    return host ? guest_errno::from_host(pthread_cond_signal(host)) : EINVAL;
}

SHIM_SYSV int api_cond_broadcast(bionic_cond* cond) {
    auto* host = get_cond(cond);
    return host ? guest_errno::from_host(pthread_cond_broadcast(host)) : EINVAL;
}

SHIM_SYSV int api_rwlock_init(bionic_rwlock* lock, const void*) {
    if (!lock) return EINVAL;
    // bionic zeroes the lock before it uses it; do the same.
    std::memset(lock, 0, sizeof(*lock));
    return get_rwlock(lock) ? 0 : ENOMEM;
}

SHIM_SYSV int api_rwlock_rdlock(bionic_rwlock* lock) {
    wait_trace wt("rwlock_rdlock");
    auto* host = get_rwlock(lock);
    if (!host) return ENOMEM;
    int result = guest_errno::from_host(pthread_rwlock_rdlock(host));
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    return result;
}

SHIM_SYSV int api_rwlock_tryrdlock(bionic_rwlock* lock) {
    auto* host = get_rwlock(lock);
    return host ? guest_errno::from_host(pthread_rwlock_tryrdlock(host)) : ENOMEM;
}

SHIM_SYSV int api_rwlock_wrlock(bionic_rwlock* lock) {
    wait_trace wt("rwlock_wrlock");
    auto* host = get_rwlock(lock);
    if (!host) return ENOMEM;
    int result = guest_errno::from_host(pthread_rwlock_wrlock(host));
    guest_tcb::install_for_current_thread(); // re-publish FS base after block/wake
    return result;
}

SHIM_SYSV int api_rwlock_trywrlock(bionic_rwlock* lock) {
    auto* host = get_rwlock(lock);
    return host ? guest_errno::from_host(pthread_rwlock_trywrlock(host)) : ENOMEM;
}

SHIM_SYSV int api_rwlock_unlock(bionic_rwlock* lock) {
    auto* host = get_rwlock(lock);
    return host ? guest_errno::from_host(pthread_rwlock_unlock(host)) : EINVAL;
}

SHIM_SYSV int api_rwlock_destroy(bionic_rwlock* lock) {
    if (!lock) return EINVAL;
    return release_rwlock(lock);
}

SHIM_SYSV int api_once(int32_t* control, void (SHIM_SYSV* routine)()) {
    std::atomic<int32_t>* state = reinterpret_cast<std::atomic<int32_t>*>(control);
    int32_t expected = 0;
    if (state->compare_exchange_strong(expected, 1, std::memory_order_release,
                                        std::memory_order_acquire)) {
        routine();
        state->store(2, std::memory_order_release);
        return 0;
    }
    while (state->load(std::memory_order_acquire) == 1) {
        // Guest threads use this simple spin; production can be improved later.
    }
    return 0;
}

SHIM_SYSV int api_key_create(unsigned* key, void (*)(void*)) {
    pthread_key_t host_key = 0;
    // Guest destructors are intentionally not forwarded yet: winpthreads would
    // call them through the wrong ABI at thread exit.
    int result = pthread_key_create(&host_key, nullptr);
    if (result) return result;
    *key = static_cast<unsigned>(host_key);
    return 0;
}

SHIM_SYSV int api_key_delete(unsigned key) {
    return pthread_key_delete(static_cast<pthread_key_t>(key));
}

SHIM_SYSV int api_setspecific(unsigned key, const void* value) {
    return pthread_setspecific(static_cast<pthread_key_t>(key), value);
}

SHIM_SYSV void* api_getspecific(unsigned key) {
    return pthread_getspecific(static_cast<pthread_key_t>(key));
}

} // namespace

void add_sync_symbols(std::vector<shimmed_symbol>& list) {
    list.insert(list.end(), {
        {"pthread_cond_init", (void*)api_cond_init},
        {"pthread_cond_destroy", (void*)api_cond_destroy},
        {"pthread_cond_wait", (void*)api_cond_wait},
        {"pthread_cond_signal", (void*)api_cond_signal},
        {"pthread_cond_broadcast", (void*)api_cond_broadcast},
        {"pthread_rwlock_init", (void*)api_rwlock_init},
        {"pthread_rwlock_rdlock", (void*)api_rwlock_rdlock},
        {"pthread_rwlock_tryrdlock", (void*)api_rwlock_tryrdlock},
        {"pthread_rwlock_wrlock", (void*)api_rwlock_wrlock},
        {"pthread_rwlock_trywrlock", (void*)api_rwlock_trywrlock},
        {"pthread_rwlock_unlock", (void*)api_rwlock_unlock},
        {"pthread_rwlock_destroy", (void*)api_rwlock_destroy},
        {"pthread_once", (void*)api_once},
        {"pthread_key_create", (void*)api_key_create},
        {"pthread_key_delete", (void*)api_key_delete},
        {"pthread_setspecific", (void*)api_setspecific},
        {"pthread_getspecific", (void*)api_getspecific},
    });
}

} // namespace shim::win32

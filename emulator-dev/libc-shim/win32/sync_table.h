#pragma once

// Host side tables for the bionic condition variables and read/write locks.
//
// The shim never stores anything inside the guest object: those bytes belong
// to bionic's own bookkeeping and the guest overwrites them. The host object
// that stands in for the guest object lives in a host side table keyed by the
// guest object address, exactly like the mutex side table in threads.cpp.
//
// This matters because the host objects are tiny. On this toolchain winpthreads
// declares
//
//   typedef intptr_t pthread_mutex_t;   // 8 bytes, a pointer to its own object
//   typedef intptr_t pthread_cond_t;
//   typedef intptr_t pthread_rwlock_t;
//
// and libwinpthread's pthread_mutex_lock() starts with
//
//   movq (%rcx), %rcx        ; load the internal object out of the 8-byte slot
//
// So the eight bytes the host hands over must be a real host pointer. The old
// design kept that pointer inside the guest object (at guest + 8) and trusted
// whatever it found there. A guest object that the shim had not written yet
// still held the Windows debug heap's uninitialised fill, 0xBAADF00D, and the
// shim handed that value to libwinpthread. 0xBAADF00DBAADF00D is not a
// canonical x86-64 address, so the dereference raised a general protection
// fault, which Windows reports as STATUS_ACCESS_VIOLATION with the fault
// address 0xffffffffffffffff.
//
// The side table removes the whole failure mode: the value passed to the host
// is always a pointer this shim allocated itself.
//
// bionic's pthread_cond_t is 48 bytes and its pthread_rwlock_t is 56 bytes;
// both are opaque to the shim.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <unordered_map>

namespace shim::win32::internal {

// bionic x86_64 pthread_cond_t / pthread_rwlock_t.
struct bionic_cond {
    int32_t data[12];
};
struct bionic_rwlock {
    int32_t data[14];
};

// Diagnostics for the sync primitive investigation. Same switch as the rest
// of the shim: T5D9A_TRACE=1.
inline bool sync_trace_enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("T5D9A_TRACE");
        return value && *value && *value != '0';
    }();
    return enabled;
}

// Maps a guest object address to the host object that stands in for it.
template <typename Host>
class HostObjectTable {
public:
    Host* find(const void* guest) {
        std::lock_guard<std::mutex> lock(guard_);
        auto it = entries_.find(reinterpret_cast<uintptr_t>(guest));
        return it == entries_.end() ? nullptr : it->second;
    }

    // Inserts the host object if the guest address has none yet and returns
    // the object that is in the table afterwards. When another thread won the
    // race the loser gets the winner's object and must dispose of its own.
    Host* insert(const void* guest, Host* host) {
        std::lock_guard<std::mutex> lock(guard_);
        auto result = entries_.emplace(reinterpret_cast<uintptr_t>(guest), host);
        return result.second ? host : result.first->second;
    }

    // Removes the guest address and hands the host object to the caller, which
    // owns it from then on.
    Host* erase(const void* guest) {
        std::lock_guard<std::mutex> lock(guard_);
        auto it = entries_.find(reinterpret_cast<uintptr_t>(guest));
        if (it == entries_.end()) return nullptr;
        Host* host = it->second;
        entries_.erase(it);
        return host;
    }

private:
    std::mutex guard_;
    std::unordered_map<uintptr_t, Host*> entries_;
};

inline HostObjectTable<pthread_cond_t>& cond_table() {
    static HostObjectTable<pthread_cond_t> table;
    return table;
}

inline HostObjectTable<pthread_rwlock_t>& rwlock_table() {
    static HostObjectTable<pthread_rwlock_t> table;
    return table;
}

// Returns the host condition variable that stands in for the guest one,
// creating it on first use. Never returns a value that came out of guest
// memory.
inline pthread_cond_t* get_cond(bionic_cond* cond) {
    if (!cond) return nullptr;
    if (auto* found = cond_table().find(cond)) return found;
    auto* created = static_cast<pthread_cond_t*>(std::malloc(sizeof(pthread_cond_t)));
    if (!created) return nullptr;
    if (pthread_cond_init(created, nullptr) != 0) {
        std::free(created);
        return nullptr;
    }
    pthread_cond_t* winner = cond_table().insert(cond, created);
    if (winner != created) {
        // Another thread created the host object first.
        pthread_cond_destroy(created);
        std::free(created);
    } else if (sync_trace_enabled()) {
        std::fprintf(stderr, "[T5d9a] cond_create guest=%p host=%p\n",
                     static_cast<void*>(cond), static_cast<void*>(created));
    }
    return winner;
}

// Drops the host condition variable of a guest one the guest destroyed.
inline int release_cond(bionic_cond* cond) {
    pthread_cond_t* host = cond_table().erase(cond);
    if (!host) return 0;
    int result = pthread_cond_destroy(host);
    std::free(host);
    return result;
}

// Same for the read/write locks.
inline pthread_rwlock_t* get_rwlock(bionic_rwlock* lock) {
    if (!lock) return nullptr;
    if (auto* found = rwlock_table().find(lock)) return found;
    auto* created = static_cast<pthread_rwlock_t*>(std::malloc(sizeof(pthread_rwlock_t)));
    if (!created) return nullptr;
    if (pthread_rwlock_init(created, nullptr) != 0) {
        std::free(created);
        return nullptr;
    }
    pthread_rwlock_t* winner = rwlock_table().insert(lock, created);
    if (winner != created) {
        pthread_rwlock_destroy(created);
        std::free(created);
    } else if (sync_trace_enabled()) {
        std::fprintf(stderr, "[T5d9a] rwlock_create guest=%p host=%p\n",
                     static_cast<void*>(lock), static_cast<void*>(created));
    }
    return winner;
}

inline int release_rwlock(bionic_rwlock* lock) {
    pthread_rwlock_t* host = rwlock_table().erase(lock);
    if (!host) return 0;
    int result = pthread_rwlock_destroy(host);
    std::free(host);
    return result;
}

} // namespace shim::win32::internal

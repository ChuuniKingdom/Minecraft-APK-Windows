#pragma once

// Internal shared layout for bionic sync primitives re-created on the host.
// Not installed and not part of any public surface.
#include <cstdint>
#include <pthread.h>

namespace shim::win32::internal {

// Bionic x86_64 pthread_mutex_t is forty bytes and only four-byte aligned.
//
// The shim never stores anything inside the guest mutex: those bytes belong
// to bionic's own bookkeeping (state, owner_tid, __reserved) and the guest
// overwrites them. The host mutex that stands in for the guest mutex lives
// in a host side table keyed by the guest mutex address.
struct bionic_mutex {
    int32_t data[10];
};

// The mutex type as bionic encodes it in bits 14..15 of the state word.
constexpr int kMutexTypeShift = 14;
constexpr int kMutexTypeMask = 3;
// bionic's PTHREAD_MUTEX_NORMAL/RECURSIVE/ERRORCHECK are 0/1/2, the same
// order as the host's (bionic/libc/include/pthread.h).
constexpr int kMutexTypeNormal = 0;
constexpr int kMutexTypeRecursive = 1;
constexpr int kMutexTypeErrorcheck = 2;

// Returns the host mutex that stands in for the guest mutex, creating it on
// first use. Returns nullptr when the guest mutex is unusable.
pthread_mutex_t* get_mutex(bionic_mutex* mutex);

// Replaces the host mutex of a guest mutex that the guest (re-)initialised.
void reset_mutex(bionic_mutex* mutex, int type);

// Drops the host mutex of a guest mutex that the guest destroyed.
int release_mutex(bionic_mutex* mutex);

} // namespace shim::win32::internal

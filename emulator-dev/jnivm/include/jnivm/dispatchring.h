#ifndef JNIVM_DISPATCHRING_H
#define JNIVM_DISPATCHRING_H

#include <stddef.h>
#include <stdint.h>

// §826 (issue #40): lock-free last-N JNI dispatch record. The VEH crash
// handler reads this after a fault, so the producer side must never take a
// lock and must never dereference anything that could itself fault: each
// slot is a fixed-size POD written with a seq-twice protocol.
namespace jnivm {
    namespace diag {
        // Record one dispatch. Safe to call from any thread, never allocates,
        // never throws. clazz/method are copied (bounded) so transient strings
        // stay readable after the call returns.
        void NoteDispatch(const char* clazz, const char* method);

        // §878 (issue #40, dc proposal): same record with a one-char variant
        // tag rendered as "X:Class.method" in the ring. Tag 'M' = the Win64
        // vararg slot body, which on Windows only HOST-direct calls reach
        // (guest M-slot calls go through the SysV bridge and re-enter the
        // jvalue* path) - so an M: entry in a crash ring is direct evidence
        // of host-side dispatch, and its absence marks guest-table traffic.
        void NoteTagged(char tag, const char* clazz, const char* method);
    }
}

// Crash-handler consumer: writes up to `max` most-recent distinct entries as
// "Class.method@tid" joined by " | " into out/outsz. Returns bytes written
// (excluding the NUL). Lock-free: readers may race with writers; a torn slot
// is skipped via the seq-twice check. Global scope with C linkage so the VEH
// handler can call it without pulling C++ name mangling into crash paths.
extern "C" size_t jnivm_dispatch_ring_recent(char* out, size_t outsz, size_t max);

#endif

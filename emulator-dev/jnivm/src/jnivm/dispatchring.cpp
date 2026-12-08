// §826 (issue #40): lock-free last-N dispatch ring for the crash handler.
// Producer: any guest-call thread, via NoteDispatch(). Consumer: the VEH
// handler, via jnivm_dispatch_ring_recent().
//
// Slot protocol (seq-twice): seq is even = idle, odd = a write is in
// flight. Writers do seq.fetch_add(1) -> write fields -> seq.store(+1,
// release). Readers snapshot seq, read the fields, re-read seq and skip the
// slot if it changed or is odd. No locks, no allocation, VEH-safe.
#include <jnivm/dispatchring.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <pthread.h>
#endif

namespace jnivm {
    namespace diag {
        namespace {
            constexpr size_t kRingSlots = 64;
            constexpr size_t kNameMax = 52; // keeps the slot POD at a nice size

            struct Slot {
                std::atomic<uint64_t> seq; // even=idle, odd=writing
                uint32_t tid;
                char name[kNameMax]; // "Class.method", NUL-terminated
            };

            Slot g_ring[kRingSlots];
            std::atomic<uint64_t> g_counter{0};

            void CopyName(char* dst, char tag, const char* clazz, const char* method) {
                size_t i = 0;
                if(tag) {
                    if(i + 2 < kNameMax) {
                        dst[i++] = tag;
                        dst[i++] = ':';
                    }
                }
                if(clazz) {
                    while(i + 1 < kNameMax && *clazz) dst[i++] = *clazz++;
                }
                if(method && i + 1 < kNameMax) {
                    dst[i++] = '.';
                    while(i + 1 < kNameMax && *method) dst[i++] = *method++;
                }
                dst[i] = '\0';
            }
        }

        void NoteTagged(char tag, const char* clazz, const char* method) {
            uint64_t ticket = g_counter.fetch_add(1, std::memory_order_relaxed);
            Slot& s = g_ring[ticket % kRingSlots];
            uint64_t before = s.seq.fetch_add(1, std::memory_order_relaxed); // odd: writing
            (void)before;
#ifdef _WIN32
            s.tid = (uint32_t)GetCurrentThreadId();
#else
            s.tid = (uint32_t)(uintptr_t)pthread_self();
#endif
            CopyName(s.name, tag, clazz, method);
            s.seq.store(before + 2, std::memory_order_release); // even: done
        }

        void NoteDispatch(const char* clazz, const char* method) {
            NoteTagged(0, clazz, method);
        }

        namespace {
            struct Snapshot {
                uint64_t stamp; // global counter at capture, for recency sort
                uint32_t tid;
                char name[kNameMax];
                bool valid;
            };
        }

        size_t RingRecentImpl(char* out, size_t outsz, size_t max) {
            if(!out || outsz == 0) return 0;
            out[0] = '\0';
            Snapshot snaps[kRingSlots];
            uint64_t counter = g_counter.load(std::memory_order_relaxed);
            for(size_t i = 0; i < kRingSlots; i++) {
                Slot& s = g_ring[i];
                snaps[i].valid = false;
                for(int attempt = 0; attempt < 4 && !snaps[i].valid; attempt++) {
                    uint64_t s1 = s.seq.load(std::memory_order_acquire);
                    if(s1 & 1) continue; // write in flight
                    snaps[i].tid = s.tid;
                    memcpy(snaps[i].name, s.name, kNameMax);
                    snaps[i].name[kNameMax - 1] = '\0';
                    uint64_t s2 = s.seq.load(std::memory_order_acquire);
                    if(s2 == s1) {
                        snaps[i].valid = snaps[i].name[0] != '\0';
                        // recency stamp: how many tickets ago this slot was
                        // last written, approximated from its sequence
                        snaps[i].stamp = counter - (counter - s1) % kRingSlots;
                    }
                }
            }
            // insertion sort by stamp descending (most recent first)
            for(size_t i = 1; i < kRingSlots; i++) {
                Snapshot key = snaps[i];
                size_t j = i;
                while(j > 0 && snaps[j - 1].valid && key.valid && snaps[j - 1].stamp < key.stamp) {
                    snaps[j] = snaps[j - 1];
                    j--;
                }
                snaps[j] = key;
            }
            size_t off = 0, used = 0;
            for(size_t i = 0; i < kRingSlots && used < max; i++) {
                if(!snaps[i].valid) continue;
                char line[kNameMax + 24];
                int n = snprintf(line, sizeof(line), "%s@%u", snaps[i].name, snaps[i].tid);
                if(n <= 0) continue;
                size_t need = (size_t)n + (used ? 3 : 0); // " | " separator
                if(off + need + 1 > outsz) break;
                if(used) { out[off] = ' '; out[off + 1] = '|'; out[off + 2] = ' '; off += 3; }
                memcpy(out + off, line, (size_t)n);
                off += (size_t)n;
                used++;
            }
            out[off] = '\0';
            return off;
        }
    }
}

// §826: global-scope wrapper matching the extern "C" declaration in the
// header (declaring the C-linkage function inside the namespace would make
// it reachable only as jnivm::diag::jnivm_dispatch_ring_recent).
extern "C" size_t jnivm_dispatch_ring_recent(char* out, size_t outsz, size_t max) {
    return jnivm::diag::RingRecentImpl(out, outsz, max);
}

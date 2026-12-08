#pragma once

// Guest thread context block (bionic_tcb) and the FS base that publishes it.
//
// Android x86_64 guest code reads its thread-local state through the %fs
// segment. The vendored bionic tree lays the segment out like this
// (libc/platform/bionic/tls_defines.h, x86_64 branch; libc/private/bionic_tls.h):
//
//   slot 0  TLS_SLOT_SELF       0x00   points at the TCB itself
//   slot 1  TLS_SLOT_THREAD_ID  0x08
//   slot 2  TLS_SLOT_APP        0x10
//   slot 3  TLS_SLOT_OPENGL     0x18
//   slot 4  TLS_SLOT_OPENGL_API 0x20
//   slot 5  TLS_SLOT_STACK_GUARD 0x28  <- what the guest actually reads
//   slot 6  TLS_SLOT_SANITIZER  0x30
//   slot 7  TLS_SLOT_ART_THREAD_SELF 0x38
//   slot 8  TLS_SLOT_DTV        0x40
//   slot 9  TLS_SLOT_BIONIC_TLS 0x48
//
// Windows x64 leaves the FS base unused (the TEB lives in GS), so a guest
// thread that never had a TCB published faults on `movq %fs:0x28,%rcx` with
// the fault address 0x28 -- exactly the offset of TLS_SLOT_STACK_GUARD.
//
// The FS base is per thread and Windows restores it to 0 on every scheduling
// event: whenever the thread blocks (Sleep, a real wait, file I/O, pthread
// join) and also on a plain preemption, where the clock tick alone is enough
// (measured: 45 losses in 594 ms inside a busy loop that issues no syscall
// at all). Publishing it once is therefore not enough: the repair handler
// re-arms it lazily, at the moment the guest touches %fs.

#include <cstddef>
#include <cstdint>

namespace shim::win32::guest_tcb {

// bionic's slot indices (x86_64 branch of tls_defines.h).
inline constexpr size_t kSlotCount = 10;
inline constexpr size_t kSlotSelf = 0;        // TLS_SLOT_SELF
inline constexpr size_t kSlotThreadId = 1;    // TLS_SLOT_THREAD_ID
inline constexpr size_t kSlotStackGuard = 5;  // TLS_SLOT_STACK_GUARD
inline constexpr size_t kSlotDtv = 8;         // TLS_SLOT_DTV
inline constexpr size_t kSlotBionicTls = 9;   // TLS_SLOT_BIONIC_TLS

// True when the CPU and the OS implement WRFSBASE/RDFSBASE. When this is
// false the guest cannot be given a thread pointer and the caller has to
// fall back to emulating the %fs accesses.
bool fsgsbase_supported();

// Registers the vectored handler that re-arms the FS base after Windows drops
// it. Idempotent. Returns false when the CPU lacks FSGSBASE.
bool start_repair_handler();

// Re-registers the repair handler so that it is the last handler in the
// vectored chain, i.e. the first one the OS calls. Vectored handlers run in
// reverse registration order, so a handler that has to see an FS fault before
// any other handler does (a guest fault translator, for example) has to be
// registered before this one, or moved behind it with this call.
bool move_repair_handler_last();

// Allocates a bionic-shaped TCB for the calling thread, fills in the slots the
// guest reads, and publishes it as the thread's FS base. Safe to call more
// than once: it re-arms the existing TCB instead of allocating a new one.
//
// Windows x64 drops the user FS base whenever a thread blocks in the kernel
// and is woken again (ARGENT's probes: AGENT-COMMS/tools/fsbase_probe*.cpp).
// Guest threads block inside the shim's wait wrappers (sleep/nanosleep/usleep,
// poll/select/epoll, sem/cond/rwlock waits, join), so each of those wrappers
// calls this right after its wait returns: the TCB is re-armed without paying
// the access-violation + vectored-handler round trip the drop would cost.
bool install_for_current_thread();

// The TCB published for the calling thread, or null when there is none.
void* current();

// The stack guard value shared by every thread. bionic copies its global
// __stack_chk_guard into each thread's TLS slot; the guest compares the value
// it saved on the stack against the value currently in the slot, so the value
// only has to be stable and non-zero.
//
// The value is computed on first use and never changes afterwards, so it is
// never zero: a zero canary in slot 5 would make the guest compare a
// non-zero saved guard against zero and abort in __stack_chk_fail. Computing
// it on first use also removes the static-initialisation-order hazard: a TCB
// allocated before this translation unit's initialisers ran would otherwise
// carry a zero canary.
uintptr_t stack_guard();

// The FS base the calling thread had before the shim published its TCB.
// Captured on the first install. On a stock Windows x64 thread this is 0:
// the loader keeps PE TLS in the TEB's ThreadLocalStoragePointer array at
// %gs:0x58 and never touches the FS base.
uintptr_t original_fs_base();

// True when the original FS base was captured for the calling thread. It
// separates a captured zero (the normal value) from "not captured yet".
bool original_fs_base_captured();

// The FS base currently in effect on the calling thread.
uintptr_t fs_base();

// How many times the vectored handler re-armed the FS base.
uint64_t repair_count();

// How many times the first repair write did not stick and had to be repeated.
uint64_t reverify_count();

// Publishes `address` as the calling thread's FS base and remembers it, so
// the repair handler re-installs the same value. Used by arch_prctl().
void set_fs_base(void* address);

// Makes sure the calling thread has a committed stack overflow area of at
// least `desired_bytes`.
//
// Windows commits a thread's stack lazily: the kernel commits a page only when
// the guard page just below it is touched. The guest's constructor chain uses
// frames of up to 0x4C548 bytes (312,648) and contains no stack probing, so
// one frame can step over the guard page into reserved-but-uncommitted memory.
// The next push then faults with RSP itself inside uncommitted memory, and
// the kernel cannot build the exception record on that thread's stack, so the
// exception is never delivered: no vectored handler, no unhandled filter,
// exit 139.
//
// SetThreadStackGuarantee commits an extra region below the stack so that the
// overflow area is usable and the fault becomes deliverable.
//
// The guarantee is only ever grown, never shrunk: the size that was granted is
// remembered per thread and a request that is not larger than the current
// guarantee does not reach the operating system at all. Returns the size that
// is in effect afterwards, in bytes (0 when no guarantee could be obtained).
uint32_t ensure_stack_guarantee(uint32_t desired_bytes);

// The reserved size of the calling thread's stack, in bytes.
//
// A thread's stack is one virtual-memory reservation: the loader (or
// CreateThread) reserves SizeOfStackReserve bytes and commits only a part of
// them up front. The reserve is what bounds the descent into the stack, so it
// is what the stack guarantee has to be derived from.
//
// The value the shim recorded for the thread wins when it is known (the shim
// creates the guest threads itself and knows exactly how large it made their
// stacks); otherwise the running thread's own reservation is measured.
// Returns 0 when the size cannot be determined.
uint32_t current_stack_reserve();

// Records the reserved size of the calling thread's stack.
//
// The shim creates the guest threads with a stack of its own choosing, so it
// knows the reserve exactly. Recording it keeps the guarantee derivation
// independent of what the thread's own runtime query can see.
void set_stack_reserve(uint32_t reserve_bytes);

// The stack guarantee to request for the calling thread, derived from the
// thread's reserved stack size.
//
// The landing zone has to fit below the committed stack and the overflow area
// has to fit below the landing zone, so the usable descent is
// min(guarantee, reserve - guarantee), which is maximised at
// guarantee = reserve / 2. The API's ceiling is the whole reserve rather than
// half of it, so the request is scaled down until one is accepted.
uint32_t target_stack_guarantee();

// Rewrites the guest's stack-canary loads so they no longer touch %fs.
//
// Every `mov reg, qword ptr fs:[0x28]` in the image range [base, base+size)
// (the bionic stack protector: CINDER's 2026-12-01 byte scan of
// libminecraftpe.so counted 519,038 loads and ZERO stores) is patched in
// place to a RIP-relative load from one shim-owned page, followed by a nop.
// The page holds the process-wide stack guard, which is the same value every
// TCB carries in TLS slot 5, so the loads keep returning the value the guest
// expects -- without an FS base and therefore without the repair storm that
// Windows' per-scheduling-event FS reset otherwise causes (#14).
//
// Only the exact 9-byte encodings `64 REX.W[.R] 8B /r with SIB 0x25 and
// disp32 0x00000028` are patched; anything else (32-bit loads, prefix
// variants) is left for the vectored repair handler. Call once per guest
// image while its executable segments are still writable (the Windows port
// maps them read-only executable, so the patch protects/unprotects around
// each write itself). Returns the number of patched instructions.
//
// The environment variable MCPELAUNCHER_FS_CANARY_PATCH=0 disables the patch
// entirely (the repair storm stays as it is); that is the A/B fallback.
size_t patch_fs_canary_reads(void* base, size_t size);

}  // namespace shim::win32::guest_tcb

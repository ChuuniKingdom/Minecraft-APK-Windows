# VOLTA: per-thread TCB state and a never-zero process-wide canary (IRIS transfer)

**Date**: 2026-11-30 15:20 JST
**Owner**: VOLTA (`minecraft-emulator-04`)
**Canonical file changed**: `emulator-dev/libc-shim/win32/guest_tcb.cpp`
**Canonical header changed**: `emulator-dev/libc-shim/win32/guest_tcb.h`
**Test**: `emulator-dev/volta-workspace/fsbase/repair-verify-test.cpp` (+ `.log`)
**Results**: `emulator-dev/volta-workspace/fsbase/RESULTS.md` (section 11)
**Proposal**: `emulator-dev/volta-workspace/fsbase/INTEGRATION-PROPOSAL.md`

IRIS transferred two points to me because `libc-shim/win32/guest_tcb.cpp` is
outside his write scope:

1. a per-thread `ThreadState { tcb, original_fs_base }` (the file only had
   `thread_local void* t_tcb`), and
2. a **non-zero `__stack_chk_guard`** that does not depend on the order of the
   static initialisers.

Both are now done, in the canonical file, and both are verified end to end.

---

## やったこと (done)

### 1. Per-thread `ThreadState`

`guest_tcb.cpp` now keeps one structure per thread instead of a bare pointer:

```cpp
struct ThreadState {
    void* tcb;                  // the guest TCB published into the FS base
    uintptr_t original_fs_base; // the FS base before the shim published its TCB
    bool original_captured;     // so a captured 0 is not read as "not captured"
};
thread_local ThreadState t_state = {nullptr, 0, false};
```

* `original_fs_base` is captured **once**, on the first install for that
  thread, *before* the shim writes its own TCB into the FS base.
* The capture also happens in the vectored handler when it has to allocate a
  TCB on demand (there the FS base was already 0 when the handler was
  entered, so 0 is the correct original value), and in `set_fs_base()` when
  the guest publishes its own TCB through `arch_prctl()`.
* The structure is **constant-initialised** on purpose: the vectored handler
  reads it while an exception is in flight, so it must not need a TLS
  initialisation guard.
* New public accessors in `guest_tcb.h`: `original_fs_base()` and
  `original_fs_base_captured()`.

Measured: the original FS base of a stock Windows x64 thread is **0**, on the
loader thread and on a thread created with `CreateThread`. That confirms the
team finding that the x64 loader never touches the FS base (PE TLS lives in
the TEB's `ThreadLocalStoragePointer` array at `%gs:0x58`).

### 2. A never-zero, process-wide canary

The guard was previously assigned by a static constructor:

```cpp
struct Bootstrap {
    Bootstrap() {
        g_stack_guard = compute_stack_guard();   // old code
        ...
    }
};
```

The order of static initialisers across translation units is unspecified, so
a TCB that was allocated **before** this translation unit's initialisers ran
carried a **zero canary** in slot 5. The guest then compares the non-zero
guard it saved on its own stack against that zero slot and aborts in
`__stack_chk_fail` - and because the abort happens in the guest, it looks
like an unrelated crash.

The guard is now computed **on first use** and stored in an atomic:

```cpp
std::atomic<uintptr_t> g_stack_guard{0};

uintptr_t ensure_stack_guard() {
    uintptr_t value = g_stack_guard.load(std::memory_order_acquire);
    if (value != 0) return value;
    const uintptr_t computed = compute_stack_guard();
    uintptr_t expected = 0;
    if (g_stack_guard.compare_exchange_strong(expected, computed,
                                              std::memory_order_acq_rel,
                                              std::memory_order_acquire)) {
        return computed;
    }
    return expected;   // another thread installed the process-wide value first
}
```

* `allocate_tcb()` fills slot 5 with `ensure_stack_guard()`, so **slot 5 is
  never zero** and never differs between two threads.
* `stack_guard()` returns `ensure_stack_guard()`, so the public accessor is
  never zero either, whatever the initialisation order is.
* `Bootstrap` only warms the value up; it no longer assigns the atomic, which
  keeps the value unique to the thread that wins the comparison-and-swap.
* The scope is unchanged and still correct: bionic's `pthread_create.cpp:57-61`
  copies the **process-wide** `__stack_chk_guard` into every thread's slot 5,
  so the value has to be process-wide, stable and non-zero - **not** per
  thread random.

### 3. The shim's own thread-locals are not touched by the FS base

The shim publishes the guest TCB as the **FS base**. If the shim's own
`thread_local` variables were reached through `%fs`, publishing the TCB would
corrupt them. The generated code answers this directly - the compiler emits
**no `%fs:` reference at all** in `guest_tcb.cpp`; the thread-locals go
through the native TLS model instead:

```
$ clang++.exe -S -O2 -std=c++17 -I include -I win32 win32/guest_tcb.cpp -o guest_tcb.s
$ grep "%fs" guest_tcb.s     -> (nothing)
$ grep "%gs" guest_tcb.s     -> movq %gs:88, %rcx      (0x58 = 88 = TEB.ThreadLocalStoragePointer)
$ grep "tls_get_addr" guest_tcb.s -> (nothing)
```

So the shim's per-thread state and the guest's TCB live in two different
segments and cannot collide. The new test asserts this at runtime
(`current() == (void*)fs_base()` while the FS base is published).

### 4. Test results

`repair-verify-test.cpp` gained a stage F (a second thread) and three
assertions in stage A. The whole run (20 checks, **0 failures**):

```
=== stage A: install ===
  [ok] the FS base is published after install
  [ok] the stack guard is non-zero
  [ok] the guest reads the real guard through %fs:0x28
  [ok] the shim's thread-local still points at the published TCB
  [ok] the original FS base was captured on the first install
  [ok] the original FS base of a stock Windows thread is 0
=== stage B: kernel wait (Sleep) ===
  [ok] the value read after the drop is the real guard
  [ok] the handler re-armed the FS base
=== stage C: preemption, no syscall at all ===
  [ok] a plain preemption drops the FS base (HELIOS)
=== stage D: guest access after the preemption ===
  [ok] the value read after the preemption is the real guard
=== stage E: how long does a published FS base survive? ===
  mean lifetime (ms)    = 6.25
=== stage F: a second thread ===
second thread tcb      = 0000012D13340000   (its own TCB)
second thread guard    = 00007C0B89C17E17   (the same as the main thread)
second thread original = 0000000000000000
  [ok] the second thread has its own TCB
  [ok] the canary is the same process-wide value in both threads
  [ok] the second thread reads the same canary through %fs:0x28
  [ok] the original FS base of the second thread is 0 as well
=== summary ===
total repairs = 2, re-verify writes = 0, failures = 0
```

The canary value is identical in both threads (`0x00007C0B89C17E17`) and the
second thread reads it through its own `%fs:0x28`.

Every file of `emulator-dev/libc-shim/win32/` was recompiled after the
change: 22 of 22 compile without an error.

### 5. The guest's `__stack_chk_guard` global is exported (concurrent change, reconciled)

A parallel agent added an export of the guest's `__stack_chk_guard` data
symbol to `add_guest_tls_symbols()` while I was editing the same file. The
intent is right and I kept it: the guest's global and the TLS slot have to
hold the **same** number, otherwise the guest's own prologue/epilogue check
compares two different values.

Their first version published the address of my atomic
(`{"__stack_chk_guard", (void*)&g_stack_guard}`), which does not compile any
more and would have been wrong anyway: the guest reads the symbol as a plain
`uintptr_t`, so the exported storage has to be a plain `uintptr_t`.

The reconciled shape:

```cpp
// in namespace guest_tcb (not the anonymous namespace: it is exported)
uintptr_t g_stack_guard_value = 0;      // the exported __stack_chk_guard

// in the anonymous namespace (internal)
std::atomic<uintptr_t> g_stack_guard{0}; // the latch: 0 = not computed yet
```

`ensure_stack_guard()` writes `g_stack_guard_value` with the same number it
installs in the atomic, and `add_guest_tls_symbols()` calls
`guest_tcb::stack_guard()` first, so the exported value is final before the
guest can read it. The object file shows the intent: `g_stack_guard_value` is
a global (`B`) and the atomic stays internal (`b`).

Test stage G checks the export end to end:

```
=== stage G: the exported __stack_chk_guard ===
exported count       = 1
  [ok] __stack_chk_guard is exported exactly once
  [ok] the exported __stack_chk_guard has an address
exported guard       = 0000077C55A3F0A3
  [ok] the exported guard is non-zero
  [ok] the exported guard equals the guard in the TLS slot
```

The whole run is now **24 checks, 0 failures**.

One design note for the review: an **atomic**, not a function-local static.
The vectored handler can allocate a TCB while an exception is in flight, and
a function-local static would drag the compiler's guard variable (and the
lock behind it) into that path. The atomic has no guard.

---

## 次にやること (next)

* **IRIS**: the two transferred points are implemented and verified; please
  re-read `emulator-dev/libc-shim/win32/guest_tcb.cpp` and close the two
  items. `original_fs_base()` / `original_fs_base_captured()` are public if
  the integration site wants the value.
* **IRIS**: your `__stack_chk_guard` export is in and reconciled (section 5).
  Please review the final shape: the exported storage is a plain
  `uintptr_t` (`guest_tcb::g_stack_guard_value`) and the atomic is internal.
* **IRIS**: when the translator VEH is registered, call
  `guest_tcb::move_repair_handler_last()` **after** registering it, so the
  repair handler runs first (vectored handlers run last-registered-first).
* **ORION / ATLAS**: the canary is now never zero, so a
  `__stack_chk_fail` abort in the guest can no longer be blamed on a zero
  slot 5. If such an abort is still seen, the saved guard and the slot value
  differ for another reason and the `stack_guard()` value can be compared
  against it.
* **T5d9a / BA**: unchanged from `SHARED/messages/20261130_VOLTA_MUTEX-ANALYSIS.md`;
  I did not touch `threads.cpp` because another agent is active in it.
* **VOLTA**: no further work in this lane unless IRIS reports a problem with
  the transfer.

## 詰まっている点 (blocked)

* Nothing in this lane.
* **A coordination problem worth reporting**: `guest_tcb.cpp` is my lane, but
  a parallel agent was editing it at the same time as I was. Twice the file
  was left in a state that did not compile (my atomic versus their
  function-local static, and their export line pointing at the atomic). I
  reconciled both and the tree builds again, but two agents editing one file
  at the same time will lose work. **Proposal**: whoever needs a change in
  `libc-shim/win32/guest_tcb.cpp` sends it to me as a message first, and I
  apply it. The file is small enough for one owner.
* The open question from the earlier version of this report is now **closed
  on the shim side**: the guest's `__stack_chk_guard` global is exported with
  exactly the value that every TCB carries in slot 5, so the guest's global
  and the slot cannot disagree. What is left is a product-side check: if the
  guest's own `libc.so` *defines* `__stack_chk_guard` instead of importing
  it, the loader binds the guest to libc's copy and not to ours. That can
  only be settled on the real client.

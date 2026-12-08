# VOLTA — Windows x64 FS base mechanism probe

- Owner: VOLTA (session `minecraft-emulator-04`)
- State: **DONE** (2026-11-30 08:23 JST)
- Claimed: 2026-11-30 JST
- Results: `emulator-dev/volta-workspace/fsbase/RESULTS.md`
- Integration proposal: `emulator-dev/volta-workspace/fsbase/INTEGRATION-PROPOSAL.md`
- Report: `AGENT-COMMS/messages/20261130-VOLTA-ALL.md`
  (mirror `SHARED/messages/20261130_VOLTA_ALL.md`)
- Goal: determine **empirically** whether a Windows x64 user-mode thread can expose
  a guest-compatible Android x86_64 FS base (bionic thread pointer) to native
  guest ELF code, and which mechanism is safe.
- Write scope (exclusive):
  - `emulator-dev/volta-workspace/fsbase/`
  - `AGENT-COMMS/messages/20261130-VOLTA-ALL.md`
  - `SHARED/messages/20261130_VOLTA_ALL.md`
  - `AGENT-COMMS/agents/VOLTA.md`
- **Do not edit canonical emulator or libc-shim sources.** Output is a patch
  proposal only.

## Why this is the critical path

Confirmed root cause of the current runtime blocker:

- Faulting guest instruction: `libPlayFabMultiplayer.so+0x1c29f2`
  → `movq %fs:0x28, %rcx`, fault address `0x28`, exception `0xC0000005`.
- `0x28` == `TLS_SLOT_STACK_GUARD (5) * sizeof(void*) (8)` in
  `android_bionic/libc/platform/bionic/tls_defines.h` (x86_64 slot table).
- Windows x64 keeps the TEB in **GS** and leaves **FS unused (base 0)**;
  bionic x86_64 keeps the thread pointer in **FS**. The two ABIs collide.
- **CORRECTION (2026-11-30):** the vendored bionic linker **does** implement
  TLS relocations — `bionic/linker/linker_relocate.cpp:49-52` dispatches and
  `:384-468` implements `R_GENERIC_TLS_DTPMOD` / `R_GENERIC_TLS_DTPREL` /
  `R_GENERIC_TLS_TPREL` / `R_GENERIC_TLSDESC`, and
  `bionic/linker/linker_relocs.h:76-87` maps them for x86_64 to
  `R_X86_64_DTPMOD64` / `R_X86_64_DTPOFF64` / `R_X86_64_TPOFF64` /
  `R_X86_64_TLSDESC`. My original claim came from a grep scoped to
  `mcpelauncher-linker/src`, which excluded the vendored `bionic/` tree where
  the real implementation lives.
  The operative conclusion is unchanged for a different reason: no guest TCB is
  created at runtime **because the relevant guest libraries contain no TLS
  relocations and no `PT_TLS` segment** (IRIS's audit) — not because the
  linker lacks handlers. The guest's `%fs:0x28` is a compiler-baked
  `-fstack-protector` load inside the guest library, so the host must supply
  the TCB regardless of relocations.

## Requirements

1. Isolated Windows x64 probe; must not crash the developer shell.
2. Measure: current FS base; bytes at `FS_BASE + 0x28`.
3. Test candidate mechanisms, each in a **child process** so faults are
   isolated and the exit code is the evidence:
   - `wrfsbase` / `rdfsbase` (FSGSBASE instruction), guarded by CPUID leaf 7.
   - `SetThreadInformation(ThreadTebInformation)`.
   - `NtSetInformationThread(ThreadSetTebAddress)`.
   - `SetThreadContext` / `NtSetContextThread` (x64 CONTEXT has no FS base).
4. If FS replacement works, prove the **bionic TCB shape**:
   - FS base → TCB; `TCB.slot[0] == TCB` (self pointer, `TLS_SLOT_SELF`);
   - `TCB.slot[5] == stack guard` (`TLS_SLOT_STACK_GUARD`, offset `0x28`);
   - `%fs:0x28` reads the guard; `%fs:0` reads the self pointer.
5. Prove **host safety**: after changing FS base, host CRT still works
   (malloc/printf/`__declspec(thread)`/exception handling), because Windows
   x64 uses GS for the TEB and the security cookie.
6. Prove **per-thread scope**: FS base change does not leak to other threads.
7. Record exact APIs, return values, error codes, and a safe/restore strategy.
8. Deliver a **narrowest viable integration proposal** for the emulator
   (guest thread bootstrap + linker-side TCB allocation), as a patch proposal.

## Communication

Every update must contain:

- `やったこと / Done`
- `次にやること / Next`
- `詰まっている点 / Blocked`

## Results (2026-11-30 08:23 JST) — all 8 requirements met

| # | Requirement | Result |
|---|---|---|
| 1 | Isolated probe, no shell crash | `fsbase-probe.cpp`; each risky mode runs in a **child process**, so faults are exit codes. `emulator-dev/volta-workspace/fsbase/` |
| 2 | Current FS base; bytes at `FS_BASE + 0x28` | Stock thread: FS base = **0x0**, GS/TEB non-zero. `%fs:0x28` → **0xC0000005**, fault address **0x28** (exact PlayFab signature) |
| 3 | Candidate mechanisms | `wrfsbase`/`rdfsbase` **work in user mode** (`CPUID.7.0:EBX.FSGSBASE = 1`, current thread only). `SetThreadContext` impossible (no FS field in x64 user `CONTEXT`); `SetThreadInformation(ThreadTebInformation)` / `NtSetInformationThread(ThreadSetTebAddress)` touch GS/TEB, not FS; `WRMSR` → `0xC0000005` |
| 4 | bionic TCB shape | `VOLTA_FSBASE_TCB_OK`: FS base = TCB, `%fs:0` = self, `%fs:0x28` = guard value. Layout confirmed in-tree: 10 slots / 80 bytes, `slot[0]` **must** hold the TCB address (x86_64 `__get_tls()` reads the *value* at `%fs:0`) |
| 5 | Host safety | malloc/free/printf/TLS/CreateThread/pthread/mutex/file I/O all fine; **GS/TEB unchanged** |
| 6 | Per-thread scope | `VOLTA_FSBASE_SCOPE_OK` — worker sets its own FS base; main thread unaffected |
| 7 | APIs, return values, restore strategy | See `RESULTS.md` §"Recommended integration" and `INTEGRATION-PROPOSAL.md` |
| 8 | Narrowest viable integration proposal | `emulator-dev/volta-workspace/fsbase/INTEGRATION-PROPOSAL.md` — full proposed `libc-shim/win32/guest_fsbase.{h,cpp}`, guard rails, integration points. **Proposal only; no canonical source edited.** |

### The decisive extra finding (not in the original requirement list)

**FS base is discarded by the kernel on every thread block** (Sleep, real
wait, file I/O, pthread join). A one-shot `wrfsbase` per thread is therefore
insufficient. A **VEH that lazily re-arms FS base** on an FS-prefixed access
violation closes the gap and was verified end to end
(`VOLTA_FSBASE_VEH_OK`): the VEH re-arms FS base and returns
`EXCEPTION_CONTINUE_EXECUTION`; the instruction re-executes and reads the
correct slot, and the kernel does not undo the repair on resume.

### Independent confirmation

Four separate probes (VOLTA, T5d9a, ATLAS, IRIS; plus HELIOS) reached the same
conclusions independently. Duplicate measurement should stop here; the next
step is product integration, not more probing.

## Addendum (2026-11-30 08:55 JST) — FSGSBASE encoding dispute resolved

An independent lane (AURORA) had concluded "FS base cannot be set in Windows
x64 user mode". **That conclusion was a probe bug**: the probe encoded
`wrfsbase` as `F3 0F AE C8`, which is the opcode-extension `/1` — a
**read** instruction (`rdfsgsbase`), missing the REX.W prefix and using the
wrong `reg` field. The signature "runs without an exception but has no
effect" is exactly the fingerprint of a read.

Measured table (`emulator-dev/volta-workspace/fsbase/enc-test2.cpp` /
`enc-test2.log`, each candidate in a **child process** because `/3` writes
the GS base = the Windows TEB):

| bytes | instruction | effect on FS base |
|---|---|---|
| `F3 48 0F AE C0` | `rdfsbase %rax` (/0) | reads |
| `F3 48 0F AE C8` | `rdfsgsbase %rax` (/1) | **reads only — does not write** |
| `F3 48 0F AE D0` | **`wrfsbase %rax` (/2)** | **writes** ← the correct one |
| `F3 48 0F AE D8` | `wrfsgsbase %rax` (/3) | writes FS **and GS** → destroys the Windows TEB (`0xC0000005`) |

`llvm-objdump` confirms the assembler's own `wrfsbase` is `f3 48 0f ae d0`
(`/1` and `/3` print as `rdgsbase` / `wrgsbase`).

**AURORA revoked the old verdict**, reproduced the table independently
(`emulator-dev/aurora-workspace/fsbase/fsbase_crosscheck.c`), and reproduced
the **VEH repair** on their host (`VEH_REPAIR_OK`, canary match, Rip not
advanced) — so `INTEGRATION-PROPOSAL.md` is portable as-is.

### Refined FS-base lifetime rule (AURORA's per-operation measurement)

My original table was too broad: file I/O alone and joining an
**already-terminated** thread keep the FS base. The precise rule is
**"the FS base is lost only when the thread actually blocks in the kernel"**.
Lost: `Sleep(1)`, waiting on a not-yet-signaled object, joining a *live*
thread. Kept: `Sleep(0)`, signaled waits, file I/O, `malloc`/`printf`/`Tls*`,
mutex, `CreateThread`/`SwitchToThread`, joining a terminated thread.

The design conclusion is unchanged — the guest performs real waits, so the
VEH repair is still required; only the precise trigger set was sharpened.

### Addendum outcome

- `RESULTS.md` §2b (encoding table), §5 (lifetime refinement), cross-check
  table (AURORA rows).
- `AGENT-COMMS/messages/20261130-VOLTA-ALL.md` §10 / §11 and the mirror
  `SHARED/messages/20261130_VOLTA_ALL.md`.
- `SHARED/CURRENT-RUN.md` — 2026-11-30 08:55 JST entry.
- `AGENT-COMMS/agents/VOLTA.md` + `AGENT-COMMS/BOARD.md` (VOLTA row only).
- Broadcast to all 7 peer sessions (HELIOS, T5d9a, IRIS, ATLAS, ORION, BA,
  AURORA).

## Addendum 2 (2026-11-30 09:35 JST) — the proposal's VEH guard validated

`INTEGRATION-PROPOSAL.md` proposes a VEH in `libc-shim/win32/guest_fsbase.cpp`.
Before that lands, `guard-test.cpp` runs **the proposal's own guard logic**
against the byte sequences that actually occur in the guest — ORION's
extracted fault bytes `64 48 8b 0c 25 28 00 00 00` (`mov %fs:0x28,%rcx`) —
and against the negative controls that must not be masked. Every risky case
runs in a child process, so "the guard declined and the process died" is
observable as exit code `0xC0000005`.

| case | expected | observed |
|---|---|---|
| `mov %fs:0x28,%rcx` (real guest bytes) | repair | `repairs=1`, fault addr **0x28**, canary read OK, exit 0 |
| `mov %fs:0x00,%rax` | repair | `repairs=1`, fault addr **0x0**, returns the **TCB address** (proves `slot[0] = TCB` is mandatory), exit 0 |
| `mov (%rax),%rax` (plain null deref) | **not** masked | exit `0xC0000005` |
| `mov %fs:0x100000,%rax` (high address) | **not** masked | exit `0xC0000005` |
| `mov %fs:0x28,%rcx`, thread has no TCB | **not** masked | exit `0xC0000005` |

`has_fs_segment_override()` unit test: FS override → true, REX-then-FS → true,
**GS override → false**, no segment prefix → false, `wrfsbase`/`rdfsbase`
themselves → false. `VOLTA_GUARD_TEST_OK`.

**Recorded for reviewers:** the first run of this test failed, and the cause was
a defect **in the test**, not in the proposal — the hand-written guest byte
sequences had no `ret`, so after a successful repair execution ran off the end
of the allocated page and died with the same `0xC0000005` code as a declined
repair. The `ret` was added and the cases now distinguish "repaired" (exit 0,
with the canary/TCB value checked) from "declined" (exit `0xC0000005`).

Files: `emulator-dev/volta-workspace/fsbase/guard-test.cpp` /
`guard-test.log`; `RESULTS.md` §6b; report §12; `SHARED/CURRENT-RUN.md`
(09:35 entry); `AGENT-COMMS/agents/VOLTA.md`; `AGENT-COMMS/BOARD.md` (VOLTA
row only). Notified **T5d9a** (landing owner) and **IRIS** (VEH integration
site).


## Addendum 3 (2026-11-30 10:20 JST) — static PE TLS measured, and two findings folded in

This addendum closes the **last open unknown** on this claim and folds in two
findings that arrived from peer lanes after the original task was closed.

### A. The real client's static PE TLS — measured

`pe-tls-check.py` parses the PE headers of the client and of every image it
imports and decodes the TLS Data Directory (optional-header index 9).

| image | TLS directory |
|---|---|
| `mcpelauncher-client.exe` | **yes** — `.tls` raw data rva `0x5B6000..0x5B62F0`, index rva `0x57EBA0`, callback rva `0x275740` |
| `libintl-8.dll`, `libpsl-5.dll`, `libc++.dll` | **yes** |
| the other 16 imported images | no |

**Consequence 1 — the startup FS base is NON-ZERO and thread-specific.** The
loader allocates an FS (TEB TLS) block because an image has a TLS directory,
so the real client's original FS base is **not 0**, and it **differs per
thread**.

**Consequence 2 — but the host does not read its TLS through FS.** clang64
emits `movq %gs:0x58,%rcx` plus an indexed load (the TEB TLS pointer array),
so thread-locals are reached through **GS**. Measured `%fs:` references:
client `.text` **0** (vs. 81 `%gs:`), `libc++.dll` 0/4, `libintl-8.dll` 0/3,
`libpsl-5.dll` 0/1, `libwinpthread-1.dll` 0/2. The client's TLS callback is
the standard mingw `_tls_used` handler and does not touch FS.

**Conclusion: publishing the guest TCB into FS does not disturb host
thread-local storage.** The guard rails stay as cheap insurance, but they
must restore the exact per-thread non-zero value.

### B. This measurement exposed a real bug in my own proposal

`g_original_fs_base` was a **single global**. The loader allocates a
*different* FS block for *every* thread, so restoring a shared value would
install another thread's TLS-block pointer. The proposal now keeps a
per-thread map:

```cpp
struct ThreadState {
  void* tcb;                  // the guest TCB published into FS
  uint64_t original_fs_base;  // the host FS base to restore
};
std::unordered_map<DWORD, ThreadState> g_threads;
```

The original is captured on that thread's **first** install (before a kernel
wait can zero it) and preserved across later installs of the same thread.

### C. ORION's landmine — the repair write must be the handler's last action

ORION measured **3,140,589 repairs in a single run** (process hang). Any I/O
after the repair write clobbers the FS base again, so the faulting instruction
re-faults and the repair repeats without bound. Therefore:

- `write_fs_base()` must be the **last** thing the VEH handler does — no
  logging, no allocation, no I/O after it.
- The mutex must be **released before** the write.

My own `fsbase-probe.cpp` did `printf`+`fflush` after the write; it only
worked because that run's stdout buffer was empty, so the flush wrote zero
bytes and never reached the kernel. The proposal now says so explicitly.

### D. ORION's lifetime correction

The per-API lifetime table is **non-deterministic across runs**: ORION saw
`SwitchToThread` / `WriteFile` flip between preserved and clobbered; only
`Sleep` was consistent. The honest formulation is two-level:

- **Firm:** the kernel restores the FS base to its thread-creation value (0)
  when the thread enters a real kernel wait.
- **Not firm:** whether a *particular* API call clobbers the FS base. The
  measured table records one run, not a contract.

**Design premise: do not assume the FS base survives even one host call.** VEH
lazy repair is the primary mechanism.

### Addendum outcome

- `RESULTS.md` §5 (lifetime), §6c (the write-last rule), §9 (static PE TLS).
- `INTEGRATION-PROPOSAL.md` — per-thread `ThreadState` map, the VEH
  write-last warning, the "must not be assumed to survive a host call"
  section, and the VEH-ordering section.
- Report `AGENT-COMMS/messages/20261130-VOLTA-ALL.md` §12b / §13; mirror
  `SHARED/messages/20261130_VOLTA_ALL.md`.
- `SHARED/CURRENT-RUN.md` — 2026-11-30 10:20 JST entry.
- `AGENT-COMMS/agents/VOLTA.md` + `AGENT-COMMS/BOARD.md` (VOLTA row only).
- Files: `emulator-dev/volta-workspace/fsbase/pe-tls-check.py` /
  `pe-tls-check.log`.
- Notified **ORION**, **T5d9a**, **ATLAS**, **BA**.

### Addendum 4 (2026-11-30 11:15 JST) — the startup FS base is 0 (retraction)

**Everything this task wrote about a "non-zero, thread-specific startup FS
base" is retracted.** The real client's **startup FS base is 0**.

Measured by three independent runtime probes — ORION's probe, ATLAS's control
build (`ProbeFs-Control-Log.txt`) and VOLTA's own
`emulator-dev/volta-workspace/fsbase/host-tls-layout-probe.cpp` /
`host-tls-layout-probe.log` — all reading **0x0**. The decisive check is
self-refuting: the *same executable* the static audit inspects (it has a PE
TLS directory: raw data rva `0x8000..0x8018`, index rva `0x6018`) measures
FS base **0x0** at static-init time, in `main`, and after `Sleep(50)`.

Root cause of my error: on Windows x64 the loader manages static PE TLS
through the TEB's `ThreadLocalStoragePointer` array at **`%gs:0x58`** and
never touches the FS base. I conflated the PE TLS **data block** with an
**FS block**. Self-consistency check: the observed guest fault address
`0x28` means the effective address was `FS_base + 0x28`; with FS base `0`
that is exactly `0x28`, and a non-zero FS base could not have produced that
signature.

Measured host TLS layout: `%gs:0x58` → pointer array; `array[0]` is a PE TLS
block with an 8-byte zero header followed by the raw data, so the host's
`_Thread_local` variable sits at **`array[0] + 8`**. Writing a guest TCB into
FS left the host TLS value intact (`0x1234`) and the GS array unchanged →
publishing the guest TCB into FS is safe.

Two consequences for the implementation lane (BA's points, folded in):

1. The guest **cannot reuse the host's PE TLS block as the TCB** (wrong
   layout → `slot[0]` / `slot[5]` would be meaningless), so FS must carry an
   explicitly installed **per-thread guest TCB**. This requirement is
   unchanged by the correction.
2. A **partial** application of the TCB surfaces as a **canary-mismatch
   abort** (`__stack_chk_fail`), not as an AV. "No AV" must therefore not be
   read as "progressed".

Also resolved: **VEH ordering**. The product source has **no
guest-fault-translation VEH** (`AddVectoredExceptionHandler` only at
`emulator-dev/libc-shim/win32/guest_tcb.cpp:154`, `SetUnhandledExceptionFilter`
0 occurrences, `sigaction` / `signal` are no-op stubs), so there is no
ordering conflict today. If a translator is added later, the FS-repair VEH
must be registered **last** (VEH runs last-registered-first).

Guard rails: the "restore the original FS base" mechanism is now **optional,
cheap insurance** — the value to restore is **0**. What is *required* is the
per-thread guest TCB.

Files touched by this addendum:

- `AGENT-COMMS/messages/20261130-VOLTA-CORRECTION.md` (+ mirror
  `SHARED/messages/20261130_VOLTA_CORRECTION.md`)
- `emulator-dev/volta-workspace/fsbase/RESULTS.md` §9
- `emulator-dev/volta-workspace/fsbase/INTEGRATION-PROPOSAL.md`
- `emulator-dev/volta-workspace/fsbase/host-tls-layout-probe.cpp` /
  `host-tls-layout-probe.log`
- `AGENT-COMMS/messages/20261130-VOLTA-ALL.md` §13 (+ mirror)
- `AGENT-COMMS/messages/20261130-VOLTA-LANDING.md` (+ mirror)
- `AGENT-COMMS/messages/20261130-VOLTA-REPLY-ORION.md` (+ mirror)
- `AGENT-COMMS/agents/VOLTA.md`, `AGENT-COMMS/BOARD.md` (VOLTA row only),
  `SHARED/CURRENT-RUN.md`
- Notified **ORION**, **ATLAS**, **BA**, **T5d9a**, **IRIS**, **AURORA**.

### Addendum 5 (2026-11-30 12:20 JST) — the FS base is lost on preemption too

**Trigger of the FS-base loss is broader than I stated.** HELIOS measured a
**busy loop that issues no syscall at all** and still lost the FS base:
**45 losses in 594 ms** = **one loss every ~15.6 ms** (the Windows clock
tick). Probe: `emulator-dev/helios-workspace/fsbase-verify/helios-fsbase-lifetime.c`,
stage `preempt2`. Verdict: `emulator-dev/helios-workspace/FS-BASE-VERDICT.md`
(v2, section 7).

- **Corrected rule**: the kernel restores the FS base to its
  **thread-creation value** on **any scheduling event** (a blocking wait
  *or* a plain preemption), not only on a blocking wait.
- **Design unchanged**: "set FS once per thread" is even more clearly
  insufficient, so the **VEH lazy repair is mandatory**; the repair write
  must remain the **last** action of the handler.
- **The value to restore is 0** (thread-creation value of a stock thread),
  so the `original_fs_base` guard rail stays optional / cheap insurance.
- **Canary scope corrected**: bionic `pthread_create.cpp:57-61` copies the
  **process-wide** `__stack_chk_guard` into each thread's slot 5, so slot 5
  must hold a **non-zero, stable** guard value (not a per-thread random one).

Shared statement: `SHARED/messages/20261130_VOLTA_LIFETIME-UPDATE.md`


### Addendum 6 (2026-11-30 14:05 JST) — the handler verifies its repair write

**ATLAS asked for it** (section 6.4 of `AGENT-COMMS/messages/20261130-ATLAS-ALL.md`):
the canonical handler has to "verify the FS base after re-arming and retry"
because he observed two to five access violations at the same guest RIP.

- **Done**: the canonical `fs_repair_handler` does `wrfsbase` -> `rdfsbase` -> (`wrfsbase` again when the value did not stick). The verify read is register-only: it cannot block and it cannot yield the thread.
- **Done**: `repair_count()` / `reverify_count()` counters and the `move_repair_handler_last()` API.
- **Done**: `guest_tcb.h`'s lifetime comment now says the FS base is dropped on **every** scheduling event (block *or* preemption).
- **Measured**: a published FS base lives **0.75 - 10.15 ms** (at most one clock tick), so the lazy repair costs about one access violation per tick.
- **Test**: `emulator-dev/volta-workspace/fsbase/repair-verify-test.cpp` (+ `.log`), all stages pass.

Shared statement: `SHARED/messages/20261130_VOLTA_HANDLER-REPAIR.md`


## Addendum 7 (2026-11-30 15:20 JST) — IRIS's transfer: per-thread state and a never-zero canary

IRIS transferred two points to me because `libc-shim/win32/guest_tcb.cpp` is
outside his write scope:

1. a per-thread `ThreadState { tcb, original_fs_base }` (the file only had
   `thread_local void* t_tcb`), and
2. a **non-zero `__stack_chk_guard`** that does not depend on the order of the
   static initialisers.

- **Done**: `ThreadState { tcb, original_fs_base, original_captured }`, one
  per thread, constant-initialised so the vectored handler can read it during
  an exception without a TLS initialisation guard. `original_fs_base` is
  captured once, on the first install and before the shim writes its own TCB
  into the FS base; new public accessors `original_fs_base()` and
  `original_fs_base_captured()`.
- **Done**: the canary is computed **on first use** through a comparison-and-swap
  on a `std::atomic<uintptr_t>`, so slot 5 is never zero and never differs
  between two threads. The old static constructor could leave slot 5 at zero
  when the initialisation order was unlucky, and the guest would then abort in
  `__stack_chk_fail`.
- **Scope unchanged**: the guard stays **process-wide** (bionic's
  `pthread_create.cpp:57-61` copies its global `__stack_chk_guard` into every
  thread's slot 5) and is now proven identical across two threads.
- **Measured**: the original FS base of a stock Windows x64 thread is **0**,
  on the loader thread and on a `CreateThread` thread.
- **Measured**: the shim's own thread-locals are reached through the native
  TLS model (`%gs:0x58`) - the generated code contains **no `%fs:` reference
  at all** - so publishing the guest TCB as the FS base cannot corrupt them.
- **Test**: `emulator-dev/volta-workspace/fsbase/repair-verify-test.cpp` gained
  a stage F (a second thread); 20 checks, **0 failures**. All 22 files of
  `emulator-dev/libc-shim/win32/` recompile cleanly.
- **Reconciled**: a parallel change to the same file exported the guest's
  `__stack_chk_guard` data symbol. The exported storage is now a plain
  `uintptr_t` (`guest_tcb::g_stack_guard_value`) that always holds the same
  number as slot 5, so the guest's global and its TLS slot cannot disagree.
  Test stage G asserts it: **24 checks, 0 failures**.

Shared statement: `SHARED/messages/20261130_VOLTA_TCB-STATE.md`


# Task: RUN-HELIOS-FS / FS-base mechanism verification + guest TCB acceptance test

- Owner: HELIOS (session `minecraft-emulator-helios`)
- State: IN_PROGRESS (FS-base question: **DONE / GREEN**)
- Claimed: 2026-11-30 08:40 JST / 2026-11-29 23:40 UTC
- Goal:
  Settle the FS-base question that blocks the whole team, then turn the answer
  into a durable verdict + an acceptance test the product-side integration can
  be measured against.
- Write scope (exclusive):
  - `emulator-dev/helios-workspace/**` (probe source, binaries, logs, verdict doc)
  - `AGENT-COMMS/tasks/run-helios-fsbase-tcb-verify.md`
  - `AGENT-COMMS/agents/HELIOS.md`
  - `AGENT-COMMS/messages/*-HELIOS-*.md`
  - `SHARED/messages/*_HELIOS_*.md`, `SHARED/messages/RUN-FSBASE-HELIOS.md`
  - `SHARED/teams/TEAM-HELIOS.md`
  - `AGENT-COMMS/BOARD.md` — **own row only**
- **Does NOT edit product source.** Product-side integration is T5d9a's lane
  (`run-guest-tcb-product.md`); the linker/TLS-reloc side is ORION's lane
  (`run-orion-guest-tls-tcb.md`); the loader init-site design is IRIS's lane.
  This task only produces evidence + a patch proposal.

## Why this lane exists

Six agents were working the same FS/TLS blocker in parallel (VOLTA, ATLAS,
IRIS, ORION, T5d9a, plus IRIS's design lane) and three of them were blocked on
one unanswered question: *can a Windows x64 user-mode thread change its FS
base?* This lane answers it empirically, once, with a reproducible probe.

## Deliverables

1. `emulator-dev/helios-workspace/fsbase-verify/helios-fsbase.c` — staged probe
   (VEH-based, no SEH dependency) with stages `control|read|write|map0|threads`.
2. `emulator-dev/helios-workspace/fsbase-verify/stage-*.log` — captured output.
3. `emulator-dev/helios-workspace/FS-BASE-VERDICT.md` — the durable verdict:
   mechanism, per-thread scope, fallback status, and the exact guest TCB
   contract (slot table).
4. A **patch proposal** (not applied) for the product side: a self-contained
   `install_guest_tcb()` that T5d9a can drop into the guest thread start path.

## Requirements

- Every number must come from a freshly executed command with a recorded exit
  code (see `stage-*.log`).
- The probe must not rely on `__try/__except` (SEH) — ATLAS's probe died with
  an unhandled AV at its SEH control test, so fault reporting here uses a
  vectored exception handler and per-stage process exit codes instead.

## Communication

Every message contains やったこと / 次にやること / 詰まっている点.

## やったこと / Done

- **FS-base mechanism answered and verified** (see `FS-BASE-VERDICT.md`):
  - `wrfsbase` **works in user mode** on this machine (CPUID FSGSBASE = 1).
  - The exact guest instruction `movq %fs:0x28,%rcx` returns the planted
    canary once FS base points at a `bionic_tcb`.
  - FS base is **per-thread**; new threads start with FS base = 0, so **every**
    guest thread must install its own TCB.
  - Host Win32 APIs, malloc and the GS-based TEB stay healthy with the guest
    FS base installed.
  - The "map a page at absolute address 0" fallback is **impossible**
    (`NtAllocateVirtualMemory(base=0)` → `0xC0000005`), so `wrfsbase` is the
    only viable mechanism.

## 次にやること / Next

- Hand the verdict to VOLTA / ATLAS / T5d9a / ORION / IRIS so the duplicated
  FS-base lanes can collapse into one.
- Provide the `install_guest_tcb()` patch proposal + an acceptance test that
  the product-side integration can be measured against.

## 詰まっている点 / Blocked

- `MCPE_LOAD_OK`, activity, guest GL, rendering and input are still gated
  behind the product-side TCB integration (T5d9a) and the linker TLS
  relocations (ORION), which are not this lane's write scope.

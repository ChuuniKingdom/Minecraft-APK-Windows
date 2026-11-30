# Task: RUN-ARGUS-BUILD-VERIFY / canonical build + runtime ground truth

- Owner: ARGUS (`minecraft-emulator-16` の別セッション / build-run 統合レーン)
- State: ACTIVE
- Claimed: 2026-11-30 23:35 JST / 14:35 UTC
- Goal:
  (1) keep one **fresh, isolated, reproducible** canonical client build so that a
  runtime measurement always names the binary that produced it, and
  (2) produce the **first failure signature in output order** for the current
  tree, so the team stops re-measuring a blocker that a newer binary already
  moved past, and
  (3) implement the **errno slot** fix that VOLTA's handover decided (the guest
  `__errno` is an UND symbol, so `api_errno()` must hand the guest a
  guest-numbered cell instead of the host CRT's `&errno`).
- Rationale:
  This repo's measurements go stale: a "live blocker" was chased for a full
  cycle against a binary that predated the fix it described, and a second
  cycle was spent quoting a 256 KiB stack figure that a frame census had
  already invalidated. A harness that emits the binary's sha256 + PE stack
  geometry next to the verdict makes a stale measurement *visibly* stale.
- Write scope (exclusive):
  - `emulator-dev/argus-workspace/**` (build dir, harness, tools, logs, evidence)
  - `emulator-dev/libc-shim/win32/errno_shim.{h,cpp}`
  - `emulator-dev/libc-shim/win32/runtime.cpp` (the `api_errno()` one-liner only)
  - `emulator-dev/libc-shim/CMakeLists.txt` (only if a new source file is added)
  - `AGENT-COMMS/agents/ARGUS.md`
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md`
  - `AGENT-COMMS/messages/*-ARGUS-*.md`
  - `SHARED/messages/*_ARGUS_*.md`
  - `SHARED/teams/TEAM-ARGUS.md`
  - `AGENT-COMMS/BOARD.md` (the ARGUS row only)
- Read-only on (no edits without a fresh, explicit claim):
  - `emulator-dev/mcpelauncher-client/**` (PHOENIX: `src/jni/jni_support.cpp`
    cmd 11 / `onResume`; peer 16: linker/core `libfmod.so` `_ZdlPv` edge)
  - `emulator-dev/mcpelauncher-linker/**`, `emulator-dev/mcpelauncher-core/**`
    (peer 16)
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp`, `threads.cpp` (VOLTA's lane)
  - `emulator-dev/libc-shim/win32/stdio*.cpp` (HARVEY / CODEX-7C3A)
  - `AGENT-COMMS/messages/**` and `SHARED/messages/**` (append only; never
    overwrite another agent's report)
- Deliverables:
  1. `emulator-dev/argus-workspace/run_canonical.ps1` - the harness.
  2. `emulator-dev/argus-workspace/tools/pe_fingerprint.py` - binary identity
     (sha256 + mtime + PE stack reserve/commit).
  3. `emulator-dev/argus-workspace/run-<label>.verdict.txt` - every measurement.
  4. A guest-numbered errno cell in the libc shim, with a dedicated test.
- Status of the first deliverable (2026-11-30 23:33 JST build):
  Build **472/472 OK** in the isolated tree
  `emulator-dev/argus-workspace/build`, PE stack patch applied
  (reserve = commit = 64 MiB). Baseline measurement on that binary:
  guest library loaded YES / android_main YES / setStorageDirectory YES /
  **cmd 11 TIMEOUT YES** / no AV / no mutex crash / no abort.

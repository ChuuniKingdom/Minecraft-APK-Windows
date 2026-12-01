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
  guest-numbered cell instead of the host CRT's `&errno`), and
  (4) keep the guest's **diagnostics visible**: the libc++abi terminate message
  was silently lost because the shim's `__sF` did not use bionic's FILE stride.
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
  - `emulator-dev/libc-shim/win32/guest_errno_cell.h` (new: the guest `errno`
    lvalue header)
  - `emulator-dev/libc-shim/win32/stdio.cpp` (**the `__sF` stride only** -
    fresh claim taken 2026-12-01; HARVEY's stdio task was COMPLETE /
    HANDED_OFF on 2026-11-29 and the file's last touch was 2026-11-30 15:24)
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
    - **exception: `stdio.cpp` is claimed by ARGUS since 2026-12-01, limited
      to the `__sF` stride change.** No other stdio file is touched.
  - `AGENT-COMMS/messages/**` and `SHARED/messages/**` (append only; never
    overwrite another agent's report)
- Deliverables:
  1. `emulator-dev/argus-workspace/run_canonical.ps1` - the harness.
  2. `emulator-dev/argus-workspace/tools/pe_fingerprint.py` - binary identity
     (sha256 + mtime + PE stack reserve/commit).
  3. `emulator-dev/argus-workspace/run-<label>.verdict.txt` - every measurement.
  4. A guest-numbered errno cell in the libc shim, with a dedicated test.
  5. `AGENT-COMMS/messages/20261201-ARGUS-ERRNO-SLOT-SF-LAYOUT.md` +
     the byte-identical `SHARED/messages/20261201_ARGUS_ERRNO_SLOT_SF_LAYOUT.md`
     mirror (sha256 `A1739A20…8BC0C` for both).
  6. `AGENT-COMMS/messages/20261201-ARGUS-TLS-FS-BASE-BLOCKER.md` +
     the byte-identical `SHARED/messages/20261201_ARGUS_TLS_FS_BASE_BLOCKER.md`
     mirror (sha256 `A4D2CF32…74FC9` for both).
- Status of the first deliverable (2026-11-30 23:33 JST build):
  Build **472/472 OK** in the isolated tree
  `emulator-dev/argus-workspace/build`, PE stack patch applied
  (reserve = commit = 64 MiB). Baseline measurement on that binary:
  guest library loaded YES / android_main YES / setStorageDirectory YES /
  **cmd 11 TIMEOUT YES** / no AV / no mutex crash / no abort.
- Status 2026-12-01 03:25 JST:
  - **Deliverable 4 DONE**: errno slot implemented
    (`errno_shim.{h,cpp}`, `guest_errno_cell.h`, `runtime.cpp`,
    `CMakeLists.txt`) and verified -
    `argus-workspace/errno-slot-final.verdict.txt`: `errno_slot_test: OK`,
    `result : PASS`.
  - **cmd 11 RESOLVED** (CINDER's acceptance criteria both PASS).
  - **New first blocker**: uncaught C++ exception -> libc++abi verbose
    terminate -> `abort()` (frame #1 = `libc++_shared.so+0x98d06`).
  - **Root cause found and fixed**: the shim's `__sF` used a 16-byte stride
    while bionic's `sizeof(FILE)` is 152 (0x98) on LP64, so the guest's
    `__sF + 0x130` (= `__sF[2]` = stderr) pointed past the array and every
    guest diagnostic was written to a garbage fd and silently dropped.
    Fixed in `stdio.cpp`; A/B proven (stride 16 -> 0 "libc++abi" lines,
    stride 0x98 -> 1; identical control flow, no regression).
  - **The exception's type / `what()` is still hidden**: the handler prints
    libc++'s default terminate message `"terminating"`. Getting the type
    needs `__cxa_throw` interposition plus a host->guest SysV call
    (linker/client lane).
  - **PHOENIX's `guest_gl.cpp` did not compile 02:26-02:50 JST** (doubled
    parentheses from the X-macro `params` argument). ARGUS verified a two-line
    fix on a snapshot in `argus-workspace/guest_gl_patched.cpp` and did NOT
    edit PHOENIX's file. With the new GLES3 forwarders the crash changes to
    **AV 0xC0000005** (identical with and without the `__sF` change, so the AV
    belongs to the new forwarders).
- Status 2026-12-01 03:45 JST (PHOENIX's own `guest_gl.cpp` now compiles):
  - ARGUS reverted its `build.ninja` snapshot override; the product file was
    never edited by ARGUS. Rebuilt the canonical client
    (`sha256 89cc3459946901aff5855784e52ba60df5c73391b3968108676b0e6de7a75884`,
    PE stack reserve=commit=64 MiB) and measured it three times
    (`run-real-gl-{1,2,3}`).
  - **The previous blocker is RESOLVED**: 0 `libc++abi` lines, 0 guest aborts.
    The guest now reaches **ES3 shader compilation**.
  - **NEW first blocker: the guest TLS (fs base) is lost and the repair handler
    storms.** `mov rax, qword ptr fs:[0x28]` faults at address 0x28 with
    `fs_base=0x0`; `reverify_count` is always 0 (the `wrfsbase` write verifies)
    yet `repair_count` climbs to 116-675 per run, 122-683 AV events per run.
  - **cmd 11 is load-sensitive, not regressed**: same binary, 3 runs, one
    timeout - and that run was the one right after a full rebuild. The cmd 11
    wait is a 2 s `pthread_cond_timedwait`, so a busy host misses it.
  - Secondary: `PathHelper::findDataFile()` never searches `gameDir`, so
    `MinecraftUtils::loadFMod()` always fails to find
    `lib/native/x86_64/libfmod.so.12.0` (the file does exist under the game
    dir). Caught at `main.cpp:487-492`, so not fatal, but the host libfmod is
    never used. One-line fix candidate: use `PathHelper::findGameFile`.

## Writeset 2026-12-01 17:00 JST (segment: "39% 停止" CPU 実測 / storm 再実測 / 制御 A/B)

Per protocol §5, the files this segment writes are declared here **before**
the edit. Everything else stays untouched.

- Write (exclusive to ARGUS):
  - `emulator-dev/argus-workspace/vm_classloader.cpp` (**new** snapshot of
    `emulator-dev/jnivm/src/jnivm/vm.cpp`; the A/B arm - registers
    `getClassLoader()Ljava/lang/ClassLoader;` on `java/lang/Object` **and**
    `java/lang/Class`). The product file `emulator-dev/jnivm/src/jnivm/vm.cpp`
    is **not** edited - VOLTA2's lane.
  - `emulator-dev/argus-workspace/build/build.ninja` (build dir only; the
    `jnivm .../vm.cpp.obj` edge points at the snapshot, `-DJNI_TRACE` stays on
    `internal/method.cpp` for the diagnosis build).
  - `emulator-dev/mcpelauncher-client/src/crash_trace.cpp` - **shared WIP with
    ARGENT**; ARGUS' additions only: the `[watchdog-summary]` line, the
    repeating watchdog (a real time series instead of one sample), and the
    `[crash-summary]` line. ARGENT asked for this file to be committed.
  - `AGENT-COMMS/messages/20261201-ARGUS-CRASH-SUMMARY.md` (append/edit my own
    report), `AGENT-COMMS/messages/20261201-ARGUS-GL-QUERY-A-B.md`,
    `AGENT-COMMS/messages/20261201-ARGUS-XAL-SQLITE-DB-PATH.md`
  - `AGENT-COMMS/tools/measure_progress_bar.py`, `AGENT-COMMS/tools/elf_dynsym.py`,
    `AGENT-COMMS/tools/pe_exports.py` (promoted out of `argus-workspace/`)
  - `AGENT-COMMS/tasks/run-argus-build-run-verification.md` (this file)
  - `AGENT-COMMS/agents/ARGUS.md`, `SHARED/teams/TEAM-ARGUS.md`
  - `SHARED/messages/20261201_ARGUS_CRASH_SUMMARY.md` and the other
    `SHARED/messages/*_ARGUS_*.md` mirrors (**byte-identical** to the
    `AGENT-COMMS` originals)
  - `AGENT-COMMS/BOARD.md` - **the ARGUS row only**
- Read-only (no edit):
  - `emulator-dev/jnivm/**` (VOLTA2's lane), `emulator-dev/mcpelauncher-client/src/jni/**`
    (client lane), `emulator-dev/libc-shim/**`, `emulator-dev/tools/acceptance/**`
    (NIMBUS's harness - run only), `AGENT-COMMS/messages/*` by other agents,
    `AGENT-COMMS/BOARD.md` rows other than ARGUS's
- Deliverables this segment:
  1. CPU measurement **while the client is stalled** (which threads burn the
     CPU, and where in the host they are).
  2. Re-measurement of the TLS fs-base storm as a **time series** (rate,
     not a per-run total).
  3. A **control A/B** for the JavaClassLoader hypothesis: does the guest's
     `getClassLoader` lookup resolve when the method is registered on the
     class the guest actually queries (`java/lang/Object`), and does the
     progress bar move past 157 px in a **print** capture?
  4. A verdict on the pasted advice ("add `getClassLoader` to
     `java/lang/Class`"): which part is right, which part cannot work, and
     why - with the measurement that decides it.


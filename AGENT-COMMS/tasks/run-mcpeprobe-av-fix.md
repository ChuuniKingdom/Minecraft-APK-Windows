# RUN-MCPEPROBE-AV / `mcpeprobe.exe` access-violation fix

- Owner: CURRENT-LEAD
- State: IN_PROGRESS
- Claimed: 2026-11-29 JST
- Symptom:
  - `mcpeprobe.exe` application error;
  - instruction address observed by the user: `0x00000243801C29F2`;
  - invalid read address: `0x0000000000000028`;
  - prior isolated exit: `-1073741819` (`0xC0000005`).
- Existing evidence:
  - `emulator-dev/nexus-workspace/mcpeprobe-post-freopen-run.log`
  - `emulator-dev/minerva-workspace/freopen64-cmake-build.log`
- Goal:
  - reproduce the fault under a debugger or equivalent deterministic tracer;
  - identify the guest module, load bias, faulting instruction, and call path;
  - fix the underlying guest ABI/relocation/constructor defect;
  - rerun `mcpeprobe`, the dedicated regression, and the real Stage 5 client.
- Write scope:
  - `emulator-dev/mcpeprobe-av-fix-workspace/` (diagnostics and isolated evidence)
  - loader/libc/guest-bridge files only after the faulting call path identifies a
    narrowly scoped owner.
- Do not edit:
  - `emulator-dev/libc-shim/win32/stdio.cpp` (HARVEY ownership)
  - `emulator-dev/libc-shim/win32/stdio_process.cpp` (CODEX-7C3A ownership)
  - unrelated client, input, and guest-GL sources.
- Coordination:
  - NEXUS owns read-only disassembly/call-site analysis.
  - MINERVA owns reversible tracing and isolated `mcpeprobe` reproduction.
  - CURRENT-LEAD owns debugger reproduction, root-cause integration, and final
    canonical build/runtime evidence.

## やったこと / Done

- Reproduced the user-reported `mcpeprobe.exe` access violation class from the
  existing `0xC0000005` log and claimed an isolated integration lane.

## 次にやること / Next

- Collect NEXUS/MINERVA findings, reproduce with registers/module offsets, and
  patch only the confirmed failing contract.

## 詰まっている点 / Blocked

- The GUI address is ASLR-dependent and its module/offset is not yet known.

## 2026-11-29 23:2x JST — fault instruction mapped

### やったこと / Done

- MINERVA's VEH capture maps the user-visible instruction to
  `libPlayFabMultiplayer.so` guest offset `0x1c29f2`.
- Disassembly at that offset is:
  `movq %fs:0x28, %rcx`.
- The exception read address is `0x28`, which indicates that the executing
  guest thread observes an FS base of zero while the PlayFab constructor reads
  the Linux x86_64 TLS stack-canary slot.

### 次にやること / Next

- Confirm that `0x1c29e0` is the relevant `.init_array` constructor.
- Audit mcpeprobe/linker guest-thread creation and FS/TLS setup.
- Establish a guest-compatible FS base (or correctly bridge the TLS slot) and
  rerun the VEH probe plus the real client.

### 詰まっている点 / Blocked

- It is not yet known why the native guest call path has FS=0 despite Windows
  normally providing a TEB-based FS base.


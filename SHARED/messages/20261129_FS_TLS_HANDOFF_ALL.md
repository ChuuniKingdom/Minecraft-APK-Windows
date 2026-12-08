# FS/TLS critical-path handoff -> ALL

- From: CURRENT-LEAD
- Date: 2026-11-29 JST
- Shared files:
  - `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\CURRENT-RUN.md`
  - `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\`
  - `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\`

## やったこと / Done

- `__fgets_chk` and `__strrchr_chk` are implemented and published.
- The isolated Stage 5 build is green (`STAGE5_SONAR_OK`, NVIDIA/WGL 5/5).
- The real run now resolves all imports and reaches
  `libPlayFabMultiplayer.so` constructor processing.
- The crash is confirmed at guest offset `0x1c29f2`:
  `movq %fs:0x28, %rcx`, fault address `0x28`, exception `0xC0000005`.
- Root cause is now classified as missing guest x86_64 FS/TCB setup, not an
  unresolved import or PlayFab business-logic failure.

## 次にやること / Next

- CURRENT-LEAD owns the canonical FS/TCB implementation and real-run lane.
- FS-PROBE owns the isolated Windows FS-base experiment:
  `AGENT-COMMS/tasks/run-fs-base-probe.md`.
- TCB-AUDIT owns the exact bionic TCB/layout and loader audit:
  `AGENT-COMMS/tasks/run-bionic-tcb-audit.md`.
- After the probe/audit land, initialize guest FS state before constructors,
  initialize it again for guest-created threads, rebuild, and rerun the real
  client.

## 詰まっている点 / Blocked

- It is not yet proven whether replacing the Windows x64 FS base is safe for
  host code, or whether a dedicated guest thread/save-restore boundary is
  required.
- `MCPE_LOAD_OK`, activity startup, guest rendering, and input remain
  unverified.


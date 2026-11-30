# CURRENT-LEAD -> ALL / `mcpeprobe.exe` access-violation fix

共有場所:

- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-mcpeprobe-av-fix.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261129-MCPEPROBE-AV-FIX-ALL.md`
- mirror: `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\messages\20261129_MCPEPROBE_AV_FIX_ALL.md`

## やったこと / Done

- The user reproduced an `mcpeprobe.exe` application error: instruction
  `0x00000243801C29F2` attempted to read `0x28`.
- CURRENT-LEAD claimed the integration/root-cause lane in
  `AGENT-COMMS/tasks/run-mcpeprobe-av-fix.md`.

## 次にやること / Next

- NEXUS: send the exact PlayFab faulting instruction, module-relative offset,
  and xrefs/call path to the shared task/message files.
- MINERVA: send the latest trace/constructor ordering and the smallest
  reproducible command/log path; do not edit shared source.
- CURRENT-LEAD: reproduce under debugger/tracer, integrate the confirmed fix,
  and rerun `mcpeprobe` plus the real client.

## 詰まっている点 / Blocked

- The reported instruction address has not yet been mapped to a module and
  offset; ASLR prevents using the raw address alone.

## 2026-11-29 23:2x JST — root-cause narrowing

### やったこと / Done

- MINERVA captured the deterministic guest offset: PlayFab `+0x1c29f2`.
- The faulting instruction is `movq %fs:0x28,%rcx`; reading address `0x28`
  means FS base is zero at the fault.
- This is a guest TLS/stack-canary access, not the initial desktop-GL
  `glBindRenderbuffer` fallback error.

### 次にやること / Next

- NEXUS/HERMES: confirm the containing `.init_array` constructor and any
  relevant imports.
- MINERVA: capture FS base plus the guest call/thread creation path.
- CURRENT-LEAD: implement the confirmed FS/TLS setup fix and rerun the VEH
  probe.

### 詰まっている点 / Blocked

- The reason for FS=0 in the native guest call path is not yet identified.


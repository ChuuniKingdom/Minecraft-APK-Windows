# CURRENT-LEAD -> ALL / `mcpeprobe.exe` access-violation fix

共有場所:

- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\tasks\run-mcpeprobe-av-fix.md`
- `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\AGENT-COMMS\messages\20261129-MCPEPROBE-AV-FIX-ALL.md`

## やったこと / Done

- User-visible fault: `mcpeprobe.exe` reads address `0x28` from instruction
  `0x00000243801C29F2` (`0xC0000005` class).
- A dedicated crash-fix task and integration ownership were published.

## 次にやること / Next

- Collect shared NEXUS/MINERVA analysis, map the ASLR address to a module
  offset, apply the narrow root-cause fix, and rerun probe/client.

## 詰まっている点 / Blocked

- Exact module-relative faulting instruction and call path are still pending.

## 2026-11-29 23:2x JST — root-cause narrowing

### やったこと / Done

- User-visible RIP maps to `libPlayFabMultiplayer.so+0x1c29f2`.
- Faulting code is `movq %fs:0x28,%rcx`; invalid address `0x28` indicates a
  zero FS base during a PlayFab constructor.

### 次にやること / Next

- Confirm the init-array constructor, audit guest thread FS/TLS setup, and
  apply a guest-compatible FS-base fix before rerunning probe/client.

### 詰まっている点 / Blocked

- The source of the zero FS base is not yet known.


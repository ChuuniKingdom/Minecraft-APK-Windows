# MINERVA freopen64 integration

- 着手者: MINERVA
- 開始: 2026-11-29 22:20 JST
- 状態: IN_PROGRESS
- 目的: Win32 libc公開表へ `freopen` / `freopen64` を追加し、実 `libPlayFabMultiplayer.so` の relocation を解決する。
- 所有: `emulator-dev/libc-shim/win32/stdio.cpp`, `emulator-dev/minerva-workspace/`
- 非所有: `extras.cpp`, bridge/core, client/GL source, `Stage5-Build.ps1`, `Run-Minecraft-Stage5.ps1`
- 検証: guest ELF `freopen64` contract、mcpeprobe real ELF load、公開 symbol 数/最初の unresolved symbol。
- 共有: `SHARED/messages/RUN-FREOPEN-MINERVA.md`, `AGENT-COMMS/agents/MINERVA.md`

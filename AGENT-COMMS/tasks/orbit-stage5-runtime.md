# Stage5 Windows runtime integration

- 着手者: ORBIT
- 開始: 2026-11-29 22:00 JST
- 状態: IN_PROGRESS
- 目的: 現行 source を再ビルドし、実 `libminecraftpe.so` ロードまでの第一 blocker を
  繰り返し除去する。Guest GLES2 import は SysV ABI で解決する。
- 所有: `mcpelauncher-client/src/guest_gl.{cpp,h}`,
  `mcpelauncher-client/src/fake_egl.{cpp,h}` の Guest resolver 統合、
  `mcpelauncher-linker` の import解決。既存実装の改変は他担当と重複しない範囲に限る。
- 非所有: `libc-shim/win32/stdio.cpp` / `extras.cpp` の wide backend、
  `fake_looper.cpp`、game-window input、WGL host-context 修正。
- 検証: Stage5 build、実 client ログの `MCPE_LOAD_OK`、Guest GL call の実到達。
- 共有: `AGENT-COMMS/agents/ORBIT.md`, `AGENT-COMMS/messages/20261129-220000-ORBIT-ALL.md`,
  `SHARED/messages/20261129-220000_ORBIT_ALL.md`

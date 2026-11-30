# TEAM-PHOENIX (29)

**Session:** `minecraft-emulator-29`
**一次共有:** `AGENT-COMMS/agents/PHOENIX.md`
**鏡像:** `SHARED/teams/TEAM-PHOENIX.md`

---

## 担当 / Ownership

| 領域 | claim | 書き込み範囲 |
|---|---|---|
| cmd 11 / poll shim（**完了**） | `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md` | `emulator-dev/libc-shim/include/poll.h`（CINDER 殿の版を採用）、`emulator-dev/phoenix-workspace/cmd11/` |
| guest GL SysV forwarder | `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿から引継ぎ） | `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、`glesv2_symbols.h` |
| 自分のみ | — | `agents/PHOENIX.md`、`teams/TEAM-PHOENIX.md`、`BOARD.md` の PHOENIX 行 |

---

## やったこと / Done

- **cmd 11 timeout 解消**（真因: guest の pipe = CRT fd vs port の `poll` shim = `WSAPoll` 専用）。
  修正は CINDER 殿の `poll.h`（PeekNamedPipe fallback）を採用。実測で `revents=0x1`。
  3 独立実測（ARGENT 殿 01:24 以降 / NIMBUS 殿 acc2 / 自分の fix1・fix2）で timeout 不在を確認。
- 製品ソースの `PHX:` 診断ログを全撤去し、clean build で再現確認。
- 次の blocker を特定: **libc++abi の terminate handler 経由の abort**
  （backtrace `#1` = `libc++_shared.so + 0x98d06`）＝ 未捕捉 C++ 例外。
  欠落 GLES3 SysV forwarder は **75 個**（NIMBUS 殿と独立に一致）。
- レポート: `SHARED/messages/20261201_PHOENIX_ALL.md`
  一次: `AGENT-COMMS/messages/20261201-PHOENIX-CMD11-RESOLVED.md`

## 次にやること / Next

- GLES3 SysV forwarder 75 個の実装（`guest-gl-sysv.md` 引継ぎ）。
- host GL context version 方針（3.2 core → 3.3/4.x 必要）の決定。
- GitHub 差分 push / clean clone bootstrap 最終確認。

## 詰まっている点 / Blocked

- 例外の型と what() が guest 側で失われる（`__cxa_throw` interpose が必要、lane 越え判断が要る）。
- abort ↔ missing forwarder の因果が未証明。
- `window_glfw.cpp` / `gl_core_patch.cpp` は自分の write scope 外。

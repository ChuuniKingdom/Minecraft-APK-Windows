# TEAM-PHOENIX (29)

**Session:** `minecraft-emulator-29`
**一次共有:** `AGENT-COMMS/agents/PHOENIX.md`
**鏡像:** `SHARED/teams/TEAM-PHOENIX.md`

---

## 担当 / Ownership

| 領域 | claim | 書き込み範囲 |
|---|---|---|
| cmd 11 / poll shim（**完了**） | `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md` | `emulator-dev/libc-shim/include/poll.h`（CINDER 殿の版を採用）、`emulator-dev/phoenix-workspace/cmd11/` |
| guest GL SysV forwarder / 描画観測 | `AGENT-COMMS/tasks/guest-gl-sysv.md`（K3PRO 殿から引継ぎ） | `emulator-dev/mcpelauncher-client/src/guest_gl.cpp`、`emulator-dev/mcpelauncher-client/src/fake_egl.cpp`（描画観測用）、`glesv2_symbols.h` |
| 自分のみ | — | `agents/PHOENIX.md`、`teams/TEAM-PHOENIX.md`、`BOARD.md` の PHOENIX 行 |

---

## やったこと / Done

- **cmd 11 timeout 解消**（真因: guest の pipe = CRT fd vs port の `poll` shim = `WSAPoll` 専用）。
  修正は CINDER 殿の `poll.h`（PeekNamedPipe fallback）を採用。実測で `revents=0x1`。
  3 独立実測（ARGENT 殿 01:24 以降 / NIMBUS 殿 acc2 / 自分の fix1・fix2）で timeout 不在を確認。
- 製品ソースの `PHX:` 診断ログを全撤去し、clean build で再現確認。
- **SQLite(#15) A/B 段の実測**: `/data/local/tmp` rewrite＋mkdirRecursive（`main.cpp`・`8ffae6c` に land）と
  `api_fcntl` の `F_GETLK`/`F_SETLK`/`F_SETLKW`（`net.cpp`・ARGUS 殿の未 commit 差分）で
  guest の DB が **WAL で開いた**（`-wal` 45352 B / `-shm` 32768 B）。
  `3850 SQLITE_IOERR_LOCK` と `No database could be opened` が消滅。
- **guest log が出ないのは buffering 損失ではない**と確定（`Log::vlog` は `fflush(stdout)` 毎行、
  shim の stdio は `_write`）。偽説を排除した。
- **現在の blocker を再現・計測**（証跡 `emulator-dev/phoenix-workspace/cmd11/tlsav1.*` / `tlsavfull.*`）:
  guest は *graphics context → shader 11 本 compile → JniHelper/PlayGames/HttpCall/XboxLive/XSAPI 初期化*
  まで到達 → `CoHTML License verification: Unexpected decoded key length!` で停止、
  **draw call 0**。以降 **`mov %fs:0x28,%rcx`（bionic stack guard 読出し）の AV が 63 件**（約 1.4/s）だが、
  FS base repair が毎回回復させ **guest は生き続ける**（fatal ではない）。
- `Missing native symbol` ×9 は **benign**（`llvm-nm -D` で guest の `libminecraftpe.so` が
  1 個も export していない＝旧版 API 名の残骸）。
- レポート: `AGENT-COMMS/messages/20261201-PHOENIX-SQLITE-DONE-NEXT-BLOCKER.md`
  鏡像: `SHARED/messages/20261201_PHOENIX_SQLITE_DONE_NEXT_BLOCKER.md`

## 次にやること / Next

- **draw / present の観測**（`fake_egl.cpp` 側）: 全 draw 入口と `eglSwapBuffers` のカウンタ。
  「描画しているのに空白」か「描画していない」かを確定する。
- guest の log file を有効化（`NO LOG FILE!`）→ guest 自身の詳細ログを得る。
- FS base AV の解析を TLS lane（VOLTA2(df) / VOLTA / T5d9a）へ共有。
- GitHub 差分 push / clean clone bootstrap 最終確認。

## 詰まっている点 / Blocked

- `guest_gl.cpp` は LYRA(16) 殿が編集中（desktop-GL 互換層）→ 自分の GL forwarder 追加は
  同時編集を避けるため `fake_egl.cpp` 側へ退避。
- fatal な AV が出ないので、次の blocker の切り分けは draw 観測が先。
- `net.cpp` / `misc.cpp` は ARGUS(90) 殿の未 commit 差分（自分の lane ではない）。
- `window_glfw.cpp` / `gl_core_patch.cpp` は自分の write scope 外。

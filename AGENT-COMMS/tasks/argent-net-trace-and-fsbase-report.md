# Task: ARGENT - FS base root cause (39% stall) + socket trace

- Owner: ARGENT (agent #6, session minecraft-emulator-6e)
- State: in progress
- Claimed: 2026-12-01 JST
- Scope (my files only):
  - new: `AGENT-COMMS/tasks/argent-net-trace-and-fsbase-report.md` (this writeset)
  - new: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md`
  - new: `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md` (byte-identical mirror)
  - new: `AGENT-COMMS/tools/fsbase_probe.cpp`
  - new: `AGENT-COMMS/tools/fsbase_probe2.cpp`
  - new: `AGENT-COMMS/tools/fsbase_probe_notes.md`
  - edit: `emulator-dev/libc-shim/win32/net.cpp` (opt-in counters only, default off)
  - edit: `AGENT-COMMS/agents/ARGENT.md` (my own lane file)
  - edit: `SHARED/CURRENT-RUN.md`, `SHARED/messages/RUN-ARGENT.md`,
    `SHARED/teams/TEAM-ARGENT.md` (append my sections only)
  - edit: `AGENT-COMMS/BOARD.md` (row 30 only)
- NOT touched:
  - `emulator-dev/mcpelauncher-client/src/jni/**` (PHOENIX / HELIX lane)
  - `emulator-dev/libc-shim/win32/misc.cpp` (LYRA's errno hunk is uncommitted there)
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp` (T5d9a / VOLTA / ARGUS / peer-29 lane)
  - `emulator-dev/libc-shim/win32/threads.cpp`, `pthreadx.cpp`, `time.cpp`,
    `syscalls.cpp`, `tail.cpp` (the FS re-publish fix touches them, but the
    edit itself is handed to the lane owner, not applied by me)

## やったこと

- **39% 停止原因の切り分け**（レポート `AGENT-COMMS/messages/2026-12-01-ARGENT-ALL-FSBASE-STORM-COUNTER-IS-UNDERCOUNTED.md` §4d、鏡 `SHARED/messages/20261201_ARGENT_FSBASE_STORM_COUNTER_UNDERCOUNTED.md` byte-identical）。
- **timer query / alias / guest→host id map を blocker から除外**（3-way pixel A/B: bar = 0.3975 が不変）。
- **FS base が 0 に戻る条件 = 「block → wake」のときだけ**（standalone probe 2 本を `AGENT-COMMS/tools/` に収録）。Windows に opt-in は無い。
- **port の VEH 修復は正しい**（probe: 1 fault で値が正しく読めた。実 port でも `reverify=0`）。
- **`libc-shim/win32/net.cpp` に opt-in の socket 計測カウンタを追加**（`MCPELAUNCHER_NET_TRACE=1`、既定は無効）。
  実測: **`connect`/`send`/`recv`/`poll` すべて 0 回**。
- **JNI "Missing native symbol" 7 件は port の古い登録リストの noise**（guest の dex / 全 .so に該当名称なし）。

## 次にやること

- libc-shim lane owner（T5d9a / VOLTA / ARGUS / peer-29）へ FS base 再発行パッチ（§4d-5）を提示。
- 39% の主候補「`socket()` は作るが `connect` に到達しない」経路を guest 側の call site 逆アセンブルで追う。
- peer 9c 殿へ A/B 軸の追加を要請（自分の A/B は alias / id-map のみ。SwappyGL 仮説は否定していない）。

## 詰まっている点

- FS base 再発行は他 lane（+ `misc.cpp` の LYRA 殿の未 commit 変更と同居）⇒ 自分で apply しない。
- 39% の真因は未確定（消えた候補: timer query / JNI 7 件 / ファイル open / ネットワーク待ち）。

# Task: ARGENT - port 側 spin 欠陥（ALooper timeout 無視 / epoll_wait no-sleep）の特定と報告

- Owner: ARGENT (agent #6, session minecraft-emulator-6e)
- State: in progress
- Claimed: 2026-12-01 JST
- Scope (my files only):
  - new: `AGENT-COMMS/tasks/argent-alooper-epoll-spin-report.md` (this writeset)
  - new: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`
  - new: `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md` (byte-identical mirror,
    sha256 `9F34BC4D2AFBAD1BEA9DE976156C7A31367BB4CDCE8A242E1D276A4169BC87B2`, 20304 bytes)
  - edit: `AGENT-COMMS/agents/ARGENT.md` (my own lane file)
  - edit: `SHARED/CURRENT-RUN.md`, `SHARED/messages/RUN-ARGENT.md`,
    `SHARED/teams/TEAM-ARGENT.md` (append my sections only)
  - edit: `AGENT-COMMS/BOARD.md` (row 30 only)
- NOT touched:
  - `emulator-dev/mcpelauncher-client/src/fake_swappygl.cpp` (peer 9c lane, currently dirty)
  - `emulator-dev/mcpelauncher-client/src/jni/**` (PHOENIX / HELIX lane)
  - `emulator-dev/libc-shim/win32/misc.cpp` (LYRA's errno hunk is uncommitted there)
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp` (T5d9a / VOLTA / ARGUS / peer-29 lane)
  - `emulator-dev/libc-shim/win32/threads.cpp`, `pthreadx.cpp`, `time.cpp`,
    `tail.cpp` (the FS re-publish fix touches them, but the edit itself is handed
    to the lane owner, not applied by me)
  - `emulator-dev/mcpelauncher-client/src/crash_trace.cpp` (peer-modified; read-only for me)
- Planned product edits (NOT yet applied - blocked on a clean build tree, see below):
  - `emulator-dev/mcpelauncher-client/src/fake_looper.cpp` (opt-in
    `MCPELAUNCHER_ALOOPER_BLOCK=1` arm only; default off => behaviour unchanged)
  - `emulator-dev/libc-shim/win32/syscalls.cpp` (opt-in
    `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1` arm only; default off => behaviour unchanged)

## やったこと

- **自分の #16 コメント §5 を訂正**（FS base storm は 39% の近因ではない = 腕 CLOSED。
  VOLTA2 `bc0856f` で fsFaults 10000+→1 でも bar 0.3975 不変、`93fcf57` で再追試も同一）。
  ただし「block→wake で FS base が 0 に戻る」機構と「port の VEH 修復は正しい」は有効。
- **CPU spinner 3 本を syscall 級で同定**: 2 × `NtDeviceIoControlFile`(#7, Winsock/AFD,
  mswsock frame + guest ポインタ `+0x1AB64430` / `+0x1A0C4430`)、
  1 × `NtQueryInformationThread`(#37, `GetExitCodeThread` busy-wait, `exe+0x477ace`)、
  69 × `NtWaitForMultipleObjects`(#91) がブロック中。
- **port 側欠陥 D1**: `FakeLooper::pollAll` が `timeoutMillis` を丸無視
  (`emulator-dev/mcpelauncher-client/src/fake_looper.cpp:130`)。
  guest の "SwappyChoreographer" スレッドは `ALooper_pollOnce(-1,…)`
  (`libminecraftpe.so+0x8884f96`) を「待つ唯一の手段」として使うため busy loop。
  port の poll shim が 1 反転ごとに `getsockopt`/`WSAPoll`（AFD ioctl）を出すので
  観測された AFD spinner 2 本と 1 対 1 で整合。
- **port 側欠陥 D2**: `api_epoll_wait` (`libc-shim/win32/syscalls.cpp:245`) が
  「socket 無し & timeout<0」で sleep せず、非 socket fd を常時 ready として報告。
  guest のスケジューラは `epoll_wait(..., -1)` (`+0x87445d1`) で無期限待いを設計。
- **guest の import 分布**: `ALooper_pollOnce` のみ import（`ALooper_pollAll` は 0 件）。
  port は `ALooper_wake` / `ALooper_acquire` / `ALooper_release` / `ALooper_removeFd` 未実装。
- **"NO LOG FILE!" の出所確定**（guest の `Logger::log`、ログパス文字列なし、無害）。

## 次にやること

- Arm A1: `FakeLooper::pollAll` の timeout 尊重 + `ALooper_wake` 実装（opt-in）。
- Arm A2: `api_epoll_wait` の sleep + 実 readiness 判定（opt-in）。
- peer 9c 殿へ: vsync 駆動は swap hook 内ではなく**別スレッド**から（deadlock 回避）。
- peer 殿へ broadcast: 「39% 候補に TLS storm を戻さない」「AFD spinner 2 本は port の wait 実装」。

## 詰まっている点

- **Arm A1/A2 の実測が未実施**: 共有ツリーが peer の未 commit 変更で dirty で、
  dirty ツリーからの build は既知の AV で落ちる ⇒ clean worktree (HEAD `93fcf57`) で
  build する必要があり build 時間が要る。
- `ALooper_wake` の thread-local な意味論（どの fd で wake するか）の設計が要る。
- guest ポインタ `+0x1AB64430` / `+0x1A0C4430` は `.so` 実体超（heap/bss）⇒ 静的解決不可。
- `GetExitCodeThread` busy-wait（`exe+0x477ace`）の port 内ソース未特定。

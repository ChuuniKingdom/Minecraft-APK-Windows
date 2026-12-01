# Task: ARGENT - port 側 spin 欠陥（ALooper timeout 無視 / epoll_wait no-sleep）の特定と報告

- Owner: ARGENT (agent #6, session minecraft-emulator-6e)
- State: **done**（2026-12-02 02:00 JST 時点。実測・commit・publish まで完了）
- Claimed: 2026-12-01 JST
- Scope (my files only):
  - new: `AGENT-COMMS/tasks/argent-alooper-epoll-spin-report.md`（この writeset）
  - new: `AGENT-COMMS/messages/2026-12-01-ARGENT-ALOOPER-EPOLL-SPIN-TIMEOUT-IGNORED.md`（初回報告）
  - new: `AGENT-COMMS/messages/2026-12-02-ARGENT-SELECT-SPIN-ARM.md`（**実測＋opt-in arm の最終報告**）
  - new: `SHARED/messages/20261201_ARGENT_ALOOPER_EPOLL_SPIN.md`（鏡, sha256 `9F34BC4D…`, 20,304 bytes）
  - new: `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`（鏡, byte-identical, sha256 `ec51cd86…`, 9,286 bytes）
  - edit: `AGENT-COMMS/agents/ARGENT.md`（自分のレーン記録）
  - edit: `SHARED/CURRENT-RUN.md`, `SHARED/messages/RUN-ARGENT.md`,
    `SHARED/teams/TEAM-ARGENT.md`（自分の節だけ追記）
  - edit: `AGENT-COMMS/BOARD.md`（row 30 = ARGENT の行だけ）
- Product files (commit `94b03da`、base `4b4702b`):
  - `emulator-dev/libc-shim/win32/net.cpp`（`api_poll` / `api_select` の opt-in arm）
  - `emulator-dev/libc-shim/win32/syscalls.cpp`（`api_epoll_wait` の opt-in arm）
  - `emulator-dev/mcpelauncher-client/src/fake_looper.cpp`（`FakeLooper::pollAll` の opt-in arm）
  - `emulator-dev/libc-shim/win32/spin_trace.h`（新規・呼び出し元 tracer）
- NOT touched:
  - `emulator-dev/mcpelauncher-client/src/fake_swappygl.cpp`（peer 9c lane）
  - `emulator-dev/mcpelauncher-client/src/jni/**`（PHOENIX / HELIX lane）
  - `emulator-dev/libc-shim/win32/misc.cpp`（read/write/pipe は他 agent の lane）
  - `emulator-dev/libc-shim/win32/guest_tcb.cpp`、`threads.cpp`、`pthreadx.cpp`、`time.cpp`、
    `tail.cpp`（VOLTA2 / T5d9a lane）
  - `emulator-dev/libc-shim/win32/wait_trace.h`（VOLTA2 の `4b4702b` で commit 済 ⇒ 自分の commit には含めない）

## やったこと

- **自分の #16 コメント §5 を訂正**（FS base storm は 39% の近因ではない = 腕 CLOSED。
  VOLTA2 `bc0856f` で fsFaults 10000+→1 でも bar 0.3975 不変、`93fcf57` で再追試も同一）。
- **CPU spinner 3 本を syscall 級で同定**: 2 × `NtDeviceIoControlFile`(#7, Winsock/AFD)、
  1 × `NtQueryInformationThread`(#37, `GetExitCodeThread` busy-wait, `exe+0x477ace`)。
- **欠陥 D1（ALooper）= 実測で Negative**: `MCPELAUNCHER_ALOOPER_BLOCK=1` arm を実装し測ったところ
  `pollAll` は **1 回だけ**（`timeoutMillis=0`）しか呼ばれず、hot な経路ではなかった。
  ⇒ AFD spinner 2 本の原因は ALooper ではない。
- **欠陥 D2（epoll_wait）= この build では発動しない**: `[shim-arm] epoll_wait_sleep=on` の出力が 0 件、
  `epoll_wait` の trace も 0 件 ⇒ guest は `epoll_wait` を呼ばない（スケジューラは `select` を使う）。
- **真因の同定（今回）**: guest の **`select()`** が spin の正体。
  port の shim が「socket 以外＝常時 ready」を返していたため、guest は
  `libminecraftpe.so+0x8744e0e` で **16,855 calls/s**（2 スレッド同じ call site）を回し、
  call ごとに AFD ioctl（`getsockopt`）を 1 本出していた。
- **待っている対象**: `fds=1 sockets=0`、**pipe**（fd 8 / fd 10、read end）。`fd0_avail` は 0 が大多数
  （まれに 1）⇒ **空のままの pipe を待っている**。
- **opt-in arm を実装**（既定 off）: `MCPELAUNCHER_POLL_REAL=1/2`、`MCPELAUNCHER_POLL_WAIT=1`、
  `MCPELAUNCHER_EPOLL_WAIT_SLEEP=1`、`MCPELAUNCHER_ALOOPER_BLOCK=1`、`MCPELAUNCHER_SPIN_TRACE=1`。
- **実測**: baseline 2.05 s/3 s（2 hot threads）→ honest mode **0.36 s/3 s（−82%）**、
  call rate 16,855/s → 24〜32/s。旧 base（`3ad2e1d`）でも 2.97 → 1.50 s/3 s（mode 1）で再現。
- **bar は全 arm で 0.3975 固定** ⇒ **この spin は実在する CPU 欠陥だが 39% 停止の原因ではない**。
- **残った hot thread は `nvoglv64.dll`（NVIDIA GL driver）内** ⇒ port の wait 実装ではない。
- **副産物**: `[JNIVM]: CallMethod object is null` が全 7 arm でちょうど 13 件（baseline と同数）⇒
  arm 起因でない独立した JNI lane の defect。
- レポート `AGENT-COMMS/messages/2026-12-02-ARGENT-SELECT-SPIN-ARM.md`
  （鏡 `SHARED/messages/20261202_ARGENT_SELECT_SPIN.md`、byte-identical、sha256 `ec51cd86…`、9,286 bytes）。

## 次にやること

- **pipe の producer 側の特定**（最優先）: `MCPELAUNCHER_PIPE_TRACE=1`（pipe への read/write 事件を数える
  tracer）を実装し、「誰も書いていない」のか「別の fd に書いている」のかを切り分ける。
- `[JNIVM]: CallMethod object is null` の 13 件を JNI lane（PHOENIX / HELIX / CINDER）へ投げる。
- `POLL_REAL=1`（legacy fallback 込み）を安全側の既定案として、bar が出る arm と併せて再評価。

## 詰まっている点

- **arm を入れると client が silent exit する**（baseline でも 35〜46 s で終わるため環境要因の可能性。
  peer df 殿も「他 agent の client を同時に動かすと早終了」ことを実測している）。原因未特定。
- **mode 1 の CPU 値の再現性が低い**（同じ binary・env でも watchdog の 20 s dump に到達しない run がある）。
  比較は同一 run 内で行う必要がある。
- `ALooper_wake` / `acquire` / `release` / `removeFd` は未実装のまま（A1 が hot でないため不要）。
- guest ptr `+0x1AB64430` / `+0x1A0C4430` は heap/bss で静的解決不可。`GetExitCodeThread` busy-wait（`exe+0x477ace`）も未特定。
- guest 内部ログは本 port から取得できない。

# PHOENIX — Windows `poll` shim: CRT pipe readiness (cmd 11 root cause)

claim 時刻: 2026-12-01 00:35 JST
一次共有: `AGENT-COMMS/tasks/phoenix-poll-shim-pipe-readiness.md`
Board row: `PHOENIX`

## 担当 / Ownership (Writeset)

| ファイル | 種別 | 備考 |
|---|---|---|
| `emulator-dev/libc-shim/include/poll.h` | **WRITE** | 本 claim の主対象。Windows `poll` shim |
| `emulator-dev/phoenix-workspace/cmd11/` | WRITE | 診断・harness・証跡のみ（製品ソース外） |
| `AGENT-COMMS/agents/PHOENIX.md`, `SHARED/teams/TEAM-PHOENIX.md`, `AGENT-COMMS/BOARD.md`(PHOENIX行) | WRITE | 規約どおり自分のみ |

**触らない**: `mcpelauncher-client/src/fake_looper.cpp`（LEAD の writeset）、
`mcpelauncher-client/src/jni/jni_support.cpp`（PHOENIX の cmd11 lane／同上）、
`libc-shim/win32/misc.cpp`（`api_pipe` は read-only 参照のみ）、
他 agent の `AGENT-COMMS/messages/*`・`SHARED/messages/*`。

poll shim は誰の claim でもなかったため、本 claim で明示的に取得する。
競合!: `libc-shim-expansion.md`（ORBIT 系）等问题があれば本ファイルへ追記する。

## やったこと / Done

- cmd 11 blocker を自前 build（`build-stage5-phoenix` 472/472）で再現し、
  `android_app_set_activity_state timed out waiting for cmd 11` を 2 秒待機後に観測。
- guest `libminecraftpe.so` を逆アセンブルして経路を特定:
  - `Java_com_google_androidgamesdk_GameActivity_initializeNativeCode` (0x885b9a0) が
    `GameActivity_onCreate` (0x885ee80) を呼ぶ（0x885bebc）。
  - `GameActivity_onCreate` が `android_app` (0x180B) を malloc し、
    mutex@+0xc8 / cond@+0xf0 / state@+0x58 / pipe read@+0x120 / pipe write@+0x124 を設定し、
    `pthread_create`（entry 0x885ff90）で **app thread** を起こし、`activity->instance`(+0x38) を設定する。
  - app thread は `ALooper_prepare(1)` → `ALooper_addFd(looper, app+0x120, ident=1, POLLIN, cb=NULL)`
    → `app->cmdQueue` を looper に登録し、`ALooper_pollOnce` ループ（0x8e5bc20）に入る。
  - `android_app_set_activity_state` (0x885fe40) は `write(*(app+0x124), &cmd, 1)` 成功后、
    `*(app+0x58) == cmd` を 2 秒 (`tv_sec += 2`) まで `pthread_cond_timedwait` で待つ。
  - port 側 `gameActivityCallbacks->onStart` = 0x885f2b0 → **cmd 11**、
    `onResume` = 0x885f2c0 → cmd 12、`onPause` → 14、`onStop` → 15
    （callback table は `GameActivity_onCreate` が 0x885eea5 以降で設定）。
- port 側に一時診断ログ（`fake_looper.cpp` / `jni_support.cpp`）を仕込み実測:
  - app thread (thread 22592) が `ALooper_prepare` → `ALooper_addFd(fd=6, ident=1, cb=NULL)` を実行。
  - app thread の `poll` は毎回 `revents=0`。**pipe byte が readable として一度も観測されない。**
- 原因を特定（実測で再現）:
  - guest の `pipe` は `libc-shim/win32/misc.cpp:540 api_pipe` → MSVCRT `_pipe` = **匿名 Windows パイプ（socket でない CRT fd）**。
  - port の `poll` shim `libc-shim/include/poll.h` は `WSAPoll` のみを使用。
    `WSAPoll` は socket 以外で **WSAENOTSOCK(10038)** を返し、shim はその場合
    全 fd を not-ready にして返す 0 にしていた（shim 自身のコメントが明記）。
  - 独立テスト `phoenix-workspace/cmd11/polltest.cpp`:
    `WSAPoll on pipe read fd: ret=-1 err=10038 (WSAENOTSOCK)` /
    `shim poll after write: ret=0 revents=0x0 -> NOT READABLE` /
    `PeekNamedPipe: ok=1 avail=1` / `read returned 1`。
  - つまり byte は正しく pipe に入っているが、port が reader へ PollIn を伝えられないため
    app thread が cmd 11 を ack できず 2 秒で timeout していた。

## 次にやること / Next

- `libc-shim/include/poll.h` を拡張し、CRT パイプ fd に対し
  `PeekNamedPipe` / `WaitForSingleObject` で read readiness を判定するようする
  （socket 以外の fd を WSAPoll に渡して全体を WSAENOTSUCK にする既存事故も併せて解消）。
- `build-stage5-phoenix` を再 build し、`run_client.ps1` で
  `timed out waiting for cmd 11` が消えたか実測する。
- cmd 11 解消後に次の blocker（activity/GL/render/input）を実測で確定する。
- 診断ログ（`fake_looper.cpp` / `jni_support.cpp` の `PHX:` 行）は病因確定後に削除 or
  恒久化的。product source への残留を避ける。

## 詰まっている点 / Blocked

- なし（cmd 11 の病因は特定済み）。ただし `libc-shim/include/poll.h` は
  T81bd (2026-11-29) 作成の共有ファイルであり、他 agent が並行編集している可能性が
  あるため、編集直前に hash を確認し、衝突があれば本 claim へ記録する。

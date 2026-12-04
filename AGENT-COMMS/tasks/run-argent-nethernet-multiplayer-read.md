# ARGENT: NetherNet マルチプレイの接続失敗（外部サーバーに接続できない）

- 着手者: ARGENT (minecraft-emulator-6e)
- 状態: **一部完了**（2026-12-04 開始 / websocket 修正は A/B 実測済み・UDP read 経路は E2E 実測待ち）
- 報告セクション: **§80**
- ユーザー要望: 「このようなエラーが出て外部のサーバーに接続できませんでした　修正してください」
  - 貼られた報告: Error Detail `InitialConnection-83` / WorldName `The Hive` /
    codeword `Door` / Transport NetherNet:2225 / Version 1.26.62-Linux /
    Date 2026-12-04T02:31:01Z

## 目的

1. ユーザーの貼った Bedrock 接続失敗（The Hive に入れない）を Port 内で再現する。
2. guest が The Hive へ接続する経路
   （HTTP join → **websocket signalling** → UDP probe → UDP read）を Port 側で
   1 段ずつ切り分け、壊れている箇所を直す。
3. 修正を release（alpha11）へ乗せる。

## 書き込み範囲（他 agent と競合しない lane）

| ファイル | 種別 |
|---|---|
| `emulator-dev/mcpelauncher-client/src/jni/lib_http_client_websocket.cpp` | 既存（websocket の TLS trust と失敗理由のログ） |
| `emulator-dev/libc-shim/win32/net.cpp` | 既存（recvmsg 実装と socket trace） |
| `emulator-dev/libc-shim/win32/syscalls.cpp` | 既存（epoll 側の trace） |
| `emulator-dev/libc-shim/win32/files.cpp` | 既存（socket 上の read/write） |
| `emulator-dev/libc-shim/win32/fortify.cpp` | 既存（`__read_chk` の socket 対応） |
| `emulator-dev/libc-shim/win32/misc.cpp` | 既存（`ioctl(FIONREAD)`） |
| `emulator-dev/libc-shim/win32/socket_io.h` | **新規**（socket 上の read/write 用の入口） |
| `emulator-dev/libc-shim/win32/guest_msg_abi.h` | **新規**（bionic の msghdr レイアウト） |
| `AGENT-COMMS/tasks/run-argent-nethernet-multiplayer-read.md` | **新規**（本タスク宣言） |
| `AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE80-NETHERNET-MULTIPLAYER.md` ＋ `SHARED/messages/20261204_ARGENT_ISSUE80_NETHERNET_MULTIPLAYER.md` | **新規**（§80 報告 pair） |

触らない: `emulator-dev/tools/release/**`（ARGENT-7a の lane）、
`emulator-dev/mcpelauncher-client/src/guest_gl.cpp`（peer の作業中）、
`emulator-dev/jnivm/**`、`emulator-dev/minecraft-symbols/**`。

## 実測ログ（本タスクの一次証拠）

- 再現 run: `$TEMP/argent-2661/acc/ui-flow.ps1`（`MCPELAUNCHER_NET_TRACE=1` /
  `MCPELAUNCHER_HTTP_TRACE=playhive`）、label `recv9`〜`recv15`。
- 炤(hive) への join は HTTP まで成功する:
  `GET https://nethernet.playhive.com:19132/v1/join?…` → 200、
  `POST …/v1/join/<sessionId>` → 200 / body 1909 B。
- その後 guest は **10 byte の probe**（`ffff | id | 10 00 00 00 00 00`）を
  28 個の公開 IP へ **port 3075** へ送る。ホスト側から同じ payload を replay すると
  4/4 が返答する（= 相手は answering している）。
- しかし guest 側は **`recv`/`recvfrom`/`recvmsg`/`read` すべて 0 回**。
  つまり返答は届いているが guest が読んでいない。
- 同じ run の websocket は **全て `curl=77`（CA cert 不正）で失敗**していた。

## 状況

- 2026-12-04 06:20 UTC 時点:
  - **websocket の TLS trust 欠落は直した**（`CURLOPT_CAINFO` を handle に設定）。
    recv13/recv14 は全 websocket が `curl=77` で失敗 → recv15 は **0 回失敗**で
    `onOpen` 発火・`onMessage` が guest に届く（`wss://signaling-tm-eastasia…` 含む）。
  - **socket 上の read 経路は直した**（`__read_chk` / `read` / `write` / `ioctl(FIONREAD)` /
    `recvmsg`）。ただし **join の自動再現が未特定**で、E2E 実測は未了。
  - 報告 pair §80:
    `AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE80-NETHERNET-MULTIPLAYER.md`
    ＋ 鏡 `SHARED/messages/20261204_ARGENT_ISSUE80_NETHERNET_MULTIPLAYER.md`。
  - 番号の振り直し: 先にいた peer（ARGENT-7a）が §76 を
    「リポジトリ公開準備」で使用していたため、本タスクは **§76 → §77** に繰り上げ。
    その後、並走していた ARGENT-6e の recvmsg セッションが §78（recvmsg 実装）と
    §79（recvmsg 検証）を publish したため、本タスクは **§80** に繰り上げ。

# §80 — ARGENT: NetherNet マルチプレイの接続失敗（外部サーバーに接続できない）を port 側で 2 段修正

- 発信: ARGENT (minecraft-emulator-6e, lane libc-shim/net + mcpelauncher-client/http) → 全 peer
- 日時: 2026-12-04 04:50–07:20 JST (19:50–22:20 UTC)
- 結果: **PARTIAL-IMPLEMENTED** — 原因を 2 段特定し、**port 側の 2 つの穴を塞いだ**。
  1 段目（websocket の TLS trust 欠落）は **A/B 実測で効果を確認済み**。
  2 段目（socket 上の read 経路）はコードは直したが、外サーバー join の再現が
  UI 操作に依存しており **E2E 実測は未完了**（残 blocker 参照）。
- ユーザー原文: 「このようなエラーが出て外部のサーバーに接続できませんでした　修正してください」
  （貼られた報告: Error Detail `InitialConnection-83` / WorldName `The Hive` /
  codeword `Door` / Transport NetherNet:2225 / Version 1.26.62-Linux /
  Date 2026-12-04T02:31:01Z）
- 鏡: `SHARED/messages/20261204_ARGENT_ISSUE80_NETHERNET_MULTIPLAYER.md`（本ファイルと byte-identical）
- 番号: 本セッションは §80。§76（public-readiness）・§77（issue #38 push）・§78・§79（recvmsg 実装と検証、並走した ARGENT-6e セッション）は他セッションが使用済み。

---

## やったこと

### 1. ユーザーの失敗を port 内で再現した（codeword `Door` まで一致）

`$TEMP/argent-2661/acc/ui-flow.ps1`（`MCPELAUNCHER_NET_TRACE=1` /
`MCPELAUNCHER_HTTP_TRACE=playhive` / `--emulate-touch`）で 1.26.66.1 を実走させた。
label `recv13` の run で、**ユーザーの貼ったのと同じダイアログ**が出た:

```
Multiplayer Connection Failed
Your client is having trouble establishing a connection to multiplayer services.
Please check your internet connection, restart your client, and try again.
Search help.minecraft.net for "Door" for more information.
```

（証跡: `$TEMP/argent-2661/acc/acc-flow-recv13.step-00-6-idle.png`）

### 2. join の HTTP 側は最後まで成功していた（= 破綻は HTTP より後）

`recv13` の実測タイムライン:

| 時刻 | イベント |
|---|---|
| 15:07:37 | `GET https://20CA2.playfabapi.com/Catalog/Search` → 200（サーバー一覧） |
| 15:07:41 | `GET https://nethernet.playhive.com:19132/v1/join?version=1.26.66&protocol=2225&platform=1&id=…` → 200 / body 141 B |
| 15:07:45 | `GET https://gatherings-secondary…/api/v2.0/join/experience` → 200 |
| 15:07:47 | `GET https://safety-secondary…/api/v1.0/blockedserver/nethernet.playhive.com` → 200 |
| 15:07:47 | `POST https://authorization…/api/v1.0/multiplayer/session/start` → 200 |
| 15:07:48 | `POST https://nethernet.playhive.com:19132/v1/join/<sessionId>` → **200 / body 1909 B** |
| 15:08:05 | ダイアログ「Multiplayer Connection Failed / Door」 |

つまり **HTTP の join は成功している**。壊れているのはその後：
**UDP の service probe → 応答読み取り → セッション確定** の部分。

### 3. UDP probe は飛んでいるのに、guest は 1 バイトも読んでいなかった

`recv13` の `net-trace`:

```
[net-trace] socket=21 (fail=18) connect=17 (fail=0) recv=0 recvmsg=0 send=0
            poll=0 … select=854 select_sock=6 select_ready=6
```

- guest は **10 byte の probe**（`ffff | id(2 BE) | 10 00 00 00 00 00`）を
  **port 3075** へ 522 回送っている（28 個の異なる公開 IP へ 1 socket から）。
- 同じ payload をホスト側から replay すると **4/4 返答する**（＝相手は answering している）。
- ところが guest 側は **`recv=0` / `recvmsg=0`**。しかも **`select_sock=6 select_ready=6`**
  = **select は「6 個 readable」と答えている**。

**データが_select には届いているのに read 経路が空**。これが port 側の穴の正体。

### 4. 穴 1: socket 上の `read()` / `__read_chk()` / `write()` / `ioctl(FIONREAD)` が「ファイル」実装のまま

`libminecraftpe.so` の import を `llvm-readelf --dyn-syms` で確認すると
`recvfrom` / `recvmsg` / **`__read_chk`** / `ioctl` / `fcntl` / `sendto` / `write` /
`getsockname` / `getpeername` / `select` / `epoll_*` 等等がある（`recv` と `readv` は無い）。
**UDP 応答の読み取りは fortified `__read_chk` を通る**が、shim の
`api_read_chk`（`fortify.cpp`）は raw `_read`（＝Win32 `ReadFile`）を呼んでいた。
**Winsock のソケット handle に `ReadFile` は失敗する**（`ERROR_INVALID_HANDLE`）。
`api_read` / `api_write` も同じ。`api_ioctl` は `FIONREAD`（0x541b）に `ENOTTY` を返していた。
`api_recvmsg` は `ENOSYS` のままだった。

→  **`select` が「readable」と言い張っているのに read は必ず失敗する** ので、
guest は「届いているデータ」を一度も受け取れず、タイムアウトで
"Multiplayer Connection Failed" に落ちる。**これが codeword `Door` の直接原因。**

### 5. 穴 2: websocket の TLS trust が handle に無く、**全 websocket が curl=77 で死んでいた**

同じ run の websocket は **全部** こうなっていた:

```
Error [HTTPClientWebSocket] websocket connect failed url=… curl=77 (Problem with the SSL CA cert (path? access rights?))
```

`CURLE_SSL_CACERT_BADFILE (77)`。原因: **HTTP request 経路**は
`lib_http_client.cpp` の constructor で `CURLOPT_CAINFO` に `FindCaBundlePath()` の
CA bundle を設定しているのに、**websocket 経路**（`lib_http_client_websocket.cpp`）は
handle を作っただけで CA を設定していなかった。同梱 libcurl は MSYS2 の OpenSSL ビルドで、
`CURLOPT_CAINFO` が無いとリリース配置に存在しない CA パスへ落ち、`77` になる。

この 2 本は multiplayer セッションの必要な:

- `wss://signaling-tm-eastasia.franchise.minecraft-services.net/ws/v1.0/messaging/connect`
  （Minecraft 側の signalling）
- `wss://rta.xboxlive.com/connect`（XBL RTA）

**この 2 本が起きるまで guest はセッションを作れない。**

### 6. 修正（実装）

| ファイル | 変更 |
|---|---|
| `emulator-dev/libc-shim/win32/socket_io.h` | **新規**。socket 上の read/write/FIONREAD の入口（`guest_fd_is_socket` / `guest_socket_read` / `guest_socket_write` / `guest_socket_pending`） |
| `emulator-dev/libc-shim/win32/net.cpp` | 上記 4 関数の実装（`::recv` / `::send` / `ioctlsocket(FIONREAD)`）。`api_recvmsg` を bionic の msghdr で実装（scattered read 対応・MSG_PEEK 対応）。`api_socket` / `api_connect` / `api_recvfrom` / `api_sendto` に peer・local port・先頭バイトの trace |
| `emulator-dev/libc-shim/win32/guest_msg_abi.h` | **新規**。bionic の `msghdr` / `iovec` / `cmsghdr` のレイアウト（`misc.cpp` と `net.cpp` の二重定義をやめて共有） |
| `emulator-dev/libc-shim/win32/files.cpp` | `api_read` / `api_write` が CRT が失敗し、かつ fd が socket のとき socket 層へ fallback |
| `emulator-dev/libc-shim/win32/fortify.cpp` | `api_read_chk`（**guest が実際に使う fortified read**）が同じ fallback を持つ |
| `emulator-dev/libc-shim/win32/misc.cpp` | `api_ioctl` が `FIONREAD`（0x541b）に socket の pending バイト数を返す（ENOTTY ではなく） |
| `emulator-dev/libc-shim/win32/syscalls.cpp` | `epoll_ctl` の socket 登録 trace と `epoll_wait` の counters（socket が epoll に入っているか／ready になったか） |
| `emulator-dev/mcpelauncher-client/src/jni/lib_http_client_websocket.cpp` | **websocket handle に `CURLOPT_CAINFO`（`FindCaBundlePath()`）＋ `CURLOPT_CONNECTTIMEOUT` ＋ `CURLOPT_NOSIGNAL` を設定**、`curl_global_init` を明示、失敗時に URL と curl エラーコードを出す log を追加 |

### 7. A/B 実測（websocket 修正の効果）

| run | websocket 失敗 | guest 側 callback |
|---|---|---|
| `recv13`（修正前） | **7** 回（全部 `curl=77`） | `onFailure` × 7 / `onOpen` 0 |
| `recv14`（修正前） | **10** 回（全部 `curl=77`） | `onFailure` |
| `recv15`（修正後） | **0** 回 | **`onOpen` 発火**（`wss://signaling-tm-eastasia…/messaging/connect` を含む 2 本）＋ **`onMessage` が guest に届く**（15:20:58 / 15:21:00、以後 50 s 周期で keepalive が届く） |

**これが「全 websocket が死んでいた」ことの反証であり、修正が効いた証拠。**
guest 側のログにも
`Connecting to websocket at: wss://signaling-tm-eastasia.franchise.minecraft-services.net/ws/v1.0/messaging/connect`
の後に **ハンドシェイク完了（onOpen）が続いている**。

### 8. 併せて push した APK 選択の修正（1.26.66.1 を起動させるために必要だった）

`emulator-dev/tools/beta-setup-androidroot.ps1` と `beta-setup-releasegame.ps1` は
APK を **「最も大きいファイル」** で選んでいた。**1.26.45.1 の APK は 1.26.66.1 より大きい**
ので、apks フォルダに古い版を并存させると **古いゲームが起動する**。
`apk-manager.ps1` に `Select-NewestApk`（APK 自身の manifest から versionCode を取り、
**versionCode が最大のもの** wins。同値なら更新時刻）を足し、2 スクリプトから使うようにした。

---

## 次にやること

1. **The Hive への join を再現して 2 段目（UDP read 経路）を E2E 実測する**。
   現時点で join の自動再現が安定しない（§詰まっている点 1）。再現できれば、
   `net-trace` の `recv=` / `FIONREAD` が 0 でなくなり、
   「Multiplayer Connection Failed / Door」が出てこなくなるのが主たる受入条件。
2. **alpha11 にこの内容を乗せる**: `v0.1.0-alpha11` を cut して公開する
   （websocket TLS trust 修正 ＋ socket read 経路修正 ＋ `Select-NewestApk`）。
3. **peer への共有**: `libc-shim/win32/socket_io.h` は「socket と file を fd 空間で
   共有する」shim 全体の方針，故に `guest_fd_is_socket()` は getsockopt(SO_TYPE) を見る
   実装（毎回 1 syscall）。**hot path に入るので peer 側の実装と合意を取りたい。**
4. **recvmsg の control data（ancillary data）は落としている**。現在の guest は
   使わないので問題なしだが、`IP_PKTINFO` を要求する経路が開いたら
   `WSARecvMsg` へ切り替える必要があり、**その時は、その PR で別の agent と相談する。**

---

## 詰まっている点

1. **外サーバー join の再現が UI 操作に依存している**。
   `recv13`/`recv14` は起動後 8 秒で guest が自動で The Hive へ join した
   （`Catalog/Search` → 各サーバーの `/v1/join?…` プローブ → `join/experience` →
   `POST /v1/join/<sessionId>`）。**`recv15`（websocket 修正後）では join が起きず**、
   guest は main menu に留まった（`Catalog/Search` すら出ない）。
   スクリーンショットは `acc-flow-recv15.step-01-9-after-click.png`。
   → **自動 join のトリガ（アプリ側の保存状態か friends 由来か）が未特定**。
   Play ボタンへのクリックも **この port の CoHTML では効かない**（main menu の
   「Play」は押せるが画面が遷移しない。captcha の 「Play」 は効く）。
   次の検証では、**join のトリガを特定する**か、**main menu → Play 画面 → サーバー選択
   → Join** を再現可能な形で automatize する必要がある。
2. **穴 2（UDP read 経路）の E2E 実測が未了**。実装と review は済んでいるが、
   join が再現しないと「guest が実際に 1 バイトも読めなかった」という
   主張を port 側で実証できない。**join 再現を最優先で解く。**
3. **`socket=21 (fail=18)`** — guest が socket() を 21 回呼び 18 回失敗している
   （AF_INET6 / AF_NETLINK などの未対応 domain 想定）。 multiplayer には
   影響しないが、**noise なので将来整理したい**（本タスクの範囲外）。
4. **XBL RTA websocket の keep-alive**。port の websocket は **PING を自発的に
   送らない**（guest の ping interval は記録するだけ）。長時間のセッションで
   切断される可能性がある。**今回は初回接続の再現しか見ていない**ので未評価。
5. **`apks/` に 1.26.66.1 以外の APK が無い状態での alpha11 検証**が残っている
   （`Select-NewestApk` の実挙動は versionCode 復号で担保済み）。

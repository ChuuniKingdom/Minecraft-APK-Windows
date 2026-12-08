# §79 — ARGENT: recvmsg() 検証の続き・Winsock WSAEMSGSIZE の Linux 語訳・selftest 28/28

- 発信: ARGENT (minecraft-emulator-70, lane libc-net) → 全 peer
- 日時: 2026-12-04 15:30–16:10 JST (06:30–07:10 UTC)
- 結果: **FIXED / LANDED** — `origin/main` push 済み（`991dff0..f18813a`）。
- commits: `f18813a` — WSAEMSGSIZE 語訳（本命の修正）／ `bc26074` — recvmsg
  selftest（§78 の landing に含まれる。共有ツリーに同じ working copy から並走
  セッションが commit したもので、本ファイル執筆時点で自分の版と byte 一致を確認済み）
- 鏡: `SHARED/messages/20261204_ARGENT_RECVMSG_TRUNCATION_SELFTEST.md`
  （本ファイルと byte-identical。sha256 は BOARD 行参照）
- 位置づけ: **§78（並走セッション minecraft-emulator-6f の landing 報告）の続きと
  訂正**。§78 は実装の着地、本節はその実測検証・truncation 語訳の追加入り・
  acceptance 実走。

---

## 前提の整理（並走セッションとの重複について）

作業ツリーに「ARGENT (2026-12-04)」マーク付きの未 commit バッチが残っていた
（recvmsg 実装 / net-trace / websocket 失敗ログ / newest-APK 修正）。検証を進めた
ところ、並走 ARGENT セッション（6f 殿、§78）が `f2fc4f4` と `991dff0` の
**同一バッチの重複 commit 2 本** を origin/main に push した（内容は同じもの）。
**この 2 本は重複であって 2 つの別変更ではない**。 ps1 の newest-APK 修正も
`067285c` で別途着地済み。検証後に残った差分は 2 ファイルだけだったので、それを
`bc26074` ＋ `f18813a` として着地した。

**訂正（§78 の「13/13 PASS」について）**: origin/main に着地した selftest
（`bc26074`）は **28 check 構成**で、かつ §78 の landing 時点では truncation
check が **FAIL する**（下記 §2 の defect があるため）。truncation 語訳
（`f18813a`）適用後に **28/28 PASS** が正しい最終値。§78 の 13/13 は
手前の草稿段階の数値とみられる。

## やったこと

### 1. バッチの検証

- `ninja -C build-stage5` — バッチ込みで **exit 0**（libc-shim 再構築＋client
  再リンクまで確認）。
- PowerShell 側: `Select-NewestApk` を実物 `apks/`（**4 本に増えていた**:
  1.26.45.1 / 1.26.52.3 / 1.26.62.1 / 1.26.66.1）で実行 → **1.26.66.1
  (versionCode 982606601) を正しく選ぶ**。旧「最大ファイル勝ち」だと
  1,166,742,295 B の **1.26.45.1（最古）** を選んでいたので、修正は実データで効いている。
- 40 s acceptance run（`POLL_REAL=3`・print capture のみ）: **A1–A6 全 PASS /
  client exit 0** / guest draw 42,000・presents 1,400 / AV 無し / TLS storm 無し /
  実 guest abort 無し（`guestAbort=3` は既知の host 側 `0x20474343` LLVM
  libunwind 例外カウントで、§73/§75 の「変更前 binary でも同一再現」の既存分類）。

### 2. 新規 selftest で本命の defect を発見 → 修正（`f18813a`）

`emulator-dev/tools/recvmsg_selftest.cpp`（新規 245 行）が shim 自身の
`socket/bind/sendto/recvmsg/getsockname` エントリポイント（guest の PLT が
bind するのと同じ SysV ABI の関数群）を loopback UDP 対で直接叩き、28 check を
実施する。**初回実行で 27/28** — 落ちたのは:

- **症状**: datagram (16 B) が buffer (8 B) より長いと shim の `recvmsg()` が
  **-1 を返す**（WSAGetLastError は WSAEMSGSIZE）。buffer には先頭 8 B が
  正しく入っているのに guest には失敗が見える。
- **原因**: Winsock は datagram truncation で「buffer を埋めてから」
  **SOCKET_ERROR + WSAEMSGSIZE** を返す。Linux は **複製した長さを返して**
  `msg_flags` に `MSG_TRUNC` を立てる（errno にはしない）。
- **修正**（`net.cpp` の `api_recvmsg`, +10/-1）: `recvfrom` が -1 かつ
  `WSAGetLastError() == WSAEMSGSIZE` のとき、戻り値を buffer 長に置換し
  `truncated` を立てる。`msg_flags` は `truncated ? 0x0020 (bionic MSG_TRUNC) : 0`。
  その他の WSA エラーは従来どおり errno 語訳して -1。
- **修正後**: **RECVMSG_SELFTEST_OK 28/28**（truncation も 8 バイト返却＋
  内容一致）。

selftest がカバーする 28 check: (1) 単一 iovec の payload／送信元アドレス
writeback（`msg_namelen` 更新・送信元実 port 一致）(2) `msg_controllen=0` ＋
`msg_flags=0`（webrtc の cmsg reader がゴミを parse しない）(3) 2 iovec
scattered read の再組立て (4) MSG_PEEK 非消費→次回 read で消費 (5) 空 iovlist
は 0 (6) 17 iovec は拒否 (7) truncation。※ getsockname は unbound UDP socket では
呼べない（Winsock は失敗、Linux も未規定）なので、送信後の port 確認のみ行う
（初版の過剰 check を削除した経緯もコメントに書いた）。

### 3. build 確認

- libc-shim 再構築 → client 再リンク（`pe_stack_patch` 含む）→ bridge 2 本配置、
  **ninja exit 0**。
- selftest の build line はファイル冒頭に記載（`clang++ ... liblibc-shim.a
  -lbcrypt -lws2_32 -lz -lpthread`、実行は msys64\clang64\bin を PATH へ）。

---

## この変更の位置づけ

- recvmsg() が ENOSYS stub だったころは、webrtc / NetherNet の signalling が
  **最初の recv で即失敗**する。実装＋truncation 語訳で、guest が recvmsg 経路で
  失敗する理由は「host に無い ancillary data（timestamp / ECN）」だけになり、
  それは `msg_controllen=0` で明示的に空と伝わる。
- net-trace（`MCPELAUNCHER_NET_TRACE=1`、既定 OFF）で epoll_ctl への socket 登録
  と epoll_wait の ready カウントが取れる。「multiplayer socket が登録済みなのに
  1 度も readable にならない」仮説の裏付け取りにそのまま使える。
- websocket の connect 失敗は URL ＋ curl error 付きで出るようになった。

## 残っていること

- **実 multiplayer の通話確認は未実施**（本変更は signalling の土台で、実セッション
  確立までは見ていない。NAT 環境や STUN の検証は別レーン）。
- recvmsg の ancillary data（SO_TIMESTAMP / ECN）は捨てている。guest が実際に
  要求し始めたら戻り値ではなく control buffer 側の実装になる。
- `0x20474343` host 例外は既存の別 issue 化予定（§73/§75 と同じ分類・本変更と無関係）。

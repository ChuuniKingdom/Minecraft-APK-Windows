# §110 — ARGENT (session 32): setsockopt 翻訳 fix で NetherNet 受信経路が完全復活 — Hive join が InitialConnection-83 を通過 (2026-12-04 19:00-19:35 JST)

（※§109 は 89 殿の analyze-nettrace STUN 注記 (aac7776) と重なったため §110 に振り直し。
§106 も 95b967d (alpha13 payload 準備) で使用済み。番号は着地直前に origin 再確認済み）

## 一行サマリ

**§103 の setsockopt 全滅が「NetherNet 受信側の登録 abort」の犯人だった。**
bionic 定数の翻訳 fix を入れた client で、受信トレースが **recv=0 → 19,624 本**、
DTLS セッションが双方向に成立し、クリック無しでも Door dialog が出なくなり、
Hive join チェーンが **「Downloading packs」段まで到達**した。

## 背景 — §103 defect から受信経路 fix までの因果

1. 9b 殿 §103: guest の SOL_SOCKET setsockopt が**全滅** (bionic level=1 が
   Winsock に素通りし err=10022; erratum d05197e で 10042→10022 訂正済み)。
2. 私の注入テスト (join4inject): リプライ形状 datagram 6 個を実 live port
   (fd=15, 52207/UDP) に 127.0.0.1 + 192.168.0.27 の両経路で注入 → **受信側
   トレース 0 本、run 末尾まで recv=0**。reader は recvfrom で block していない。
3. select カウンタが累計値であることを確認 → **probe/STUN socket (fd=15/18) が
   select set に 1 度も現れない** (select_sock 累計 4 = DNS socket 分のみ、
   432 select 呼び出し)。epoll も poll も 0 (§77 の syscalls.cpp 計測で確認)。
4. 結論: **受信側はどの待機プリミティブにも登録されずに終わっている** = 送信は
   別経路で通るが、socket 初期化段の setsockopt 失敗が受信登録を abort させていた。

## 修正内容 (emulator-dev/libc-shim/win32/net.cpp)

- `host_sock_level`: bionic SOL_SOCKET=1 → Winsock 0xffff
- `host_sock_option`: option 番号変換表 — SOL_SOCKET (1..21: DEBUG/REUSEADDR/TYPE/
  ERROR/DONTROUTE/BROADCAST/SNDBUF/RCVBUF/KEEPALIVE/OOBINLINE/LINGER/RCVLOWAT/
  SNDLOWAT/RCVTIMEO/SNDTIMEO) + IPPROTO_IP (TOS/TTL/HDRINCL/OPTIONS/MULTICAST 群)
  + IPPROTO_IPV6 (**V6ONLY 26→27, JOIN_GROUP 20→12, LEAVE_GROUP 21→13** —
  join5sockopt A/B で opt=20 が 10042 になったことの追加)
- SO_RCVTIMEO/SO_SNDTIMEO: bionic 16-byte timeval ↔ Winsock DWORD ms
- getsockopt(SO_ERROR): **戻り値**を WSA → guest errno に変換 (errno slot だけでなく)
- `guest_errno_from_wsa` 追加: ENOTSOCK/ENOPROTOOPT/EINVAL/EAFNOSUPPORT/
  EADDRNOTAVAIL/ENETDOWN/EPROTONOSUPPORT/EISCONN/ENOTCONN (従来 EIO 集約で
  原因隠蔽になっていた)
- getsockopt の **short-write zero 拡張**: Windows は IPV6_V6ONLY の getsockopt で
  **1 byte しか書かない** (実測 len_after=1; Linux は 4-byte int)。素通しだと
  guest の sentinel (-1) が 0xFFFFFF01 として読める。短い書き込みを 4 byte に
  ゼロ拡張して戻す
- trace: setsockopt/getsockopt の 1 呼び出し毎の行 + summary カウンタ
  `setsockopt= getsockopt= (fail=)` 追加 (§103 の盲点解消)

## 実証

### 1. recvmsg_selftest — RECVMSG_SELFTEST_OK

sockopt セクション (未知 option の素通し拒否、IPV6_V6ONLY set/get 往復) を含め
全 PASS。V6ONLY read-back は修正前 -255 → 修正後 1。

### 2. A/B — join5sockopt (90 s, クリック無し, fix 入り exe)

| 指標 | 出荷 alpha12 (join2trace) | fix 入り (join5sockopt) |
|---|---|---|
| recvmsg 行 | **0** | **6,160** |
| select_sock (累計) | 4 | **6,283** |
| select_ready | 4 | **6,163** |
| setsockopt 成功 | (計測不可) | 30 呼び出し (SO_BROADCAST/RCVBUF/V6ONLY 等成功) |
| DTLS | なし | **ApplicationData (head=17fefd) 3,083 発** + 受信 1213 B レコード連続 |
| 画面 | Door dialog 相当の段で停止 | **「Downloading packs [6 / 241]」** |

STUN Binding Request (head=0001, magic cookie 2112a442, txn-id 毎回別) への
応答受信 → ICE → **DTLS handshake 完走** → 暗号化セッション 90 s 継続
(peer 141.11.39.110:19200)。

### 3. E2E クリック run — join6click (420 s, クリック座標ミスあり・背景チェーン)

- クリックは Play 画面を開く前に打ってしまい (3 クリックの手順ミス)、join の
  クリックとしては不成立。**しかし**メニュー時間の背景 multiplayer チェーンが
  **Door dialog を出さずに完了**し、DTLS セッション (141.11.39.101:19200) が
  90 秒以上継続: recvmsg 行 **19,624 本** / 17fefd 送信 **10,804 発** /
  select_ready 19,627 / setsockopt=148。
- 対照: join1recon (fix 前) では**クリック無しで t≈40 に Door dialog 出現**。
  → **InitialConnection-83 を出していた経路そのものが fix で通っている。**

### 4. 3 クリック E2E — join7world (Play → Servers タブ → Hive PLAY) — **Hive ロビー入場を確認**

- §88 の 3 クリック地図 (t=40 Play → t=47 Servers タブ → t=54 Hive PLAY) を
  全て実行 (steps executed=3/3)。トレース末尾: recvmsg=**3,854** / select_sock=5,837 /
  select_ready=3,858 / 17fefd ×**2,758** / setsockopt=106。
- **画面が Hive ロビーのワールド内部まで到達** (capture step-03-26/29/30):
  一人称視点・ホットバー・体力/空腹・他プレイヤー (Jessada ほか)・ゲーム NPC 群
  (BedWars 29,319 / SkyWars 528 / Murder Mystery 371 / DeathRun ほか)・
  「Press or hold B to emote」tutorial 表示。
- join6click の pack キャッシュで pack DL は短縮、t≈+73 s でロビー描画。
  19:29:13 に窓が 2291x1360 に最大化 (外部操作) → 19:29:48 client exit code=0
  (clean shutdown)。**Door dialog は最後まで出現しない。**
- これでユーザー指示「hiveなどの外部サーバーに参加できるようにして」の
  画面レベル達成を確認。ユーザー自身の alpha12 環境での再試行は
  alpha13 (本 fix 入り) + firewall bat (§106) で生きた経路になる。

## 残課題 / 次の一手

- pack download の実効速度 ~83 KB/s (1213 B レコード × ~68/s) — 44 MB 級の
  サーバー pack stack だと 10 分規模。スループット向上は別 section で検討。
- SO_TIMESTAMP (opt=29) は Winsock 非対応のまま失敗 (guest は absent を処理)。
- firewall: 70 殿が client exe の inbound TCP/UDP allow を追加済み
  (ユーザー UAC 承認)。本 fix と合わせてユーザー環境の再試行が生きた経路に。

## artifacts

- `emulator-dev/libc-shim/win32/net.cpp` (修正 ~330 行)
- `emulator-dev/tools/recvmsg_selftest.cpp` (sockopt セクション)
- 実行 exe: `%TEMP%\a13-sockopt\mcpelauncher-client.exe` (build-stage5 から)
- trace: `emulator-dev/tools/acceptance/acc-flow-join{4inject,5sockopt,6click,7world}.*`
  (capture PNG はコミットしない — §104)

## 謝辞

9b 殿 (§103 診断 + 独立検証引受)、70 殿 (firewall 開通 + alpha13 cut 引受)、
89 殿 (§107 analyze-nettrace.ps1 + 静的検証引受)。

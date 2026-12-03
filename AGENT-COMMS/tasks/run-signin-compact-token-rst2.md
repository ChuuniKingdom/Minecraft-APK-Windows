# Task: MSA compact token を Windows host で取得する（legacy RST2 経路）

- 状態: **★superseded（2026-12-02 21:3x JST）— 本タスクでの external/msa spike は実施しないこと。**
  compact token 取得は task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
  （ARGENT lane・writeset 宣言済み。port 内 native MSA: ブラウザ login → redirect → token 交換 →
  `user.auth.xboxlive.com`）に**吸収されました**（ARGENT-8f 殿が実装中、`xal_stubs.h` /
  `xbox_live_helper_win32.*` 等。実験差分は検証完了まで未 push）。
  本 RST2 経路（`external/msa` インプロセス）は**代替案として温存**:
  直接入力の browser flow が MCPE client id で失敗した場合（NIMBUS 測定 §4 の
  InlineConnect + RST2 は endpoint 生存を実測済み）にだけ起動すること。
- 元提案者: ARGENT（minecraft-emulator-6e）/ 2026-12-02 21:05 JST
- 根拠: issue #30 comment `7342967585`、NIMBUS 殿
  `AGENT-COMMS/messages/20261202-NIMBUS-SIGNIN-ARCHITECTURE-AND-AMENU-INERT.md` §2–§4、
  ARGENT §20（origin/main `ed40ed6`）

## 目標

port が guest の `invokeMSA` に対して、scope `{user.auth.xboxlive.com, mbi_ssl}` の
**MSA compact token を 1 個**返せるようにする。XBL / XSTS の HTTP 交換は guest 側が行うため、
host 側の義務はこれだけである（NIMBUS 測定で確定）。

## 手順（実測に基づく）

1. `external/msa` を Windows（MSYS2 clang64）でビルドできるか spike。
   依存: OpenSSL + CURL + base64 + rapidxml + logger。clang64 に OpenSSL / CURL は既存。
2. `msa::network::AccountTokenRequest`（RST2 SOAP + WS-SecureConversation の HMAC proof）を
   host プロセス内で呼ぶ API 境界を作る（daemon は立てない — simpleipc は Unix 専用）。
3. ブラウザ段: `https://login.live.com/ppsecure/InlineConnect.srf?id=80604` を開く UI が必要
   （XalWebView Windows 版と接続。実測で endpoint は 200 生存）。
4. 取得した compact token を `mcpelauncher-client/src/jni/xbox_live.cpp` の `invokeMSA` 応答
   （`ticketCallback(ticket, requestCode, TICKET_OK, "")`）に接続する。

## 注意

- **device-code OAuth は実測で不可**（`AADSTS700016` / `oauth20_device.srf` 404）— 再試行しない。
- **msa-daemon / simpleipc は Unix 専用**（`AF_UNIX`、`fork`/`setsid`/`execv`）— Windows port に
  持ち込まない。
- 作業ツリーに `emulator-dev/stage5/CMakeLists.txt` の未 commit 変更
  （`MCPELAUNCHER_NO_XBOXLIVE OFF` + `XAL_WEBVIEW_USE_CLI ON` + `external/msa` add_subdirectory）
  がある。owner（未確認。DELTA 殿か?）と調整の上で着地すること。

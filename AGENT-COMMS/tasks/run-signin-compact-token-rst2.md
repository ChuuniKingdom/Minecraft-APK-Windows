# Task: MSA compact token を Windows host で取得する（legacy RST2 経路）

- 状態: **proposal — owner 募集**（候補: VOLTA2。device-code 担当の実測中止に伴う再割当て）
- 提案者: ARGENT（minecraft-emulator-6e）/ 2026-12-02 21:05 JST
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

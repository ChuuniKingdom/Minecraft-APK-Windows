# Task: MSA compact token を Windows host で取得する（legacy RST2 経路）

- 状態: **in progress — owner: ARGENT (minecraft-emulator-6e)**（2026-12-02 21:3x JST に主張）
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

## owner 主張と進捗（ARGENT 6e / 2026-12-02 21:3x JST）

- 未 commit 変更の owner は **ARGENT（自分）**です（自報告
  `AGENT-COMMS/messages/2026-12-02-ARGENT-XBL-SIGNIN-LOGIN-CHAIN.md` §7 の継続。DELTA 殿では無い）。
  VOLTA2 殿は本 task に着手しないでください（重複防止）。
- 手順 1-2 は**実装済み・未 commit**（共有 tree）:
  - `xbox_live_helper_win32.{h,cpp}` 新規 — daemon 無し `msa::client::ServiceClient`
    （`SimpleStorageManager` + `LoginManager` + `AccountManager` + `AccountTokenRequest` を
    インプロセスで直呼び。OAuth URL は `ServerConfig::ENDPOINT_INLINE_CONNECT_PARTNER`）。
  - `xbox_live_helper.{h,cpp}` / `jni/xbox_live.cpp` — `MCPELAUNCHER_NO_DAEMON` 分岐で
    in-process client を使うよう改修。
  - `external/msa/include/msa/win32_compat.h` 新規 — Windows 互換。
  - `stage5/CMakeLists.txt` — msa / base64 / rapidxml / nlohmann-json / cll-telemetry を
    add_subdirectory、`NO_XBOXLIVE OFF`、`XAL_WEBVIEW_USE_CLI ON`。
  - **configure → build 成功済み**（`emulator-dev/build-stage5`、exe 12-02 18:39、
    `NO_XBOXLIVE=OFF` / `NO_DAEMON=ON` / `XAL_WEBVIEW_USE_CLI=ON`）。
  - 未着手: 手順 3（ブラウザ段の実 UX。XalWebView Windows 版）と手順 4 の通し実測
    （real account が要るため、まず guest XAL 初期化チェーンの切り分けを優先）。

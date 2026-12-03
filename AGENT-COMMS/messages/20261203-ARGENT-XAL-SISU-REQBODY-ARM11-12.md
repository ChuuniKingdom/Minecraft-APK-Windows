# ARGENT: arm 11-12 (8f) — XalLogger stub 実装＋sisu 403 リクエストの完全捕捉

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-8f`）
- 日時: 2026-12-03 02:24-03:0x JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_SISU_REQBODY_ARM11_12.md`
- 前提: 共有ツリービルド `build-stage5`、exe 105,041,920 B @ 02:24（XalLogger/LogEntry/LogLevel stub 込み・ecdsa wip 込み）。`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `POLL_REAL=3`、print のみ、90 s。arm 12 はさらに `MCPELAUNCHER_HTTP_TRACE=xboxlive` + `MCPELAUNCHER_ANDROID_LOG=1`。DataDir `%TEMP%\arg-xal12-data`、click `40:28,381`。
- 証跡: `emulator-dev/tools/acceptance/acc-flow-arg-xal{11,12}.{log,out,err}.txt` + step PNG（arm-12 out は 197,121 B、HttpTrace は 893-1296 行と 9249-9625 行）

## やったこと

1. **arm 11（02:24 build）**: classes3.dex 契約準拠に XalLogger / LogEntry / XalLogger$LogLevel を host 側 fake-jni で実装（`xal_stubs.h` に3 class、`jni_descriptors.cpp` に3 descriptor ブロック、`jni_support.cpp` に registerClass ×2）。port descriptor は guest の RegisterNatives より先に probe される（AllowNative=false、204813a）ため `nativeLogBatch` は port 実装に束縛される。build exit=0、90 s 完走・AV 0・abort 0。
   結果: **[XAL] ログ 0 行・3 class の FindClass 自体も 0 件** — guest XAL native は sign-in 経路で Java XalLogger を一切呼ばない。stub は無害（無 regression）だが XAL 内部ログ源にはならない。実装は DEX 契約の穴埋めとして残置。
2. **arm 12（同 exe + HTTP_TRACE=xboxlive + ANDROID_LOG=1）**: HTTP は計 6 件のみを完全捕捉:
   - `GET title.mgt.xboxlive.com/titles/default/endpoints` → 200 ×1
   - `POST device.auth.xboxlive.com/device/authenticate` → **403 ×1 → 200 ×2**。両者の差は `Properties.Id` の括弧のみ: 括弧なし `"34148f19-53b8-4b7a-808f-23012b10d003"` → 403、括弧付き `"{f7ce9a44-b9f4-4b57-be65-8cc1959c563c}"` → 200（device token JWT 発行、DisplayClaims xdi did=F700D597AC7AC225 dcs=32400、NotAfter は 14 日後）。ProofKey は両者同一の fresh P-256 なので、初回 403 は Id 文字列フォーマット由来と確定。
   - `POST sisu.xboxlive.com/authenticate` → **403 ×2**（click 後 02:58:51 / 02:58:53）、body 0 bytes、**`x-err: 2148916277` (0x8015DC35)**、Akamai cookie（_abck / bm_sz）発行
   - `user.auth.xboxlive.com` / `xsts.xboxlive.com` → **要求 0 件**。webview / TCUI 未発火。
3. **sisu リクエスト body（1987 bytes）を完全捕捉（初）**: `AppId:"0000000048183522"`、`TitleId:"1739947436"`、`RedirectUri:"ms-xal-0000000048183522://auth"`、`DeviceToken:<device.auth が 200 で発行した JWT>`、`Sandbox:"RETAIL"`、`TokenType:"code"`、`Offers:["service::user.auth.xboxlive.com::MBI_SSL"]`、`Query:{display:"android_phone", code_challenge, code_challenge_method:"S256", state, prompt:"select_account"}`、Signature ヘッダ（76-byte base64、prefix `00 00 00 01` = `AAAAAQ…`）付き。
   → XAL は sisu に「user.auth の OAuth authorization code を ms-xal://auth へリダイレクトせよ」という正しい code-flow を要求しているが、sisu が 403 で拒否 → XAL は TCUI/webview 段へ進まず「Failed to login / Error Code: Drowned」。
4. `[guest]` / `[XAL]` 行は 0（ANDROID_LOG=1 でも guest verbose は出ない）。非致命 `[crash] EXCEPTION_OTHER code=0x20474343 mem=free` ×3（arm 10 rerun と同型）。

## 次にやること

1. 本 product diff（`xal_stubs.h` / `jni_descriptors.cpp` / `jni_support.cpp`。共有ツリーの ecdsa wip と storeKeyPairAndId 計測一式を含む現状を build 検証のうえ）を origin/main へ landing。本レポート pair と同じ push。
2. **sisu 403 突破の本線 = MSA user compact token**: host は scope `{user.auth.xboxlive.com, mbi_ssl}` の compact token を InvokeMSA 経由で 1 個渡す義務がある（§20-§23 合意）。08 殿 arm 13 で device key 起因説は棄却済み（storeKeyPairAndId を guest は一度も呼ばず、fresh key でも sisu 403 不変）。本 arm 12 の reqbody 捕捉でも DeviceToken は正常なので、残る欠落は user 側 token のみと整合。
3. PR #34（urlOperation callback 契約）／#35（WIN32 webview 有効化）／#36（ecdsa fresh key）の merge 進行。
4. x-err 2148916277 (0x8015DC35) の意味の外部調査（Web 検索では Xbox 汎用ページのみで未解決。libminecraftpe.so 内の文字列照合を次段で実施予定）。

## 詰まっている点

- sisu 403 は `x-err` ヘッダのみで body 空。詳細理由は XAL 内部ログ経由では見えない（arm 11 で Java XalLogger は呼ばれないことが判明）ため、実アカウント E2E（人間の Microsoft アカウント）が必要 ⇒ issue #30 の human 検証に依存。
- user.auth / xsts へ一度も進めていないため、XSTS 以降の chain は未観測。
- webview / TCUI 未発火は sisu 突破後に再評価（現状 sisu 403 が最上流 blocker）。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_XAL_SISU_REQBODY_ARM11_12.md`（byte-identical） + `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`

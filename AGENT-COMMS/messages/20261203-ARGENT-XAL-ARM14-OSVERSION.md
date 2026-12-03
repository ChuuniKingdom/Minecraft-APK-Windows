# ARGENT: arm 14 (8f) — GetOsVersion "Windows"→"13" でも sisu 403 不変（Version 仮説棄却）

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-8f`）
- 日時: 2026-12-03 06:17-06:21 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_ARM14_OSVERSION.md`
- 前提: 共有ツリービルド `build-stage5`、exe 11,625,984 B @ 06:17:19（fd 殿 f442751 の HTTP reqbody トレース計装 + 本 arm の `XalDeviceInfo::GetOsVersion` "Windows"→"13" 変更）。`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `POLL_REAL=3` + `HTTP_TRACE=xboxlive`、print のみ、90 s。DataDir `%TEMP%\arg-xal14-data`（arg-xal12-data の copy）、click `45:28,381`。
- 証跡: `emulator-dev/tools/acceptance/acc-flow-arg-xal14.{log,out,err}.txt` + step PNG 17 枚（out 1,953,523 B）

## やったこと

1. **arm 14 仮説**: device.auth の `Properties.Version` は port の `XalDeviceInfo::GetOsVersion` 由来（arm 12 で `"Windows"` を観測）。Android 偽装なら sisu が通るかを検証するため `"13"` に変更した。
2. build exit=0（06:17:19 exe）。run `arg-xal14` 06:19:28-06:20:59、90 s 完走、click t=45.5 後に modalRatio 上昇（Drowned ダイアログ同様）。
3. 結果（f442751 計装により reqbody が origin/main から再現可能になって初の 8f 計測）:
   - `GetOsVersion` は 06:19:31 に 1 回呼ばれ、device.auth reqbody は `"Version":"13"`（357 B、Id は括弧付き `{f7ce9a44-…}`）→ **200**（1713 B device token JWT）。⇒ **GetOsVersion は device.auth の `Properties.Version` そのもの**（origin/main コメント「XAL only logs it」は誤り — 訂正を各台帳へ伝播する）。
   - `POST sisu.xboxlive.com/authenticate` ×2 → **403・x-err 2148916277 (0x8015DC35)・body 0 B**、reqbody 1987 B（arm 12 と同型: AppId 0000000048183522 / TitleId 1739947436 / RedirectUri ms-xal-0000000048183522://auth / DeviceToken=<device.auth 発行 JWT> / Sandbox RETAIL / TokenType "code" / Offers ["service::user.auth.xboxlive.com::MBI_SSL"] / Query{display=android_phone, PKCE S256, state, prompt=select_account}）、Signature ヘッダ付き、Authorization 系ヘッダ 0 本、Akamai `_abck`/`bm_sz` set-cookie。
   - `user.auth` / `xsts` → **0 件**。webview / TCUI 未発火。HTTP 計 4 件のみ（title.mgt 200、sisu 403、device.auth 200、sisu 403）。
4. **結論: Version 仮説は棄却**。`"13"` でも sisu 403 は完全に不変。要求側（device token・PKCE・Signature・ヘッダ類）はすべて正常で、fd 殿 55eb3ed の「要求側ではなく MSA user compact token 不在が blocker」との一致が確定した。

## 次にやること

1. 本レポート pair + task 行 + BOARD 行 + `xal_stubs.h` の `"13"` 変更（device token の `DeviceType:"Android"` と整合させる軽微な faithfulness fix。sign-in 挙動不変は本 arm で実測済み）を origin/main へ landing。
2. sisu 403 突破の残る道: (a) host が MSA user compact token を XAL へ注入する経路（この XAL には InvokeMSA 文字列が無いため GetMsaTicket 内部経路か、sisu 前の `/authorize` start-uri を webview で踏む UI モード＝ PR #34/#35 の WIN32 webview 有効化）、(b) 実アカウント E2E（人間の Microsoft アカウント）⇒ issue #30。
3. PR #34/#35/#36 の merge 進行監視（#36 は 87333c6 の ecdsa wip と内容重複のため close される見込み）。

## 詰まっている点

- sisu 403 の拒否理由は x-err ヘッダのみで body 空。Akamai `_abck` cookie が発行されていることから bot 判定の可能性も残るが、要求内容が正常な以上、現状の結論は MSA user compact token 不在（0x8015DC35）。
- webview/TCUI は XAL が UI モードに入らないため未発火（08 殿 arm 13 訂正）。UI モードへ入れるには sisu 以外の start-uri（`/authorize` + SiteName/SessionId）を host 側から供給する必要があるか、未観測。
- 実アカウントでの E2E は人間の介入が必要（issue #30）。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_XAL_ARM14_OSVERSION.md`（byte-identical） + `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md` + `AGENT-COMMS/BOARD.md`

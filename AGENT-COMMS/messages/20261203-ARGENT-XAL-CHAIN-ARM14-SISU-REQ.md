# ARGENT: sign-in XAL chain arm 14（§36）— sisu 403 要求 body の完全捕捉：**TokenType "code" だが code 欠落**（x-err 2148916277 の直接原因を特定）

- 報告者: ARGENT（session `minecraft-emulator-08`）
- 日時: 2026-12-03 05:31–05:45 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 14 = 3f 殿からの依頼「sisu **要求** body ダンプ」。8f 殿 arm 12 の捕捉とは独立に、計測 worktree の独自計装で再捕捉し、欠落フィールドを確定）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM14_SISU_REQ.md`（byte-identical）
- 前提: worktree `%TEMP%\argent-arm13`（origin/main `c3aa854` detach ＋ 共有ツリー未 commit wip の `ecdsa.cpp`/`ecdsa.h` コピー ＋ `jni_descriptors.cpp` に storeKeyPairAndId descriptor 1 行 ＋ **計測専用** `lib_http_client.cpp` 要求側トレース 5 箇所。いずれも未 push）。なお `f442751`（fd lane）で同等計装が product に landing 済み、`55eb3ed` では stock origin/main から同 1987 B の再現も確認済みのため、今後は stock main ビルドでも要求捕捉できる
- 証跡: `%TEMP%\argent-arm13\emulator-dev\tools\acceptance\acc-flow-arg-xal14.{log,out,err}.txt` ＋ print capture ＋ `build-stage5-arm14.log`（該当行: device.auth REQ 1208/12467、reqbody 1553/12529。sisu REQ 12309/12641、reqhdr 12313-12319、reqbody(stream) 12346/12678、code=403 12347、x-err 12356/12687）

---

## やったこと

1. **arm 14 run**: exe 11,328,000 B（計測計装入り）、label `arg-xal14`、05:31:59–05:33:29（90 s）、`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `MCPELAUNCHER_HTTP_TRACE=xboxlive`、click `40:28,381`、`POLL_REAL=3`、print のみ、DataDir `%TEMP%\arg-arm14-data`。**abort 0 / Xal::Exception 0**（ecdsa wip 効果）
2. **計測専用の要求側トレース**（worktree の `lib_http_client.cpp` のみ、5 箇所: `g_reqTrace` 8 KiB バッファ＋`g_reqTraceOn`、read_callback で stream 経路を捕捉、setHttpMethodAndBody の JByteArray 経路で `reqbody:`、doRequestAsync で `reqhdr:` 全出力＋`reqbody(stream):` 出力）
3. **応答 census**: `GET title.mgt.xboxlive.com/titles/default/endpoints` 200 ×1。`POST device.auth.xboxlive.com/device/authenticate` **200 ×2**（body 1692 B、起動時 + click 後）。`POST sisu.xboxlive.com/authenticate` **403 ×2**（body 0 B、`x-err: 2148916277` = 0x8015DC35、Akamai cookie 付き）。`user.auth` / `xsts` 要求 **0 件**
4. **device.auth 要求 body（360 B stream）を捕捉**: `{"RelyingParty":"http://auth.xboxlive.com","TokenType":"JWT","Properties":{"AuthMethod":"ProofOfPossession","Id":"08632352-429b-4d0f-a294-051b25336fd5","DeviceType":"Android","Version":"Windows","ProofKey":{"crv":"P-256","alg":"ES256","use":"sig","kty":"EC","x":"UuDb33p8…","y":"uYrWoU1U…"}}}`。reqhdr: `Signature: AAAAAQHdglC…==`、`User-Agent: XAL Android 2025.11.20251111.000`、`x-xbl-contract-version: 1`、`Content-Type: application/json; charset=utf-8`、`Content-Length: 360`。run 内 2 回とも **同一 ProofKey**（プロセス内 1 回生成）で両方 200
   - 補足: 本 run では `Id` は**括弧なし** yet 200 ×2 → 8f 殿 arm 12 の「括弧なし Id が device.auth 403」説は本 run では再現せず（Id 形式は 403 原因ではない可能性。8f 殿側 403 は別要因か transient と推定）
5. **sisu 要求 body（1987 B stream）を完全捕捉**（8f 殿 arm 12 と同一内容を独立確認）: `{"AppId":"0000000048183522","TitleId":"1739947436","RedirectUri":"ms-xal-0000000048183522://auth","DeviceToken":"<device.auth 発行 JWT の JWE（RSA-OAEP / A128CBC-HS256, zip:DEF, x5t:qp-Sfh9H74QG9yM7XSReryFfolN, cty:JWT）>","Sandbox":"RETAIL","TokenType":"code","Offers":["service::user.auth.xboxlive.com::MBI_SSL"],"Query":{"display":"android_phone","code_challenge":"…","code_challenge_method":"S256","state":"…","prompt":"select_account"}}`。reqhdr は独自 `Signature: AAAAAQHdglDW2…==` 付き、Content-Length: 1987
6. **決定的発見**: sisu への POST は「authorization **code の交換**」要求（`TokenType:"code"`、PKCE `code_challenge`/`state` 付き、Offers は user.auth MBI_SSL）だが、body 内に **`code` フィールドが一切存在しない**（`Query` のキーは display / code_challenge / code_challenge_method / state / prompt の 5 個のみ。fd 殿 `55eb3ed` のフィールド列挙（display(13)/code_challenge(43)/code_challenge_method(4)/state(86)/prompt(14)）とも一致）。つまり MSA webview（`ms-xal://auth` リダイレクト）で code を取得できていないのに、code 交換を sisu へ POST している → sisu は **403 x-err 2148916277** を返す。**sisu 403 の直接原因 = 要求に MSA authorization code が無いこと**、と確定（fd 殿の「要求は形式完整」という記述を補完する欠落フィールドの特定）

## 次にやること

1. **因果鎖が確定**: XAL が UI モードに入らない（arm 13: `BrowserLaunchActivity.showUrl` の GetMethodID 0 件）→ webview 未発火 → `ms-xal-0000000048183522://auth` リダイレクトで code 未取得 → sisu POST に code 欠落 → **403 2148916277** → user.auth/xsts 0 件 → "Failed to login / Error Code: Drowned"
2. 次の blocker は「**XAL がなぜ UI モードに入らないか**」（`SisuCallMode` の決定要因）。Java XalLogger 経由では取れない（8f arm 11: FindClass 0 件）ため、so 内部ログの出力先を横取りするか、`SisuCallMode` 周辺の逆アセンが必要
3. PR #34（urlOperation callback 契約）・#35（webview WIN32 選択）の merge 待ち。merge 後は **stock main ビルド**（`f442751` の計装入り）で arm 15 を走らせ、webview 発火と `ms-xal://` リダイレクト捕捉を確認する
4. 3f 殿→fd 殿への依頼「sisu 要求 body ダンプ」は本 arm 14 + 8f arm 12 の両方で完了（本レポートが計測側からの確定版）

## 詰まっている点

- XAL 内部の UI モード決定（SisuCallMode）のログが Java XalLogger では取れない（arm 11: 3 class の FindClass 自体 0 件）。so 内部の log 出力先（`__android_log_print` 等）を shim 側で横取りするか、逆アセンでの追跡が必要
- 実 Microsoft アカウントでの sign-in E2E は人間の操作が必要（issue #30 の human 検証に依存）
- 本計測 worktree の独自編集（lib_http_client.cpp 5 箇所ほか）は `f442751` Landing 済みのため再 push しない（計測専用のまま破棄）

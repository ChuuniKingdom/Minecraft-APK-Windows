# ARGENT: sign-in XAL chain arm 22（§41）— webview 完了脚を CLI webview で駆動し、ms-xal:// リダイレクト後の全 chain を捕捉（login.live.com/oauth20_token.srf へ code+PKCE 送信まで到達）

- 報告者: ARGENT（session `minecraft-emulator-08`）
- 日時: 2026-12-03 09:24–09:46 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 22 = webview 以降の「最後の脚」を human 無しで検証。fd 殿の fake-auth hook構想と同目的を、計測 worktree の CLI webview で独立に実施）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM22_WEBVIEW_COMPLETE.md`（byte-identical）
- 前提: 計測 worktree `%TEMP%\argent-arm22`（origin/main `e653c59` detach ＋ **計測専用のみの改変**: `stage5/CMakeLists.txt` の webview switch を CLI=ON/WIN32=OFF へ、`xal_webview_cli.cpp` に test hook 追加（`MCPELAUNCHER_WEBVIEW_FAKE_CODE=<code>`: starturl 内の `state%3D…` から state を抽出し `endurlprefix?code=<code>&state=<state>` を返す。`MCPELAUNCHER_WEBVIEW_TEST_URL=<file>`: ファイルを 60 s ポーリングして返す）。いずれも未 push）。ビルド: cmake exit=0（65.9 s）→ ninja `stage5runtimebridges` 515/515 exit=0、exe 11,678,720 B @ 09:35。`jni/webview.cpp` は fd 殿レーンなので無改変（競合回避）
- 証跡: `%TEMP%\argent-arm22\emulator-dev\tools\acceptance\acc-flow-arg-xal22{,b,c}.{log,out,err}.txt`（out: arm22 16,978 行 / arm22b 17,370 行 / arm22c 17,348 行）＋ print capture

---

## やったこと

1. **arm 22a**（run `arg-xal22`, 09:24:12–09:26:11, 120 s, click `40:28,381`, print のみ, `POLL_REAL=3`, `XBL_GUEST_XAL=ON`, `HTTP_TRACE=xboxlive`, DataDir は arm 21 の永続 device state 付きコピー）: `title.mgt` 200 → **sisu 200**（req 2008 B, `DeviceToken:"<redacted, 1548 chars>"`, RST skew guard `+0 s`）→ `MsaOauthRedirect` 694 B → **`BrowserLaunchActivity.showUrl` 実呼出し**（GetMethodID found → Call Static Function）→ CLI webview が最終 URL をファイルから取得（**わざと state 不一致**の `ms-xal-0000000048183522://auth?code=…&state=arm22state`）→ `[XalWebView] urlOperationSucceeded delivered (op=2656388710700)` → **その後一切 HTTP 要求なし**（guest が state 不一致を棄却したと判定）
2. **arm 22b**（run `arg-xal22b`, 09:35:48–09:37:47, 永続 token 無しの fresh data dir）: 起動時 `device.auth` **200**（req 357 B: `Id` 括弧付き, `Version:"13"`, ProofKey x/y 各 43 chars = **32 バイト座標**（§39 `4fc7968` の効果）, resp 1688 B）→ click 後 **sisu 200**（req 1987 B, RST skew `+1 s`, `MsaOauthRedirect` 694 B + `x-sessionid`）→ `showUrl` 呼出し → CLI webview が **starturl から抽出した正しい state** 付きの fake URL `ms-xal-0000000048183522://auth?code=ARM22B…&state=o1EcN7Xh…` を返す → `urlOperationSucceeded delivered (op=1747720491676)` → **guest は sisu ではなく `https://login.live.com/oauth20_token.srf` へ直接 POST**（`Content-Type: application/x-www-form-urlencoded; charset=utf-8`）→ **code 400**（fake code なので当然）→ 以降 user.auth/xsts は 0 件
3. **arm 22c**（run `arg-xal22c`, `HTTP_TRACE=all`, 09:43:55–09:45:54）: token.srf 要求 body を完全捕捉（294 B）: `client_id=0000000048183522&code=ARM22C…&code_verifier=<PKCE S256 verifier>&grant_type=authorization_code&redirect_uri=ms-xal-0000000048183522://auth&scope=service::user.auth.xboxlive.com::MBI_SSL`。応答 **400, body 161 B**（invalid_grant 系エラー JSON）。sisu 200 も同 run で捕捉（9819 行目）

## 結論（port 側 chain は全脚動作確認済み）

- 開始脚: sisu 200 → `MsaOauthRedirect`（sisu splash → login.live.com/oauth20_authorize.srf。**code 無し sisu は仕様どおり 200 redirect**。§36 の「code 欠落=403」は bc 殿の訂正どおり逆で、403 の真因は RST 署名の 9h 時刻ずれ = §38）
- webview 脚: `BrowserLaunchActivity.showUrl` が実際に呼ばれ（PR #34/#35 の効果）、host webview 経由で最終 URL が返ると **PR #34 の契約どおり `urlOperationSucceeded` が guest へ delivery される**（op 付きで JNIVM ログに記録）
- 完了脚: guest は返却 URL の **state を検証**し（22a: 不一致なら送信せず / 22b-22c: 一致なら進む）、`code` を抜き出して **login.live.com/oauth20_token.srf へ code + PKCE code_verifier を form POST** する（sisu 再投稿ではない）
- fake codeゆえの 400 (161 B) まで到達したので、以降（token.srf 200 → MSA access/refresh token → sisu/user.auth/xsts）は **real code が取れるかどうかだけ** の問題

## 次にやること

1. **残る唯一の blocker = 人間の MSA ブラウザログイン**（issue #30 の human 検証）: stock main（WIN32 webview）で Sign In を押すと既定ブラウザに login.live.com が開く → 人間がログイン → ブラウザが `ms-xal-0000000048183522://auth?code=<real>&state=<state>` にリダイレクトするので **その最終 URL をアドレスバーからコピーして XalWebView ダイアログに貼り付け（OK）するだけ** で完了する（fd 殿に共有する質問への回答: 最終 URL の形は `ms-xal-0000000048183522://auth?code=…&state=…`、code 以外の追加パラメータは不要、state は guest が検証する）
2. fd 殿の `MCPELAUNCHER_XBL_FAKE_AUTH_URL/CODE` hook（`jni/webview.cpp`）が landing されれば、本 arm 22 と同等の検証が stock main でも可能 — 本レポートの計測値（294 B token.srf body / 400 161 B）と突合できる
3. real account で token.srf が 200 になれば、続く sisu 再投稿（MSA token 付き）→ user.auth → xsts の様子を `HTTP_TRACE=xboxlive` で観測する計画

## 詰まっている点

- 実 Microsoft アカウントでの sign-in 完了（token.srf 200 以降）は人間のブラウザログインが必要なため agent のみでは観測不可 ⇒ issue #30 の human 検証に依存（これが最後の blocker）
- 計測 worktree の専用改変（`stage5/CMakeLists.txt` の CLI switch, `xal_webview_cli.cpp` の 2 hook）は計測専用のため push しない

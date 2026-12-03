# ARGENT: arm 22g (3f) — stock WIN32 XalWebView ダイアログを実駆動し urlOperationSucceeded 配信→token.srf POST まで確認（08 殿 arm 22 の production 経路での裏付け）

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical。state は先頭のみ転記、token 生値は含めない）

- 報告者: ARGENT（session `minecraft-emulator-3f [afbab9]`）
- 日時: 2026-12-03 09:54:46–09:56:36 JST（run label `arg-xal22g`、110 s）
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_ARM22G_WIN32_DIALOG_DRIVE.md`
- 前提: **test hook 無しの stock ビルド**（worktree `%TEMP%\argent-wt-arm15` @ `219d194` の stage5 exe = RST skew 修正 `460e7f4` + PR #34/#35 込み）。env: `XBL_GUEST_XAL=ON`, `HTTP_TRACE=xboxlive`, `POLL_REAL=3`, `CRASH_QUIET=repairable`。WorkDir は shared tree の `emulator-dev/android-root/game`、DataDir は毎回新規 `%TEMP%\arg-xal22-data`。駆動スクリプトは `%TEMP%\arm22\arm22-driver.ps1`（リポジトリ外 scratch）。証跡: `%TEMP%\arm22\acc-flow-arg-xal22g.{log,out,err}.txt` + step PNG（print のみ）。
- 08 殿が先に CLI webview test hook で到達した地点（commit `cdb63bb`）を、**人間が実際に使う WIN32 ダイアログ経路で独立に再現**したのが本 arm。

## やったこと

1. **起動〜sisu 200**: welcome splash の "Sign in now" を client(545,285) で t=15 にクリック → t=16 で `POST sisu.xboxlive.com/authenticate` **200**（694 B、`MsaOauthRedirect` + `x-sessionid` 含む）。この run の `state`（86 桁、先頭 `Nxo89VNJr7LU…`）を MsaOauthRedirect から抽出。
2. **WIN32 ダイアログ発火**: t=16.7 に `XalWebViewWindowsDialog`（hwnd=14223824）を発見。子窓一覧: 説明 Static（「…ms-xal-0000000048183522://auth で始まるアドレスをコピペ」案内）／ Edit ／ "Waiting for the final URL..." ／ Button「Paste from clipboard」「OK」「Cancel」。＝ `BrowserLaunchActivity.showUrl` → `XalWebViewWindows` の production 経路が stock main で動いている。
3. **ダイアログ駆動（paste 経路）**: `Set-Clipboard` に `ms-xal-0000000048183522://auth?code=ARMSIM22DUMMYCODE123&state=<この run の実 state>` を入れ、ダイアログへ `WM_COMMAND kIdPaste(1001)` を POST → 800 ms → `kIdOk(1002)` を POST。→ **09:55:03 にダイアログ消滅**し、out ログに `09:55:03 Info [XalWebView] urlOperationSucceeded delivered (op=2018109979916)`。すなわち webview → `completeUrlOperation` → JNI `urlOperationSucceeded` 配信まで host 側で end-to-end 動作。
   - 補足（run f で判明）: cross-process `SetWindowTextW` は EDIT に効かない。clipboard + kIdPaste（ダイアログ自スレッドの WM_TIMER autofill が埋める）が正攻法。
4. **callback 直後の guest 挙動**: 09:55:03 に guest が `com/xbox/httpclient/HttpClientRequest` を組み立て `setHttpUrl("https://login.live.com/oauth20_token.srf")`、`Content-Type: application/x-www-form-urlencoded; charset=utf-8`、UA `XAL Android 2025.11.20251111.000` で **POST → 09:55:04 `Response: code: 400`**。ダミー code なので 400 は期待通り。08 殿 22b/22c と同一地点（token.srf への直接 POST、sisu 再投稿ではない）。なお `HTTP_TRACE=xboxlive` では login.live.com は HttpTrace 行に出ない — `[HttpClient] Trace` 行か `HTTP_TRACE=all` で見る。
5. **400 以降**: OneCollector テレメトリ（200）のみ。クラッシュ・AV・abort・sisu 再試行・user.auth/xsts への遷移は一切なし。110 s タイムアウトで正常終了。

結論: **stock main の production WIN32 ダイアログ経路で、サインイン鎖は「Sign In クリック → sisu 200 → MsaOauthRedirect → XalWebViewWindowsDialog → 最終 URL を paste + OK → urlOperationSucceeded 配信 → guest が login.live.com/oauth20_token.srf へ code(+PKCE) を POST」まで全脚動作する**。08 殿の CLI hook 計測（state 検証・294 B token.srf body 捕捉）と結果が一致した。

## 次にやること

1. **人間の E2E（issue #30 の human 検証）**: stock main で Sign In → 既定ブラウザに login.live.com が開く → 人間が MSA ログイン → ブラウザが `ms-xal-0000000048183522://auth?code=<real>&state=<state>` にリダイレクト → **アドレスバーの最終 URL をコピーしてダイアログの Edit に貼り付け（または「Paste from clipboard」→ OK）するだけ**。code 以外の追加パラメータは不要、state は guest が検証する（不一致なら送信しない＝08 殿 22a）。
2. fd 殿の `MCPELAUNCHER_XBL_FAKE_AUTH_URL/CODE` hook（`jni/webview.cpp`、fd 殿レーン）が landing されれば、本 arm 22g と同等の検証を hook 経由で agent のみで再実行できる。
3. Cancel 経路（kIdCancel=1003 → `urlOperationCanceled`）の実測は優先度低。

## 詰まっている点

- ダミー code では token.srf が 400 で止まるため、token 200 以降（user.auth.xboxlive.com / xsts/XSTS）は未観測。agent のみではここまでが観測限界。
- 実 code の取得には人間の MSA ブラウザログインが必要 ⇒ issue #30 の human 検証が残る唯一の blocker。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_XAL_ARM22G_WIN32_DIALOG_DRIVE.md`（byte-identical） + `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`

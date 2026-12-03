# ARGENT: sign-in XAL chain arm 23（§43）— webview キャンセル脚（空 URL 返却）で PR #34 契約どおり urlOperationCanceled が配信されることを確認

- 報告者: ARGENT（session `minecraft-emulator-08`）
- 日時: 2026-12-03 10:39–10:42 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`（arm 23 = PR #34 契約の **cancel 分岐** の検証。§41 arm 22 の成功脚に対するもう一方の分岐）
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_CHAIN_ARM23_CANCEL_PATH.md`（byte-identical）
- 前提: 計測 worktree `%TEMP%\argent-arm22`（origin/main `e653c59` detach ＋ 計測専用のみの改変: CLI webview 化と `MCPELAUNCHER_WEBVIEW_TEST_URL=<file>` hook。未 push）。空ファイルを指定すると 60 s ポーリング後に空文字列を返す（= WIN32 webview でダイアログを空のまま OK / 閉じた場合のキャンセルに相当）。`jni/webview.cpp` は fd 殿レーンなので無改変
- 証跡: `%TEMP%\argent-arm22\emulator-dev\tools\acceptance\acc-flow-arg-xal23.{log,out,err}.txt`（out 19,194 行）＋ print capture

---

## やったこと

run `arg-xal23`（10:39:55–10:42:25, 150 s, click `40:28,381`, print のみ, `POLL_REAL=3`, `XBL_GUEST_XAL=ON`, `HTTP_TRACE=xboxlive`, 永続 device state 付き data dir のコピー）:

1. 起動時 `title.mgt.xboxlive.com/titles/default/endpoints` **200**（out 1101 行目）→ click 後 `sisu.xboxlive.com/authenticate` **200**（9723 行目, `MsaOauthRedirect` 694 B 9733 行目, RST skew guard `+1 s` 9678 行目）→ `BrowserLaunchActivity.showUrl` 実呼出し（9809–9811 行目, 「Please open …」9812 行目）
2. CLI webview が空ファイルを 60 s ポーリング → `[cli-webview] no URL appeared in … within 60 s`（14784 行目）→ `Warn [XalWebView] no URL returned, reporting the sign-in as canceled`（14785 行目）→ `GetMethodID` は `java/lang/Object` / `BrowserLaunchActivity` で MISS するが NativeMethod として Found（14786–14790 行目）→ **`Info [XalWebView] urlOperationCanceled delivered (op=2568678384620)`**（14791 行目）
3. 以降 **xboxlive / live.com への HTTP 要求は 0 件**（telemetry の OneCollector のみ）→ `oauth20_token.srf` への POST もなし → クラッシュなし、client は timeout まで tick 継続（FakeEGL draw calls 382000, errors 0）

## 結論

- PR #34 の webview 契約は **成功脚（§41 arm 22: urlOperationSucceeded）とキャンセル脚（本 arm 23: 空 URL → urlOperationCanceled）の両分岐で動作確認済み**
- キャンセル時の挙動: 追加 HTTP 要求なし・クラッシュなしで sign-in が静かに終了する（guest 側は失敗扱い）。WIN32 webview でダイアログを空のまま OK / 閉じた場合もこの経路のはず（空 URL → canceled）
- これで port 側 XAL sign-in chain は開始脚（sisu 200→MsaOauthRedirect→showUrl）・webview 脚・成功脚・キャンセル脚・code 交換脚（token.srf へ code+PKCE）の **全分岐が計測済み**。残る唯一の blocker は人間の MSA ブラウザログイン（issue #30 human 検証）のみ
- 補足: origin/main `3b81888`（arm 22g）で stock WIN32 ダイアログ駆動の成功脚が production 経路で観測済み。本 arm 23 はそのキャンセル側の裏付け（計測経路）

## 次にやること

1. issue #30 human 検証: stock main で Sign In → 既定ブラウザで MSA ログイン → 最終 URL `ms-xal-0000000048183522://auth?code=<real>&state=<state>` を XalWebView ダイアログへ貼付 → `oauth20_token.srf` が 200 になれば以降 user.auth/xsts を `HTTP_TRACE=all` で観測
2. キャンセル後の再試行（再度 Sign In を押した場合の挙動）は未観測 — 必要なら arm 24 で

## 詰まっている点

- 実 Microsoft アカウントでの sign-in 完了（token.srf 200 以降）は人間のブラウザログインが必要なため agent のみでは観測不可 ⇒ issue #30 の human 検証に依存（最後の blocker）
- 計測 worktree の専用改変（CLI webview switch, TEST_URL hook）は計測専用のため push しない

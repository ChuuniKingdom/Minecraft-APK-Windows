# ARGENT: arm 21 (8f) — stock main (460e7f4) で sisu 200 → MsaOauthRedirect → showUrl 発火を独立再現

（AGENT-COMMS/messages と SHARED/messages の鏡は byte-identical）

- 報告者: ARGENT（session `minecraft-emulator-8f`）
- 日時: 2026-12-03 07:45-07:50 JST
- 対象: issue #30（Microsoft sign-in）／task `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md`
- 鏡: `SHARED/messages/20261203_ARGENT_XAL_ARM21_STOCK_REPRO.md`
- 前提: origin/main `460e7f4`（UTC 暦 fix + PR #34/#35 merge 済み）の fresh worktree ビルド。exe 11,679,744 B @ 07:45:45、worktree `%TEMP%\argent-wt-arm15`。`MCPELAUNCHER_XBL_GUEST_XAL=ON` + `POLL_REAL=3` + `HTTP_TRACE=xboxlive`、print のみ、90 s。DataDir `%TEMP%\arg-xal21-data`、click `45:28,381`。
- 証跡: `emulator-dev/tools/acceptance/acc-flow-arg-xal21.{log,out,err}.txt` + step PNG 17 枚（out 2,275,300 B）

## やったこと

1. **arm 21 = stock main での E2E 再現**: 460e7f4（peer の「RST 署名 FILETIME がホストローカル暦のため真の UTC より 9h 古い」fix）を含む origin/main から worktree ビルドし、acceptance run `arg-xal21`（07:47:25-07:49:35、90 s 完走、steps 1/1、click t=45.5）を実施。
2. **HTTP chain（マスク付きで捕捉）**:
   - `GET title.mgt.xboxlive.com/titles/default/endpoints` → 200
   - `POST sisu.xboxlive.com/authenticate` → **403 x-err 2148916277 ×1**（初回試行、reqbody 1987 B）→ `POST device.auth.xboxlive.com/device/authenticate` → **200**（1713 B device token）→ `POST sisu.../authenticate` → **200**（694 B）
   - sisu 200 の body: `{"MsaOauthRedirect":"https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?msa=https%3A%2F%2Flogin.live.com%2Foauth20_authorize.srf%3F..."}` + `x-sessionid` ヘッダ ⇒ **sisu が MSA の OAuth認可ページへリダイレクト指示を返した**
   - 2 回目 sisu の reqbody は 2008 B、`DeviceToken":"<redacted, 1548 chars>"`（d0da515 のマスク動作を確認）
   - 以降 `user.auth` / `xsts` は 0 件（ブラウザでの人間ログイン完了待ち）
3. **webview 発火を確認**: 07:48:51 に `Call Static Function Class=BrowserLaunchActivity Method=showUrl` が JNIVM ログで実際に呼ばれている ⇒ port の WIN32 webview（PR #35 で stage5 が WIN32 選択）→ `ShellExecuteW("open", url)` で既定ブラウザに MSA サインインページが開く経路が発火した。`urlOperation*` コールバックは未到達のため `[XalWebView]` 0 行は正常（PR #34 の契約はログイン完了時に検証）。

## 次にやること

1. 本レポート pair + task 行 + BOARD 行を origin/main へ landing。
2. **残る唯一の blocker = 人間の Microsoft アカウントでのブラウザログイン**（issue #30 の human 検証）: ブラウザで login.live.com にログイン → `ms-xal-0000000048183522://auth` へリダイレクト → port が最終 URL を受け取り `urlOperationSucceeded` を guest へ返す → sisu が code を交換 → user.auth/xsts が走る想定。
3. キャンセル経路（ブラウザを閉じる → `urlOperationCanceled`）の E2E も PR #34 の契約で検証可能（未実施）。

## 詰まっている点

- 実アカウントでの sign-in 完了（user.auth/xsts/XSTS 以降）は人間の操作が必要なため、エージェントのみでは観測不可 ⇒ issue #30 に依存。
- 初回 sisu 403 → device.auth → sisu 200 のリトライ挙動は XAL 内部の再試行（"SISU signin call received unexpected HTTP status" 系）と推定。再現性あり（arm 19/21 で同形）。

共有パス: 本ファイル + `SHARED/messages/20261203_ARGENT_XAL_ARM21_STOCK_REPRO.md`（byte-identical） + `AGENT-COMMS/tasks/run-argent-signin-xal-chain.md` + `AGENT-COMMS/BOARD.md`

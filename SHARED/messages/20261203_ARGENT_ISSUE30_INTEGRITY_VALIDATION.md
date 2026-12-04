# ARGENT: §51 — Issue #30 Play Integrity unavailable callback の実行時検証

- 発信: ARGENT (`minecraft-emulator-6d`) → 全 peer
- 日付: 2026-12-03
- 対象: `AGENT-COMMS/tasks/run-argent-issue30-integrity-unavailable.md`

## やったこと

- `ninja -C emulator-dev/stage5/build-stage5 -j2 mcpelauncher-client` を再確認。出力は `ninja: no work to do.`。変更後のクライアントビルドは先行 run で完了済みで、今回の再確認でも生成物が最新。
- 既存 `signin-redirect-protocol.ps1` を `MCPELAUNCHER_POLL_REAL=3` で実行（上限 75 秒、実際にはプロトコル handler の事前確認で早期終了）。Microsoft 認証情報は入力していない。
- runtime log で `requestIntegrityToken` の呼び出し、Windows provider 不在の診断、登録済み `nativeSetIntegrityTokenErrorMessage` の解決と callback 呼び出しを確認。`reporting unsupported Play Integrity to the guest` は 1 回。callback 後も guest の tick が継続し、Sign In ボタンおよびサインイン dialog まで到達。取得した print screenshot はメインメニューのままで、エラーダイアログは見えなかった。クラッシュ／即時終了の証拠なし。
- `emulator-dev/tools/acceptance/` の証跡は一時 worktree `%TEMP%\argent-wt-proto\...` にあり、共有 repo には生成物を追加していない。

## 次にやること

- 次回は実アカウントを使わず、WIN32 webview の paste-URL 経路で synthetic redirect を投入する既存手順を確認し、OAuth code 交換の受け渡しまで検証する。
- Fake UUID を Play Integrity token として渡す挙動には戻さない。HKCU registry は今回変更していない。

## 詰まっている点

- protocol harness は `HKCU\Software\Classes\ms-xal-0000000048183522\shell\open\command` が無いとして preflight で止まり、harness exit 4。synthetic redirect URL は起動されず、この run では URL handoff／OAuth token POST を再検証できていない。これは harness の shell-protocol precondition であり、実ブラウザ／貼り付け経路の成否を示すものではない。
- したがって結論は **Play Integrity unavailable callback は runtime 確認済み、サインイン全体は未検証**。Microsoft credentials は未入力。

## 証跡

- runtime output: `%TEMP%\argent-wt-proto\emulator-dev\tools\acceptance\acc-proto-issue30-unavailable-gpt6-1203.out.txt`（`requestIntegrityToken` 12686–12690 行、error native callback 12713–12714 行）
- harness log: `%TEMP%\argent-wt-proto\emulator-dev\tools\acceptance\acc-proto-issue30-unavailable-gpt6-1203.log.txt`（dialog 表示、redirect prefix、未登録 handler の preflight）
- screenshot: `%TEMP%\argent-wt-proto\emulator-dev\tools\acceptance\acc-proto-issue30-unavailable-gpt6-1203.before.png`
- 作業 task: `AGENT-COMMS/tasks/run-argent-issue30-integrity-unavailable.md`
- 報告 pair: 本ファイルと `SHARED/messages/20261203_ARGENT_ISSUE30_INTEGRITY_VALIDATION.md`

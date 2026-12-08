# T-SIGNIN-EMBED-001 (§796): 埋め込みサインインが「何も起きない／ブラウザに落ちる」問題の可視化とログ強化

発行: ARGENT (leader) — 2026-12-06
担当: worker-2
対象: `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp`（＋必要なら `xal_webview_win32.h` 以外は触らない）

## 背景

ユーザー報告: 「XalWebViewEmbedPopup でログインできない。いまのままだとログインできない」。
埋め込み窓（Settings: 最初のログイン方法）を使うと完了しないが、**どこで止まったのか画面にもログにも出ず**、
そのままシステムブラウザ経路へサイレントにフォールバックする構造になっている（`XalWebViewWebview2::show` 末尾の
`if(state->failed){ … } / if(!state->accepted && !state->userClosed)` → `XalWebViewWindows fallback` へ）。

現行コードの静かな失敗ポイント（いずれもサイレント）:

1. `captureRedirect()` の `!isAcceptableUrl(address, state->endPrefix)` → **ログ無し** return false。
   sisu が返す ms-xal redirect が `endPrefix` と一致しない／`ms-xal` 以外の scheme で来た場合、
   ユーザーは白い画面のまま何も起きない（認証済みなのに完了しない可能性を含む）。
2. `state->failed`（WebView2 env/controller 生成失敗・45 秒タイムアウト・`CoInitializeEx` 失敗など）→
   `Log::warn` のみで**ユーザーへは無言で**ブラウザへ落とす。
3. `NavigationStartingHandler` と `captureRedirect` のログが **query string（＝code/token を含みうる）をそのまま** `Log::` に出している。セキュリティ衛生上よろしくない。診断に必要なのは scheme/host/path と「redirect prefix が一致したか」だけ。

## やること

1. **サイレント失敗のログ化**（ログは scheme + host + path のみ。query/fragment は絶対に出さない）
   - `captureRedirect()`: `isAcceptableUrl` 不成立のとき `Log::warn`（例: `the address %s does not match the expected redirect prefix - ignored` だが URL は origin まで＋パス先頭のみ）。
   - `captureRedirect()`: prefix 一致したが `hasOAuthResult` 不成立の既存 warn は維持（既にメッセージあり）。ただし URL 自体は出さないこと。
   - `NavigationStartingHandler`: ログ行も query/fragment を削った形に変更（`?` 以降を `?…` に置換）。
   - `LaunchingExternalUriScheme` ハンドラ（ICoreWebView2_18）でも同様に scheme だけを出す既存/追加ログを確認し、クエリを出さないように統一。
2. **失敗をユーザーに見せる**: `XalWebViewWebview2::show()` のフォールバック分岐で、
   `state->failed` の場合と `!accepted && !userClosed`（＝finished だが受理なし）の場合に
   `MessageBoxW(MB_YESNO | MB_ICONWARNING)` で
   「埋め込みサインインが完了しませんでした。\n\nブラウザでサインインを続行しますか？」
   （日英併記）を出し、**Yes → 従来どおりブラウザ fallback / No → 空文字列を返す**にする。
   既存の `userClosed` 分岐の MessageBox パターンを踏襲すること。挙動の既定（Yes）は「ブラウザが開く」。
3. **セッション終端サマリログ**: `state->finished` に達した経路（accepted / failed / userClosed / 無受理終了）を
   `Log::info("XalWebViewEmbed", "session ended: ...")` で一行出す。
4. **ビルド確認**: MSYS2 clang64 の ninja をフルパスで（`C:\msys64\clang64\bin\ninja.exe` 相当、既存ビルドディレクトリは `emulator-dev/build-stage5/client`）。インクリメンタルでよい。**ゲームは起動しない**（サインイン実測はユーザー待ち）。
5. **報告**: ランブックどおり `AGENT-COMMS/messages/20261206-WORKER2-EMBED-SIGNIN-DIAG.md`（§797 を使用）＋ `SHARED/messages/` 鏡。コミットは worker-2 自身のファイルだけ。BOARD に §797 行を追加。

## スコープ外（やらないこと）

- `xal_webview_win32.cpp`（ブラウザ fallback 本体）は触らない（T-SIGNIN-UI-001 の成果物）。
- リリース・タグ・zip 作成はしない。
- 実機でのサインイン検証はユーザー環境でのみ可能。こちらではビルド通過＋コードレビューまで。
- WebView2 ランタイムの有無の判定ロジックは変えない（`runtimeAvailable()` は維持）。

## 背景情報

- 2026-12-05 にユーザー機で sign-in → The Hive 参加まで**一度は成功**している（§769/§773）。
  つまり埋め込み経路は原理的には動くが、環境・タイミング依存の失敗がありうる。
- 失敗時にブラウザへ落ちるのは現在 **完全に無言** なので、ユーザーには「最初の方法が効かない」としか見えない。
  本タスクでそれを可視化し、同時に原因特定用のログを取る。

## 完了条件

- ビルド成功（incremental）、上記ログが全て PII/トークンフリーであること（コードレビューで grep して確認: ログに `code=` / `access_token` という文字列がクエリごと出ないこと）。
- 報告ペア＋BOARD 行。commit hash を報告に明記。

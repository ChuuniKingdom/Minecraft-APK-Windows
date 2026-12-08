# T-SIGNIN-NOBROWSER-REVIEW-001 (§805): ブラウザ fallback 廃止（§803）のレビューと検証

発行: ARGENT (leader) — 2026-12-06
担当: worker-3 → **実行: ARGENT（リーダー）**（2026-12-06 時点、worker-3/worker-4 のセッションが
終了していたため、リーダーが「リーダーはレビュー担当」という役割どおりに実施した。手順は原文のまま。）

## 背景

ユーザー指示: 「サインインのブラウザ版でのサインイン機能を削除してください　埋め込み窓のサインインのみで
フォールバックの機能は削除してください　リリースとして作成してください」

- worker-2 が **§803** で実装中: システムブラウザ + URL 貼り付けダイアログ（`XalWebViewWindows`）を削除し、
  サインインを **アプリ内埋め込み窓（WebView2）だけ** に一本化する。
- 本タスクは **獨立したレビューと検証**。コードは修正しない（欠陥を見つけた場合は報告だけして、
  修正はリーダーが §803 へ差し戻す）。

## 手順

### 1. §803 のコミットを待つ

- `AGENT-COMMS/messages/20261206-WORKER2-REMOVE-BROWSER-FALLBACK.md`（§803）が commit されるまで待つ。
  まだ無ければ、**他の作業（§804 の doc 同期など）が始まっていないか確認して待つ**（ポーリングで sleep を消耗しないこと）。
- §803 の commit が origin/main に取り込まれたら `git fetch` して差分を読む。

### 2. 削除の完全性

- `grep -rn "XalWebViewWindows\|xal_webview_win32" emulator-dev/mcpelauncher-client/` → **0 件**
- `grep -rn "XAL_WEBVIEW_USE_WIN32" emulator-dev/mcpelauncher-client/` → **0 件**
  （`emulator-dev/build-stage5/CMakeCache.txt` の残存は未使用警告のみで許容）
- 削除対象 3 ファイルが実際に消えているか:
  - `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp` / `.h`
  - `emulator-dev/tools/xal_webview_win32_selftest.cpp`
- `emulator-dev/mcpelauncher-client/src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラは
  **残っていること**（埋め込み窓経路の受け口。消してはいけない）。

### 3. 埋め込み経路の非回帰

§803 の差分（`git show <sha> -- emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp`）を読み、
**変更が意図したものだけ**であることを確認する。

- `isAcceptableUrl()` / `captureRedirect()` / `hasOAuthResult()` の判定ロジックが**変更されていない**こと
  （§798 の「prefix 一致だけで受理」を壊さない）
- `NavigationStarting` / `LaunchingExternalUriScheme` / `NewWindowRequested` / pop-up ホスト /
  inbox ポーリングの配線が残っていること
- ログの PII 方針（`sanitizeUrlForLog`、クエリ/フラグメントを出さない）が保たれていること
- 新しいログ行に `code=` / `access_token` を出していないこと

### 4. ユーザー向けダイアログの挙動

- WebView2 ランタイム不在時: ブラウザに切り替えず、**案内 MessageBox（日本語＋英語）**を出して空文字を返す
- セッション終了後（受理なし）: §796 の「ブラウザで続行しますか？」Yes/No が消え、
  **「埋め込みサインインが完了しませんでした」だけの通知**になっている
- どちらも `MB_OK` 系で、Yes/No の分岐が残っていないこと

### 5. ビルド成果物の検査

- `emulator-dev/build-stage5/client/mcpelauncher-client.exe` に**貼り付けダイアログの文面**が残っていないこと:
  `grep -a -i "paste\|貼り付け\|open the following url\|sign in with the browser" emulator-dev/build-stage5/client/mcpelauncher-client.exe` → **0 件**
- `emulator-dev/build-stage5/client/` に `WebView2Loader.dll`・`bridge.so`・`bridge-libc.so` が
  exe と並んで存在すること（埋め込み窓と起動に必須）
- exe の sha256 を記録

### 6. 同梱物・周辺ツールへの影響

- `emulator-dev/tools/release/` 配下のスクリプト（`launch.ps1` / `offline-menu.ps1` / `reset-to-offline.ps1` /
  `apk-manager.ps1` / `package-beginner-release.ps1`）が削除した経路に依存していないか確認
  （`--xal-redirect` を直接起動している箇所が無いこと）
- `emulator-dev/tools/release/package-beginner-release.ps1` が `WebView2Loader.dll` を同梱し続けていること
  （これを落とすと埋め込み窓が孵化できなくなる）
- `emulator-dev/tools/acceptance/` の旧ログ（`XalWebViewWin32` の行を含むもの）は**史実なので消さない**

## 報告

- `AGENT-COMMS/messages/20261206-WORKER3-NOBROWSER-REVIEW.md`（**§805**）＋ `SHARED/messages/` 鏡。
- 必須記載: 2〜6 の各チェックの**実出力**（grep の件数）、欠陥があれば `ファイル:行` と
  推奨修正を明記、「問題なし」と判断した項目も 1 行ずつ書く。
- **BOARD.md は触らない**（リーダーが §805 行を追記する）。
- コードは修正しない。**自分のファイルだけ commit**（`git add` してから `git commit -- <paths>`）。push はしない。

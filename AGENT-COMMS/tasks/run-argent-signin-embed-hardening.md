# Task: sign-in 埋め込み窓のハードニング (§761) — §758 pop-up hosting の上に 5 つの穴を塞ぐ

- **Owner:** ARGENT (session `minecraft-emulator-9c [b1fb1e]`)
- **Claimed:** 2026-12-05
- **Section:** §761
- **Scope:** `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` のみ
  (userDataFolder の CP_ACP 変換、WebView2Loader.dll の絶対パスロード、
  45s readiness watchdog、PromiseGuard、空 profileFolder の nullptr 化)。
- **Do NOT touch:** 他 lane のファイル、release 文書、`xal_webview_win32.cpp`、
  §758 の pop-up hosting / protocol door 部分 (ff 殿の §758、§762 で確定済み)。

## やったこと

1. origin/main (§758 込み) の `xal_webview_webview2.cpp` に対し、上記 5 修正を実装。
   - `toWideAnsi` (CP_ACP + UTF-8 fallback) を追加し `userDataFolder()` の戻り値に適用。
     unit test (`test-toWideAnsi.cpp`, CP_ACP=932): CP932「日本語」bytes で正しい
     wide パスに一致、ASCII は不変。exit 0。
   - `webView2Loader()`: `GetModuleFileNameW` で exe 隣の `WebView2Loader.dll` を絶対パスで
     LoadLibraryW → 失敗時のみ bare name。
   - メッセージループを `MsgWaitForMultipleObjectsEx` + `PeekMessageW` に置換:
     webview 未生成時は 250ms poll、45s deadline で failed+DestroyWindow。
     webview 生成後は INFINITE。inbox timer (WM_TIMER) は従来通り dispatch。
   - `PromiseGuard` を追加し `runSignInSession` を impl + wrapper に分離。
   - `loader.create(nullptr, profileFolder.empty() ? nullptr : profileFolder.c_str(), ...)`。
2. ビルド: `ninja -C emulator-dev/build-a14fix mcpelauncher-client` exit 0。
   `--version` exit 0。exe 内に新旧ログ文字列の存在を確認。
3. 受入: `signin-embed-close-flow.ps1 -Label a14fix-h5 -Answer no` (fresh data dir)
   — 埋め込み窓表示 → UA override → sisu splash への遷移 → 窓を閉じる →
  質問ダイアログ → No → urlOperationCanceled、クライアント生存。
   `data-a14fix-h5/xal/webview2/EBWebView` 作成を確認。
4. plumbing push で origin/main に commit `eddd337` (cpp blob `b144861c...`) を着地。

## 次にやること

- comms (報告 pair + BOARD row) を origin/main へ push。
- GitHub issue (alpha14 sign-in regression) の作成と進捗コメント。
- alpha16 release は ARGENT-74 殿の lane。

## 詰まっている点

- 実 MSA 対話サインインの E2E は自動化不可（実アカウントなし)。
- 非 ASCII data-dir での guest abort (XNNPACK exit 134) は出荷 alpha14 でも再現する
  pre-existing 問題。別件として切り出し候補。

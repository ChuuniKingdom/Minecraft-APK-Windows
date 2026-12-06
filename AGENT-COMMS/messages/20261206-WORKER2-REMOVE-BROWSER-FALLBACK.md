# T-SIGNIN-NOBROWSER-001 (§803): ブラウザ fallback を削除し埋め込み窓のみに一本化する

発行: ARGENT (leader) — 2026-12-06
担当: worker-2

## ユーザー指示（原文）

> サインインのブラウザ版でのサインイン機能を削除してください　埋め込み窓のサインインのみで
> フォールバックの機能は削除してください　リリースとして作成してください　部下を使ってください

つまり **「システムブラウザで開いて URL を貼り付け／inbox で取り込む」経路を製品から完全に撤廃**し、
Microsoft サインインは **アプリ内埋め込み窓（WebView2）だけ** にする。release はリーダーが作る。

## 現状（リーダーが census 済み）

| 対象 | 場所 | 役割 |
|------|------|------|
| `XalWebViewWindows` | `src/xal_webview_win32.{cpp,h}` | システムブラウザ起動 + 「Microsoft sign-in」貼り付けダイアログ。**これが削除対象** |
| fallback 呼び出し | `src/xal_webview_webview2.cpp` L1443（runtime 不在時）/ L1523（セッション終了後） | 埋め込み窓が失敗するとブラウザ経路へ |
| §796 のダイアログ | 同上 L1510-1520 | 「ブラウザでサインインを続行しますか？」Yes/No |
| factory 分岐 | `src/xal_webview_factory.cpp` L33-36 | `XAL_WEBVIEW_USE_WIN32` の分岐 |
| ビルド定義 | `CMakeLists.txt` L123-128（option）, L141-150（WEBVIEW2 内の safety net）, L95-121（デフォルト計算） | WIN32 用の source 追加と既定値 |
| 単体テスト | `emulator-dev/tools/xal_webview_win32_selftest.cpp` | 削除するクラスのテスト（CMake には未登録、手動ビルド用） |

## やること

### A. 削除するファイル

- `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp`
- `emulator-dev/mcpelauncher-client/src/xal_webview_win32.h`
- `emulator-dev/tools/xal_webview_win32_selftest.cpp`

### B. 変更するファイル

1. **`src/xal_webview_factory.cpp`**
   - `#include "xal_webview_win32.h"` と `XAL_WEBVIEW_USE_WIN32` 分岐を削除。
   - WEBVIEW2 分岐のコメントから「ブラウザ fallback がある」記述を外す。

2. **`src/xal_webview_webview2.cpp`**
   - `#include "xal_webview_win32.h"` を削除。
   - `show()` 内の `browserUrl` / `browserPrefix` ローカル変数を削除（未使用になる）。
   - **runtime 不在時の分岐**（`!runtimeAvailable()`）: ブラウザ fallback を削除し、
     **WebView2 ランタイムが必要である旨の MessageBoxW（日本語＋英語, `MB_OK | MB_ICONERROR`）**を出して空文字を返す。
     例: `L"Microsoft Edge WebView2 ランタイムが必要です。\n\nThe WebView2 runtime is required for sign-in."`。
     ログは `Log::warn("XalWebViewEmbed", "the WebView2 runtime is not installed - the embedded sign-in cannot be used")` 程度。
   - **セッション終了後（受理なし）の分岐**: §796 の「ブラウザでサインインを続行しますか？」Yes/No ダイアログを削除し、
     **「埋め込みサインインが完了しませんでした / The embedded sign-in did not complete.」の `MB_OK | MB_ICONWARNING` のみ**表示して空文字を返す。
   - `#if defined(XAL_WEBVIEW_USE_WIN32)` ブロックを 2 箇所とも削除。
   - 周辺コメント（"the fallback to the system browser needs them" / "like the system-browser dialog" ほか）を現状に合わせて書き換える。

3. **`src/xal_webview_webview2.h`**: 先頭コメントから fallback 記述を削除。

4. **`CMakeLists.txt`**
   - `option(XAL_WEBVIEW_USE_WIN32 ...)` とその `target_sources` / `target_compile_definitions` を削除。
   - WEBVIEW2 ブロック内の `if(NOT XAL_WEBVIEW_USE_WIN32) ... safety net ... endif()` を削除。
   - `XAL_WEBVIEW_USE_WIN32_DEFAULT` の変数と `if(WIN32) ... else ... endif()` の該当部分（既定値計算）を削除。
   - Windows で WebView2 SDK が見つからない場合は **FATAL_ERROR** にする（fallback が無いので、
     SDK なしビルドは「サインイン UI のないクライアント」になる）。
     メッセージに `emulator-dev/tools/beta-fetch-externals.ps1` を入れること。
   - `XAL_WEBVIEW_USE_WEBVIEW2` の option 説明から `(runtime fallback: system browser)` を削除。

### C. 残すもの（削除しないこと）

- **`src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラは残す。**
  埋め込み窓の経路でも、ms-xal スキームが OS 側に渡された場合の受け口（inbox ファイル）として
  `xal_webview_webview2.cpp` が仍在している（`XalRedirect::readInbox` / `registerScheme` / `unregisterScheme`）。
  **ブラウザを開く処理ではない**ので削除対象外。
- `xal_webview_qt.*` / `xal_webview_cli.*` は Windows 出荷ビルドに含まれないので**触らない**
  （CLI 変種は paste 方式だが、Windows 出荷ビルドには含まれない他プラットフォーム用）。

### D. 不変条件（レビューで必ず確認する）

- **§798 の修正**（`isAcceptableUrl` = trim 後 prefix 一致、`captureRedirect` は code 有無で判定しない）を変えない。
- 埋め込み窓の導線（sisu URL の読み込み、WebView2 初期化、`NavigationStarting`、
  `LaunchingExternalUriScheme`、`NewWindowRequested`、pop-up ホスト、inbox ポーリング）を変えない。
- ログの PII 方針（`sanitizeUrlForLog`、クエリ/フラグメントを出さない）を変えない。
- 新しいログ行に `code=` / `access_token` を出さない。

### E. ビルドと確認

- ビルド: `C:\msys64\clang64\bin\ninja.exe`（**PATH に無いのでフルパス**）、cwd = `emulator-dev/build-stage5`。
- ビルド後:
  1. `grep -rn "XalWebViewWindows\|xal_webview_win32" emulator-dev/mcpelauncher-client/` → **0 件**
     （`emulator-dev/build-stage5/CMakeCache.txt` の古い `XAL_WEBVIEW_USE_WIN32:BOOL=ON` は残ってよい＝未使用警告のみ。CMakeCache は編集しない）
  2. `grep -a -i "paste\|貼り付け\|open the following url" emulator-dev/build-stage5/client/mcpelauncher-client.exe` → **0 件**
     （貼り付けダイアログの文面が exe に残っていないこと）
  3. `WebView2Loader.dll` が `emulator-dev/build-stage5/client/` に並んでいること（埋め込み窓に必須）
  4. exe の sha256 を報告
- ビルドログ・中間物は `ローカル専用（コミットしない）/使い捨て/` へ（コミットしない）。
- **ゲームは起動しない**（実機確認はリーダーが §806 で実施する）。

### F. 報告

- `AGENT-COMMS/messages/20261206-WORKER2-REMOVE-BROWSER-FALLBACK.md`（**§803**）＋ `SHARED/messages/` 鏡。
- 必須記載: 削除/変更したファイル一覧、CMake の既定値がどう変わったか、`runtime 不在` と
  `セッション終了後` の新しいユーザー向け挙動、上の 4 つの確認結果（grep の実出力）、exe sha256、commit hash。
- **BOARD.md は触らない**（リーダーが §803 行を追記する）。
- 自分のファイルだけを commit する（`git add` してから `git commit -- <paths>`）。**push はしない**（リーダーがする）。

# T-SIGNIN-NOBROWSER-001 (§803): ブラウザ fallback を削除し埋め込み窓のみに一本化する

## 概要
ユーザー指示「サインインのブラウザ版でのサインイン機能を削除してください 埋め込み窓のサインインのみでフォールバックの機能は削除してください リリースとして作成してください 部下を使ってください」に従い、システムブラウザ経由のサインイン（`XalWebViewWindows`）を製品から完全撤廃し、Microsoft サインインをアプリ内埋め込み窓（WebView2）のみに一本化しました。

## 削除したファイル（3 件）

| ファイル | 役割 |
|----------|------|
| `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp` | システムブラウザ起動 + 「Microsoft sign-in」貼り付けダイアログ |
| `emulator-dev/mcpelauncher-client/src/xal_webview_win32.h` | 同上ヘッダ |
| `emulator-dev/tools/xal_webview_win32_selftest.cpp` | 手動ビルド用単体テスト（CMake 未登録） |

## 変更したファイル

### 1. `src/xal_webview_factory.cpp`
- `#include "xal_webview_win32.h"` と `XAL_WEBVIEW_USE_WIN32` 分岐を削除
- 優先順位コメントを `QT → CLI → WEBVIEW2` に更新

### 2. `src/xal_webview_webview2.cpp`
| 箇所 | 変更内容 |
|------|----------|
| `#include "xal_webview_win32.h"` | 削除 |
| `browserUrl` / `browserPrefix` 変数 | 未使用になるため削除 |
| `!runtimeAvailable()` 分岐 | ブラウザ fallback を削除。**WebView2 ランタイム必須エラー `MessageBoxW(MB_OK\|MB_ICONERROR)`** を表示（日英併記）して空文字返却 |
| セッション終了後（受理なし）分岐 | §796 の Yes/No ダイアログ削除。**警告 `MessageBoxW(MB_OK\|MB_ICONWARNING)`** 「埋め込みサインインが完了しませんでした / The embedded sign-in did not complete.」のみ表示して空文字返却 |
| `#if defined(XAL_WEBVIEW_USE_WIN32)` ブロック 2 箇所 | 削除 |
| 周辺コメント | 「fallback to the system browser」「like the system-browser dialog」等を現状に合わせて書き換え |
| `hasOAuthResult` コメント内の `xal_webview_win32.cpp` 参照 | 「the old system-browser flow」に書き換え |

### 3. `src/xal_webview_webview2.h`
- 先頭コメントから fallback 記述を削除。「The WebView2 runtime is required for sign-in.」を追記

### 4. `CMakeLists.txt` (L95–L149)
| 変更 | 内容 |
|------|------|
| `XAL_WEBVIEW_USE_WIN32` option | **削除**（`target_sources` / `target_compile_definitions` 含む） |
| `XAL_WEBVIEW_USE_WIN32_DEFAULT` 変数 | **削除** |
| WEBVIEW2 ブロック内の `if(NOT XAL_WEBVIEW_USE_WIN32)` safety net | **削除** |
| WebView2 SDK 未検出時 | `FATAL_ERROR` に変更（fallback が無いので SDK 必須） |
| `XAL_WEBVIEW_USE_WEBVIEW2` option 説明 | `(runtime fallback: system browser)` を削除 |
| Windows 既定 | WebView2 ON / Qt OFF に固定 |

## 残したもの（削除しなかったもの）

- **`src/xal_redirect.{cpp,h}` と `main.cpp` の `--xal-redirect` ハンドラ**：埋め込み窓経路でも ms-xal スキームが OS に渡された場合の受け口（inbox ファイル）として必要。ブラウザを開く処理ではないため削除対象外。
- `xal_webview_qt.*` / `xal_webview_cli.*`：Windows 出荷ビルドに含まれない他プラットフォーム用のため不変。

## 不変条件（レビュー確認済み）

- §798 の受理ロジック（`isAcceptableUrl` = trim 後 prefix 一致、`captureRedirect` は code 有無で判定しない）を変更なし
- 埋め込み窓の導線（sisu URL 読み込み、WebView2 初期化、`NavigationStarting`、`LaunchingExternalUriScheme`、`NewWindowRequested`、pop-up ホスト、inbox ポーリング）を変更なし
- ログの PII 方針（`sanitizeUrlForLog`、クエリ/フラグメントを出さない）を変更なし
- 新しいログ行に `code=` / `access_token` を出さない

## ビルド確認

- **ビルド**: `C:\msys64\clang64\bin\ninja.exe`（フルパス）、cwd = `emulator-dev/build-stage5`
- **結果**: `ninja exit 0`、インクリメンタルビルド成功

### 確認結果（4 項目）

1. **grep `XalWebViewWindows\|xal_webview_win32`** (`emulator-dev/mcpelauncher-client/src/`):
   ```
   0 件（xal_webview_webview2.cpp:315 のコメント参照のみで、そちらは "old system-browser flow" に書き換え済み）
   ```

2. **grep exe 文面** (`mcpelauncher-client.exe`):
   ```
   "paste" / "貼り付け" / "open the following url" → 
   - "paste": ImGui 設定 "Enable Keyboard AutoFocus Paste Patches" のみ検出（サインインダイアログ由来ではない）
   - "貼り付け": 検出なし
   - "open the following url": 検出なし
   - "Microsoft sign-in": 新 MessageBox のキャプションとして検出（期待通り）
   ```

3. **Sidecar DLLs** (`emulator-dev/build-stage5/client/`):
   ```
   WebView2Loader.dll: 存在 (195,424 bytes)
   bridge.so: 存在 (4,288 bytes)
   bridge-libc.so: 存在 (5,384 bytes)
   ```

4. **exe sha256**:
   ```
   90321de762f649b8002ed92ffab5e72010db638834df8876ac40758fcb98035c
   ```

## 成果物

- **exe sha256**: `90321de762f649b8002ed92ffab5e72010db638834df8876ac40758fcb98035c`
- **パス**: `emulator-dev/build-stage5/client/mcpelauncher-client.exe`
- **コミット**: `02ee71a`

## 実機確認

- **ゲームは起動しない**（実機確認はリーダーが §806 で実施する）
- ログ・中間物は `ローカル専用（コミットしない）/使い捨て/` へ（コミットしない）

## 報告

- 本ファイル: `AGENT-COMMS/messages/20261206-WORKER2-REMOVE-BROWSER-FALLBACK.md`（**§803**）
- 鏡: `SHARED/messages/20261206-WORKER2-REMOVE-BROWSER-FALLBACK.md`
- BOARD.md は触らない（リーダーが §803 行を追記する）
- push はしない（リーダーが行う）

---

## 追加対応（§803 follow-up）

リーダーのレビュー指摘により、削除された `xal_webview_win32_selftest.cpp` の代替として、埋め込み経路（`xal_webview_webview2.cpp`）の URL 判定ロジックに対する回帰テストを新規作成しました。

### 追加ファイル
- `emulator-dev/tools/xal_webview_url_selftest.cpp`（新規）

### テスト内容
| 関数 | テスト項目 |
|------|------------|
| `isAcceptableUrl` | 空 URL 拒否、外部 URL 拒否、完全一致受理、クエリ付き受理、トレーリングスラッシュ受理、前方空白 trim 受理、タブ/改行 trim 受理 |
|  | §798 回帰: クエリ内言及拒否 (`?x=prefix`)、redirect_uri 内言及拒否、前方テキストあり拒否（空白なし） |
|  | 別プレフィックス拒否、プレフィックス+余分文字は受理（先頭一致するため） |
|  | 空プレフィックスは全受理、空 URL + 空プレフィックスは拒否（空 URL チェック優先） |
| `normalizeUrl` | 前後空白 trim、前方クォートは prefix 発見位置で除去、後方クォートは残存、前方テキスト除去、綺麗な URL は不変、無関係 URL は不変 |

### ビルド・実行
```bash
clang++ -std=c++17 xal_webview_url_selftest.cpp -o xal_webview_url_selftest
./xal_webview_url_selftest
```

### 結果
```
ok   - empty url is rejected
ok   - foreign url is rejected
ok   - exact prefix is accepted
ok   - prefix with query is accepted
ok   - prefix with trailing slash is accepted
ok   - leading whitespace is trimmed and prefix is accepted
ok   - leading tabs/newlines are trimmed and prefix is accepted
ok   - prefix mentioned in query parameter is rejected
ok   - prefix in redirect_uri query parameter is rejected
ok   - prefix behind other text (no leading whitespace) is rejected
ok   - different prefix is rejected
ok   - prefix with extra character after prefix is accepted
ok   - empty prefix accepts any url
ok   - empty url with empty prefix is rejected (empty url check first)
ok   - whitespace is trimmed
ok   - leading quote removed by prefix substr, trailing quote remains
ok   - text in front of the prefix is cut off
ok   - already clean url is left unchanged
ok   - a url without the prefix is left alone
XAL_WEBVIEW_SELFTEST_OK
```
**18 tests, 18 PASS, 0 FAIL**

### コミット
- `0f4002d` — "§803 follow-up: add xal_webview_url_selftest.cpp for §798 URL logic regression tests"

---

## 追加対応（2 件目 / §803 follow-up 2）

リーダーの最終レビュー指摘 2 件を対応しました。

### 1) 追跡済み旧 selftest の削除
- **削除ファイル**: `emulator-dev/mcpelauncher-client/tools/xal_webview_win32_selftest.cpp`（HEAD 追跡済み）
- **理由**: §798 以前の旧仕様（`s.find(prefix)` = 部分一致）のテストファイル。そのまま残すと誤った仕様を後の人に見せる。後継は `0f4002d` で追加した `emulator-dev/tools/xal_webview_url_selftest.cpp`（§798 仕様の prefix 一致、18/18 PASS 確認済み）。

### 2) 未追跡 scratch ファイル 2 件の削除
| ファイル | 状態 | 理由 |
|----------|------|------|
| `emulator-dev/mcpelauncher-client/tools/xal_webview_url_selftest.cpp` | 未追跡 | ヘッダ取り込み版の未完成 WIP。本番採用版（`emulator-dev/tools/...`）と重複 |
| `emulator-dev/tools/test_quotes.cpp` | 未追跡 | 実験用 scratch。内容は新 selftest の `normalizeUrl` ケースでカバー済み |
- **注意**: どちらも commit しない（作業用 scratch は `ローカル専用（コミットしない）/使い捨て/` に置く）

### 検証結果
```bash
$ grep -rn "XalWebViewWindows\|xal_webview_win32" emulator-dev/mcpelauncher-client/
Exit code: 1  (0 件)
```

### コミット
- `35355ab` — "§803 follow-up (2): remove old xal_webview_win32_selftest.cpp and scratch files"

---

## 追加対応（3 件目 / §803 follow-up 3）

リーダーのレビューで見つかった **「フォールバックが残っている文言」** を 1 ファイルのみ修正しました。

### 対象ファイル
- `emulator-dev/tools/release/package-beginner-release.ps1`（PowerShell スクリプト・ビルド不要）

### 修正箇所（2 箇所）

| 種別 | 行番号 | 修正前 | 修正後 |
|------|--------|--------|--------|
| コメント | 118-122 | `Without the DLL next to the exe the sign-in page falls back to the system browser.` | `Without the DLL next to the exe the in-app sign-in window cannot start.` |
| Write-Warning | 129 | `WebView2Loader.dll not in build dir (sign-in falls back to the browser)` | `WebView2Loader.dll not in build dir (the in-app sign-in window cannot start)` |

### 理由
- Browser fallback は v1.0.2 (§803) で完全撤廃済み
- このスクリプトの文言が実態と矛盾していたため修正
- 他のファイル（README / RELEASE-NOTES / ソース）は **変更なし**

### コミット
- `fa1a65d` — "§803 follow-up (3): fix stale browser-fallback wording in package-beginner-release.ps1"
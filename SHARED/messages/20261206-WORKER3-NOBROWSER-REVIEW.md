# T-SIGNIN-NOBROWSER-REVIEW-001 (§805): ブラウザ fallback 廃止（§803）のレビューと検証

発行: ARGENT (leader) — 2026-12-06
担当: worker-3 → **実行: ARGENT（リーダー）**（worker-3 / worker-4 のセッションが既に終了していたため、
ブリーフの手順どおり「リーダーはレビュー担当」という役割でリーダーが実施した。コードは修正していない）

対象コミット: `02ee71a`（§803 本体）/ `0f4002d`（follow-up 1: URL selftest 新規）/ `35355ab`（follow-up 2: 旧 selftest・scratch 削除）/ `fa1a65d`（follow-up 3: packager 文言修正）

**結論: 問題なし（欠陥 0 件）**。§803 は「ブラウザ fallback を削除し、埋め込み窓のみに一本化する」という
ユーザー指示どおりに実装されており、§798 の受理ロジックと埋め込み経路の配線は非回帰。

---

## 1. 削除の完全性

```
$ grep -rn "XalWebViewWindows\|xal_webview_win32" emulator-dev/mcpelauncher-client/
exit=1   (0 件)

$ grep -rn "XAL_WEBVIEW_USE_WIN32" emulator-dev/mcpelauncher-client/
exit=1   (0 件)
```

削除対象 4 ファイル（3 ファイル + follow-up 2 で追加削除された 1 ファイル）:

```
deleted: emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp
deleted: emulator-dev/mcpelauncher-client/src/xal_webview_win32.h
deleted: emulator-dev/tools/xal_webview_win32_selftest.cpp
deleted: emulator-dev/mcpelauncher-client/tools/xal_webview_win32_selftest.cpp
```

**残すべきもの（残っていること = 問題なし）**:

```
-rw-r--r-- 1 GALLERIA_USER 197121 9843 emulator-dev/mcpelauncher-client/src/xal_redirect.cpp
-rw-r--r-- 1 GALLERIA_USER 197121 2691 emulator-dev/mcpelauncher-client/src/xal_redirect.h
main.cpp 内の "--xal-redirect" ハンドラ: 1 件
```

`xal_redirect.{cpp,h}` と `main.cpp --xal-redirect` は埋め込み窓経路の inbox 受け口なので残すのが正しい。**問題なし**。

## 2. 埋め込み経路の非回帰

`git show 02ee71a -- emulator-dev/mcpelauncher-client/src/xal_webview_webview2.cpp` で
`isAcceptableUrl` / `captureRedirect` / `hasOAuthResult` / prefix 判定 / trim 処理に
該当する行の増減を grep した結果は **0 件**（`exit=1`）。

```
$ git show 02ee71a -- .../xal_webview_webview2.cpp | grep -n "^[+-].*\(isAcceptableUrl\|captureRedirect\|hasOAuthResult\|prefixAtStart\|trimAscii\)"
exit=1   (§798 の判定ロジックは 1 行も変更されていない)
```

配線の生存確認（`xal_webview_webview2.cpp`）:

```
NavigationStarting / LaunchingExternalUriScheme / NewWindowRequested の出現: 20 箇所
L233  constexpr UINT kCloseWindowMessage = WM_APP + 1;
L327  static std::string sanitizeUrlForLog(const std::string& url);
L382/462/486/494/516/653  PostMessageW(state->hwnd, kCloseWindowMessage, 0, 0);
L537  Log::info("XalWebViewEmbed", "the sign-in window is navigating to: %s", sanitizeUrlForLog(address).c_str());
L603  Log::info("XalWebViewEmbed", "the sign-in window wants to open an external address: %s", sanitizeUrlForLog(address).c_str());
L721  ICoreWebView2_18* webview18 = nullptr;
```

**§798 の prefix 一致受理は維持、pop-up ホスト・外部 URI ハンドラ・inbox ポーリング・PII サニタイズも維持。問題なし。**

## 3. ユーザー向けダイアログの挙動

```
$ grep -rn "MessageBoxW" emulator-dev/mcpelauncher-client/src/
.../xal_webview_webview2.cpp:1435:        MessageBoxW(nullptr,
.../xal_webview_webview2.cpp:1489:    MessageBoxW(nullptr,

$ grep -rn "MB_YESNO\|IDYES\|IDNO" emulator-dev/mcpelauncher-client/src/
exit=1   (Yes/No ダイアログは残っていない)
```

- 1435 行目: WebView2 ランタイム不在時の **案内 MessageBox（MB_OK | MB_ICONERROR、日英併記）** → 空文字を返す
- 1489 行目: セッション終了後（受理なし）の **警告 MessageBox（MB_OK | MB_ICONWARNING）**
  「埋め込みサインインが完了しませんでした / The embedded sign-in did not complete.」→ 空文字を返す

**ブラウザへの切替も行われず、Yes/No 分岐も残っていない。問題なし。**

## 4. ビルド成果物の検査（バイト差分 A/B 対照）

v1.0.1 出荷 exe（対照） vs v1.0.2 新 exe（`emulator-dev/build-stage5/client/mcpelauncher-client.exe`）を
UTF-8 / UTF-16LE 両方で全文検索した実測値:

| 文字列 | v1.0.1 | v1.0.2 | 判定 |
|---|---|---|---|
| `XalWebViewWindowsDialog` | 1 | **0** | 削除 OK |
| `XalWebViewWindows` | 2 | **0** | 削除 OK |
| `opening the sign-in page in the default browser` | 1 | **0** | ブラウザ起動の削除 OK |
| `waiting for a redirect URL` | 1 | **0** | paste ダイアログ削除 OK |
| `the redirect URL was accepted` | 2 | 1 | 埋め込み側の 1 件だけ残存 |
| `Paste the URL` | 0 | 0 | OK |
| `Continue in the browser` | 0 | 0 | OK |
| `貼り付け` | 5 | **0** | 貼り付けダイアログ削除 OK |
| `Microsoft sign-in` | 5 | 1 | 新 MessageBox のキャプション 1 件のみ（期待通り） |
| `The embedded sign-in did not complete` | 0 | **1** | 新警告メッセージ |

残存する `ShellExecute` / `shell32` は **署名経路ではない**:
`__imp_ShellExecuteW` / `__imp_ShellExecuteA` はインポートテーブル由来で、
ソース上の参照は `src/jni/main_activity.cpp:261` / `:285` の Android `Intent` 互換層の `ACTION_VIEW` 処理のみ
（`emulator-dev/mcpelauncher-client/src/` 内のサインイン経路からは `shell32` 参照 0 件）。
残存する `Browser` / `fallback` 文字列は SDL 内部と guest Java
（`com/microsoft/xal/browser/BrowserLaunchActivity`）由来で、削除対象ではない。

**「貼り付けダイアログが製品に含まれない」ことがバイト差分で確認できた。問題なし。**

### sidecar / 成果物

```
client/mcpelauncher-client.exe        12,029,952 B
  sha256 (build-dir, strip 前) 28a4607233f1f7835bf0038080ff04e037904b9aef24ff144837655e5706b05c
client/mcpelauncher-client.exe (llvm-strip --strip-all コピー) 8,017,408 B
  sha256 885d135914e4b7ba4e9c55a01de25a99db6fd7d96f02f93d8652662ea82e28eb

client/WebView2Loader.dll   195,424 B
client/bridge.so              4,288 B
client/bridge-libc.so         5,384 B
```

`ninja mcpelauncher-client` → `ninja: no work to do.`（ソースと成果物の同期済み）。

## 5. 同梱物・周辺ツールへの影響

- `emulator-dev/tools/release/` 配下の release スクリプトから `--xal-redirect` を直接起動している箇所は **0 件**
  （`emulator-dev/tools/` 内の `xal-redirect` 文字列は acceptance の**過去ログ**と RELEASE-NOTES の説明文のみ）
- `package-beginner-release.ps1` は `WebView2Loader.dll` を引き続き同梱している
  （実測: zip に `WebView2Loader.dll` あり。DLL closure **19 ファイル**で 15 未満の拒否条件にも該当しない）
- follow-up 3（`fa1a65d`）で、同スクリプトに残る古い fallback 文言 2 箇所を修正済み:
  - コメント: `falls back to the system browser` → `the in-app sign-in window cannot start`
  - `Write-Warning`: `(sign-in falls back to the browser)` → `(the in-app sign-in window cannot start)`
- `emulator-dev/tools/acceptance/` の旧ログのうち `XalWebViewWin32` を含む **8 ファイルは史実としてそのまま残置**（削除していない）

**問題なし。**

## 6. 補足: 新規 selftest の妥当性（follow-up 1）

`emulator-dev/tools/xal_webview_url_selftest.cpp`（`0f4002d`）は §798 の URL 判定ロジックの自前コピーとハーネスで構成され、
リーダーが実際にビルド・実行して **18/18 PASS（`XAL_WEBVIEW_SELFTEST_OK`）** を確認した。
`isAcceptableUrl` の受理・拒否ケース（空 URL / 外部 URL / 完全一致 / クエリ付き / 末尾スラッシュ /
前後空白 trim / §798 回帰 3 ケース / 別プレフィックス / 空プレフィックス）と `normalizeUrl` 6 ケースを網羅。
旧 `xal_webview_win32_selftest.cpp`（§798 以前の部分一致仕様）は follow-up 2 で削除済み。**問題なし。**

---

## 残課題（リーダーが §806 で対応）

- **README.md 32 行目付近と「Microsoft サインイン（人間が操作する部分）」節（1028〜1096 行付近）に
  古いブラウザ／貼り付けフローの記述が残っていた** → worker-1 に §807 で修正を指示済み
- `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` の v1.0.2 節の `exe sha256: §803 のビルド結果`
  プレースホルダ → §806 で leaders が実測値に記入済み

## 報告

- 本ファイル: `AGENT-COMMS/messages/20261206-WORKER3-NOBROWSER-REVIEW.md`（**§805**）
- 鏡: `SHARED/messages/20261206-WORKER3-NOBROWSER-REVIEW.md`
- BOARD.md は触らない（リーダーが §805 行を追記する）
- コードは修正しない（本タスクでは 1 行も変更していない）

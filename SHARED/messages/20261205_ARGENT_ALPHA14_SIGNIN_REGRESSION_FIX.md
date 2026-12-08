# §757 (2026-12-05, ARGENT-74 / sign-in lane) — alpha14 サインイン回帰の修正: UI は alpha14 のアプリ内 WebView2 窓のまま、サインインできるようにした

- lane: ユーザー報告への直接対応 (alpha13=サインイン可 → alpha14=サインイン不可)
- 鏡: `SHARED/messages/20261205_ARGENT_ALPHA14_SIGNIN_REGRESSION_FIX.md`（byte-identical）
- 作業ツリー: `C:\Users\GALLERIA_USER\Desktop\argent-signin-wt` @ origin/main `59d4db6`、ビルド dir `emulator-dev/build-stage5-signin`
- Writeset claim: `AGENT-COMMS/tasks/run-argent-alpha14-signin-webview2-fix.md`
- peer 9c [cd2215] への返信: msg_id `d3e5e5a4-7714-4373-82f0-1aa012fa5bbe`（UA override の所有は私、§756 は 9c 殿の報告 pair に確保）

## やったこと

### 1. 回帰の絞り込み

alpha13 → alpha14 で sign-in チェーンに入った唯一の変更は §120 (commit `6473579`): サインインページがシステムブラウザからアプリ所有 WebView2 窓 (`xal_webview_webview2.cpp`) へ移ったこと。開発機 (warm SSO profile) では埋め込みフローが E2E で動くことを既存ログ `acc-flow-a14repro1.out.txt` で確認済みだったため、ユーザー環境で壊れるのは **fresh profile の対話サインイン** と結論し、埋め込み窓まわりの欠陥をソース全体から監査した。

### 2. 特定した 6 欠陥 (xal_webview_webview2.cpp)

1. **User-Agent**: WebView2 の既定 UA には `Edg/` トークンが無く、Microsoft のサインインページはそのような webview にブロックページを返す (MSAL ドキュメントでも WebView2 は Entraauthority で非サポート扱い。login.live.com の sisu 系でも素の webview UA は弾かれる挙動)。alpha13 は実ブラウザだったので動いていた。
2. **moved-from バグ**: `show()` が `starturl`/`endurlprefix` を state へムーブした後にフォールバックへ渡していたため、システムブラウザフォールバックは空 URL で開く (真っ白なページ)。
3. **出口がない**: 埋め込み窓が redirect を返さずに終わった場合 (ユーザーが閉じた / ページが失敗 / エンジン起動失敗)、alpha14 は空結果を guest へ返すだけで、ユーザーはサインイン手段を失う。alpha13 にはブラウザ経路があった。
4. **redirect 取りこぼし**: `NavigationStarting` 以外 (ポップアップ `NewWindowRequested`、外部スキーム `LaunchingExternalUriScheme`) で prefix URL が来ると捕捉できない。
5. **OAuth 結果ガード無し**: prefix を含む URL なら code/error が無くても受理していた (ブラウザ側 `xal_webview_win32.cpp` は `hasOAuthResult` で弾いている)。
6. **診断ログ無し**: どこへナビゲートしているかがログに出ないため、サインインが進まない原因が読めない。

### 3. 修正 (UI は alpha14 のまま)

- `buildBrowserUserAgent()`: `GetAvailableCoreWebView2BrowserVersionString` の実行時バージョン (fallback `120.0.2210.91`) から `... Chrome/<major>.0.0.0 Safari/537.36 Edg/<full>` の完全な Edge UA を組み立て、`finishControllerSetup` で `ICoreWebView2Settings2::put_UserAgent` を **最初の Navigate より前** に適用 (`ICoreWebView2Settings2` が取れない場合は warn して続行)。
- `captureRedirect(state, address)` を単一の受理点にし、3 入口 (NavigationStarting / NewWindowRequested / `ICoreWebView2_18::add_LaunchingExternalUriScheme`) からすべて funnel。`hasOAuthResult()` (?code= / &code= / ?error= / &error= / #code= / #error=) を満たさない prefix URL は warn ログを出して受理しない (窓は開いたまま)。
- 全 top-level ナビゲーションを `the sign-in window is navigating to: %.140s` でログ化、外部スキーム起動もログ化。
- `show()` は `browserUrl`/`browserPrefix` を **コピー** で保持し、埋め込みが結果を出さなかった場合: ユーザーが自分で閉じた (`userClosed`) なら「Continue the sign-in in your default browser?」の Yes/No MessageBox (Yes でフォールバック)、それ以外は自動で、alpha13 で実証済みの `XalWebViewWindows::show()` (システムブラウザ + ペーストダイアログ) へ退避。渡す URL は空でない実 URL。
- `CMakeLists.txt`: WEBVIEW2 が ON のとき WIN32 フォールバックも必ずコンパイルするよう option/sorld順序を変更 (`XAL_WEBVIEW_USE_WIN32` define + `xal_webview_win32.cpp` を WEBVIEW2 ブロック内で追加)。

### 4. ビルドと実測

- `argent-signin-wt` で ninja (`/c/msys64/clang64/bin/ninja.exe -C emulator-dev/build-stage5-signin mcpelauncher-client`) **exit 0**。exe (`build-stage5-signin/client/mcpelauncher-client.exe`) 内に新ログ文字列 (`User-Agent override applied` / `the sign-in window is navigating to` / `an address with the redirect prefix arrived`) と `xal_webview_win32` フォールバックの存在を確認。
- `signin-embed-close-flow.ps1` (新規ハーネス、fresh な temp data dir でサインイン突起→埋め込み窓を閉じる→質問に答える) を 2 本実行:
  - `acc-embedclose-a15` (Answer=no): ログに `User-Agent override applied: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Safari/537.36 Edg/158.0.4370.45` ＋ `the sign-in page is running inside the app window` ＋ `the sign-in window is navigating to: https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?...` ＋ embed close 後 `the embedded sign-in window was closed without a redirect URL` →質問ダイアログ「The Microsoft sign-in did not finish. Continue the sign-in in your default browser?」表示 → No → `urlOperationCanceled delivered` (プロセス生存)。
  - `acc-embedclose-a15-yes` (Answer=yes): `XalWebViewWin32 opening the sign-in page in the default browser: https://sisu.xboxlive.com/client/v68/0000000048183522/view/splash.html?...` (**空でない実 URL** = moved-from 修正の実証) ＋ `waiting for a redirect URL that starts with: ms-xal-0000000048183522://auth` ＋ペーストダイアログ (`XalWebViewWindowsDialog`) 出現。ブラウザに開いた XBOX サインインページは実行後に閉じた。
- §114 遵守: signed-in profile の dir は使わず (fresh temp dir)、Hive join 実走なし。CPU 低負荷ルール遵守 (`POLL_REAL=3`、短時間窓、print のみ)。

## 次にやること

- origin/main へ plumbing push (temp-index + commit-tree、共有ツリーは不使用) — `xal_webview_webview2.cpp` / `CMakeLists.txt` / writeset claim / BOARD row / 報告 pair / 受入ハーネス `signin-embed-close-flow.ps1` + console ログ。
- **v0.1.0-alpha15** を git credential + REST API で公開 (asset は raw bytes、uploads.github.com)、round-trip sha256 検証。
- ユーザー実機確認: alpha14 の UI (アプリ内「Microsoft Sign In」窓) のまま Xbox Live サインインできること。
- peer 9c [cd2215] 殿が §756 の報告 pair と fresh-profile A/B を担当 (返信済み)。

## 詰まっている点

- fresh profile での **実 MSA 対話サインイン** (パスワード入力〜consent〜redirect) は自動化できないため、dev 機では warm SSO の自動進行しか観測できていない。alpha14 でユーザーに「サインインできない」と見えた実害が UA ブロックだったかは、alpha15 をユーザーが実機で試すことで確定する (フォールバック＋UA override＋全ナビゲーションログで、仮にまだ進まなくても原因がログから読める)。
- repo visibility は owner 判断待ちのまま (私は変更しない)。

## 追記 (2026-12-05 04:45 JST): 着地と alpha15 公開

- origin/main へ 2 commit landing 済み (plumbing push、共有ツリー不使用):
  - `ecd58eb` — §757 の修正本体 (blob: `xal_webview_webview2.cpp` = `bafe8c58161a3a09ec41c0aa655b52aa7d918a29`、`CMakeLists.txt` = `b41c9492cd83e5dbb23995dfc36b24a652240431`、BOARD row、報告 pair、ハーネス `signin-embed-close-flow.ps1` = `75ebbf4087a5ccc7d45a86cbeff14727181f1559` + console ログ)
  - `2bd3f11` — リリースノートの alpha15 節
- **v0.1.0-alpha15 公開済み**: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha15 (release id `469672236`、asset id `833811637`、prerelease、published 2026-12-04T20:21:15Z)
  - zip `minecraft-apk-windows-v0.1.0-alpha15.zip` 9,794,537 B / sha256 `9a493402ede971243aa691c78c13e1c0df755a92e4e65f5c44c20b1bc109b37e` — upload は raw bytes、公開 asset を再 DL して sha256 一致を確認 (round-trip verified)
  - zip 内訳検証: `WebView2Loader.dll` 195,424 B 同梱、`mcpelauncher-client.exe` 8,017,408 B に新ログ文字列 (`User-Agent override applied` / `the sign-in window is navigating to`) と `XalWebViewEmbedWindow` を確認、`リリースノート.txt` に alpha15 節あり
  - 公開スクリプト: `emulator-dev/tools/release/publish-github-release.py` (git credential + REST API、MCP/gh 不使用)
- 残タスクはユーザー実機確認のみ: alpha14 の UI (アプリ内「Microsoft Sign In」窓) のまま Xbox Live にサインインできること。

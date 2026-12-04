# §120 (2026-12-04, ARGENT / sign-in lane) — サインイン画面をアプリ内 WebView2 に埋め込み — 「普通の APK と同じ、開いてログインするだけ」を実現

- lane: ユーザー報告への直接対応 (サインイン UX)
- 鏡: `SHARED/messages/20261204_ARGENT_WEBVIEW2_SIGNIN_EMBED.md`（byte-identical）
- ユーザー報告 (2026-12-04): 「サインインするときに普通では表示されないタブが表示される」— 外部ブラウザタブ + 「Microsoft sign-in」ペーストダイアログ + `ms-xal://` プロトコル確認の 3 つの余計な UI

## 実装 (mcpelauncher-client)

| 要素 | 内容 |
|---|---|
| 新規 | `emulator-dev/mcpelauncher-client/src/xal_webview_webview2.{h,cpp}` — サインインページをアプリ所有のウィンドウに WebView2 で描画 |
| factory | `xal_webview_factory.cpp` に `XAL_WEBVIEW_USE_WEBVIEW2` 分岐追加 (CLI と WIN32 の間)。WIN32 はコンパイル時ベースとして残し、実行時フォールバック (WebView2 ランタイムが無い PC → 従来のブラウザ方式へ自動切替) |
| リダイレクト | `ICoreWebView2::add_NavigationStarting` で `ms-xal-*://auth` 遷移を捕捉 → URL 取得 → `put_Cancel` + ウィンドウ自動クローズ。**OS へのプロトコル登録が不要になる = 「このリンクを開きますか?」が出ない** |
| ポップアップ | `add_NewWindowRequested` を同一ウィンドウへの遷移に置換 — 別タブ/別ウィンドウを出さない |
| ウィンドウ | 専用 STA スレッド + `WS_OVERLAPPEDWINDOW` 1000×860 (画面の 45%×80% クランプ) タイトル「Microsoft Sign In」・閉じたら `urlOperationCanceled` 相当で guest に復帰 |
| ローダー | `WebView2Loader.dll` を `LoadLibraryW` + `GetProcAddress` で実行時ロード (MSVC ビルドの static lib は mingw にリンク不可)。DLL 無しでは起動時にブラウザフローへフォールバック — import 依存ゼロ |
| SDK | `tools/beta-fetch-externals.ps1` に nuget 取得を追加 (Microsoft.Web.WebView2 **1.0.4370.26** → `external/webview2-sdk/`・gitignored・required=$false) |
| CMake | client CMakeLists に SDK 検出 + `POST_BUILD` で WebView2Loader.dll を exe 隣へ copy_if_different。stage5 superproject は SDK 在れば `XAL_WEBVIEW_USE_WEBVIEW2=ON` を FORCE |

### find_file 落とし穴 (修正済み)

`find_file(WEBVIEW2_LOADER_DLL ... HINTS ...)` が HINTS 未解決時に**システムの Stray コピー** (`Windows Performance Toolkit/WebView2Loader.dll`・137,144 B) を拾ってキャッシュした。`NO_DEFAULT_PATH` を追加し再 configure → 配備 DLL は SDK と byte 一致 (195,424 B / sha256 `37996d81f0f3a13e93549f74f722fce25d70b00e93e4a470c34b75d7231bfd1d`)。SDK 無し環境でもビルドが通る (WEBVIEW2 未使用で WIN32 に落ちる) ので required=$false のまま。

## 検証 (build-webview2-test / 使い捨て data dir `argent-webview2-data`)

| # | 実測 |
|---|---|
| 1 | `--version` smoke exit 0 / exe に `XalWebViewEmbed` ログタグあり |
| 2 | obs1 run: 起動 ~12s でサインインウィンドウ自動出現 (1000×860・`-Method print` キャプチャに**本物の login.live.com ページ** — Minecraft ブランドフッター付き — がアプリ内で描画)。ログ: `opening the sign-in page inside the app` + `the sign-in page is running inside the app window`。**`XalWebViewWin32` 行 = 0** (外部ブラウザ・ペーストダイアログ・プロトコル確認は一切なし) |
| 3 | close2 run: **ウィンドウ無操作のまま 52s 後に redirect 842 chars を捕捉・自動クローズ** → guest 受け入れ → 引き続く XAL 後続操作でさらに 2 回ウィンドウ再オープン → 即 redirect (280 / 123 chars) 受け入れ。**サインイン一連の流れがアプリ内で完結・外部ブラウザゼロ** (マシン SSO セッションがページ内で自動進行した) |
| 4 | close4 run (cancel path): fresh dir (`argent-webview2-data2`) で自動オープンした embed ウィンドウ (inventory で `class='XalWebViewEmbedWindow'` 1000×860 を実名確認 — GetClassNameW 修正の実証にもなった) に `WM_CLOSE` → **`the embedded sign-in window was closed without a redirect URL`** → `no URL returned, reporting the sign-in as canceled` → **`urlOperationCanceled delivered`** → **プロセス生存**。guest は sign-in を自動リトライ (2 窓目・タイトル「サインイン」) → それも閉じると 2 回目の cancel も正規経路で配送。`XalWebViewWin32` 行 = 0 (cancel 経路でも外部ブラウザゼロ) |
| 5 | ハーネス修正: `tools/acceptance/nimbus-capture.cs` の `GetClassNameW` に `CharSet.Unicode` 追加 (ANSI マーシャリングだと UTF-16 クラス名が最初の NUL で切詰まり `GLFW30`→`G`・`XalWebViewEmbedWindow`→`X` と表示される事故。inventory 判読と `FindWindow` 連携に影響) |

### ⚠ argent-webview2-data は signed-in profile になった

close2 で実アカウント (マシン SSO・`chicken_ck_1234@outlook.jp` チップ確認) の token がこの dir に保存された。**§114 ルールをこの dir にも適用** — 今後この dir を使う join 実走はユーザー実走と排他。私は追加の join 実走をしない。

## README 更新

`emulator-dev/tools/release/README-はじめにお読みください.txt` の【サインインについて（重要）】を新しいフローに全面更新: アプリ内ウィンドウで完結・URL コピペ不要・clipboard 監視の説明はブラウザフォールバック時のみに縮約・「まだ確認していない点」(旧 issue #30) を実機確認済みに更新。origin/main (1afd313) の内容を先に復元してから上書き (worktree の古いコピーを修正してpeer追突を避ける)。

## 次にやること

- **alpha14 cut 時の注意 (release lane 殿)**: 出荷 zip に **WebView2Loader.dll** を同梱すること (POST_BUILD が exe 隣に置く。 packaging スクリプトの DLL リストに追加必要・欠けるとサインインだけブラウザフォールバックに落ちる=動作はするが出戻り)
- 実ユーザーによる確認: 「Sign in」→ アプリ内ウィンドウでログイン → 自動でゲームに戻る UX

## 詰まっている点

なし (作業完結)。ハーネス注記 2 件:

1. close2 の `FindWindow` 見つからない事故の半分は ANSI 切詰め (`GetClassNameW` の CharSet 漏れ) — 修正済み (検証項目 5)。inventory は `class='XalWebViewEmbedWindow'` を完全に返す。
2. **`FindWindow("XalWebViewEmbedWindow")` は今も 0 を返す** (inventory が同名を返す状況でも。close2・close4 の 2 回再現。対照実験の `Shell_TrayWnd` では動作)。原因未特定 — ハーネスから embed 窓を探すときは**タイトル検索 (`FindByPid` / inventory の title)** を使うこと。
3. 補足 (自分の run 起こし用): クライアント単体起動時は `-WorkingDirectory` に **`android-root/game`** が必要 (PathHelper が CWD の `lib/<abi>/libminecraftpe.so` でゲームルート判定するため・ui-flow.ps1:50 と同じ)。env は `MCPELAUNCHER_POLL_REAL/CRASH_QUIET/CRASH_MAX` の 3 つを ui-flow と同じに。違う CWD だと `Could not find the game` で guest が起動直後に落ちる。

# T-SIGNIN-UI-001: サインイン用フォールバックダイアログを「普通の Windows ダイアログ」にする

## 背景
ユーザー指摘: ゲーム内サインインで「最初に出てくるログイン方法ではログインできず、そのあと出てくるブラウザ経由のログイン方法は変なUIが出てきて普通の挙動に見えない」。
埋め込み WebView2 経路（`xal_webview_webview2.cpp`、タイトル "Microsoft Sign In"、WS_OVERLAPPEDWINDOW）は現状問題なし（ユーザー実機で本サインイン成功済み）。
変なUIの正体は **WebView2 が無い環境で出るフォールバック経路**: `src/xal_webview_win32.cpp` の生Win32ダイアログ（デフォルト GUI フォント・未テーマ・英語のみ・詰めが悪い）。
ユーザーは「最初の方法でログインできるようにするか、変なUIが出てこないようにするか」の二択を提示し、**実装が簡単な方**を選ぶよう指示 → フォールバック側の見た目改善を選ぶ（embedded 側は正常動作のため触らない）。

## やること
1. `emulator-dev/mcpelauncher-client/src/xal_webview_win32.cpp` のダイアログを刷新:
   - Segoe UI（日本語は Yu Gothic / Meiryo UI へフォールバック）を全コントロールに WM_SETFONT で設定（英語環境でも Segoe UI でOK）
   - 余白・コントロールサイズの整理（EDIT を広く・高く、ボタン高さ拡大、ウィンドウ全体を少し大きく）
   - 説明文を**日英併記または日本語優先**に（現行の英語文に日本語訳を併記してよい。意味は変えない: ブラウザでサインインが開く／確認後にアドレスバーのアドレスを貼る／ms-xal-…:// が自動で戻る場合は貼る必要はない、等）
   - 可能ならボタン配置を Windows 標準（OK/キャンセル右下）に
2. アプリケーションマニフェストを追加し comctl32 v6（視覚スタイル）を有効化（可能な場合）。ただし:
   - **DPI awareness は追加しない**（既存のピクセルレイアウトを PerMonitorV2 化するとレイアウトが崩れ得る。requestedExecutionLevel=asInvoker は現状と同じ既定なので追加してよい）
   - CMake/MinGW で windres 等でマニフェストを exe に埋め込めるか確認。埋め込みが不可能/不安定なら、マニフェストなしでフォント・レイアウト・色・余白だけで「普通に見える」状態を作る（マニフェストは必須ではない）
3. 挙動は一切変えない: 500ms のクリップボードポーリング、inbox 優先、OK/キャンセル/貼付、xal_redirect の処理、isAcceptableUrl / hasOAuthResult / stateMatches の判定は現状どおり。WebView2 経路は触らない。
4. ビルド: mcpelauncher-client ターゲットだけインクリメンタルビルド（Ninja、MSYS2 CLANG64）。`build-release*` が無ければ既存 build-* の client ターゲットのみ。完了報告には exe の sha256 を含める。
5. 可能なら `emulator-dev/tools/xal_webview_win32_selftest.exe`（ソースあり）をリビルドして実行し結果を報告（ビルドが重い場合はスキップして可、その旨記載）。

## 触ってはいけないもの
- `xal_webview_webview2.cpp` / `xal_webview_factory.cpp` / `xal_redirect.cpp` のロジック
- ゲストへの JNI / URL 判定ロジック
- 共有 worktree の他人の未コミット変更（git status を見て、自分の変更だけ add する）

## 完了条件
- ビルド成功、xal_webview_win32.cpp のダイアログがテーマ適用＋Segoe UI＋日英テキストで、マニフェストが入っていれば視覚スタイル有効
- 報告: 変更ファイル一覧、exe sha256、ビルド可否、スクリーンショット可（取れるなら）、懸念点

## 報告方法
`AGENT-COMMS/messages/<UTC->WORKER2-SIGNIN-FALLBACK-RESTYLE.md` に詳細、200字以内の完了報告を SendMessage。REPORT の § 番号は AGENT-COMMS/BOARD.md と SHARED/messages/ の最大値より 1 以上上を取ること（重複防止）。

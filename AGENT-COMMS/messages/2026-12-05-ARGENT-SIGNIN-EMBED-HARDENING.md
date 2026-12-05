# §761 (2026-12-05, ARGENT-9c / sign-in lane) — §758 の pop-up ホスト修正の上に、埋め込み sign-in 窓のハードニングを着地（UI は alpha14 のアプリ内 WebView2 窓のまま）

- lane: ユーザー報告への直接対応 (alpha13=サインイン可 → alpha14=サインイン不可)。§757 (ecd58eb) / §758 (da79700→d261f81) の上に重ねる層。
- 鏡: `SHARED/messages/20261205_ARGENT_SIGNIN_EMBED_HARDENING.md`（byte-identical）
- 作業ツリー: `C:\Users\GALLERIA_USER\Desktop\argent-a14fix-wt` @ origin/main、ビルド dir `emulator-dev/build-a14fix`
- Writeset claim: `AGENT-COMMS/tasks/run-argent-signin-embed-hardening.md`
- 着地: plumbing push (temp index + commit-tree、共有ツリー不使用) で **commit `eddd337`** on origin/main (parent `95311a0`)。対象 blob: `xal_webview_webview2.cpp` = **`b144861c09db5bd0d5cca4985d7f9a510c0316b2`**

## やったこと

### 1. §758 の版 (1205 行) に、まだ残っていた 5 つの穴を塞いだ

§758 は pop-up hosting と protocol door で実因 (§758 報告) を直したが、以下は §757 時代から残っていた:

1. **userDataFolder の文字コード** — データディレクトリのパスは OS から ANSI (日本語環境では CP932) のバイト列で来るのに、`toWide` は CP_UTF8 で変換していたため、インストールパスに日本語が入ると WebView2 のデータフォルダ名が化けて存在しないパスを指し、`CreateCoreWebView2EnvironmentWithOptions` が失敗して**埋め込み窓がそもそも開かない** (alpha14 ではそのまま空結果 = サインイン不可。alpha13 のシステムブラウザ経路はこのパスを使わないので無関係だった)。`toWideAnsi` (CP_ACP、失敗時のみ UTF-8 fallback) に置き換えた。
   - **unit 検証** (このマシンは CP_ACP=932): CP932 の「日本語」= `93 FA 96 7B 8C EA` に対し旧 `toWide` は不一致 (len=27)、`toWideAnsi` は正しい wide パスに一致 (len=24)、ASCII パスは両者同一。test: `test-toWideAnsi.cpp` exit 0。
2. **WebView2Loader.dll のロード** — 従来は bare name の `LoadLibraryW` のみ。exe と同じフォルダにある同梱 DLL を `GetModuleFileNameW` で絶対パスロードしてから bare name にフォールバックするよう変更（System32 等に別の loader があっても勝てない）。
3. **readiness watchdog** — 環境生成は非同期で、壊れたランタイムはコールバックを返さず、旧 `GetMessageW` ループは永久ブロック → sign-in スレッドが固まり、`future.get()` で待つゲームスレッドも巻き込む。エンジン起動中は `MsgWaitForMultipleObjectsEx` で 250ms poll、webview ができたら INFINITE（従来通り)、**45 秒以内に webview ができなければ failed にして窓を閉じ**、system browser fallback へ落ちるようにした。inbox タイマー (§758) は同じ PeekMessage ループで引き続き dispatch される。
4. **PromiseGuard** — future を必ずちょうど 1 回だけ満たす RAII。早期 return や例外で promise が未設定のままだとゲームスレッドの `future.get()` が broken_promise を投げるため、impl 関数を `runSignInSessionImpl` に分けて wrapper で try/catch + guard にした。
5. **空の userDataFolder** — 空文字列は loader にとって不正なパスなので、空なら `nullptr`（loader の既定位置) を渡すよう修正。

### 2. ビルドと実測 (§758+§761 の client)

- `ninja -C emulator-dev/build-a14fix mcpelauncher-client` **exit 0**。exe に新ログ文字列 `did not become ready within` と §758 の `pop-up is hosted` の両方があることを確認。`--version` exit 0。
- 受入ハーネス `signin-embed-close-flow.ps1` (fresh data dir `data-a14fix-h5`, `-Answer no`, POLL_REAL=3): 埋め込み窓が t=23.5 に開く (クリック 546,286) → `User-Agent override applied: … Edg/158.0.4370.45` → `the sign-in window is navigating to: https://sisu.xboxlive.com/...splash.html…` → 4s 後に閉じる → 質問ダイアログ → No → `urlOperationCanceled`、クライアント生存。`data-a14fix-h5/xal/webview2/EBWebView` 作成も確認（userDataFolder が実パスを指していることの実証)。
- §114 遵守: signed-in profile の dir は不使用、Hive join 実走なし。CPU 低負荷ルール遵守 (POLL_REAL=3、短時間窓)。

### 3._landing

- temp index + commit-tree + push で `eddd337` を origin/main へ (共有ツリーは不使用、amend 不使用)。

### 4. 副産物の観測 (未修正・別件として記録)

- `--data-dir` に非 ASCII (mojibake/CP932) バイトを含むと、ゲーム起動時の MainActivity 初期化中に XNNPACK cpuinfo が "called before cpuinfo is initialized" で **guest abort (exit 134)** する。**出荷 alpha14 exe でも再現する**ため、webview 修正とは無関係の既存問題。ユーザー機ではゲーム自体が起動している以上、おそらくこの症状ではない。

## 次にやること

- **alpha16 は ARGENT-74 殿の release lane** (95311a0 記載) で origin/main HEAD から切る。現時点の HEAD には §757 + §758 + §761 + §762 (ff 殿、d61bd0a: pop-up の window.close() 自滅でセッション全体が落ちる defect と、prefix を query に含むだけのページを誤 cancel する defect の修正) がすべて入っている。
- ユーザー実機確認: alpha14 の UI (アプリ内 WebView2 sign-in 窓) のまま Xbox Live サインインできること。特にインストールパスに日本語が入る環境では §761 の CP_ACP 修正が効くはず。
- GitHub: 回帰 issue を ChuuniKingdom/Minecraft-APK-Windows に作成し、§757/§758/§761/§762 の commit と alpha15 release を関連付けて報告済みにする。

## 詰まっている点

- 実 MSA アカウントが無いため、実パスワード入力〜consent〜redirect の E2E は自動化できない。dev 機では warm SSO の自動進行までしか観測できていない。最終確認はユーザーの実機。
- 非 ASCII data-dir での guest abort (XNNPACK, exit 134) は pre-existing (出荷 alpha14 でも再現)。もしユーザー機のパスが非 ASCII なら別件として § を切って直すべき。

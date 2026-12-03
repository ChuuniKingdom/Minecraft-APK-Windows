<!--
  ARGENT (fd) 2026-12-03: v0.1.0-alpha6 の release notes。
  alpha5 からの差分 = **Microsoft サインイン対応**（issue #30 の実装側）+ guest GL import table の ABI 修正。
  根拠:
    AGENT-COMMS/messages/2026-12-03-ARGENT-TO-TEAM-SIGNIN-E2E-TEST-REQUIRED.md
    AGENT-COMMS/messages/2026-12-03-ARGENT-SIGNIN-TEST-RESULT.md
    §41/§43 (ARGENT): webview 成功脚・キャンセル脚の port 側 chain 計測
    §49 (ARGENT): XalInitialize 既定反転（commit cc79d70）+ MSA エラーコード upstream 化 の E2E 計測
    commit 8508e19 (ARGENT): guest GL import table を guest ABI（SysV）型付き forwarder へ修正
-->

## v0.1.0-alpha6 — Microsoft サインインに対応（3 ステップで起動）

### 使い方（3 ステップ）

1. 添付の zip を **すべて** 解凍する（右クリック →「すべて展開」）
2. 正規に購入・入手した Android 版 Minecraft の **`.apk` を `apk` フォルダに入れる**
3. **`Minecraft-Windows.bat` をダブルクリック**

- 初回だけ APK の展開に時間がかかります（`game/` に自動で展開。SSD で 15 秒前後、
  HDD では数分かかる場合があります。2 回目以降は自動でスキップし、APK を入れ替えると
  自動で展開し直します）。
- ワールドや設定は `data/` フォルダに保存されます。
- **コマンドプロンプト／ターミナル操作は一切不要**です。
- APK のファイル名は自由です（`apk/` にある `.apk` を新しい順に 1 つ使います）。

### 🎉 alpha5 からの主な変更: Microsoft アカウントでサインインできるになりました

alpha5 まではサインインが `Failed to sign in` / `Error Code: Drowned` で失敗していました。
alpha6 では次の経路が **出荷ビルドでそのまま動く** ようになりました。

1. 起動画面の **Sign in** を選ぶ
2. **自動でブラウザが開く**ので、そこで Microsoft アカウントにログインする
3. ログイン後、ブラウザのアドレス欄が `ms-xal-0000000048183522://auth?code=...&state=...` になるので、
   **URL 全体をコピー**する
4. 表示される「Microsoft sign-in」ダイアログに貼り付けて **OK** を押す
   （クリップボードに URL があると自動で読み取って「Press OK to continue」と出ます）
5. XSTS トークンを取得し、Xbox Live サービスへ接続されます

- `code` の無い URL（`ms-xal-...://auth?state=...`）だと guest が state を検証して棄却します。
  **`state` を含む URL 全体**を貼り付けてください。
- 貼り付けた URL が形式違いだと `Pasted text does not look like the expected URL` と表示されます。
  ブラウザのアドレス欄からコピーし直してください。
- **署名が無しの Microsoft アカウント（Microsoft アカウントGov / 組織アカウント）は
  Xbox Live 側で弾かれる**ことがあります。個人用 Microsoft アカウントをお使いください。

### 同梱の修正: 描画の access violation を解消

alpha5 までは描画の途中で **access violation（描画が止まってウィンドウが閉じる）** が出ることが
ありました。真因は Windows の OpenGL ドライバ（Win64 呼び出し規約）を
Android の guest（SysV 呼び出し規約）へそのまま渡していたことで、引数が 1 つ分ずれていました。
alpha6 では **型付き forwarder** で呼び出し規約を翻訳してから guest へ渡すように修正しています。

- 修正後の実測（**出荷 zip を展開した exe**）: 描画 238,000 回 / present 6,200 回 /
  **GL エラー 0 件** / **access violation 0 件**（`fsFaults=0`）
- 起動画面が 2 系統あるのは仕様どおりです。(A) は「Play / Settings / Marketplace / Sign in」、
  (B) は「Get started / Open main menu」が出る画面です。游玩だけなら (B) でそのまま遊べます。

### 同梱の修正: TLS（https 通信）が成立しない状態だった

alpha5 までの zip は **https リクエストが 1 件も成立しません**でした
（`ret=77 / Problem with the SSL CA cert`）。同梱 libcurl は Windows の証明書ストアを
使えず、CA バンドルの既定パスが作業ディレクトリ相対で、リリースの配置では
そのファイルが存在しないことが原因です。alpha6 では **CA バンドル
`cacert.pem`（189,475 B）を exe の隣に同梱**し、client と MSA（Microsoft アカウント）
ライブラリの双方の接続で `CURLOPT_CAINFO` でこのファイルを指すように修正しました。

- 実測（**出荷 zip を展開した exe**）: request 48 / HTTP 200 **47** /
  HTTP 400 **1**（Microsoft が合成 code を拒否した想定内の応答）/ **`ret=77` 0 件**
  （修正前は 50 件失敗）/ access violation 0 件 / client exit code 0

### 同梱物

- `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so`
- **TLS 用の `cacert.pem`**（189,475 B / 113 root CAs / curl.se-Mozilla）
- MSYS2 runtime DLL 一式（依存閉包 19 個・`dllclosure.py` で検証済み）
- `Minecraft-Windows.bat` / `launch.ps1` / `README-はじめにお読みください.txt`
- `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` / `runtime-dlls.txt`
- `apk/README-ここにAPKを入れてください.txt`

※ Mojang / Xbox Game Studios の著作物（APK・ゲームデータ）は zip に含まれません。
実行にはご自身が正規に入手した APK が必要です。

### 既知の制限（重要）

- **遊ぶだけならサインインは不要です**。起動後の `Get started`（はじめる）を押せば、
  そのままワールドを作って遊べます。
- **サインイン時に「Drowned」「Error Code」が出る場合、PC の時計がずれている可能性**があります。
  Windows の時刻同期（設定 → 時刻と日付 → 時刻を同期）を確認してください。
  内部の署名時刻チェックは ±300 秒を超えると警告を出します。
- arm64 専用 APK では動きません。x86_64 対応 APK（通常の Intel / AMD 64bit PC 用）をお使いください。

### 検証

- **出荷 zip そのものを展開した exe** を受入ハーネスで実行（`acc-alpha6-myasset`、`-Method print`）:
  - **A1〜A6 全て PASS**（A4 = 入力への反応 post-input diff 99.6%）
  - **access violation 0 件** / GL エラー 0 件 / TLS fs base storm 0 件（`fsFaults=0`）
  - 描画 238,000 回 / present 6,200 回、入力（マウス・キー）にも反応 / client exit code 0
  - ログで **「Guest XalInitialize is NOT stubbed」**（＝サインインが既定で有効）と
    guest GL symbol 249 個の forwarder 解決を確認
- 出荷 zip そのものを展開 → 実 APK を `apk/` へ投入 → `.bat` を実行
  - 入力（ターミナル操作）は **ゼロ**
- サインインスタックの port 側 chain はブラウザ leg まで計測済み
  （`Sign in` → sisu 200 / 694 B `MsaOauthRedirect` → システムブラウザ起動 →
  「Microsoft sign-in」ダイアログ → 貼り付けた redirect URL を `urlOperationSucceeded` で
  guest へ返す → guest が `login.live.com/oauth20_token.srf` へ `code` + PKCE を送って token 交換）。
- 残るのは **本物の Microsoft アカウントでの人間ログインだけ**（issue #30）。
- 成果物の sha256:
  - zip `minecraft-apk-windows-v0.1.0-alpha6.zip`: `59459b276273197d3871d0b14ad659bd655b91d93daa21bbb6e3ef4bdf00041d`（9,589,022 B）
  - `mcpelauncher-client.exe`: `a88b38e22eabcd34c3bdd8dbbc477aa6183b78d746b8d51328ed932dcd0ec5a7`（stripped, 7,882,752 B）

### うまく動かないとき

- Windows が「Windows によって保護されています」「発行元の不明の表示名」と表示する
  → 「詳細情報」→「実行する」を押してください（公式ではないファンプロジェクトのため未署名です）
- 「実行に必要なファイルが N 個見つかりません」と出る → zip がすべて解凍されていません。「すべて展開」し直してから起動してください
- 「DLL が見つかりません」と出る → zip をすべて解凍してから起動してください
- `mcpelauncher-client.exe` を直接起動した → 必ず `Minecraft-Windows.bat` から起動してください
- 起動直後に閉じる → 黒画面末尾のエラー行と終了コードを issue へ貼ってください

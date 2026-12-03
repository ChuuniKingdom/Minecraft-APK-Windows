<!--
  ARGENT (fd) 2026-12-03: v0.1.0-alpha7 の release notes（**公開済み**）。
  alpha6 からの差分 = **ブラウザ → ゲームへの自動 hand-over**
  （`ms-xal-…://` の protocol handler: 9d8857d / 69fcc98 / 2012942）。
  alpha6 の内容（XalInitialize の既定反転 / guest GL import table の guest ABI forwarder /
  CA バンドル同梱）はすべて含む。
  根拠:
    AGENT-COMMS/messages/2026-12-03-ARGENT-PROTO-REDIRECT-E2E.md（§54）
    AGENT-COMMS/messages/2026-12-03-ARGENT-PROTOCOL-REDIRECT-CONFIRMATION.md（§56）
    AGENT-COMMS/messages/2026-12-03-ARGENT-RELEASE-LAYOUT-SIGNIN-E2E.md（§57）
    AGENT-COMMS/messages/2026-12-03-ARGENT-RELEASE-ALPHA7-ASSET-AUDIT.md（§59）
-->

## v0.1.0-alpha7 — Microsoft サインインが「自動で」ゲームに戻ります（3 ステップで起動）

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

### 🎉 alpha6 からの主な変更: ブラウザ → ゲームへの自動復帰（URL のコピペが不要に）

alpha6 では、ブラウザの同意画面で「続行」を押すと `ms-xal-…://auth?code=…&state=…` に
戻ろうとします。alpha6 の exe にはその scheme の受け手が無いため、**URL を手でコピーして
ダイアログへ貼り付ける**必要がありました。

alpha7 では **クライアント自身がその URL の受け手として Windows に登録されます**
（`HKCU\Software\Classes\ms-xal-<scid>` に protocol handler を登録）。そのため:

1. 起動画面の **Sign in** を選ぶ
2. **自動でブラウザが開く**ので、そこで Microsoft アカウントにログインする
   （同意画面が出たら「続行」を押す）
3. ブラウザが `ms-xal-…://auth?code=…&state=…` に戻そうとすると、
   **そのまますでに起動しているゲームへ自動で渡されます**（アプリ選択ダイアログは出ません）
4. 「Microsoft sign-in」ダイアログが自動で URL を取り込み、**自分で閉じます**
   （OK を押す必要もありません）
5. XSTS トークンを取得し、Xbox Live サービスへ接続されます

- 自動で取り込まれなかったときだけ、ブラウザのアドレス欄の URL を全文コピーして
  ダイアログへ貼り付けてください（ダイアログはクリップボードを監視しています）。
- 登録は **サインイン中だけ** 有効で、終了時に `HKCU\Software\Classes\ms-xal-<scid>`
  の key 全体が削除されます。
- サインイン中は **クリップボードがリダイレクト URL で上書き**されます
  （手動貼り付け用の予備動作のため。控えておく必要はありません）。
- 合成 code（実 MSA ログインを使わない自動テスト）で測れる範囲は
  `oauth20_token.srf` までです。400 `invalid_grant` は Microsoft による
  合成 code の正しい拒否で、実 code ならここで XSTS 取得へ進みます。

### ✅ サインインは「初回起動」の画面からそのまま始められます

新規インストール直後（初回起動）の画面は **「WELCOME TO MINECRAFT!」** で、
その中の **緑の「Sign in now」** を押すだけで、そのままブラウザが開いて
Microsoft アカウントのログインに進めます（**ワールドを作る必要はありません**）。

実測（出荷 zip の exe ＋ 空のデータディレクトリ）: 「Sign in now」クリック →
sisu 200 → ブラウザ起動 → protocol handler → `urlOperationSucceeded` →
`oauth20_token.srf` まで**人手ゼロで完走**（合成 code の 400 invalid_grant は正しい拒否）。

### ⚠ 2 回目以降で「Sign in」ボタンが見えないとき

初回起動の画面を閉じてから起動し直すと、画面は
「Get started / More options」の新プレイヤー画面になり、
**この画面には Sign in ボタン自体がありません**（その場所を押しても何も起きません）。
**「サインインできない」のではなく、ボタンがまだ出ていない状態です。**

1. 「Get started」を押して、**ワールドを 1 つ作成**してゲームに戻る
2. ゲームを **一度終了して、もう一度起動する**
3. 「Play / Settings / Marketplace / Sign in」のメニューで **「Sign in」** が押せます

このメニューの Sign in ボタンが出る条件は、**次のいずれか 1 つ**です（実測: §60 / §62）:

- ① データディレクトリに **ワールドが 1 個以上ある**（`data/games/com.mojang/minecraftWorlds/`）
- ② `data/games/com.mojang/minecraftpe/options.txt` の `has_dismissed_new_player_flow:1`

**ワールドが 1 個あるだけで十分**です——ゲームは起動時に ② を 1 に書き戻します。
（さらに確実にするなら ① と ② の両方を満たす状態を作ってください。）

### ⚠ alpha6 を使っていて「続行」の後に Store の画面になる場合

`v0.1.0-alpha6` の exe には **URL を受け取る仕組み（protocol handler）が入っていません**
（`xal_redirect.cpp` が alpha6 の tag `0e7b40e` に存在しないため）。そのため、ブラウザが
`ms-xal-…://` へ戻そうとすると Windows が

- 「このリンクを開くアプリがありません」
- Microsoft Store の「このアプリをインストールしますか？」

を表示します。**これは alpha6 の zip を使っているときの症状です。alpha7 に更新してください**
（下の「成果物」の zip は alpha7 です）。

### alpha6 で入っていた主な変更（この zip にも入っています）

- **Microsoft サインインが既定で有効**（`MCPELAUNCHER_XBL_GUEST_XAL` 未設定または `=1` で
  guest 自身の XAL スタックを初期化。MSA エラーコードを upstream 値に統一）。
- **guest GL import table を guest ABI（SysV）型付き forwarder へ修正**
  （`8508e19`。access violation の真因だった引数 1 レジスタずれの修正）。
- **CA バンドル `cacert.pem`（189,475 B）を exe の隣に同梱**し、client と MSA（Microsoft
  アカウント）ライブラリの双方の接続で `CURLOPT_CAINFO` でこのファイルを指すように修正
  （`0e7b40e`）。alpha5 までは release の配置で https リクエストが 1 件も成立しません
  でした（`ret=77 / Problem with the SSL CA cert`）。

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
- **本物の Microsoft アカウントでの最終完了（サインイン後のゲーム内アカウント反映）は
  人手による 1 本の確認が必要**です（GitHub issue #30 で追跡中）。ブラウザまでの流れと
  token 交換の送信までは機械側で実測済みです。
- **Windows には Google Play Services が無いため、実物の Play Integrity トークンは
  取得できません**。port 側は `nativeSetIntegrityToken` へ **ランダム UUID**
  （= 本物の Play Integrity トークンではない）を渡す方式で、**サインインは止めずに
  進みます**。実測（出荷 zip の exe + `MCPELAUNCHER_JNI_NATIVE_TRACE=1`）:
  `nativeSetIntegrityToken` は **起動時にちょうど 1 回**呼ばれ、
  `nativeSetIntegrityTokenErrorMessage` は **未発火**、偽トークンを載せた
  `device.auth` は **HTTP 200** で通ります（§59 / §61）。
  したがって **Play Integrity は現状のサインインの blocker ではありません**。
  ただし Windows 側では本物の Play Integrity トークンを生成できないため、
  Microsoft 側が受理するかの最終確認は issue #30 の実 MSA ログイン 1 本に依存します。
- **サインイン時に「Drowned」「Error Code」が出る場合、PC の時計がずれている可能性**があります。
  Windows の時刻同期（設定 → 時刻と日付 → 時刻を同期）を確認してください。
  内部の署名時刻チェックは ±300 秒を超えると警告を出します。
- **署名が無しの Microsoft アカウント（Microsoft アカウントGov / 組織アカウント）は
  Xbox Live 側で弾かれる**ことがあります。個人用 Microsoft アカウントをお使いください。
- arm64 専用 APK では動きません。x86_64 対応 APK（通常の Intel / AMD 64bit PC 用）をお使いください。

### 検証

- **新規インストール直後（データディレクトリが空）からの sign-in チェーンを実測**（§65）:
  - 初回起動の **「WELCOME TO MINECRAFT!」** 画面で緑の **「Sign in now」** を検出・クリック
  - → sisu **200** → 既定ブラウザ起動 → 「Microsoft sign-in」ダイアログ →
    protocol handler 経由で redirect 受理（141 chars）→ `urlOperationSucceeded delivered` →
    `login.live.com/oauth20_token.srf`（400 invalid_grant = 合成 code の正しい拒否）
  -  guest の telemetry も `triggerSource: "FirstTimeSignInScreen_OreUI"` を示す
  - client exit code **0**（access violation 0 件）
  - 受入ハーネス: `emulator-dev/tools/acceptance/signin-welcome-flow.ps1`（run label `welcome`）
- **出荷 zip を展開した exe**（release 配置）で sign-in チェーンを実測（`arg-proto-rel7` / §57）:
  - `Sign in`（client 座標 27,375）→ sisu **200** → システムブラウザ起動 →
    「Microsoft sign-in」ダイアログ → **protocol handler 登録**
    (`registered handler for ms-xal-0000000048183522://`) →
    **shell 経由の redirect が受理された**（`the shell accepted the redirect URL` /
    アプリ選択ダイアログなし）→ inbox → **ダイアログが自動受理して自力で閉じた**
    (`the redirect URL was accepted (141 chars)`) →
    `urlOperationSucceeded delivered` → guest が
    `login.live.com/oauth20_token.srf` へ token 交換 POST
    （400 invalid_grant = 合成 code に対する Microsoft の正しい拒否）
  - **https 52 件すべて `ret=0`** / HTTP 200 **51 件** / HTTP 400 **1 本** /
    **`ret=77` 0 件** / access violation **0 件** / guest abort **0 件** / client exit code **0**
  - sign-in 終了後に handler のレジストリ key と inbox ファイルは自動削除（`2012942`）
- **受入ハーネス**（`acc-alpha7rel` / `-Method print`）: **A1〜A6 全て PASS**
  （A4 = 入力への反応 post-input diff 99.4%）/ `fsFaults=0` / access violation 0 件
- **実ブラウザでの scheme 処理**（Chromium 159 / §58）: `ms-xal://` は外部 protocol として
  扱われ、ページ内 navigation は ERR_ABORTED（＝外部アプリへ渡る挙動）
- **公開 asset の監査**（§59）: GitHub API で zip を再ダウンロードし sha256 一致を確認、
  展開して exe の sha256 一致・`--xal-redirect` / `--xal-inbox` / `URL Protocol` /
  `Software\Classes` / `shell\open\command` / `cacert.pem` / `nativePlayIntegrityComplete` /
  `nativeSetIntegrityTokenErrorMessage` の各文字列が exe 内に存在することを確認
- 出荷 zip そのものを展開 → 実 APK を `apk/` へ投入 → `.bat` を実行
  - 入力（ターミナル操作）は **ゼロ**
- 残るのは **本物の Microsoft アカウントでの人間ログインだけ**（issue #30）。
- 成果物の sha256（**公開済み asset**）:
  - zip `minecraft-apk-windows-v0.1.0-alpha7.zip`: `a8b3cf0da359e71f8cf828fef65c19e8e7d5bb971dbe544097554088cd6fca1e`（9,597,931 B / 32 entries）
  - `mcpelauncher-client.exe`: `b0f7117ebbc0139257cbf85eb116dfa5d9c6fc207f3f5e6ff8a81f1f27de45be`（stripped, 7,899,136 B）
  - `cacert.pem`: 189,475 B

### うまく動かないとき

- Windows が「Windows によって保護されています」「発行元の不明の表示名」と表示する
  → 「詳細情報」→「実行する」を押してください（公式ではないファンプロジェクトのため未署名です）
- **ブラウザが `ms-xal-…` を開こうとして「このリンクを開くアプリがありません」/
  Microsoft Store の案内になる** → alpha6 以前を使っています。**alpha7 に更新**してください。
- 「実行に必要なファイルが N 個見つかりません」と出る → zip がすべて解凍されていません。「すべて展開」し直してから起動してください
- 「DLL が見つかりません」と出る → zip をすべて解凍してから起動してください
- `mcpelauncher-client.exe` を直接起動した → 必ず `Minecraft-Windows.bat` から起動してください
- 起動直後に閉じる → 黒画面末尾のエラー行と終了コードを issue へ貼ってください

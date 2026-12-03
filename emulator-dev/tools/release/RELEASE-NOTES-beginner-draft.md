<!--
  ARGENT (fd) 2026-12-03: v0.1.0-alpha8 の release notes。
  alpha7 からの差分:
    - Play Integrity の hand-off を可視化＋完了経路を整備 (ddb9a65 / §66)
    - 起動時の `Missing native symbol: ...PlayIntegrity_nativePlayIntegrityComplete`
      行の削除 (2afdf24 / §67)
    - 同梱ガイドを実測に即して訂正（初回起動の緑「Sign in now」ボタンからサインインできる）(a72fca9 / §65)
    - このリリースノートも zip に同梱
  根拠:
    AGENT-COMMS/messages/2026-12-03-ARGENT-PLAY-INTEGRITY-FIX-E2E.md（§66）
    AGENT-COMMS/messages/2026-12-03-ARGENT-PLAY-INTEGRITY-EVIDENCE-9A.md（§67）
    AGENT-COMMS/messages/2026-12-03-ARGENT-FRESH-INSTALL-SIGNIN-NOW.md（§65）
-->

## v0.1.0-alpha8 — サインインは初回起動の緑のボタンから／Play Integrity の経路を整備

（使い方は alpha7 と同じ 3 ステップです。**alpha7 の zip を使っていれば特に対応は不要**です）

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

### 🎉 alpha7 からの主な変更

**1. Play Integrity の hand-off が「見える」ようになりました（仕様に沿った経路）**

Windows には Google Play Services が無いので、**本物の Play Integrity トークンは
作れません**。alpha8 では port が

- guest に「本物のトークンは無い」と**明示する警告行**をログに出し
- guest 側の失敗通知（`nativeSetIntegrityTokenErrorMessage`）と完了通知
  （`nativePlayIntegrityComplete`。**guest が export しているときだけ**発火）を
  **正しく呼び出せる経路**に整えました

ログに出る行は次の 1 行です:

```
Warn  [MainActivity] requestIntegrityToken: Play Integrity backend unavailable on this Windows port; handing the guest a placeholder token (not a real integrity token)
```

**これは「サインインが止まる」エラーではありません。** そのまま続き、
`device.auth.xboxlive.com/device/authenticate` は **HTTP 200** で通ります（実測）。

**2. 起動時に出ていたエラー行が消えました**

この guest（1.26.62.1）は `nativePlayIntegrityComplete` を export していないため、
登録しても毎回

```
Error [JniSupport] Missing native symbol: Java_com_mojang_minecraftpe_PlayIntegrity_nativePlayIntegrityComplete
```

が出るだけでした（alpha7 まで毎回出ていました）。alpha8 ではその登録を削除したので、
**この行は 0 件**です（実測）。**elog に無い = 問題が無い**、という状態です。

**3. 同梱ガイド（`README-はじめにお読みください.txt`）を実測に即して訂正しました**

alpha7 の zip に入っていたガイドは「初回起動の画面には Sign in ボタンが無い」と
書いていましたが、**新規インストール直後の画面には緑の「Sign in now」ボタンがあり**、
そこから**そのまま**サインインできます（**ワールドを作る必要はありません**）。
実測に基づく訂正です。2 回目以降（welcome 画面を閉じて起動し直した後）に
ボタンが出ない場合の対処（Get started → ワールドを 1 つ作成 → 再起動 →
メニュー「Sign in」）も残しています。

**4. このリリースノートも zip に入れています**（`リリースノート.txt`）

### alpha7 までの主な変更（この zip にも入っています）

- **ブラウザ → ゲームへの自動 hand-over**（`ms-xal-…://` の protocol handler を
  クライアント自身が Windows に登録。**URL のコピペは不要**）
- **Microsoft サインインが既定で有効**
- **guest GL import table を guest ABI（SysV）型付き forwarder へ修正**
  （access violation の真因だった引数 1 レジスタずれの修正）
- **CA バンドル `cacert.pem`（192,334 B）を exe の隣に同梱**し、client と MSA
  （Microsoft アカウント）ライブラリの双方の接続で `CURLOPT_CAINFO` でこのファイルを
  指すように修正。alpha5 までは release の配置で https リクエストが 1 件も成立しません
  でした（`ret=77 / Problem with the SSL CA cert`）。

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

を表示します。**これは alpha6 の zip を使っているときの症状です。alpha8 に更新してください**
（下の「成果物」の zip は alpha8 です）。

### 同梱物

- `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so`
- **TLS 用の `cacert.pem`**（192,334 B / 113 root CAs / curl.se-Mozilla）
- MSYS2 runtime DLL 一式（依存閉包 19 個・`dllclosure.py` で検証済み）
- `Minecraft-Windows.bat` / `launch.ps1` / `README-はじめにお読みください.txt`
- **`リリースノート.txt`**（本ファイル）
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
  進みます**。実測（alpha8 の exe）: `requestIntegrityToken` は起動時に呼ばれ、
  `nativeSetIntegrityToken` は **ちょうど 1 回**呼ばれ、
  偽トークンを載せた `device.auth` は **HTTP 200** で通ります。
  したがって **Play Integrity は現状のサインインの blocker ではありません**。
  なお完了通知 `nativePlayIntegrityComplete` は、**この guest が export していない
  ため原理的に発火しません**（port 側は export されている場合に備えて発火する実装に
  してあります）。
- **サインイン時に「Drowned」「Error Code」が出る場合、PC の時計がずれている可能性**があります。
  Windows の時刻同期（設定 → 時刻と日付 → 時刻を同期）を確認してください。
  内部の署名時刻チェックは ±300 秒を超えると警告を出します。
- **署名が無しの Microsoft アカウント（Microsoft アカウントGov / 組織アカウント）は
  Xbox Live 側で弾かれる**ことがあります。個人用 Microsoft アカウントをお使いください。
- arm64 専用 APK では動きません。x86_64 対応 APK（通常の Intel / AMD 64bit PC 用）をお使いください。

### 検証

- **alpha8 の exe**（新規インストール直後＝データディレクトリが空）で sign-in チェーンを実測:
  - 初回起動の **「WELCOME TO MINECRAFT!」** 画面で緑の **「Sign in now」** を検出・クリック
  - → sisu **200** → 既定ブラウザ起動 → 「Microsoft sign-in」ダイアログ →
    protocol handler 経由で redirect 受理（141 chars）→ `urlOperationSucceeded delivered` →
    `login.live.com/oauth20_token.srf`（400 invalid_grant = 合成 code の正しい拒否）
  - guest の telemetry も `triggerSource: "FirstTimeSignInScreen_OreUI"` を示す
  - client exit code **0**
  - **`Missing native symbol` 0 件** / **`device.auth` HTTP 200**（36 桁の
    `integrityToken` を載せた状態）/ Play Integrity の警告行 1 件
  - 受入ハーネス: `emulator-dev/tools/acceptance/signin-welcome-flow.ps1`（run label `alpha8`）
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
  `Software\Classes` / `shell\open\command` / `cacert.pem` /
  `nativeSetIntegrityTokenErrorMessage` の各文字列が exe 内に存在することを確認
- 出荷 zip そのものを展開 → 実 APK を `apk/` へ投入 → `.bat` を実行
  - 入力（ターミナル操作）は **ゼロ**
- 残るのは **本物の Microsoft アカウントでの人間ログインだけ**（issue #30）。
- 成果物の sha256:
  - `mcpelauncher-client.exe`: `15cf86a533e404f7add8dbe51f5a8676073eab6ce5fc36aa15c2440b9fdfddae`（stripped）
  - `cacert.pem`: 192,334 B
  - zip 全体の sha256 は **このリリースのページ**に載せます（zip は自分自身の
    sha256 を含められないため）

### うまく動かないとき

- Windows が「Windows によって保護されています」「発行元の不明の表示名」と表示する
  → 「詳細情報」→「実行する」を押してください（公式ではないファンプロジェクトのため未署名です）
- **ブラウザが `ms-xal-…` を開こうとして「このリンクを開くアプリがありません」/
  Microsoft Store の案内になる** → alpha6 以前を使っています。**alpha8 に更新**してください。
- 「実行に必要なファイルが N 個見つかりません」と出る → zip がすべて解凍されていません。「すべて展開」し直してから起動してください
- 「DLL が見つかりません」と出る → zip をすべて解凍してから起動してください
- `mcpelauncher-client.exe` を直接起動した → 必ず `Minecraft-Windows.bat` から起動してください
- 起動直後に閉じる → 黒画面末尾のエラー行と終了コードを issue へ貼ってください

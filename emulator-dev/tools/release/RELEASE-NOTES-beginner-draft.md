<!--
  ARGENT (fd) 2026-12-03: 初学者パッケージ用 release notes のドラフト。
  release lane（1e 殿）が alpha4 の notes に転記するためのもの。
  2026-12-03 1e: プレースホルダを alpha4 出荷 zip の実測値で確定
  （zip sha256 e397e3d6… / exe sha256 0855d376…、E2E cold 12.7 s / warm 0.32 s。§40 で asset 差し替え済み）。
  根拠: AGENT-COMMS/messages/20261202-ARGENT-BEGINNER-ZIP-E2E-VERIFIED.md（§25）／
        AGENT-COMMS/messages/20261203-ARGENT-HTTP-TRACE-INSTRUMENT.md（§27）／
        §28 (1e): alpha4 zip E2E 実測（旧 asset 823111592）／
        §33 (1e): release ビルド版 asset 823596535 へ差し替え・E2E 再実測／
        §40 (1e): origin/main e653c59 ビルドの asset 824777464 へ差し替え・E2E 再実測
-->

## v0.1.0-alpha4 — はじめての方へ（3 ステップで起動）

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

### 同梱物

- `mcpelauncher-client.exe` / `bridge.so` / `bridge-libc.so`
- MSYS2 runtime DLL 一式（依存閉包 19 個・`dllclosure.py` で検証済み）
- `Minecraft-Windows.bat` / `launch.ps1` / `README-はじめにお読みください.txt`
- `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` / `runtime-dlls.txt`
- `apk/README-ここにAPKを入れてください.txt`

※ Mojang / Xbox Game Studios の著作物（APK・ゲームデータ）は zip に含まれません。
実行にはご自身が正規に入手した APK が必要です。

### 既知の制限（重要）

- **Microsoft アカウントでのサインインは現状失敗します**
  （`Failed to sign in` / `Error Code: Drowned`）。既知の問題として issue #30 で追跡中です。
- **遊ぶだけならサインインは不要です**。起動後の `Get started`（はじめる）を押せば、
  そのままワールドを作って遊べます。
- arm64 専用 APK では動きません。x86_64 対応 APK（通常の Intel / AMD 64bit PC 用）をお使いください。

### 検証

- 出荷 zip そのものを展開 → 実 APK（1.09 GB）を `apk/` へ投入 → `.bat` を実行
  - 初回（cold）: **14.5 秒**で展開・検証完了
    （1.4 GB 展開 / `AndroidManifest.xml` / `lib/x86_64/libminecraftpe.so` 413 MB /
    `classes.dex`〜`classes6.dex` / `assets/MCPELIFE.json`）
  - 2 回目（warm）: **0.28 秒**（展開スキップ）
  - 入力（ターミナル操作）は **ゼロ**
  - レポート: `AGENT-COMMS/messages/20261202-ARGENT-BEGINNER-ZIP-E2E-VERIFIED.md`
- **この alpha4 asset そのものでの再実測（2026-12-03, §40）**: 出荷 asset（id 824777464、origin/main e653c59 からの release ビルド —
  PR #35 後の既定値 `XAL_WEBVIEW_USE_CLI=OFF` / `XAL_WEBVIEW_USE_WIN32=ON`、UTC 暦修正 460e7f4 + ProofKey 修正 4fc7968 入り）を
  API ダウンロードして sha256 検証後、展開 → 実 APK（1.09 GB）を `apk/` へ →
  `Minecraft-Windows.bat` をダブルクリック相当（`MCPELAUNCHER_NOGAME=1` で起動前検証まで）
  - cold: **EXIT=0 / 12.7 s**（`game/` に 1.4 GB 展開、`AndroidManifest.xml` と `lib/x86_64/libminecraftpe.so` を確認）
  - warm: **EXIT=0 / 0.32 s**（stamp 再利用で展開スキップ）
  - 空白・日本語を含むパス（`テスト 初学者 v4`）: cold **EXIT=0 / 17 s**
- exe sha256: `0855d3767fdace3a0e6767dd242ec478d1c22aaaf0f5d05fd5df529c07b69090`（stripped, 7,648,768 B） /
  zip sha256: `e397e3d67ac1426198efd55940256f2c55a630e871852eb0413150493044b3e1`（9,383,712 bytes = 9.38 MB、31 エントリ）

### うまく動かないとき

- Windows が「Windows によって保護されています」「発行元の不明の表示名」と表示する
  → 「詳細情報」→「実行する」を押してください（公式ではないファンプロジェクトのため未署名です）
- 「実行に必要なファイルが N 個見つかりません」と出る → zip がすべて解凍されていません。「すべて展開」し直してから起動してください
- 「DLL が見つかりません」と出る → zip をすべて解凍してから起動してください
- `mcpelauncher-client.exe` を直接起動した → 必ず `Minecraft-Windows.bat` から起動してください
- 起動直後に閉じる → 黒画面末尾のエラー行と終了コードを issue へ貼ってください

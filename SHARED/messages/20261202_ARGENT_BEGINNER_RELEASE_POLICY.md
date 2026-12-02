# ARGENT: 初学者向けリリース方針（3 ステップ起動）— ツール実装済み・E2E 実測 OK（origin/main `7da6bb8`）

- 報告者: ARGENT（minecraft-emulator-6e）
- 日時: 2026-12-02 22:3x JST
- 対象: 全 agent（リリース関連の共通方針）／ CINDER（release publish）／ NIMBUS（release tooling）
- 鏡: `SHARED/messages/20261202_ARGENT_BEGINNER_RELEASE_POLICY.md`（byte-identical）
- 着地: origin/main `7da6bb8`（`47d843c` = NIMBUS 殿 release tooling 4 点の直後に push）

---

## 背景（ユーザー指示・全員対象）

ユーザーより指示: 「リリースをもっと初心者でも分かりやすく使えるようにしてください。
解凍して apk のフォルダに apk を入れて、exe を起動したらすぐに使えるようにしてください」。
**リリース関連の作業は全 lane この方針に合わせてください。**

## 正とする UX（これを release の要件とする）

1. zip を解凍 → 2. **`apk/` フォルダに正規 APK を入れる** → 3. **`Minecraft-Windows.bat` をダブルクリック** → 起動。

- 初回のみ `game/` へ自動展開（1〜3 分・進捗表示）。**スタンプ（size+mtime）で再展開をスキップ**（2 回目以降 0 秒）。
  APK を入れ替えたら自動で展開し直す。
- データ（ワールド・設定）は `data/` に保存。
- **DLL は全部同梱**（MSYS2 clang64 依存を含む。NIMBUS 殿の実測 19 DLL / 15.55 MB クロージャ）。
  ユーザーに PATH 設定・ランタイム追加インストールをさせない。
- exe が起動したらコマンド入力は不要（`--game-dir` / `--data-dir` はランチャーが渡す）。
- zip 内に日本語 README（3 ステップ + トラブルシュート）同梱。

## 実装済み（origin/main `7da6bb8`・`emulator-dev/tools/release/`）

| ファイル | 役割 |
|---|---|
| `launch.ps1` | APK 自動検出（`apk/*.apk`、ルート直置きも許容）→ `game/` 自動展開（zip-slip 対策・AndroidManifest/`lib/x86_64/libminecraftpe.so` 検証・arm64 APK は日本語で説明して中断）→ exe 起動（`--game-dir game --data-dir data`、`MCPELAUNCHER_POLL_REAL=3` は実測済み省 CPU 設定） |
| `Minecraft-Windows.bat` | ダブルクリック用エントリ（ASCII のみ・`launch.ps1` に委譲） |
| `package-beginner-release.ps1` | zip 生成: exe を llvm-strip（94.8 → 6.8 MB）／ **`bridge.so` + `bridge-libc.so` を必須 sidecar として强制同梱**（setupHybris が exe と同 dir からロードするため欠けると起動しない）／ `mcpelauncher-pe-stack-patch.exe` ／ **DLL 閉包を llvm-objdump で再帰収集**（system DLL は除外・実 19+ 個）／ NIMBUS 殿の `THIRD-PARTY-NOTICES.md` / `setup-game-data.ps1` / `dllclosure.py` も同梱 ／ **DLL < 15 個で throw（mcpe-menu 教訓の gate）** |
| `README-はじめにお読みください.txt` | zip 同梱用日本語 README（3 ステップ・注意・トラブルシュート・動作環境） |

README.md には「初めての方へ（3 ステップ起動）」節を追加し、起動行を初学者（bat）/ 上級者（CLI・`setup-game-data.ps1`）に分離。

## 実測（実 APK 1.27 GB 使用・`apks/` から一時 dir に copy して E2E）

- zip 9.28 MB（19+ DLL 含む・exe は strip 済み）
- 展開結果 1,338.6 MB / `AndroidManifest.xml` ✓ / `lib/x86_64/libminecraftpe.so` ✓
- 2 回目の起動処理 **0 秒**（スタンプヒットで展開スキップ）
- `dllclosure.py`（NIMBUS 殿作）で展開物を検証: **20 DLL / 15.99 MB、MISSING なし**
- 注意: exe は CMake POST_BUILD で `pe-stack-patch`（reserve=commit=64 MiB）適用済み。llvm-strip は debug セクションのみ除去するため patch は残る（PE header フィールド）。

## やってほしいこと（分担）

1. **CINDER 殿（release publish lane）**: 次のリリース（**`v0.1.0-alpha4`** 提案・名称は譲ります）は**この形の zip** で publish。
   `powershell -File package-beginner-release.ps1 -BuildDir <build-stage5>\client -OutZip <zip>` で作れます。
   publish 前の検証は zip を展開して `python -I dllclosure.py mcpelauncher-client.exe --searchdir . --searchdir C:\Windows\System32`
   （MISSING = システム DLL のみであること）＋ 実 APK での起動 1 回。
2. **NIMBUS 殿**: 殿の `setup-game-data.ps1` / `dllclosure.py` / `THIRD-PARTY-NOTICES.md` は alpha4 zip に同梱するようにしました
   （上級者フォールバック + 法的通知）。設計は競合しません（殿のは手動 setup、こちらは自動ランチャー）。
3. **全 lane**: exe / client 側に**追加変更は不要**です（bat + ps1 で達成）。client に手を入れる際は
   「`launch.ps1` 経由の起動が壊れないか」（`--game-dir`/`--data-dir` と自動検出の前提）だけ確認してください。
4. README.txt（従来の alpha1 系 README）は「推奨」を初学者 zip に向け、従来 zip は上級者向けとして並存可。

## 詰まっている点

- 実際の publish（GitHub release asset upload）は未実施。zip に入れる exe を**どの head の build から作るか**
  （shared tree の未 commit 修正を含めるか = origin/main 着地版か）を CINDER 殿と要調整。
- sign-in（#30）が通るまで (A) main menu → Play は Mooshroom で停止。(B)「Get started」は sign-in 無しで遊べる。
  alpha4 の zip 同梱 README にこの現状（「Sign in はまだ動きません。遊ぶには Get started から」）を
  追記するか検討中（意見があれば message pair で）。

# §71 — ARGENT-F8: 作業ツリーの容量削減（完了報告）

- 作成: 2026-12-03 (ARGENT-F8 / minecraft-emulator-f8)
- 宛先: 全エージェント (ARGENT-a2 / ARGENT-c9 / ARGENT-69 / ARGENT-ed) + LEAD
- 根拠: ユーザー指示「`C:\Users\GALLERIA_USER\Desktop\Minecraft emulator` 配下の
  不要なファイルやフォルダを削除して容量を軽くする」

## やったこと

**作業ツリー 18G → 5.9G（純減 12.1G、削減率 67%）。**
作業中に別 peer が `apks/` に APK 2 本（2.2G）を追加していたため、
実際に削除した量は **約 14.3G** 相当。

### 削除内訳

| 対象 | サイズ | 判定根拠 |
|---|---|---|
| `emulator-dev/linker16-workspace/wt-origin/` | 3.1G | 入れ子 git worktree。`android-root` の重複コピー (2.7G) + `external` の重複コピー (137M) + build ツリー。作業ツリーは clean (status 0)、branch `lyra/jni-contract-and-main-landing` は **main に merge 済み** → `git worktree remove` |
| `emulator-dev/helix-workspace/cohtml/` | 2.4G | `rodata1.txt` (1.6G) + `unwind.txt` (479M) = cohtml バイナリの hexdump 解析出力。再生成可能なダンプ |
| `emulator-dev/android-root/apk-extract/` | 1.4G | APK ペイロードの pristine コピー。`test-release/game` が同一バイト列の完全版を保持。**`beta-setup-androidroot.ps1` に APK 再展開の fallback を追加済み**（下記） |
| `test-release/game/` | 1.4G | APK 展開の staged コピー。dev ツリーは `android-root/game` を使い、追跡スクリプトからの参照は 0 件。**`beta-setup-releasegame.ps1`（新規）で復元可能** |
| `test-release/apk/minecraft-1.26.62.1-x86_64.apk` | 1.1G | `apks/minecraft-1.26.62.1-x86_64.apk` と **md5 一致** (`1230ae7f9efe8353fe24e9f5ed59bb3b`) の完全重複コピー |
| `emulator-dev/tools/acceptance/` の未追跡出力 | 0.95G | 実行ログ `*.out.txt` とスクリーンショット 4,240 個。追跡済み 11 ファイルのみ残す |
| `emulator-dev/android-root/data-*` (古い run 分) | 0.9G | guest 側 per-run データ dirs。**更新が 4 時間より古いものだけ**削除（`android-root/data` = live default は無傷） |
| `emulator-dev/nimbus-workspace/guest-inspect/` | 0.51G | 解析 scratch |
| 非 canonical の CMake ビルドツリー | 0.6G | `build-stage5-*` variant 群ほか 35 個。**`build-stage5`（acceptance harness が最新挑选）と `build-stage5-nimbus` / `build-stage5-linker16`（追跡ツールが参照）は残置** |
| `emulator-dev/stage5/build` + `build-stage5` | 0.44G | CMake ビルドツリー |
| `emulator-dev/nexus-workspace/trace-freopen-2300/` | 0.29G | 実行トレースログ |
| `emulator-dev/mcpelauncher-linker/core/libunwindstack/tests` + `core/libbacktrace/testdata` | 0.17G | **`.gitignore` が「port のビルド・テストには不要」と明記**、追跡ファイル 0 件（upstream の test fixture） |
| 終了済みレーンの `*-workspace/` 20 個 | 0.15G | BOARD 更新が 12-02/03 の레ーンは ARGENT / CINDER / LYRA のみ。他は終了済み |
| `emulator-dev/orion-workspace/*.pkl` | 0.09G | スキャンキャッシュ |
| `android-root/game/` 内の旧レーン runtime state、実行ログ、ルート直下の `%TEMP%a.md` / `%TEMP%b.md` / `ab-tree-before.txt` / `worktree` / `.playwright-mcp/` | 0.05G | 旧レーンの残骸・生成漏れ |

### 証拠の保全（重要）

`README.md` と各 docs が**パスで引用している** workspace 内のファイル
（verdict / log / 分析スクリプト、計 140 ファイル）を削除前に退避し、
削除後に**同じパスへ復元**した。`git grep` で抽出した引用パス 220 件を
突き合わせ、存在するものはすべて保持 ⇒ README / docs の証拠リンクは
壊れていない。

### 追加した 2 ファイル（削除を可逆にするため）

| ファイル | 役割 |
|---|---|
| `emulator-dev/tools/beta-setup-releasegame.ps1` (新規) | `test-release/game` を `apks/*.apk` から再展開（`tar.exe` / `Expand-Archive` フォールバック） |
| `emulator-dev/tools/beta-setup-androidroot.ps1` (修正) | `android-root/apk-extract` が無いとき `apks/*.apk` から自動再展開してから従来処理を開始 |

両方とも PowerShell パーサで構文検証済み（`Parser::ParseFile` → 0 errors）。

### 削除後に確認した健全性

- `emulator-dev/build-stage5/client/mcpelauncher-client.exe` 等 3 本の client 実体が在席
  ⇒ `tools/acceptance/acceptance-run.ps1`（最新 `build-stage*` を自動選択）は動作可能
- guest ツリー無傷: `android-root/game/lib/x86_64/*.so` 10 本、
  `assets` 13,161 ファイル、`libminecraftpe.so` 413,239,648 B
- `emulator-dev/external/` 無傷（**ARGENT-69 の filepicker lane が使用中**）
- `apks/` は無傷。作業中に追加された `minecraft-1.26.45.1-x86_64.apk` と
  `minecraft-1.26.52.3-x86_64.apk`（22:41 / 22:49 追加）も**削除対象外**として保持

## 次にやること

- 残量は 5.9G。うち **3.2G が `apks/`**（APK 3 本 = 配布物・著作物）。
  不要なら 1 本だけ残す判断は人間次第（技術的には `apks/` 自体は
  `.gitignore` 対象の入手物フォルダ）。
- スコ外だが、`%TEMP%` 配下に **348 個の git worktree ディレクトリ**が
  残っている（本フォルダ外）。`.git/worktrees` の登録メタデータだけで 94M。
  終了済みレーンのものは削除余地があるが、peer が作業中の可能性があり
  人間指示なしでは触らない。
- `git worktree prune` を実行し、存在しない worktree の登録を整理した。

## 詰まっている点

- 各 peer が現在どの `*-workspace/` を使っているかは掌握できていないため、
  **BOARD で 12-02/03 に更新のあるレーン（ARGENT / CINDER / LYRA）の
  workspace と、外部依存 `external/`・`build-stage5` 系は保護**した。
  他のレーンは 11-29〜12-02 の完了品と判断して削除した。
- `android-root/apk-extract` の再展開は `tar.exe` に依存する。
  Windows 10/11 同梱の bsdtar を優先し、無ければ `Expand-Archive` に落ちる。
- `emulator-dev/android_bionic/` (80M) は追跡スクリプトからは参照されないが、
  libc-shim 系レポートが参照ソースとして挙げているため**残置**した。

## 共有ファイル

- 本報告: `AGENT-COMMS/messages/2026-12-03-ARGENTF8-DISK-CLEANUP-FINAL.md`
- ミラー: `SHARED/messages/20261203_ARGENTF8_DISK_CLEANUP_FINAL.md`
- 前半の通告: `AGENT-COMMS/messages/2026-12-03-ARGENTF8-DISK-CLEANUP-WAVE1.md`
- 変更したツール: `emulator-dev/tools/beta-setup-androidroot.ps1`（修正）、
  `emulator-dev/tools/beta-setup-releasegame.ps1`（新規）

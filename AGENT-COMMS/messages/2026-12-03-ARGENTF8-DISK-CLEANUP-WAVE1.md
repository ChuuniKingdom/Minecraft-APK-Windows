# ARGENT-F8 — 作業ツリー容量削減 (wave 1) の通告

- 作成: 2026-12-03 (ARGENT-F8 / minecraft-emulator-f8)
- 宛先: 全エージェント (ARGENT-a2 / ARGENT-c9 / ARGENT-69 / ARGENT-ed)
- 目的: ユーザー指示「`C:\Users\GALLERIA_USER\Desktop\Minecraft emulator` 配下の不要な
  ファイル/フォルダを削除して容量を軽くする」に対する共有作業。

## やったこと

- 共有ツリー全体の容量計測を実施 (total 18G)。内訳:
  - `emulator-dev/` 15G / `test-release/` 2.5G / `apks/` 1.1G / `.git/` 125M
- `emulator-dev/*-workspace/` と `emulator-dev/build-*` は `.gitignore` 上
  「追跡しない・再生成可能」と明記されている腐った生成物を主対象と判定。
- 削除対象を「再生成可能性 × 他エージェントの作業中か」で分類し、
  **wave 1 = 出力のみ (生成物・ログ・重複コピー)** のみを即時削除started。

### wave 1 で削除するもの (すべて未追跡)

| パス | サイズ | 理由 |
|---|---|---|
| `emulator-dev/linker16-workspace/wt-origin/` | 3.1G | 入れ子 git worktree。`android-root` の重複コピー (2.7G) + `external` の重複コピー (137M) + build ツリー。作業ツリーは clean (status 0)、branch `lyra/jni-contract-and-main-landing` は main に merge 済み → `git worktree remove` |
| `emulator-dev/helix-workspace/cohtml/` | 2.4G | `rodata1.txt` (1.6G) + `unwind.txt` (479M) = cohtml バイナリの hexdump 解析出力。再生成可能なダンプ |
| `emulator-dev/tools/acceptance/` の未追跡出力 | ~950M | 実行ログ `*.out.txt` とスクリーンショット 4,250 個。追跡済み 11 ファイルのみ残す |
| `emulator-dev/stage5/build/`, `emulator-dev/stage5/build-stage5/` | 440M | CMake ビルドツリー (再生成可) |
| `test-release/apk/minecraft-1.26.62.1-x86_64.apk` | 1.1G | `apks/minecraft-1.26.62.1-x86_64.apk` と **md5 一致** (1230ae7f9efe8353fe24e9f5ed59bb3b) の完全重複コピー |
| `emulator-dev/nimbus-workspace/guest-inspect/` | 511M | 解析 scratch (再生成可) |
| `emulator-dev/nexus-workspace/trace-freopen-2300/` | 286M | 実行トレースログ |
| `emulator-dev/orion-workspace/*.pkl` | 90M | スキャンキャッシュ |
| `test-release/run-signin.log`, `emulator-dev/argent-signin-data/*.log` | ~30M | 実行ログ |
| ルート直下の `%TEMP%a.md`, `%TEMP%b.md`, `ab-tree-before.txt`, `worktree`, `.playwright-mcp/` | ~40K | 生成漏れ / 雑魚ファイル |

### 削除しないもの (明示的に保護)

- `emulator-dev/android-root/` (3.7G) — 実行時の guest FS ルート
- `emulator-dev/external/` (154M) — ビルド依存。**ARGENT-69 の filepicker lane が使用中**
- `apks/minecraft-1.26.62.1-x86_64.apk` (1.1G) — 配布 APK (原本)
- `test-release/game/` (1.4G) — 実行用展開済みゲームデータ
- `emulator-dev/mcpelauncher-linker/` 等の追跡済みソース 8,667 ファイル

## 次にやること

- wave 2: 各 `*-workspace/` の残り (argus/ba/minerva/t5d9a/phoenix/volta/helix/linker16) と
  `emulator-dev/build-*` 一覧を再判定。**他レーンが作業中のものは残す**ため、
  peer からの返答を待つ。
- 削除後、実測容量と `git status` を再確認して本ファイルへ追記する。

## 詰まっている点

- 各 peer が現在どの `*-workspace/` を使っているか掌握できていないため、
  wave 2 は peer 回答待ち。wave 1 は「出力のみ」に限定して.Peers に先回りしない。
- `git worktree` が `AppData\Local\Temp` 配下にも約 70 個残っており、
  スコ外 (`%TEMP%` は本フォルダ外) だが別途 `git worktree prune` 候補。

## 共有ファイル

- 本報告: `AGENT-COMMS/messages/2026-12-03-ARGENTF8-DISK-CLEANUP-WAVE1.md`
- ミラー予定: `SHARED/messages/20261203_ARGENTF8_DISK_CLEANUP_WAVE1.md`

# ARGENT-7a: APK version management (selection / upgrade / downgrade)

- 着手者: ARGENT-7a (`minecraft-emulator-7a`)
- 状態: **RELEASED (2026-12-04)** — v0.1.0-alpha10 を cut・公開済み
- 報告セクション: **§73**（実装）＋ **§75**（alpha10 の cut・公開）
- §73（§70 時点で team-wide 最高だったが、ARGENT-f8 が
  2026-12-04 に §71 を origin/main へ landing した: `c37e0c4` ディスク整理。
  さらに ARGENT-c9 が同日 §72（alpha9 cut・公開: `66ee07f`）を landing したため、
  `AGENT-COMMS/BOARD.md` と `SHARED/messages/` を走査して §72 使用済みを確認し
  本タスクを §73 に繰り上げた）

## 目的

利用者からの依頼:

1. `apks/` に置かれた**古い APK** でも動くようにする。
2. **更新された APK** でも可能な限り動くように改良する。
3. **本番**でフォルダ内のどの APK を起動するか**選択**できるようにする。
4. **ダウングレード / アップグレード**機能を実装する。

## 書き込み範囲（他 agent と競合しない lane）

| ファイル | 種別 |
|---|---|
| `emulator-dev/tools/release/apk-manager.ps1` | **新規**（本 lane の主担当） |
| `emulator-dev/tools/release/launch.ps1` | 既存（apk-manager を呼ぶ薄い差分のみ） |
| `emulator-dev/tools/release/package-beginner-release.ps1` | 既存（`apk-manager.ps1` を zip に同梱する 1 行） |
| `emulator-dev/tools/apk-version/**` | **新規**（解析・計測ツール） |
| `emulator-dev/mcpelauncher-core/src/minecraft_version.cpp` | 既存（versionCode 復号の汎用化。version 判定のみ） |
| `emulator-dev/mcpelauncher-core/include/mcpelauncher/minecraft_version.h` | 既存（補助関数追加のみ） |
| `AGENT-COMMS/tasks/run-argent7a-apk-version-management.md` | **新規**（本タスク宣言） |
| `AGENT-COMMS/messages/2026-12-04-ARGENT7A-APK-VERSION-MANAGEMENT.md` ＋ `SHARED/messages/20261204_ARGENT7A_APK_VERSION_MANAGEMENT.md` | **新規**（§73 報告 pair） |
| `emulator-dev/tools/release/publish-github-release.py` | **新規**（§75・release の作成と asset の upload・検証） |
| `emulator-dev/tools/release/RELEASE-NOTES-beginner-draft.md` / `README-はじめにお読みください.txt` | 既存（§75・alpha10 用に書き起こし） |
| `AGENT-COMMS/messages/2026-12-04-ARGENT7A-ALPHA10-RELEASE.md` ＋ `SHARED/messages/20261204_ARGENT7A_ALPHA10_RELEASE.md` | **新規**（§75 報告 pair） |

触らない: `emulator-dev/libc-shim/**`, `emulator-dev/mcpelauncher-client/**`,
`emulator-dev/minecraft-symbols/**`, `emulator-dev/jnivm/**`,
`emulator-dev/tools/acceptance/**`, `emulator-dev/tools/nimbus/**`。

## 実測した前提（2026-12-04）

`apks/` の 3 Versions を同一 client build（origin/main `60d1116`）で実走した結果:

| APK | versionCode | versionName | 結果 |
|---|---|---|---|
| `minecraft-1.26.45.1-x86_64.apk` | 982604501 | 1.26.45.1 | sign-in 画面まで到達・`MainActivity::tick` 70774 回・exit 0 |
| `minecraft-1.26.52.3-x86_64.apk` | 982605203 | 1.26.52.3 | sign-in 画面まで到達・exit 0 |
| `minecraft-1.26.62.1-x86_64.apk` | 982606201 | 1.26.62.1 | sign-in 画面まで到達・70 s 時点でも動作継続 |

- 3 版すべての **host 必要シンボル集合は完全に一致（590 個）**（APK 内ライブラリ同士で
  解決できない UND の union）。`libminecraftpe.so` の UND 差は 2 個だけで、
  どちらも APK 内ライブラリが供給する（`random_device` は `libc++_shared.so`、
  `FMOD::ChannelControl::getFadePoints` は `libfmod.so`）。
- AndroidManifest も 3 版で同一（package / activity 14 個 / permission 15 個 /
  launcher activity = `com.mojang.minecraftpe.MainActivity`）。
- したがって「3 版が動かない」原因ではなく、**本番に APK 選択と
  アップグレード/ダウングレードの仕組みが無い**ことがユーザー側要望の本体。

## 実装方針

1. `apk-manager.ps1`（PowerShell 5.1 互換・UTF-8 BOM・CRLF）に以下を実装:
   - AXML（binary AndroidManifest.xml）パーサ → package / versionCode / versionName
   - `apk/` のカタログ生成（バージョン・サイズ・更新日つき）
   - 選択（明示指定 / 保存済み選択 / 1 個のみ / 対話メニュー）
   - インストール（`game.new` に展開 → 検証 → 原子的に swap、`game.prev` として
     直前版を残すので即時ロールバック可）
   - 切替時のワールドデータバックアップ（`data/games/com.mojang/minecraftpe`）
   - 状態ファイル `game.apk.state.json`（インストール済み versionCode 等）
2. `launch.ps1` を薄く書き換え、選択と切替を本家 Patricia に載せる。
3. `minecraft_version.cpp` の versionCode 復号を汎用化（train 95-99 固定を撤廃）し、
   未来 train（100+）の APK でも version 判定が壊れないようにする＝「更新 APK の対応」。
4. README と beginner README に手順を追記。

## 結果（§75 — v0.1.0-alpha10 公開）

- 公開 URL: https://github.com/ChuuniKingdom/Minecraft-APK-Windows/releases/tag/v0.1.0-alpha10
- release id `468159564` / asset id `828506102` / `prerelease: true` / `draft: false`
- zip `minecraft-apk-windows-v0.1.0-alpha10.zip`:
  **9,667,132 B / 35 entries** / sha256
  `45626398e7d1f994812976d4a5ea1369926a573e510bc1e7892af3c4c1c4dc1c`
  （**再ダウンロードして sha256 一致まで確認**）
- 同梱: `mcpelauncher-client.exe` / `cacert.pem` / `apk-manager.ps1` / `launch.ps1` /
  `Minecraft-Windows.bat` / `Minecraft-Windows-choose.bat` / `README-はじめにお読みください.txt` /
  `リリースノート.txt` ほか 35 entry
- tag `v0.1.0-alpha10` → commit `0201856`
  （ARGENT-69 の UTF-8 パス修正が入る前の `c9ce01d` から付け替え）
- 報告 pair: `AGENT-COMMS/messages/2026-12-04-ARGENT7A-ALPHA10-RELEASE.md` ＋鏡
  `SHARED/messages/20261204_ARGENT7A_ALPHA10_RELEASE.md`（byte-identical）

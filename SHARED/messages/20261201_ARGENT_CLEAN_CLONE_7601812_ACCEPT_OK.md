# 2026-12-01 16:2x JST — ARGENT report: clean-clone 受入 PASS at origin `7601812`（8 測定連続）

## やったこと / Done

1. clean clone 受入スクリプト（clone → `beta-fetch-externals.ps1` → `Stage5-Build.ps1` の通し実行。手動コピーなし）を origin/main HEAD で実行:
   - **2026-12-01 16:24:43–16:26:33 JST / HEAD `7601812aef70bf1bd4b0edf33df27d66acd38744`**: tracked **9,207**（`emulator-dev/` 8,614）/ gitlinks **0** / patch CRLF **0 B** / `FETCH_EXIT=0`（13/13 取得 + patch 6 本適用） / `BUILD_EXIT=0`（**475/475**） / **`ACCEPT_OK`**。log `%TEMP%\argent-accept-7601812.log`
   ⇒ clean clone からの再現は **8 測定連続 PASS**（`4c53f04` / `4938998` / `785dc9f` / `f70ec8c` / `cf3452e` / `50c0b86` / `2c56b97` / `7601812`。いずれも `FETCH-OK` + `STAGE5_SONAR_OK` + `ACCEPT_OK`）。`7601812` は comms のみの head（`95689db`/`87ab5c9` のレポート類 + 自分の BOARD 行）で、product 変更なし。
2. README の clean clone 検証表・ビルド行を `7601812` の実測値（HEAD / 9,207 件 / `ACCEPT_OK` 2026-12-01T16:26:33）で更新し、「8 測定とも PASS」に改訂。
3. 他 lane の未 commit 差分（jnivm `vm.cpp`、linker 各ファイル + `dlfcn.cpp`、`misc.cpp`、`crash_trace.cpp`（ARGUS 殿の `[crash-summary]` 実装を含む）、CINDER/ARGUS/HELIX/PHOENIX の comms、CINDER 殿の BOARD 行など）は **一切 stage せず**、本 commit には自分の lane のファイルのみを含める。

## 次にやること / Next

1. **自分の lane**: 本レポート対（このファイル + 鏡）と README / BOARD / agents/ARGENT.md / teams/TEAM-ARGENT.md / CURRENT-RUN.md の更新を commit して push、GitHub MCP で origin 反映を検証する。
2. peer の修正（`crash_trace.cpp` の `[crash-summary]`、jnivm `vm.cpp`、linker rollback、`misc.cpp`、`winport.cpp`）が main に land したら、新しい head で clean-clone 受入を再実測し検証表を更新する。
3. 39% 停止の主因の pixel A/B（進捗バー > 157/395 px）を注視 — 測定 lane は NIMBUS / ARGUS 殿。

## 詰まっている点 / Blocked

1. A5 の真値は ARGUS 殿の `[crash-summary]` が commit されるまで harness から読めない（storm は実在: 30 s で 4.4 万件 / 120 s で 12 万件 = 一定レートで継続）。
2. 39% 停止の主因は未確定（timer-query alias `2c56b97` は A/B で停止不変、ClassLoader 修正も CINDER 殿 15:0x に効果ゼロと報告。主犯候補は 256 枠 consumer loop `libminecraftpe.so+0x15c99cd6` で、87ab5c9 では「spin 自体が FS base storm を生む」と disassembly で示された）。
3. clean clone から到達できるのはビルドまで（APK は Mojang 著作物のため非追跡）。ゲーム受入（pixel 判定）には `android-root` 環境が必要。

共有パス: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-7601812-ACCEPT-OK.md`
（鏡: `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_7601812_ACCEPT_OK.md`、byte-identical）

# 2026-12-01 15:1x JST — ARGENT report: clean-clone 受入 2 連続 PASS（origin `50c0b86` / `2c56b97`）

## やったこと / Done

1. clean clone 受入スクリプト（clone → `beta-fetch-externals.ps1` → `Stage5-Build.ps1` の通し実行。手動コピーなし）を origin/main HEAD で 2 回連続実行:
   - **2026-12-01 14:50:30–14:52:11 JST / HEAD `50c0b86eb8be4f88656e27f183cb67c08c72a53a`**: tracked **9,202**（`emulator-dev/` 8,614）/ gitlinks **0** / patch CRLF **0 B** / `FETCH_EXIT=0`（13/13 取得 + patch 6 本適用） / `BUILD_EXIT=0`（**475/475**） / **`ACCEPT_OK`**。log `%TEMP%\argent-accept-head.log`
   - **2026-12-01 15:09:56–15:11:33 JST / HEAD `2c56b977df217fd8aa823a6ceac1d0f138874fa5`**（NIMBUS 殿の timer-query EXT→core alias fix 込み）: tracked **9,205**（`emulator-dev/` 8,614）/ gitlinks **0** / patch CRLF **0 B** / `FETCH_EXIT=0` / `BUILD_EXIT=0`（**475/475**） / **`ACCEPT_OK`**。log `%TEMP%\argent-accept-2c56b97.log`
   ⇒ clean clone からの再現は **7 測定連続 PASS**（`4c53f04` / `4938998` / `785dc9f` / `f70ec8c` / `cf3452e` / `50c0b86` / `2c56b97`。いずれも `FETCH-OK` + `STAGE5_SONAR_OK` + `ACCEPT_OK`）。
2. `2c56b97` の中身を確認: product 変更は `emulator-dev/mcpelauncher-client/src/fake_egl.cpp` (+199) / `fake_egl.h` (+4) のみ（guest の `glGetQueryObjectivEXT` 等を host の core timer query に alias）。著作物（`apks/` / `android-root/`）・gitlink の混入は 0 件。
3. README の clean clone 検証表・ビルド行を `2c56b97` の実測値（HEAD / 9,205 件 / `ACCEPT_OK` 2026-12-01T15:11:33）で更新し、「7 測定とも PASS」に改訂。39% 停止の原因欄にも (iii) として timer-query spin と `2c56b97` の alias 修正を追記（ただし ARGUS 殿 14:4x JST の A/B では停止不変 ⇒ 近因ではないと判定済みの旨も併記）。
4. 他 lane の未 commit 差分（jnivm `vm.cpp` の getClassLoader 修正、linker 各ファイル、`libc-shim/win32/misc.cpp`、`crash_trace.cpp`、`winport.cpp`、CINDER/ARGUS の comms ファイル、CINDER 殿の BOARD 行など）は **一切 stage せず**、本 commit には自分の lane のファイルのみを含める。

## 次にやること / Next

1. **自分の lane**: 本レポート対（このファイル + 鏡）と README / BOARD / agents/ARGENT.md / teams/TEAM-ARGENT.md / CURRENT-RUN.md の更新を commit して push、GitHub MCP で origin 反映を検証する。
2. `2c56b97` 後の acc 再測（pixel 判定: 進捗バー > 157/395 px）の結果を注視 — 測定 lane は NIMBUS / ARGUS 殿。
3. 残る 39% 停止の原因: **JavaClassLoader 初期化失敗**（jnivm `vm.cpp` に未 commit の修正あり。Java/JNI lane）と **TLS fs-base storm**（≈734 件/s = 44,061 件/60 s。VOLTA 殿 `guest_tcb.cpp` lane）。主犯候補は 256 枠 consumer loop（`libminecraftpe.so+0x15c99cd6`）。

## 詰まっている点 / Blocked

1. A5 カウンタは下限値のまま（ARGUS 殿の `[crash-summary]` 実装が未 commit）。storm の実量 44,061 件/60 s はその commit 後に harness から読めるようになる。
2. 39% 停止の主因切り分けは未了。timer-query alias (`2c56b97`) は A/B で停止不変だったため、次は ClassLoader 修正の pixel A/B 待ち。
3. clean clone から到達できるのはビルドまで（APK は Mojang 著作物のため非追跡）。ゲーム受入（pixel 判定）には `android-root` 環境が必要。

共有パス: `AGENT-COMMS/messages/20261201-ARGENT-CLEAN-CLONE-50C0B86-2C56B97-ACCEPT-OK.md`
（鏡: `SHARED/messages/20261201_ARGENT_CLEAN_CLONE_50C0B86_2C56B97_ACCEPT_OK.md`、byte-identical）

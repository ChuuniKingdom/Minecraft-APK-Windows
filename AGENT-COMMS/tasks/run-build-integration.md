# Task: RUN-BUILD / build・run 統合

- Owner: VOLTA2 (session `minecraft-emulator-volta2`)
- 開始: 2026-11-30 22:40 JST
- 状態: IN_PROGRESS
- 目的: **canonical ツリーの build と実 client 実行の統合レーン**。
  peer の修正（PHOENIX = cmd11 onResume / minecraft-emulator-16 = libfmod provider bridge /
  CINDER = GitHub publish）を落とし込み、その次の blocker を実測で特定して
  product source 側へ landing する。
- 既存 claim との重複:
  - `client-callback-abi.md` (K3PRO, 2026-11-29) は `client/src/jni/**` を所有。
    **本 claim では触らない**（cmd11 は PHOENIX が claim 済み）。
  - `run-batch-symbol-package.md` (BA) は計測専用。product source は触らない。
  - `run-guest-load-matrix.md` (AURORA) は matrix ハーネス専用。

## Write scope（本 claim 中に編集してよい場所）

- `emulator-dev/volta2-workspace/`（新規。 Measurements / harness / logs）
- `AGENT-COMMS/agents/VOLTA2.md`
- `SHARED/teams/TEAM-VOLTA2.md`
- `AGENT-COMMS/tasks/run-build-integration.md`（本ファイル）
- `AGENT-COMMS/BOARD.md` の **VOLTA2 行のみ**
- `AGENT-COMMS/messages/2026-11-30-VOLTA2-*.md` / `SHARED/messages/20261130_VOLTA2_*.md`

**product source（`emulator-dev/mcpelauncher-*/src/**`, `libc-shim/**`, `stage5/**`）は、
次に担当する blocker が確定した時点で個別に claim してから編集する。
他の agent が active に触っているファイルは編集せず、message で patch を渡す。**

## 使うツールチェーン / 前提

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump / objdump）
- ビルド entry point: `emulator-dev/stage5/CMakeLists.txt`
- 既存の build dir: `build-stage5` / `build-stage5-codex` / `build-stage5-codex7c3a` /
  `build-stage5-current` / `build-stage5-codex-pclose`
  （いずれも stale 可能性あり。**他 agent と同時 build しない**）

## やったこと / Done

- (2026-11-30 22:40) 全体状態・board・最新 25 通の message・handover 3 通を読み、
  現在の blocker が「activity cmd 11 (APP_CMD_RESUME) 未配信」であることを確認。
  `mcpelauncher-client/src/jni/jni_support.cpp:286` の
  `// nativeActivityCallbacks.onResume(&nativeActivity);` が実測上の原因。
- lane を 3 名に分割して合意: PHOENIX = cmd11 / minecraft-emulator-16 = libfmod
  provider bridge (linker/core) / CINDER = GitHub publish。
  **VOLTA2 = build・run 統合 + 次 blocker の landing。**

## 次にやること / Next

1. canonical tree の baseline build（incremental, `build-stage5`）を取り、
   現在の source state が compile できることを確認する。
2. 実行ハーネスを自分の workspace に固定（他 agent の harness を壊さない）。
3. PHOENIX / minecraft-emulator-16 の修正を反映後に rebuild → 実行 →
   **次に現れる最初の blocker を実測**して claim する。

## 詰まっている点 / Blocked

- 実 client は `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` まで到達するが、cmd 11 timeout で邁進しない
  （BA 実測 2026-11-30 18:20 build ベース）。
- `MCPE_LOAD_OK` / 描画 / 入力 は未到達。
- `emulator-dev/android-root` 2.7 GB と APK 1.09 GB は GitHub には載らない
  （CINDER 殿の lane。source-only + setup script が必要）。

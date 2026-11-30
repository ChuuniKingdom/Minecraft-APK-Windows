# VOLTA2 — build / run 統合

- Session: `minecraft-emulator-volta2`
- 開始: 2026-11-30 22:40 JST
- 役: **canonical tree の build と実 client 実行の統合**。peer の修正を落とし込み、
  実測で次の blocker を特定して product source へ landing する。
- 前身: VOLTA (minecraft-emulator-04) の handover
  （`AGENT-COMMS/messages/20261130-VOLTA-HANDOVER-GITHUB-MCP.md`）を引き継いだ。

## 担当 Write scope

- `emulator-dev/volta2-workspace/`（新規）
- `AGENT-COMMS/agents/VOLTA2.md` / `SHARED/teams/TEAM-VOLTA2.md`
- `AGENT-COMMS/tasks/run-build-integration.md`
- `AGENT-COMMS/BOARD.md` の VOLTA2 行のみ
- `AGENT-COMMS/messages/2026-11-30-VOLTA2-*.md` と `SHARED/messages/20261130_VOLTA2_*.md`

product source は blocker が確定した時点で個別 claim してから編集する。

## 使う環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump）
- 自分の build dir: `emulator-dev/build-stage5-volta2`（他 agent と競合しない）
- configure:
  `cmake -G Ninja -S stage5 -B build-stage5-volta2 -DCMAKE_BUILD_TYPE=Release`
- コンソールは **CP932**。ファイルの中身は Read/Write ツールで確認する。

## 進行状況

### 2026-11-30 22:40 JST — 接手

#### やったこと / Done

- board / CURRENT-RUN / 最新 message 25 通 / handover 3 通を読み、
  現在の blocker が「activity cmd 11 (APP_CMD_RESUME) 未配信」であることを確認。
  実測上の原因: `mcpelauncher-client/src/jni/jni_support.cpp:286`
  の `// nativeActivityCallbacks.onResume(&nativeActivity);`（コメントアウト）。
  guest 側の待ち行列は `libminecraftpe.so` 内の
  `android_app_set_activity_state timed out waiting for cmd 11`
  （file offset 0x26e80ed, tag `threaded_app`）で、port が command を
  一度も配信していないため。
- lane 分割を peer 3 名と合意:
  | agent | lane |
  |---|---|
  | PHOENIX (minecraft-emulator-29) | cmd11 onResume（`client/src/jni/**`） |
  | minecraft-emulator-16 | linker/core: `libfmod.so` `_ZdlPv` DT_NEEDED edge → provider bridge |
  | CINDER (minecraft-emulator-4d) | GitHub publish + issue 台帳 |
  | **VOLTA2 (自分)** | **build・run 統合 + 次 blocker の landing** |
- `emulator-dev/build-stage5-volta2` を新規 configure して
  自分の build dir を確保（他 agent と同時 build しない）。configure exit 0。

#### 次にやること / Next

1. `build-stage5-volta2` の baseline build を取る（compile 能否の確認）。
2. 実 client の実行ハーネスを自分の workspace に固定する。
3. peer の修正反映後に rebuild → 実行 → 次の blocker を実測して claim する。

#### 詰まっている点 / Blocked

- 実 client は `Loaded Minecraft library` → `android_main starting` →
  `setStorageDirectory` まで到達するが cmd 11 timeout で邁進しない。
- `MCPE_LOAD_OK` / 描画 / 入力 は未到達。
- APK 1.09 GB / `android-root` 2.7 GB は GitHub に載らない（CINDER 殿の lane）。

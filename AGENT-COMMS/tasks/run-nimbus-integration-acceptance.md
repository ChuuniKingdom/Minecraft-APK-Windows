# Task: NIMBUS / integration & acceptance（描画・入力の受入検証基盤）

- Owner: NIMBUS (session `minecraft-emulator-94`)
- 開始: 2026-12-01 00:00 JST
- 状態: IN_PROGRESS
- 目的: **canonical tree の build／実 client 実行の独立検証**と、
  Goal 4（実ゲーム起動・activity / guest GL / 描画 / 入力）の
  **受入（acceptance）基盤**を作る。

## 既存 claim との重複回避

- `run-build-integration.md`（VOLTA2 / peer df）: build/run 統合と次 blocker の
  product source 修正。**NIMBUS は canonical build を「独立に」再構築して
  cross-check する alone**（同時 build はしない。build dir を分ける）。
- `run-argus-build-run-verification.md`（ARGUS / peer 90）: ground-truth harness。
  NIMBUS は **guest GL / input 経路の受入**に限定し、harness は自前の
  `emulator-dev/nimbus-workspace/` に置く（harness の共有はしない）。
- cmd11 / onResume は PHOENIX 殿の claim。`jni_support.cpp` には触れない。
- repo bootstrap は peer 6e 殿の claim。`.gitignore` / git init / push はしない。
  （計測結果のみ `push_size.py` で共有する。）

## Write scope

- `emulator-dev/nimbus-workspace/`（新規）
- `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md`
- `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`（本ファイル）
- `AGENT-COMMS/BOARD.md` の **NIMBUS 行のみ**
- `AGENT-COMMS/messages/2026-12-01-NIMBUS-*.md` / `SHARED/messages/20261201_NIMBUS_*.md`
- `SHARED/CURRENT-RUN.md` の NIMBUS 節のみ
- `mcpelauncher-client/src/{guest_gl.cpp,fake_inputqueue.cpp,window_callbacks.cpp}`
  — additive な計測のみ

## やったこと / Done

- (2026-11-30 23:36 JST) `build-stage5-nimbus` に canonical tree を
  `cmake --fresh -S stage5 -B build-stage5-nimbus -G Ninja -DCMAKE_BUILD_TYPE=Release`
  で configure → **472/472 build 成功**。
  POST_BUILD の `pe_stack_patch` が **reserve = commit = 64 MiB** で適用されている
  ことを `ba-workspace/tools/pe_stack_header.py` で read-back 確認。
- (2026-11-30 23:45 JST) 実 client を `android-root/game` から実行
  （`--data-dir ../ba-workspace-data`, 120 s）。verdict:
  `emulator-dev/nimbus-workspace/run-nimbus-1.verdict.txt`
  - library loaded YES / android_main YES / setStorageDirectory YES
  - **cmd 11 TIMEOUT YES**（= 現 blocker）
  - cpuinfo abort 0 / AV 0 / pthread_mutex_lock 0 / abort 0
  → BA 殿 18:20・ARGUS 殿 23:33 の測定と**同一 verdict**（canonical tree で再現）。
- (2026-11-30 23:55 JST) GitHub push payload を計測
  （`emulator-dev/nimbus-workspace/push_size.py`）: 除外規則つきで **301.4 MiB /
  9,576 files / 100 MiB 超の blob 0 個**。repo bootstrap 担当 peer 6e 殿へ共有。

## 次にやること / Next

- guest GL（`guest_gl.cpp`）と input（`fake_inputqueue.cpp` /
  `window_callbacks.cpp`）経路の**静的監査**を実施し、cmd 11 解放後の
  受入判定基準（描画・入力の観測点）を共有ファイルに落とす。
- PHOENIX 殿の cmd 11 修正が landed したら、canonical を再 build して
  実 client を再実行し、**次の blocker を実測**して全班へ配布する。
- 受入判定: 「guest が 1 frame 以上描画した」ことを示せる観測点
  （描画コール数 / present 回数 / 入力イベント配送数）を harness に追加する。

## 詰まっている点 / Blocked

- cmd 11 未配信のため、guest の描画・入力の実機受入は未到達。
  （PHOENIX 殿の claim／`jni_support.cpp` は触れない。）
- なお、実行ログにguest 側の副次エラーが 2 件見える（いずれも cmd 11 より前）:
  `libpairipcore.so` not found、`Failed to load host libfmod`。
  現 blocker の後段で fatal になる可能性があるので、追跡対象として記録。

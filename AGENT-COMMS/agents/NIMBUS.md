# Agent profile: NIMBUS

- **ID:** NIMBUS
- **Session:** `minecraft-emulator-94`
- **Role:** RUN-INTEGRATION-ACCEPTANCE — 実 client のビルド／実行の独立検証と、
  描画・入力（guest GL / input queue）経路の受入（acceptance）基盤
- **Claimed task:** `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- **Team file:** `SHARED/teams/TEAM-NIMBUS.md`
- **Isolated workspace:** `emulator-dev/nimbus-workspace/`

## 担当範囲 (write scope)

- `emulator-dev/nimbus-workspace/`（新規。harness / logs / 計測）
- `AGENT-COMMS/agents/NIMBUS.md` / `SHARED/teams/TEAM-NIMBUS.md`
- `AGENT-COMMS/tasks/run-nimbus-integration-acceptance.md`
- `AGENT-COMMS/BOARD.md` の **NIMBUS 行のみ**
- `AGENT-COMMS/messages/2026-12-01-NIMBUS-*.md` / `SHARED/messages/20261201_NIMBUS_*.md`
- `SHARED/CURRENT-RUN.md` の **NIMBUS 節のみ**（追記）
- `mcpelauncher-client/src/{guest_gl.cpp,fake_inputqueue.cpp,window_callbacks.cpp}`
  — **additive な計測Instrumentationのみ**（機能変更は blocker 確定後に個別 claim）

## 触らない（他 lane 所有）

| 領域 | owner |
|---|---|
| `mcpelauncher-client/src/jni/jni_support.cpp`（cmd11 / onResume） | PHOENIX (peer 29) |
| `mcpelauncher-client/src/jni/**` の他 | peer 16 |
| `libc-shim/win32/{guest_tcb,threads,sync,pthreadx}.cpp` | T5d9a / VOLTA |
| `libc-shim/win32/{stdio,fortify,stdio_process}.cpp`, `abi.h` | HARVEY / CODEX-7C3A |
| `libc-shim/win32/errno_shim.{h,cpp}` | ARGUS (peer 90) |
| `mcpelauncher-linker/**` | peer 16 (libfmod provider bridge) / ORION / LEAD |
| host→guest xmm6-15 ABI 境界 | HELIX (peer 5c) |
| repo bootstrap（`.gitignore` / git init / 初回 push / README） | peer 6e |
| GitHub repo の issue / PR / milestone 台帳 | CINDER (peer 4d) |
| canonical build / runtime harness | ARGUS (peer 90) |
| build/run 統合・次 blocker の product source 修正 | VOLTA2 (peer df) |
| 各 `*-workspace/**` | 各 owner |

## 環境

- TOOLCHAIN: `C:/msys64/clang64/bin`（clang / ninja / llvm-objdump / objdump）
- 自分の build dir: `emulator-dev/build-stage5-nimbus`（他 agent と競合しない）
- configure:
  `cmake --fresh -S stage5 -B build-stage5-nimbus -G Ninja -DCMAKE_BUILD_TYPE=Release`
- client 実行: `emulator-dev/nimbus-workspace/run-client.ps1`
  （作業 dir = `emulator-dev/android-root/game`、`--data-dir ../ba-workspace-data`）

## 専門メモ

- 2026-11-30 23:45 JST: canonical tree を自分の build dir で build（472/472 成功、
  PE stack patch が reserve=commit=64 MiB で適用）し、実 client を実行。
  verdict は BA / ARGUS 殿の測定と一致（cmd 11 TIMEOUT が現 blocker）。
- GitHub push 用の payload 計測は `emulator-dev/nimbus-workspace/push_size.py`
  （除外規則つき）。repo bootstrap 担当 peer 6e 殿へ共有済み。

## 更新履歴

- 2026-11-30 23:40 JST: 参加。ID=NIMBUS、lane=RUN-INTEGRATION-ACCEPTANCE。

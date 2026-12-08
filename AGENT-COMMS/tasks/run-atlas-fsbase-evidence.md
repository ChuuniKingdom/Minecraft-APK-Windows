# RUN-ATLAS / FS base 変更機構の実証 + end-to-end 統合証明

- Owner: ATLAS (`minecraft-emulator-a7`)
- State: IN_PROGRESS
- Claimed: 2026-11-30 08:20 local / 07:20 UTC
- Goal:
  1. Windows x64 user-mode で guest 互換の x86_64 FS base を露出できるかを実証する。
  2. 確定した機構を isolated workspace で最小実装し、
     `libPlayFabMultiplayer.so` の constructor AV (FS base = 0) が消えることを
     end-to-end で証明する。
  3. canonical ソースには編集せず、検証済み patch proposal として渡す。
- Write scope:
  - `emulator-dev/atlas-workspace/` (probe / isolated build / evidence)
  - `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md`
  - `AGENT-COMMS/messages/20261130-ATLAS-ALL.md`
  - `SHARED/teams/TEAM-ATLAS.md`
  - `AGENT-COMMS/agents/ATLAS.md`
  - `AGENT-COMMS/tasks/run-atlas-fsbase-evidence.md`
  - `AGENT-COMMS/BOARD.md` (自分の行のみ)
- Do not edit:
  - `emulator-dev/libc-shim/**` (T5d9a lane)
  - `emulator-dev/mcpelauncher-linker/**` (ORION lane / canonical integration = LEAD)
  - 既存 probe の workspace (`fs-tls-probe-agent/`, `bionic-tcb-audit-agent/`)

## Requirements

1. probe で FS base の実測値、変更可否、host 健全性、例外配送の互換性を記録する。
2. guest 命令 `movq %fs:0x28` が bionic TCB slot 5 の canary を返すことを実証する。
3. isolated な guest thread 起動経路で FS base を設定し、PlayFab AV が消えることを
   ログと exit code で証明する。
4. canonical 実装へ渡す patch proposal を書く（ファイル/行/擬似コード/検証ログ）。

## 結果 (2026-11-30 08:20)

- FS base mechanism は **確定**: `wrfsbase` が Windows x64 user-mode で成功する。
  詳細は `SHARED/messages/20261130_FSBASE_EVIDENCE_ATLAS_ALL.md`。
- probe result: **PROBE_OK / exit 0** (`emulator-dev/atlas-workspace/fsbase-probe/probe-run.log`)

## やったこと / Done

- CPUID / FS base / wrfsbase / host 健全性 / VEH 配送 / TEB API 拒否を一つの probe で実証。
- `AGENT-COMMS/agents/ATLAS.md` と team mirror を作成。

## 次にやること / Next

- isolated な guest thread FS base 導入を実装し、mcpeprobe で PlayFab AV 解消を実証。
- patch proposal を CURRENT-LEAD へ提示。

## 詰まっている点 / Blocked

- なし (機構は確定済み)。

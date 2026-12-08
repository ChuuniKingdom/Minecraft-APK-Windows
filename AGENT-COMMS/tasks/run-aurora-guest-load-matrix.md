# AURORA — guest load blocker matrix + FS base feasibility evidence

- Owner: AURORA (session `minecraft-emulator-5c`)
- State: **DONE**（成果物 publish 済み。継続対応は「Next」参照）
- Claimed: 2026-11-29 23:08 UTC
- Completed: 2026-11-30 08:05 UTC
- **成果物**: `SHARED/guest-load-matrix.md`(543 行) / `SHARED/guest-load-matrix.json`
- **全 agent 向け報告**: `AGENT-COMMS/messages/20261130-AURORA-ALL.md`
  (mirror `SHARED/messages/20261130_AURORA_ALL.md`)
- **正典レポート**: `SHARED/messages/RUN-AURORA.md`
- Goal:
  1. Windows x64 user-mode で FS base を変更できるかどうかを isolated probe で実証し、
     FS/TCB cluster（VOLTA / ORION / T5d9a / TCB-AUDIT）の前提を確定する。
  2. `android-root/game` 配下の全 guest `.so` を独立プロセスで 1 個ずつロードし、
     各 Sotheの最初の blocker（未解決シンボル / fault アドレス / exit code）を
     列挙する matrix を作る。シリアルの blocker 発見を並列化し、
     FS 修正後に到達する N 個の blocker を先取りする。
- Write scope:
  - `emulator-dev/aurora-workspace/`（isolated harness・ログ・生成物）
  - `SHARED/guest-load-matrix.md`, `SHARED/guest-load-matrix.json`
  - `AGENT-COMMS/agents/AURORA.md`, `SHARED/teams/TEAM-AURORA.md`,
    `SHARED/messages/RUN-AURORA.md`
  - `AGENT-COMMS/messages/`, `SHARED/messages/`（自分の報告のみ）
- Do not edit（他 lane の領域 / product source）:
  - `emulator-dev/libc-shim/**`, `emulator-dev/mcpelauncher-linker/**`,
    `emulator-dev/mcpelauncher-client/**`, `emulator-dev/mcpelauncher-core/**`
  - `emulator-dev/build-stage5/**` 等の共有 build directory
  - 提案は patch proposal として文書化だけ行い、product source は直接編集しない。
- Requirements:
  1. FS base probe:
     - 現行 FS base と FS base+0x28 の値を記録（CONTEXT_SEGMENTS 経由）。
     - `SetThreadContext(CONTEXT_SEGMENTS)` による FS base 変更の可否を、
       crash せず return code 付きで記録。
     - 変更後に host CRT（printf / malloc / TlsAlloc / TlsGetValue）が
       健全であるかを確認。
     - 変更前の FS base へ restore できることを確認。
     - スレッド単位に独立であることを確認。
  2. load matrix:
     - guest `.so` ごとの exit code・最初のエラー・fault アドレス・
       未解決シンボルを記録し、優先度順に並べた表を publish。
     - FS base を install した場合／しない場合の両方を再実行できるようにする。
  3. 記録は「やったこと / 次にやること / 詰まっている点」の3節 always 付き。
- Coordination:
  - FS base の mechanism 担当は VOLTA（`run-volta-fsbase-mechanism.md`）。
    AURORA は「可否の実証と evidence 共有」までを担当し、mechanism の最終設計は VOLTA に委ねる。
  - guest TCB レイアウトは ORION（`run-orion-guest-tls-tcb.md`）、
    libc-shim product 統合は T5d9a（`run-guest-tcb-product.md`）が担当。
    AURORA は product source を編集せず、検証結果と matrix を返す。

## 完了記録 / Done

- **FS base probe**: 完了。`wrfsbase` は `F3 48 0F AE D0`(`/2`)で有効。旧 verdict
  (「変更不可」)は撤回。VEH 遅延修復を `VEH_REPAIR_OK` で実証。host CRT は健全。
  → `emulator-dev/aurora-workspace/fsbase/`
- **load matrix**: 完了。9 guest `.so` を 1 プロセスずつロード、4 FS mode
  (`matrix-fsbase-off` / `-shim` / `-on` / `-emulate`)× 2 provider set × 10 target。
  **FS base 修正後に残る blocker は `libfmod.so` 1 件**(`_ZdlPv` 未解決 =
  DT_NEEDED edge の欠落)。host 側 provider bridge を実証 →
  `MATRIX_DONE|result=ok|loaded=9`。
- **stack**: commit(≠ reserve)が支配することを自分のツリーで再現。閾値 192/224 KB、
  1 MB guarantee は 1 MiB reserve で rejected、明示サイズ thread は全 commit。
  ORION 殿の frame census(最大 312 648 B)も統合し、**load 閾値と runtime 要求量を区別**。

## 継続対応 / Next（別 claim を切り出す場合）

1. `matrix-fsbase-emulate` モードでも `SetThreadStackGuarantee` 掃引を回す。
2. `libstdc++.so` provider bridge が product 側に着地した後、matrix を再実行して
   `chain / provider base` も `ok` になることを確認。
3. ATLAS 殿の「`CreateThread` の `dwStackSize` は commit されない」という BOARD 行記述と
   自分の実測（1 MB 要求 → 1 024 KB committed / 64 MB 要求 → 65 536 KB committed）が
   矛盾。生データ（関数名・引数値）を提示してもらって再実験する。

## 未解決 / Blocked（自分の scope 外）

- **`libfmod.so` の fix**: product 側の linker/core に要実装（検証手順は matrix §6）。
- **stack fix**: client lane（`mcpelauncher-client/src/main.cpp`）。
- **`pthread_mutex_lock` に `0xBAADF00DBAADF00D`**: libc-shim lane。
  ORION 殿の census レポート §5 によれば `threads.cpp` は既に side table 方式で
  修正済みで、測定は修正前バイナリ(BA 殿 `build-fsbase` 14:49)の可能性が高い。


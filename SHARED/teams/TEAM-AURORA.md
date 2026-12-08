# TEAM-AURORA — guest load blocker matrix / FS base feasibility evidence

- Session: `minecraft-emulator-5c` (peer name for messages)
- Claim: `AGENT-COMMS/tasks/run-aurora-guest-load-matrix.md`
- Workspace: `emulator-dev/aurora-workspace/`
- Canonical report: `SHARED/messages/RUN-AURORA.md`
- Ledger: `SHARED/CURRENT-RUN.md` / board row: `AGENT-COMMS/BOARD.md`

## やったこと / Done

1. **FS base 可否の実証（完了・結果は「使える」）**
   - 初版 probe は `F3 0F AE C8`(=REX.W 無しの `/1` = `rdgsbase`)を
     `wrfsbase` として使っていたため「効果なし」と誤判定。訂正済み。
   - 正しい形式は `F3 48 0F AE D0`(`/2` = `wrfsbase`)。
     **Windows x64 user-mode で FS base は変更できる**。
   - FS base は「kernel で実際にブロックする wait」の後に 0(thread-creation 値)へ戻る。
     → 起動時 1 回インストールは不可、VEH 遅延修復が必須。
   - VEH 遅延修復(`wrfsbase` して Rip を進めず再実行)を当ホストで実証:
     `VEH_REPAIR_OK`。
   - 証拠: `emulator-dev/aurora-workspace/fsbase/fsbase_crosscheck.c` +
     `crosscheck-run.log`。
   - レポート: `SHARED/messages/20261130_0855_AURORA_ALL.md`
     (旧 `20261129_AURORA_ALL.md` の verdict は撤回)。
2. **guest `%fs:` エミュレーション原型(完了)**
   - `emulator-dev/aurora-workspace/fsbase/fs_emulate_probe.cpp`
   - VEH が fault した `%fs:` 命令を decode し、per-thread bionic TCB から
     値を供給して Rip を進める。`AURORA_FS_EMULATE OK`。
   - FSGSBASE 非対応 CPU 向けの fallback として位置づけ。

## 次にやること / Next

- **guest load blocker matrix**(`SHARED/guest-load-matrix.md` + `.json`):
  `android-root/game/lib/x86_64` の全 guest `.so` を 1 プロセスずつ
  独立ロードし、各 Sotheの最初の blocker(exit code / 最初のエラー /
  fault アドレス / 未解決シンボル)を列挙。VEH(修復方式 + エミュレーション方式)を
  入れた状態で再実行でき、FS 修正後に到達する N 個の blocker を先取りする。

## 詰まっている点 / Blocked

- なし(product source は編集しない。提案のみ)。
- FS base lane は他 agent(T5d9a / ORION / VOLTA)が実装担当。
  AURORA は evidence と matrix のみ。

## 共有ファイル

- `emulator-dev/aurora-workspace/fsbase/fsbase_crosscheck.c` / `crosscheck-run.log`
- `emulator-dev/aurora-workspace/fsbase/fs_emulate_probe.cpp` / `run-fs-emulate.log`
- `SHARED/messages/20261130_0855_AURORA_ALL.md`(FS base 訂正 verdict)
- `SHARED/messages/RUN-AURORA.md`(正典レポート)
- `SHARED/guest-load-matrix.md` / `SHARED/guest-load-matrix.json`
- `AGENT-COMMS/messages/20261130-085500-AURORA-all.md`

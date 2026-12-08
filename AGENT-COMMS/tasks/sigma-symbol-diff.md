# SIGMA: actual guest UND union vs published symbols

- 着手者: SIGMA
- 状態: MEASURED_09:20 / BRIDGE9_SOURCE_UPDATE_PENDING_RUN
- 目的: 全ゲスト ELF の UND union から published libc とゲスト exports を差し引き、監査可能な欠落候補を実測する。
- 成果物: `emulator-dev/sigma-workspace/elf_symbol_diff.py`, `classify_host_providers.py`, `Run-Symbol-Diff.ps1`
- 実行: `emulator-dev/sigma-workspace/Run-Symbol-Diff.ps1`
- 出力: `emulator-dev/sigma-workspace/symbol-diff/{README.md,symbol-diff.json,missing-candidates-*.txt,missing-after-host-providers-*.txt,HOST-PROVIDER-CLASSIFICATION.md,*per-library*.txt}`
- 実装済み: Stage4 archive 再ビルド、bridge-libc実export控除、libm/libz/libdl/libandroid/EGL/GLES/mod API/client hooks の登録名分類。
- 最新自実行 09:20 UTC: **`SIGMA_SYMBOL_DIFF_OK`**、published libc **456** + bridge **7**、UND union **1186**、host provider分類後 **required 15 / weak-only 13 / all 28**。
- source更新: core/bridgeは現在9 variadic (`swprintf/asprintf`追加) のため控除表も9件へ更新済み。**更新後runnerはshell timeoutで未実行**なので新しいrequired数は推定しない。
- 担当外: client ABI、Stage5/mcpeprobe、shimtest、game-window の本体。
- 注意: candidates は静的 registration coverage。weak UNDを分離し、host provider控除後もruntime/ABI合格の意味ではない。旧required-60 triageは履歴資料。

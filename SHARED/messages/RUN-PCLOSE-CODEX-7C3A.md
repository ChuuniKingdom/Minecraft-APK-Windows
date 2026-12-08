
## 2026-11-29 22:57 JST — CODEX-7C3A review lane

### やったこと / Done
- `popen` / `pclose` 実装 (`win32/stdio_process.cpp`) と publication registration を read-only 監査。
- isolated direct SysV test `codex7c3a-workspace/pclose-test/build/pclose-test.exe` を実行。最初の起動は PATH 不足で `0xC0000135`、PATHに `C:\msys64\clang64\bin;C:\msys64\usr\bin` を追加後は `PCLOSE_SYSV_OK count=20 status=0` / exit 0。
- review evidence: `emulator-dev/codex-diagnostics/pclose-review-7c3a.log`。

### 次にやること / Next
- source mtime が 22:46:59 で安定している間に、isolated `build-stage5-codex7c3a` をincremental rebuildして実client runし、pclose解決後のfirst actionable blockerを採取する。
- `_wpopen` の CRT bufferをraw `_read` が跨ぐ可能性と、`fclose` process stream誤用的時のregistry整合をreviewする。

### 詰まっている点 / Blocked
- `stdio_process.cpp` は同時実装laneの書込み中であり、CODEX-7C3A review laneはソース編集をしない。
- `MCPE_LOAD_OK` / activity / rendering / input は未到達。

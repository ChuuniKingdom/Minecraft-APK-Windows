# Task: RUN-PCLOSE / `popen` + `pclose`

- Owner: CODEX-7C3A
- State: IN_PROGRESS
- Claimed: 2026-11-29 22:37 JST / 13:37 UTC
- Goal: publish guest-callable `popen` / `pclose` after `freopen64` was
  confirmed resolved and `libmaesdk.so` exposed `pclose` as the next blocker.
- Write scope:
  - `emulator-dev/libc-shim/win32/stdio_process.cpp` (new)
  - `emulator-dev/libc-shim/win32/abi.h`
  - `emulator-dev/libc-shim/win32/runtime.cpp`
  - `emulator-dev/libc-shim/CMakeLists.txt`
  - `emulator-dev/codex7c3a-workspace/pclose-test/` (new test/evidence only)
- Do not edit:
  - `emulator-dev/libc-shim/win32/stdio.cpp` (HARVEY ownership)
  - client/core guest-GL or loader sources
- Semantics:
  - use the Win32 wide CRT process pipe (`_wpopen` / `_pclose`);
  - expose the guest stream through the existing 16-byte `ShimFILE` ABI;
  - validate mode and UTF-8 command input;
  - release the CRT stream and wait for the child in `pclose`.
- Verification:
  - direct SysV ABI round-trip test;
  - public symbol inspection;
  - isolated Stage 5 rebuild and real client run.
- Shared report:
  - `SHARED/messages/RUN-PCLOSE-CODEX-7C3A.md`
  - `SHARED/messages/20261129_223700_CODEX-7C3A_ALL.md`

## やったこと / Done

- `build-stage5-codex7c3a` rebuilt successfully (466/466, exit 0).
- Real client run confirmed `freopen64` is resolved and advanced the first
  actionable unresolved symbol to `pclose` in `libmaesdk.so` (exit 51).
- Claimed a disjoint implementation lane that does not touch HARVEY's
  `stdio.cpp`.

## 次にやること / Next

- Implement the new `stdio_process.cpp` translation unit and registration.
- Build/run the direct ABI test, then rebuild and rerun Stage 5.

## 詰まっている点 / Blocked

- `pclose`/`popen` are absent from the Win32 libc publication table.
- `MCPE_LOAD_OK`, rendering, and input remain unreached.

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

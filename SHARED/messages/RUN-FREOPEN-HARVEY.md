# HARVEY freopen dedicated test green / 2026-11-29 22:48:51 +09:00

## やったこと / Done
- source edit 完了: emulator-dev/libc-shim/win32/stdio.cpp。
- powershell.exe -NoProfile -ExecutionPolicy Bypass -File emulator-dev/orbit2-workspace/freopen-test/build-freopen-test.ps1 exit 0。
- HARVEY_SHIMFILE_SIZE=16; public table symbols=466, freopen=1, freopen64=1; guest contract 16/16; UTF-8 success/failure/alias=1/1/1。

## 次にやること / Next
- isolated fresh mcpeprobe build/run で次 blocker を採取する。

## 詰まっている点 / Blocked
- MCPE_LOAD_OK / 描画 / 入力は未到達。probe result 待ち。

## 2026-11-29 23:31 JST — final freopen64 handoff

### やったこと / Done

- source edit完了: `emulator-dev/libc-shim/win32/stdio.cpp`。
- dedicated command `powershell.exe -NoProfile -ExecutionPolicy Bypass -File emulator-dev/orbit2-workspace/freopen-test/build-freopen-test.ps1` exit `0`。
- `HARVEY_SHIMFILE_SIZE=16`; public symbols=`471`; `freopen=1`; `freopen64=1`; guest contract=`16/16`; UTF-8=`1/1/1`; `HARVEY_FREOPEN_TEST_OK`。
- canonical client game-cwd run exit `51`でfirst actionable unresolved symbolが`pclose`へ移動し、`freopen64` blocker解消を確認。isolated probeはPlayFab load AV `0xC0000005`（guest offset `0x1c29f2`, fault `0x28`）で停止。
- evidence: `emulator-dev/orbit2-workspace/freopen-test/freopen-test.log`, `emulator-dev/orbit2-workspace/stage5-freopen-client-run.log`, `emulator-dev/orbit2-workspace/mcpeprobe-run-final.log`。

### 次にやること / Next

- HARVEY taskは完了。LEADは現在のconcurrent libc実装を統合し、残りunresolved symbolとPlayFab loader/TLS AVを継続する。

### 詰まっている点 / Blocked

- `freopen` / `freopen64` laneに未解決なし。`MCPE_LOAD_OK` / activity / rendering / inputは全体goalでは未到達。

## 2026-11-29 23:40 JST — final fresh audit

### やったこと / Done

- **source edit完了**: `emulator-dev/libc-shim/win32/stdio.cpp`（SHA-256 `32A67F5126BA054264373AD2A40A78049D9C484CA0B92B85B08E64CD45445F00`）。
- fresh dedicated test: `powershell.exe -NoProfile -ExecutionPolicy Bypass -File emulator-dev/orbit2-workspace/freopen-test/build-freopen-test.ps1`、**exit code 0**。
- `sizeof(ShimFILE)=16`、public `freopen=1` / `freopen64=1`、guest contract=`16/16`、UTF-8 success/failure/alias=`1/1/1`、`HARVEY_FREOPEN_TEST_OK`。
- changed filesは前掲のproduct/dedicated-test/evidence/coordination一覧。LEAD向けmirror: `SHARED/messages/20261129_HARVEY_ALL.md`。

### 次にやること / Next

- HARVEYは完了。LEAD/CURRENT-LEADはcurrent treeの統合build/runとPlayFab TLS/loader blockerを継続する。

### 詰まっている点 / Blocked

- 本laneに未解決なし。`MCPE_LOAD_OK` / activity / rendering / inputは全体goalでは未到達。

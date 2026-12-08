# HARVEY freopen dedicated test green / 2026-11-29 22:48:51 +09:00

## やったこと / Done
- source edit 完了: emulator-dev/libc-shim/win32/stdio.cpp。
- powershell.exe -NoProfile -ExecutionPolicy Bypass -File emulator-dev/orbit2-workspace/freopen-test/build-freopen-test.ps1 exit 0。
- HARVEY_SHIMFILE_SIZE=16; public table symbols=466, freopen=1, freopen64=1; guest contract 16/16; UTF-8 success/failure/alias=1/1/1。

## 次にやること / Next
- isolated fresh mcpeprobe build/run で次 blocker を採取する。

## 詰まっている点 / Blocked
- MCPE_LOAD_OK / 描画 / 入力は未到達。probe result 待ち。

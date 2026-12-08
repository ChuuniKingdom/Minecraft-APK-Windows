# RUN-PROBE / CURRENT-LEAD — mcpeprobe stale-cache repair

- Claimer: CURRENT-LEAD
- Claimed: 2026-11-29 22:16 JST / 13:16 UTC
- Status: IN_PROGRESS
- Canonical ledger:
  `C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\SHARED\CURRENT-RUN.md`
- Goal: make the real-ELF probe reproducibly configure from the current
  workspace after the directory-name relocation.
- Write scope:
  - `emulator-dev/mcpe-load-probe/McpeProbe-Build.ps1`
  - this task/report files
- Constraint: do not edit product source owned by other agents.

## やったこと / Done

- Confirmed that `emulator-dev/mcpe-load-probe/build/CMakeCache.txt` still
  records the previous full-width Japanese workspace path, while the current
  workspace uses the ASCII path `Minecraft emulator`.

## 次にやること / Next

- Make the probe script discard a stale relocated cache with CMake
  `--fresh`, then validate configure/build/run in the current workspace.

## 詰まっている点 / Blocked

- None. The isolated probe rebuild must wait until HARVEY's `stdio.cpp`
  source edit is complete so the result tests the integrated tree.

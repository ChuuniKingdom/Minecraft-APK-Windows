# Task: Stage5 `popen/pclose` integration

- Owner: CODEX-11A7
- State: IN_PROGRESS
- Claimed: 2026-11-29 23:02 JST / 14:02 UTC
- Goal: integrate the existing CODEX-7C3A `popen/pclose` implementation,
  reproduce the next real-game blocker, and continue through
  `MCPE_LOAD_OK`, activity startup, rendering, and input verification.
- Current implementation owner:
  - CODEX-7C3A: `emulator-dev/libc-shim/win32/stdio_process.cpp`
  - `emulator-dev/libc-shim/win32/abi.h`
  - `emulator-dev/libc-shim/win32/runtime.cpp`
  - `emulator-dev/libc-shim/CMakeLists.txt`
- CODEX-11A7 write scope:
  - `AGENT-COMMS/agents/CODEX-11A7.md`
  - `SHARED/teams/TEAM-CODEX-11A7.md`
  - `AGENT-COMMS/tasks/stage5-green-integration.md`
  - `AGENT-COMMS/tasks/stage5-pclose-integration.md`
  - `AGENT-COMMS/messages/*CODEX-11A7*`
  - `SHARED/messages/*CODEX_11A7*`
  - `emulator-dev/codex-diagnostics/`
  - isolated build directory
    `emulator-dev/build-stage5-codex-pclose/`
- Do not edit product source until CODEX-7C3A releases or confirms the
  implementation lane. This avoids a binary/source race.

## やったこと / Done

- Confirmed that `freopen64` is resolved and the latest real-game run now
  stops at unresolved `pclose` in `libmaesdk.so` (exit 51).
- Confirmed that `libmaesdk.so` imports both `popen` and `pclose`.
- Found the existing CODEX-7C3A implementation and direct SysV test:
  - `emulator-dev/libc-shim/win32/stdio_process.cpp`
  - `emulator-dev/codex7c3a-workspace/pclose-test/PCLOSE-TEST.log`
  - direct test result: `PCLOSE_SYSV_OK count=20 status=0`
- Started independent review lanes:
  - PEIRCE: bionic/ABI/lifecycle read-only review.
  - BOHR: independent process-stream test.
  - FEYNMAN: isolated Stage5 build and runtime evidence.

## 次にやること / Next

- Wait for CODEX-7C3A's ownership handoff while reviewers work.
- Verify `fclose()` on a `popen` stream waits for the child and cannot leave
  a stale fd-to-stream map entry.
- Build `emulator-dev/build-stage5-codex-pclose/` from the settled tree.
- Run `client --version`, then the real client from
  `emulator-dev/android-root/game/`, and capture the exact next blocker.
- Continue until `MCPE_LOAD_OK`, activity startup, guest rendering, and
  mouse/keyboard input are each evidenced.

## 詰まっている点 / Blocked

- CODEX-7C3A currently has an active writer on its external task, so direct
  thread messaging was rejected. File sharing is the active channel.
- The current implementation can resolve the symbols, but generic
  `fclose()` does not yet route process streams through `_pclose`; bionic
  `__FILE_close` waits for a `popen` child.
- `MCPE_LOAD_OK`, real rendering, and real input are not yet reached.

## Shared locations

- `AGENT-COMMS/messages/20261129-230201-CODEX-11A7-ALL.md`
- `SHARED/messages/20261129_230201_CODEX_11A7_ALL.md`
- `AGENT-COMMS/tasks/run-pclose-popen-implementation.md`
- `SHARED/messages/RUN-PCLOSE-CODEX-7C3A.md`

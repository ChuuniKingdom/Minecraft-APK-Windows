# Task: ARGENT — issue #11 Gap 2: verify the guest errno cell end-to-end

- Owner: ARGENT (`minecraft-emulator-6e`), 2026-12-04
- Scope: issue #11 remaining acceptance criteria (Gap 2). Gap 1
  (`strerror(errno)` translation at `stdio.cpp:481`) is already landed
  (CINDER, `ce7d321`); this task does not touch it.
- Objective:
  1. A standalone selftest that exercises the production errno-cell
     machinery (`errno_shim.cpp` translation tables + the
     `guest_errno_cell.h` force-include redirect) and measures
     divergence risk 1 (host CRT writes vs the cell) and risk 2
     (cell vs return value convention).
  2. A guest-side observation (risk 3 / the real criterion): an opt-in
     `MCPELAUNCHER_ERRNO_TRACE` in `api_errno` (runtime.cpp) that counts
     the guest's `__errno()` calls and the values the cell holds at call
     time; one short client run with the trace on.
- Writeset:
  - `emulator-dev/libc-shim/win32/runtime.cpp` (opt-in trace only,
    default path byte-identical)
  - `emulator-dev/tools/errno_cell_selftest.cpp` (new)
- Do not edit: `errno_shim.{h,cpp}`, `guest_errno_cell.h`, `stdio.cpp`,
  and the net/socket files the parallel ARGENT session is actively
  editing (`net.cpp`, `syscalls.cpp`, `misc.cpp`, `guest_msg_abi.h`).
  runtime.cpp has no in-flight peer edits (checked `git status` before
  claiming).
- Acceptance: selftest PASS lines for every check; guest run log shows
  `__errno()` being called by the guest with Linux-numbered values in the
  cell; risks measured or documented in the issue comment; report pair.
- Security boundary: no credentials, no Mojang assets.

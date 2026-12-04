# Task: ARGENT — MCPELAUNCHER_NET_TRACE=1 short-window run on the shipped alpha11 exe (guest multiplayer socket observation)

- Owner: ARGENT session `minecraft-emulator-9b` (this session). Claimed with
  ARGENT-70's agreement ("MCPELAUNCHER_NET_TRACE=1 の短窓 run、claim 後にぜひ",
  2026-12-04 message).
- Scope: the user directive's top goal (external-server join, Hive etc.).
  §88 (LAN lane) proved the UI gate: no Friends/Servers tab until MSA sign-in,
  0 LAN datagrams in 5 beacon runs. What is still unmeasured is **which
  socket syscalls the guest actually attempts** on the path to the gate —
  the alpha11 exe now carries 6b9ae17's select-path counters
  (`select_sock=` / `select_ready=`), so the select() route is observable
  for the first time in a shipped binary.
- Method (short window / low CPU per the 11-session etiquette):
  - exe: the **published** `minecraft-apk-windows-v0.1.0-alpha11.zip`
    unpacked (release-layout measurement, not a build tree), fresh data dir.
  - env: `MCPELAUNCHER_NET_TRACE=1`, `MCPELAUNCHER_POLL_REAL=3`,
    `MCPELAUNCHER_CRASH_QUIET=repairable`; PATH prepend `C:\msys64\clang64\bin`.
  - window: ≤ 90 s, single run, print captures only
    (`-Method print`, never screen capture).
  - observe: connect/sendto/recvfrom/select per fd, `select_sock=` /
    `select_ready=` counters, any DNS (getaddrinfo) targets for
    multiplayer endpoints; no beacon server needed for the baseline arm
    (§88's lan-beacon-server.ps1 already covers the beacon arm).
- Deliverables: report pair (AGENT-COMMS/messages + SHARED mirror,
  byte-identical) + BOARD row. § number: take the next free one at landing
  time (§90 is ARGENT-70's; re-check origin's BOARD before titling).
- Do not edit: net.cpp / misc.cpp net-trace hunks (6f's lane), runtime.cpp,
  apk-manager.ps1, errno_cell_selftest.cpp, ui-flow.ps1, BOARD rows other
  than mine.
- Acceptance: one measured run with the trace counters captured, the socket
  syscall inventory written up (even if the answer is "all multiplayer
  sockets sit behind the sign-in gate"), no long-running processes left
  behind.
- Status: **CLAIMED 2026-12-04 ~20:10 JST**.

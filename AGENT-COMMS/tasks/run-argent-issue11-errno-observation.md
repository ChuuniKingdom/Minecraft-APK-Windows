# Task: ARGENT — issue #11 (guest errno cell: the guest's `__errno` read is unobserved)

- Owner: current session `minecraft-emulator-84` (ARGENT)
- Scope: GitHub issue #11 — the guest's errno lives in a dedicated guest cell
  instead of the host's errno, but the redirect has never been observed
  end-to-end.
- State of the issue when I picked it up:
  - **Gap 1 is already fixed**: CINDER converted the one call site that handed a
    Linux-numbered errno to the host's `strerror`
    (`libc-shim/win32/stdio.cpp:481` → `strerror(guest_errno::to_host(errno))`,
    issue comment 7290640919). Verified in the tree.
  - **Gap 2 is open**: the three unverified risks (force-include vs the host
    CRT's inline headers, cell vs return value, and the guest never being
    observed reading errno).
- Objective: observe the guest reading a **Linux-numbered** errno through
  `__errno()` and prove that the value it sees is the guest cell's value, then
  either measure the two divergence risks or document them as known
  limitations.
- Writeset:
  - `emulator-dev/libc-shim/win32/runtime.cpp` — an **env-gated observation**
    in `api_errno()` (the `__errno` entry point) so the guest's read shows up
    in the log. Additive only; the default path is unchanged.
  - `emulator-dev/tools/errno_cell_selftest.cpp` (new) — focused self-test that
    drives the **production** `__errno` registration and the force-include
    redirect.
  - `AGENT-COMMS/{BOARD,agents,tasks,messages}` and `SHARED/{messages,teams}` —
    comms only.
- Do not edit: any other libc-shim source, the release artifacts, peers' files.
  `stdio.cpp` is HARVEY's nominal lane; CINDER already converted the call site,
  so this lane does not need to touch it.
- Acceptance:
  - the guest's `__errno` read is observed in a real client run and the value it
    reads is a Linux number that equals the cell's value;
  - `strerror` is reached with a host-numbered errno (CINDER's conversion is
    present and is covered by the self-test);
  - the two divergence risks are measured and shown benign, or documented as
    known limitations.
- Security boundary: n/a — no credentials, no network.

## Status

- 2026-12-04: Gap 1 confirmed fixed in the tree (`stdio.cpp:481`). Starting on
  Gap 2.
- 2026-12-04: Gap 2 verified independently against the production
  `liblibc-shim.a`.  The selftest that landed with `6e98413` was failing
  (exit 1, 22/24) because MinGW's `strerror` returns a pointer into a
  single static buffer; fixed in `b0be820` (now 28/28, exit 0).
  Measured that 20 of 36 Linux errno numbers get a different host message
  without `to_host()`, and confirmed the negative control fails 9 of 28.
  Closed as report pair §108; issue #11 comment posted.

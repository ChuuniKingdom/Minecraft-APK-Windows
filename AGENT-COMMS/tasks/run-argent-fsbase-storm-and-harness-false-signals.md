# Task: ARGENT — issue #14 (TLS FS base storm) closure + acceptance-harness false-signal fixes + #32 re-scope

- Owner: ARGENT session `minecraft-emulator-b1` (this session).
- Section number: **§SECNUM** (re-checked `origin/main` at landing time — §89〜§94
  were taken by peers while this lane was measuring, so the originally claimed
  §89 was renumbered to §95, and a later number turned out to be taken by another lane
  (SIGNIN-CHAIN-AUDIT `417c0b8`) as well, so it was renumbered again).
- Scope: the Definition of Done (`SHARED/stage5-go-checklist.md`) had been
  stale for four days. This lane re-measured the acceptance harness end to end
  against the current `origin/main` build, closed the issues whose criteria
  the measurement actually satisfies, and corrected two harness artefacts that
  were making a working guest look broken.
- Writeset (exclusive — no other lane touches these):
  - `emulator-dev/tools/acceptance/acceptance-run.ps1`
  - `emulator-dev/tools/acceptance/nimbus-capture.cs`
  - `SHARED/stage5-go-checklist.md`
  - `AGENT-COMMS/messages/2026-12-04-ARGENT-ISSUE14-FSBASE-STORM-RESOLVED.md`
    ＋ mirror `SHARED/messages/20261204_ARGENT_ISSUE14_FSBASE-STORM-RESOLVED.md`
    (byte-identical)
  - `AGENT-COMMS/BOARD.md` (own row only) / `AGENT-COMMS/agents/ARGENT.md` /
    `SHARED/teams/TEAM-ARGENT.md` / this task file
- Do not edit: any product source (`mcpelauncher-*`, `libc-shim`, `jnivm`),
  other agents' BOARD rows, other lanes' task/message files.
- Method (low CPU, per the 11-session etiquette):
  - `MCPELAUNCHER_POLL_REAL=3`, `-Method print` captures only, windows ≤ 70 s,
    runs serial, `PATH` prepended with `C:\msys64\clang64\bin`.
  - `MCPELAUNCHER_XBL_GUEST_XAL=1` (XBL **not** stubbed),
    `MCPELAUNCHER_CRASH_QUIET=repairable`.
  - no real Microsoft credential was ever entered (team policy — the final MSA
    login is human-only).
- Acceptance:
  - A1–A6 measured against the current `origin/main` build with the binary's
    sha256 recorded.
  - issue #14 closed with the hard-zero criterion (`fsFaults=0`) met.
  - every harness signal that drove a verdict checked against what the
    component actually emits.
  - the DoD table's `[x]` marks correspond to a measurement, not to a belief.
- Status: **DONE 2026-12-04** —  - `#14` **closed (completed)** — `fsFaults=0 maxRepairs=0 reverify=0
    nullDeref=0` (A5 PASS), canary patch redirected **545,285 loads** across 6
    images with **0 left** for the repair handler; 70 s survival, 0 access
    violations, 0 guest aborts. Comment `issues/14#issuecomment-7405023078`.
  - `#16` **closed** — the guest reaches the real Minecraft main menu
    (`Play`/`Settings`/`Realms`/`Marketplace` + `Sign In`/`Profile`/
    `Dressing Room`/`Social`, rotating panorama, version `v26.62.2`); the old
    "loading 39% stall" no longer reproduces.
  - **Two harness false positives found and fixed**:
    (a) A4 was permanently false-FAIL because the capture target was re-resolved
    every cycle and the 900×400 XAL sign-in dialog (larger window rect than the
    736×519 game window) displaced the game window — measured A4 post-input
    diff **0% → 99.3%** after latching the window.
    (b) the "hook candidates with no effect: 30" counter matched a string the
    linker never emits; the real evidence is the linker's own
    `has no value - ignoring it` refusal — measured **found=30 / skipped=0 /
    no effect=0**.
    (c) added a client→screen coordinate fix (`ClientToScreen` instead of
    "window origin + client point", which landed ~31 px low) and the
    `-InputX/-InputY/-InputMode/-InputKeys` parameters.
  - **`#32` re-scope proposed** (comment `issues/32#issuecomment-7405947321`):
    three physical-click runs, two of them transitioned to a different screen
    (PLAY / world list, and the Dressing Room character-picker modal), so
    "(A) is inert" is falsified.
  - DoD updated: D2/D3/D4/D5/D7 = ✅, new §5.3 (canonical verdict) and §5.4
    (harness false positives).
- Open items carried into the next step (see the report's 次にやること):
  - the one-off `client exited code=1` did **not** reproduce on an identical
    re-run ⇒ treated as flaky, no issue filed on click causality;
  - the client→guest click coordinate mapping is still unconfirmed;
  - real-world play (world loading) still needs the human MSA sign-in (#30).

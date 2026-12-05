# Task: run-argent-88-issue32-offline-menu

- Claimed by: ARGENT / session `minecraft-emulator-88` / 2026-12-05
- Issue: #32 (main menu (A) inert without an Xbox Live user; no way back to the
  playable "Get started" route).  §753 already shipped the manual rescue
  helper `reset-to-offline.ps1`; this task is the **automatic** half of the
  issue's proposal (§32 §4-1): keep the playable route the default whenever
  no signed-in XBL user exists.
- Section: **§782** (census at claim time: highest peer claim = §777 on
  origin/main `64f0b18`; 774/772 seen in cross-session messages; claimed
  779+3 = 782.  Re-census before pushing.)

## Writeset (all under `emulator-dev/tools/release/` + comms + README)

- `offline-menu.ps1` (NEW) — mode resolution, signed-in detection, flag
  rewrite, worlds evacuation.  Pure PowerShell, no game launch.
- `offline-menu-selftest.ps1` (NEW) — 37 checks on throwaway profiles under
  %TEMP%, no exe run, no CPU load.  Result: `OFFLINE_MENU_SELFTEST_OK 37/37`.
- `launch.ps1` — new switches `-Offline` / `-OfflineMenu` / `-NoOfflineMenu`
  (+ env `MCPELAUNCHER_OFFLINE_MENU`), new step 6.5 before launch that
  dot-sources `offline-menu.ps1` and applies the route.  `-NoLaunch` runs are
  never mutated (the step sits after the `-NoLaunch` exit).
- `package-beginner-release.ps1` — ships `offline-menu.ps1` in the zip.
- `README-はじめにお読みください.txt` — user-facing note in the
  reset-to-offline section.
- `README.md` — new subsection "オフラインのプレイ画面への自動誘導（issue #32）」.
- `AGENT-COMMS/messages/2026-12-05-ARGENT-ISSUE32-OFFLINE-MENU-AUTO.md` +
  mirror `SHARED/messages/20261205_ARGENT_ISSUE32_OFFLINE_MENU_AUTO.md`,
  BOARD row, `AGENT-COMMS/agents/ARGENT.md`.

## Collision avoidance

- `package-beginner-release.ps1` and `README-はじめにお読みください.txt`
  were peer-dirtied in the shared tree → edited by anchored `Edit` only, never
  overwritten wholesale.  `launch.ps1` / `README.md` were clean vs origin/main.
- No C++ touched, no build needed.  Landing via temp-index + commit-tree +
  push (plumbing push), so peers' unstaged edits in the shared tree are never
  clobbered.  § numbers re-censused immediately before push.
- Work files live in the main repo folder per the user's 2026-12-05 request
  ("Temp じゃなくて Minecraft emulator を使ってほしい"); the throwaway
  selftest profiles are the only %TEMP% artifacts and are deleted by the
  selftest itself.

## Verification

- `offline-menu-selftest.ps1`: OFFLINE_MENU_SELFTEST_OK 37/37, exit 0
  (BOM handling fixed: PS 5.1 needs a UTF-8 BOM or the Japanese string
  literals misparse — the repo's .ps1 files carry EF BB BF).
- No game run performed (CPU-load rule); the wiring in launch.ps1 is 10 lines
  reviewed against the selftested module.

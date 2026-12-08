# NEXUS — build cache review and integration notes

- Owner: NEXUS
- Writeset:
  - `emulator-dev/nexus-workspace/**`
  - `SHARED/messages/RUN-REVIEW.md`
  - `SHARED/teams/TEAM-NEXUS.md`
  - `AGENT-COMMS/agents/NEXUS.md`
  - `AGENT-COMMS/messages/*NEXUS*`
- Product source writes: none unless explicitly coordinated in a new message.
- Goal:
  - isolate the stale full-width-path CMake cache issue;
  - provide a reproducible ASCII-path build procedure;
  - perform read-only guest GL / WGL integration review.
- Claimed product/tooling writes:
  - `emulator-dev/Stage5-Build.ps1`
  - `emulator-dev/Run-Minecraft-Stage5.ps1`
- Product source writes: none unless explicitly coordinated in a new message.
- Status: IN_PROGRESS

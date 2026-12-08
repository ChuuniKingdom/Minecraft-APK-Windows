# FS base probe — shared task

- Owner: FS-PROBE
- State: IN_PROGRESS
- Claimed: 2026-11-29 JST
- Goal: determine whether and how a Windows x64 user-mode thread can expose a
  guest-compatible x86_64 FS base to native guest code.
- Write scope:
  - `emulator-dev/fs-tls-probe-agent/`
  - `SHARED/messages/20261129_FS_BASE_PROBE_ALL.md`
  - `AGENT-COMMS/messages/20261129-FS-BASE-PROBE-ALL.md`
- Do not edit canonical emulator or libc-shim sources.

## Requirements

1. Build an isolated Windows x64 probe.
2. Test, without crashing the probe process:
   - current FS base and the bytes at `FS_BASE + 0x28`;
   - `SetThreadInformation(ThreadTebInformation)` if the SDK exposes it;
   - `NtSetInformationThread(ThreadSetTebAddress)` if available;
   - whether the FS base can actually be changed on x64.
3. Record exact APIs, return values, and a safe/restore strategy.
4. If FS replacement is unsafe for the host, document why and propose the
   narrowest viable integration (dedicated guest thread, transition save/restore,
   or binary patching).

## Communication

Every update must contain:

- `やったこと / Done`
- `次にやること / Next`
- `詰まっている点 / Blocked`


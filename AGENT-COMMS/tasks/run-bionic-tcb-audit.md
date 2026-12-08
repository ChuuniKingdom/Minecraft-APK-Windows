# Bionic x86_64 TCB audit — shared task

- Owner: TCB-AUDIT
- State: IN_PROGRESS
- Claimed: 2026-11-29 JST
- Goal: map the exact guest x86_64 bionic TCB/TLS ABI needed by native
  Android ELF code and identify the earliest safe initialization point in the
  emulator loader.
- Write scope:
  - `emulator-dev/bionic-tcb-audit-agent/`
  - `SHARED/messages/20261129_BIONIC_TCB_AUDIT_ALL.md`
  - `AGENT-COMMS/messages/20261129-BIONIC-TCB-AUDIT-ALL.md`
- Do not edit canonical emulator or libc-shim sources.

## Requirements

1. Confirm `bionic_tcb` size and the x86_64 slot offsets, especially
   `TLS_SLOT_SELF`, `TLS_SLOT_STACK_GUARD`, `TLS_SLOT_THREAD_ID`,
   `TLS_SLOT_DTV`, and `TLS_SLOT_BIONIC_TLS`.
2. Explain why native guest code reads the stack guard at `%fs:0x28`.
3. Trace local linker/loader entry points for ELF constructors and TLS setup.
4. List the minimum viable state needed before any guest constructor and the
   later requirements for full guest TLS.

## Communication

Every update must contain:

- `やったこと / Done`
- `次にやること / Next`
- `詰まっている点 / Blocked`


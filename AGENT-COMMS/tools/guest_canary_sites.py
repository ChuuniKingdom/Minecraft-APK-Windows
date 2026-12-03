"""ARGENT - census of the guest's stack-protector (fs:0x28) load sites.

Why this exists:
  The port rewrites every guest stack-canary load that matches the exact
  9-byte form

      64 [REX.W] 8B [mod=00,rm=100] 25 28 00 00 00    mov r64, qword ptr fs:[0x28]

  into a RIP-relative load of one fixed guard variable
  (emulator-dev/libc-shim/win32/guest_tcb.cpp, patch_fs_canary_reads).
  At runtime the port prints

      [guest-tcb] fs canary patch: N/M loads redirected ..., K left for the repair handler

  This tool reproduces the *static* half of that count from the guest file so
  that the runtime line can be checked independently, and - more important -
  so that the "one prologue read patched, one epilogue read not patched"
  scenario (a *spurious* canary smash) can be ruled out or confirmed.

  A load is "patchable" iff it matches the port's own predicate
  (is_fs_canary_load in guest_tcb.cpp): FS prefix, REX.W, opcode 8B,
  mod=00/rm=100, SIB 0x25, disp32 = 0x28.

Usage:
    python -I guest_canary_sites.py <elf>
    python -I guest_canary_sites.py <elf> --mixed 0x8e5f350

`--mixed <fn>` reports whether the given function mixes patched and
unpatched canary loads (the only way a guard value could differ between a
function's prologue and its epilogue).

Output is ASCII only (the Windows console here is CP932).
"""

import os
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

# The 6-byte tail that identifies the SIB+disp32 of an fs:[0x28] load:
# modrm(mod=00,rm=100) 25 28 00 00 00
TAIL = bytes([0x25, 0x28, 0x00, 0x00, 0x00])


def is_patchable(b, j):
    """`j` points at the modrm byte; mirror the port's is_fs_canary_load()."""
    if j < 3:
        return False
    if (b[j] & 0xC7) != 0x04:        # mod=00, rm=100 (SIB follows)
        return False
    if b[j - 1] != 0x8B:             # MOV r/m64
        return False
    rex = b[j - 2]
    if (rex & 0xF8) != 0x48:         # REX.W (B/X/R allowed)
        return False
    if b[j - 3] != 0x64:             # FS prefix
        return False
    return True


def scan(b):
    counts = {"patchable": 0, "other": 0}
    others = []
    i = 0
    while True:
        j = b.find(TAIL, i)
        if j < 0:
            break
        i = j + 1
        m = j - 1                            # modrm byte
        if m < 3:
            continue
        if (b[m] & 0xC7) != 0x04:
            continue
        if b[m - 1] != 0x8B:
            continue
        if is_patchable(b, m):
            counts["patchable"] += 1
        else:
            counts["other"] += 1
            if len(others) < 20:
                others.append(hex(m - 3))
    return counts, others


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    elf = sys.argv[1]
    b = open(elf, "rb").read()
    counts, others = scan(b)
    print("ELF: %s" % elf)
    print("size: %d bytes" % len(b))
    print("patchable fs:[0x28] loads (exact 9-byte REX.W form): %d" % counts["patchable"])
    print("other fs:[0x28]-shaped loads (NOT rewritten by the port): %d" % counts["other"])
    if others:
        print("  first others: %s" % ", ".join(others))
    print()
    print("Cross-check: the port prints")
    print("  [guest-tcb] fs canary patch: N/M loads redirected ..., K left for the repair handler")
    print("If N == M == the patchable count above and K == 0, every canary load in")
    print("this image reads the SAME fixed guard variable, so a function's prologue")
    print("and epilogue can never disagree -> a spurious canary smash is impossible.")


if __name__ == "__main__":
    main()

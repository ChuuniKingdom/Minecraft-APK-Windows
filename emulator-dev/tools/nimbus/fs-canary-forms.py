#!/usr/bin/env python3
"""Census of every guest access to the bionic stack-guard TLS slot (fs:[0x28]).

Why this exists
---------------
The port's fs-canary patch (`libc-shim/win32/guest_tcb.cpp`) only rewrites
one instruction shape:

    64 48 8B 04 25 28 00 00 00    mov rax, qword ptr fs:[0x28]     (prologue)

It leaves every other shape alone.  A compiler-generated stack-protector
epilogue does not reload the guard with `mov`; it compares the value that was
saved on the stack against the *live* slot:

    64 48 2B 04 25 28 00 00 00    sub rax, qword ptr fs:[0x28]     (epilogue)

That second form is not patched, so after the patch runs the guest compares a
patched (constant) prologue value against a live TLS slot.  Whether that is
harmless depends entirely on the live slot still holding the same number.

This tool enumerates the *shapes* that touch fs:[0x28] in every guest
library, so the epilogue shape can be told apart from the prologue shape
without a disassembler.

Usage:
    python -I fs-canary-forms.py [--libdir DIR] [--out FILE]
"""

import argparse
import os
import sys

# ModRM/SIB/disp encodings of an absolute fs:[disp32] access with no index
# register: mod=00, rm=100 -> SIB, SIB=0x25 (base=101, index=none) -> disp32.
PATTERNS = (
    (b"\x04\x25\x28\x00\x00\x00", "modrm=04 sib=25 disp32=0x28"),
    (b"\x84\x25\x28\x00\x00\x00", "modrm=84 sib=25 disp32=0x28"),
    (b"\x44\x25\x28", "modrm=44 sib=25 disp8=0x28"),
)

# opcode -> human name for the shapes that can touch fs:[0x28]
OPCODES = {
    0x8B: "mov r64, fs:[0x28]      (LOAD - the shape the patch rewrites)",
    0x89: "mov fs:[0x28], r64      (STORE)",
    0x2B: "sub r64, fs:[0x28]      (READ - epilogue compare idiom)",
    0x3B: "cmp r64, fs:[0x28]      (READ - epilogue compare idiom)",
    0x81: "op r/m32, imm32         (imm form, /digit in modrm.reg)",
    0x83: "op r/m32, imm8          (imm8 form, /digit in modrm.reg)",
    0xC7: "mov r/m32, imm32        (STORE)",
}

# /digit meanings for 0x81 / 0x83
GROUP = {0: "add", 1: "or", 2: "adc", 3: "sbb", 4: "and", 5: "sub",
         6: "xor", 7: "cmp"}


def classify(chunk, pat_off):
    """Classify the instruction that ends at `pat_off` inside `chunk`.

    `pat_off` is the offset of the ModRM byte of the access.
    Returns (kind, detail) or None when the bytes do not look like an
    fs:[0x28] access at all.
    """
    # The opcode sits 1 or 2 bytes before the ModRM byte (REX optional).
    # A segment override prefix may sit before or after the REX byte.
    for back in (1, 2, 3):
        op_off = pat_off - back
        if op_off < 0:
            continue
        opcode = chunk[op_off]
        if opcode not in OPCODES:
            continue
        # Collect the bytes in front of the opcode (prefixes / REX).
        head = chunk[max(0, op_off - 3):op_off]
        if 0x65 in head:          # GS override: not our slot
            continue
        has_fs = 0x64 in head
        if not has_fs:
            continue
        detail = OPCODES[opcode]
        if opcode in (0x81, 0x83):
            reg = (chunk[pat_off] >> 3) & 7
            detail = "%s r/m32, imm (%s)" % (GROUP.get(reg, "?"), detail)
        elif opcode == 0xC7:
            detail = OPCODES[opcode]
        return opcode, detail, op_off
    return None


def scan_file(path):
    """Returns (counts_by_opcode, examples_by_opcode)."""
    counts = {}
    examples = {}
    size = os.path.getsize(path)
    overlap = 64
    with open(path, "rb") as fh:
        base = 0
        tail = b""
        while True:
            data = fh.read(1 << 24)
            if not data:
                break
            buf = tail + data
            buf_base = base - len(tail)
            for pat, patname in PATTERNS:
                idx = 0
                while True:
                    hit = buf.find(pat, idx)
                    if hit < 0:
                        break
                    idx = hit + 1
                    got = classify(buf, hit)
                    if got is None:
                        continue
                    opcode, detail, op_off = got
                    key = (opcode, detail)
                    counts[key] = counts.get(key, 0) + 1
                    examples.setdefault(key, []).append(buf_base + op_off)
            base += len(data)
            tail = buf[-overlap:]
            if len(data) < (1 << 24):
                break
    return counts, examples


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--libdir",
                    default=os.path.join("emulator-dev", "android-root", "game",
                                         "lib", "x86_64"))
    ap.add_argument("--out", default=None)
    args = ap.parse_args()

    out = sys.stdout
    if args.out:
        out = open(args.out, "w", encoding="utf-8", newline="\n")

    def w(text=""):
        out.write(text + "\n")

    libs = sorted(f for f in os.listdir(args.libdir) if f.endswith(".so"))
    w("# fs:[0x28] access shapes per guest library")
    w("# libdir: %s" % args.libdir)
    w("")
    grand = {}
    for lib in libs:
        path = os.path.join(args.libdir, lib)
        counts, examples = scan_file(path)
        if not counts:
            w("%-32s (no fs:[0x28] access found)" % lib)
            w("")
            continue
        w("%-32s size=%d" % (lib, os.path.getsize(path)))
        for (opcode, detail), n in sorted(counts.items(),
                                          key=lambda kv: -kv[1]):
            w("    %-8d  op=0x%02X  %s" % (n, opcode, detail))
            w("              first offsets: %s"
              % ", ".join("0x%x" % e for e in examples[(opcode, detail)][:6]))
            grand[(opcode, detail)] = grand.get((opcode, detail), 0) + n
        w("")
    w("=== TOTAL across all libraries ===")
    for (opcode, detail), n in sorted(grand.items(), key=lambda kv: -kv[1]):
        w("    %-8d  op=0x%02X  %s" % (n, opcode, detail))
    w("")
    patched = grand.get((0x8B, OPCODES[0x8B]), 0)
    unpatched = sum(n for (op, _), n in grand.items() if op != 0x8B)
    w("prologue shape (mov, patched by guest_tcb)      : %d" % patched)
    w("every other shape (left alone by the patch)      : %d" % unpatched)
    if out is not sys.stdout:
        out.close()


if __name__ == "__main__":
    main()

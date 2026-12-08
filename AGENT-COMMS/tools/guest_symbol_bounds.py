#!/usr/bin/env python3
"""ARGUS - resolve guest addresses to the *enclosing* exported symbol.

The thread census resolves a stack word to the nearest exported symbol at or
below it.  That is coarse: the guest library exports a few thousand JNI entry
points and the real function can be a few kilobytes further up.  This tool
prints the enclosing symbol *and* the next symbol's address, so the caller can
see how wide the gap is and decide whether the attribution is solid.

Usage:
    python -I guest_symbol_bounds.py <mcpe-dynsyms.txt> 0x8e5f575 0x15c9d8e4 ...
"""
import bisect
import sys


def load(path):
    entries = []
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            parts = line.split()
            if len(parts) < 8:
                continue
            if not parts[0].endswith(":"):
                continue
            try:
                vaddr = int(parts[1], 16)
            except ValueError:
                continue
            if vaddr == 0:
                continue
            entries.append((vaddr, parts[-1]))
    entries.sort()
    return [e[0] for e in entries], [e[1] for e in entries]


def main():
    path = sys.argv[1]
    addrs, names = load(path)
    out = []
    for raw in sys.argv[2:]:
        addr = int(raw, 16)
        i = bisect.bisect_right(addrs, addr) - 1
        if i < 0:
            out.append("%s  <before first symbol>" % raw)
            continue
        lo = addrs[i]
        hi = addrs[i + 1] if i + 1 < len(addrs) else None
        gap = (addr - lo) if hi is None else (hi - lo)
        out.append("%s  enclosing=%s  +0x%x  next=%s  (gap to next symbol: %s)" % (
            raw, names[i], addr - lo,
            ("%s+0x%x" % (names[i + 1], hi - lo)) if hi is not None else "-",
            ("0x%x" % gap) if hi is not None else "-"))
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    print("\n".join(out))


if __name__ == "__main__":
    main()

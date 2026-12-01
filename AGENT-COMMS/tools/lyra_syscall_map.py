#!/usr/bin/env python3
"""LYRA - attribute a runtime RIP to the NT syscall stub it came from.

Why: the hot threads were caught at ntdll RVAs that the export table maps to
Zw* stubs.  The "nearest export below" rule is good enough for a function, but
ntdll's syscall stubs are 5-10 bytes apart, so the attribution has to be done
on the stub entries themselves: scan .text for the x64 syscall stub pattern
(4c 8b d1 = mov r10,rcx ; b8 XX XX XX XX = mov eax,<nr>) and name each entry
from the Nt* export that points at it.  Then a sampled RIP belongs to the
greatest stub entry at or below it.

Usage:
    python -I lyra_syscall_map.py <dll> <rva> [<rva> ...]
"""

import struct
import sys


def pe_info(data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    coff = pe + 4
    (nsections,) = struct.unpack_from("<H", data, coff + 2)
    opt_size = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    dd = opt + (112 if magic == 0x20B else 96)
    (image_base,) = struct.unpack_from("<Q", data, opt + 24)
    export_rva, export_size = struct.unpack_from("<II", data, dd)
    sec = opt + opt_size
    sections = []
    for i in range(nsections):
        off = sec + i * 40
        vaddr = struct.unpack_from("<I", data, off + 12)[0]
        vsize = struct.unpack_from("<I", data, off + 8)[0]
        praw = struct.unpack_from("<I", data, off + 20)[0]
        sections.append((vaddr, vsize, praw))
    return image_base, sections, export_rva


def to_offset(sections, rva):
    for vaddr, vsize, praw in sections:
        if vaddr <= rva < vaddr + max(vsize, 1):
            return praw + (rva - vaddr)
    return None


def exports(data, sections, export_rva):
    exp = to_offset(sections, export_rva)
    if exp is None:
        return []
    nfuncs = struct.unpack_from("<I", data, exp + 20)[0]
    nnames = struct.unpack_from("<I", data, exp + 24)[0]
    func_rva = struct.unpack_from("<I", data, exp + 28)[0]
    names_rva = struct.unpack_from("<I", data, exp + 32)[0]
    ords_rva = struct.unpack_from("<I", data, exp + 36)[0]
    func_off = to_offset(sections, func_rva)
    names_off = to_offset(sections, names_rva)
    ords_off = to_offset(sections, ords_rva)
    out = []
    for i in range(nnames):
        name_rva = struct.unpack_from("<I", data, names_off + i * 4)[0]
        name_off = to_offset(sections, name_rva)
        if name_off is None:
            continue
        end = data.index(b"\0", name_off)
        name = data[name_off:end].decode("ascii", "replace")
        ordinal = struct.unpack_from("<H", data, ords_off + i * 2)[0]
        target = struct.unpack_from("<I", data, func_off + ordinal * 4)[0]
        out.append((target, name))
    out.sort()
    return out


def main(argv):
    if len(argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    path = argv[1]
    rvas = [int(a, 16) for a in argv[2:]]
    data = open(path, "rb").read()
    image_base, sections, export_rva = pe_info(data)
    exps = exports(data, sections, export_rva)

    # Nt* export -> stub entry rva (Nt and Zw share the same stub)
    stub_names = {}
    for rva, name in exps:
        if name.startswith("Nt") and not name.startswith("Nt"):
            stub_names.setdefault(rva, name)

    # every stub entry in .text
    entries = []
    for vaddr, vsize, praw in sections:
        if vaddr == 0:
            continue
        blob = data[praw:praw + vsize]
        start = 0
        while True:
            idx = blob.find(b"\x4c\x8b\xd1\xb8", start)
            if idx < 0:
                break
            nr = struct.unpack_from("<I", blob, idx + 4)[0]
            entries.append((vaddr + idx, nr))
            start = idx + 1
    entries.sort()
    entry_rvas = [e[0] for e in entries]

    print("stub entries found: %d" % len(entries))
    for rva in rvas:
        # greatest stub entry <= rva
        best = None
        for e in entries:
            if e[0] <= rva:
                best = e
            else:
                break
        if best is None:
            print("0x%X -> (below first stub entry)" % rva)
            continue
        name = stub_names.get(best[0], "?")
        # nearest Nt export as a cross-check
        near = None
        for r, n in exps:
            if r <= rva and n.startswith("Nt"):
                near = (r, n)
            elif r > rva:
                break
        cross = "%s+0x%X" % (near[1], rva - near[0]) if near else "-"
        print("0x%X -> stub@0x%X nr=%d  %-40s   [nearest Nt export: %s]" %
              (rva, best[0], best[1], name, cross))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

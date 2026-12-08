"""Find the PE export that a hot instruction pointer belongs to.

The crash trace prints the module and the offset of every hot thread's RIP
(e.g. "ntdll.dll+0x1664c4").  Windows DLLs have no public symbols, but the
export table still tells us which function the offset falls into: the export
whose RVA is the greatest one <= the offset is the function that contains it.

Usage:
    python pe_exports.py <dll> <rva> [<rva> ...]
    python pe_exports.py --all <dll> <rva>     # also print the neighbours

Output: "<rva>  <+delta>  <module>+0x<rva>  ->  <export> (+0x<delta>)"
"""

import struct
import sys


def read_exports(path):
    """Returns a sorted list of (rva, name) for every named export."""
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:2] != b"MZ":
        raise SystemExit("%s is not a PE file" % path)
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise SystemExit("%s has no PE signature" % path)
    coff = pe + 4
    sections = struct.unpack_from("<H", data, coff + 2)[0]
    opt_size = struct.unpack_from("<H", data, coff + 16)[0]
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic == 0x20B:  # PE32+
        dd = opt + 112
    else:  # PE32
        dd = opt + 96
    export_rva, export_size = struct.unpack_from("<II", data, dd)
    if export_rva == 0:
        raise SystemExit("%s has no export directory" % path)

    sec = opt + opt_size
    sections_list = []
    for i in range(sections):
        off = sec + i * 40
        vaddr = struct.unpack_from("<I", data, off + 12)[0]
        vsize = struct.unpack_from("<I", data, off + 8)[0]
        praw = struct.unpack_from("<I", data, off + 20)[0]
        sections_list.append((vaddr, vsize, praw))

    def to_offset(rva):
        for vaddr, vsize, praw in sections_list:
            if vaddr <= rva < vaddr + max(vsize, 1):
                return praw + (rva - vaddr)
        return None

    exp = to_offset(export_rva)
    if exp is None:
        raise SystemExit("cannot map the export directory")
    nfuncs = struct.unpack_from("<I", data, exp + 20)[0]
    nnames = struct.unpack_from("<I", data, exp + 24)[0]
    func_rva = struct.unpack_from("<I", data, exp + 28)[0]
    names_rva = struct.unpack_from("<I", data, exp + 32)[0]
    ords_rva = struct.unpack_from("<I", data, exp + 36)[0]

    func_off = to_offset(func_rva)
    names_off = to_offset(names_rva)
    ords_off = to_offset(ords_rva)
    out = []
    for i in range(nnames):
        name_rva = struct.unpack_from("<I", data, names_off + i * 4)[0]
        name_off = to_offset(name_rva)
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
    exports = read_exports(path)
    for arg in argv[2:]:
        rva = int(arg, 16)
        best = None
        for target, name in exports:
            if target <= rva:
                best = (target, name)
            else:
                break
        if best is None:
            print("%#010x  <no export below>" % rva)
            continue
        target, name = best
        print("%#010x  +0x%-6x  %s!%s" % (rva, rva - target, path.rsplit("\\", 1)[-1], name))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

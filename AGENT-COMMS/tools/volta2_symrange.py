"""List the guest DSO's dynamic symbols whose value falls in a vaddr range.

Usage:
    python -I volta2_symrange.py [--so PATH] [--lo VADDR] [--hi VADDR]
"""

import mmap
import os
import struct
import sys


def main():
    args = sys.argv[1:]
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    so = os.path.join(repo, "emulator-dev", "android-root", "game", "lib", "x86_64",
                      "libminecraftpe.so")
    lo = 0
    hi = 0xFFFFFFFF
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--so":
            so = args[i + 1]; i += 2
        elif a == "--lo":
            lo = int(args[i + 1], 0); i += 2
        elif a == "--hi":
            hi = int(args[i + 1], 0); i += 2
        else:
            print("unknown argument: %s" % a); return 2
    f = open(so, "rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    e_shoff = struct.unpack_from("<Q", m, 40)[0]
    e_shentsize = struct.unpack_from("<H", m, 58)[0]
    e_shnum = struct.unpack_from("<H", m, 60)[0]
    e_shstrndx = struct.unpack_from("<H", m, 62)[0]
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from(
            "<IIQQQQIIQQ", m, off)
        secs.append((sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
                     sh_link, sh_info, sh_align, sh_entsize))
    shstr = secs[e_shstrndx]

    def cstr(off):
        end = m.find(b"\x00", off)
        return m[off:end].decode("ascii", "replace")

    dynsym = dynstr = None
    for s in secs:
        name = cstr(shstr[4] + s[0])
        if name == ".dynsym":
            dynsym = s
        elif name == ".dynstr":
            dynstr = s
    e = dynsym[9] or 24
    rows = []
    for i in range(dynsym[5] // e):
        off = dynsym[4] + i * e
        st_name = struct.unpack_from("<I", m, off)[0]
        st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
            "<BBHQQ", m, off + 4)
        if not (lo <= st_value <= hi):
            continue
        nm = cstr(dynstr[4] + st_name)
        rows.append((st_value, st_size, st_info >> 4, st_shndx, nm))
    rows.sort()
    for st_value, st_size, bind, shndx, nm in rows:
        print("0x%-10x size=0x%-6x bind=%-2s shndx=%-4s %s"
              % (st_value, st_size, bind, shndx, nm))
    print("total in range: %d" % len(rows))


if __name__ == "__main__":
    sys.exit(main())

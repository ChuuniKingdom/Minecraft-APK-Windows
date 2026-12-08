#!/usr/bin/env python3
"""LYRA - read NUL-terminated strings at guest ELF virtual addresses."""
import struct, sys

def load_segments(data):
    (e_phoff,) = struct.unpack_from("<Q", data, 0x20)
    (e_phentsize,) = struct.unpack_from("<H", data, 0x36)
    (e_phnum,) = struct.unpack_from("<H", data, 0x38)
    segs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        (p_type, p_flags) = struct.unpack_from("<II", data, off)
        (p_offset, p_vaddr, p_paddr, p_filesz, p_memsz) = struct.unpack_from("<QQQQQ", data, off + 8)
        if p_type == 1:  # PT_LOAD
            segs.append((p_vaddr, p_filesz, p_offset))
    return segs

def v2o(segs, vaddr):
    for v, fsz, off in segs:
        if v <= vaddr < v + fsz:
            return off + (vaddr - v)
    return None

def main(argv):
    path = argv[1]
    data = open(path, "rb").read()
    segs = load_segments(data)
    for a in argv[2:]:
        v = int(a, 16)
        o = v2o(segs, v)
        if o is None:
            print("%#012x -> (not in a PT_LOAD file range)" % v); continue
        end = data.index(b"\0", o)
        s = data[o:end].decode("utf-8", "replace")
        print("%#012x -> %r" % (v, s))

main(sys.argv)

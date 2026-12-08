"""Dump the bytes around a guest vaddr and report every %fs:0x28 access nearby.

Usage: python -I dump_site_context.py <lib.so> <vaddr_hex> [window]
"""
import struct
import sys


def read_elf_segments(path):
    segs = []
    with open(path, "rb") as f:
        ehdr = f.read(64)
        e_phoff = struct.unpack_from("<Q", ehdr, 32)[0]
        e_phentsize = struct.unpack_from("<H", ehdr, 54)[0]
        e_phnum = struct.unpack_from("<H", ehdr, 56)[0]
        f.seek(e_phoff)
        ph = f.read(e_phentsize * e_phnum)
        for i in range(e_phnum):
            off = i * e_phentsize
            if struct.unpack_from("<I", ph, off)[0] != 1:
                continue
            p_offset = struct.unpack_from("<Q", ph, off + 8)[0]
            p_vaddr = struct.unpack_from("<Q", ph, off + 16)[0]
            p_filesz = struct.unpack_from("<Q", ph, off + 32)[0]
            segs.append((p_vaddr, p_offset, p_filesz))
    return segs


def vaddr_to_offset(segs, vaddr):
    for p_vaddr, p_offset, p_filesz in segs:
        if p_vaddr <= vaddr < p_vaddr + p_filesz:
            return p_offset + (vaddr - p_vaddr)
    return None


def main():
    lib = sys.argv[1]
    vaddr = int(sys.argv[2], 16)
    window = int(sys.argv[3]) if len(sys.argv) > 3 else 0x30
    segs = read_elf_segments(lib)
    fo = vaddr_to_offset(segs, vaddr)
    if fo is None:
        print("UNMAPPED")
        return
    with open(lib, "rb") as f:
        f.seek(fo - window)
        blob = f.read(window * 2)
    start = vaddr - window
    print("CONTEXT around vaddr 0x%x (file offset 0x%x)" % (vaddr, fo))
    print("  target byte is at window index %d" % window)
    for row in range(0, len(blob), 16):
        v = start + row
        b = blob[row:row + 16]
        hexs = " ".join("%02x" % c for c in b)
        mark = ""
        if v <= vaddr < v + 16:
            mark = "  <== faulting instruction starts here (offset +%d)" % (vaddr - v)
        print("  0x%-10x %s%s" % (v, hexs, mark))

    # "mov %fs:0x28,%reg" encodes as 64 48 8b/89 <modrm> 25 28 00 00 00
    # (REX.W with the FS override), so the disp32 "28 00 00 00" starts at j+5.
    print("fs:0x28 accesses inside the window")
    i = 0
    while True:
        i = blob.find(b"\x28\x00\x00\x00", i)
        if i < 0 or i >= len(blob) - 6:
            break
        if (blob[i - 2] & 0x07) == 0x04 and blob[i - 1:i] == b"\x25":
            startb = i - 5
            if startb >= 0 and blob[startb] == 0x64 and blob[startb + 1] == 0x48:
                op = blob[startb + 2]
                kind = "WRITE (mov %%fs:0x28,%%reg)" if op == 0x89 else \
                       "READ  (mov %%fs:0x28,%%reg)" if op == 0x8b else \
                       "opcode %02x" % op
                print("  vaddr=0x%-10x %s   %s" % (start + startb,
                      " ".join("%02x" % c for c in blob[startb:startb + 9]), kind))
        i += 1


if __name__ == "__main__":
    main()

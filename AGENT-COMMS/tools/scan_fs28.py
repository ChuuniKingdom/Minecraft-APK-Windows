"""Scan a guest .so for every %fs:0x28 access and classify read vs write.

Usage: python -I scan_fs28.py <lib.so>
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


def main():
    lib = sys.argv[1]
    segs = read_elf_segments(lib)
    reads = []
    writes = []
    other = []
    for p_vaddr, p_offset, p_filesz in segs:
        with open(lib, "rb") as f:
            f.seek(p_offset)
            blob = f.read(p_filesz)
        i = 0
        while True:
            i = blob.find(b"\x28\x00\x00\x00", i)
            if i < 0 or i >= len(blob) - 6:
                break
            # disp32 at i; ModRM at i-2, SIB at i-1, opcode at i-3
            if (blob[i - 2] & 0x07) == 0x04 and blob[i - 1] == 0x25 \
               and blob[i - 3] in (0x8b, 0x89) and blob[i - 4] == 0x48 and blob[i - 5] == 0x64:
                vaddr = p_vaddr + (i - 5)
                entry = (vaddr, " ".join("%02x" % c for c in blob[i - 5:i + 4]))
                if blob[i - 3] == 0x8b:
                    reads.append(entry)
                else:
                    writes.append(entry)
            i += 1
    print("READ  (mov %%fs:0x28,%%reg) count=%d" % len(reads))
    for v, b in reads[:10]:
        print("   0x%-10x %s" % (v, b))
    print("WRITE (mov %%reg,%%fs:0x28) count=%d" % len(writes))
    for v, b in writes[:10]:
        print("   0x%-10x %s" % (v, b))


if __name__ == "__main__":
    main()

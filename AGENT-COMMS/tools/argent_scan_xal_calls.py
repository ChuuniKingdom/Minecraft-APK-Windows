# Find direct E8 rel32 call sites targeting given vaddrs in an ELF.
# Usage: python -I argent_scan_xal_calls.py <elf> <vaddr1> [vaddr2 ...]
# Prints "vaddr_of_call site" lines. Maps file offset <-> vaddr via PT_LOAD.
import struct, sys

def main():
    path = sys.argv[1]
    targets = set(int(t, 16) for t in sys.argv[2:])
    f = open(path, "rb")
    data_head = f.read(0x1000)
    assert data_head[:4] == b"\x7fELF", "not ELF"
    e_phoff = struct.unpack_from("<Q", data_head, 0x20)[0]
    e_phentsize = struct.unpack_from("<H", data_head, 0x36)[0]
    e_phnum = struct.unpack_from("<H", data_head, 0x38)[0]
    loads = []
    f.seek(e_phoff)
    for i in range(e_phnum):
        ph = f.read(e_phentsize)
        p_type, p_flags = struct.unpack_from("<II", ph, 0)
        p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from("<QQQQQQ", ph, 8)
        if p_type == 1 and p_filesz > 0:
            loads.append((p_offset, p_vaddr, p_filesz))
    hits = []
    for off, vaddr, filesz in loads:
        f.seek(off)
        chunk = f.read(filesz)
        # scan for E8 rel32
        i = 0
        n = len(chunk)
        while True:
            i = chunk.find(b"\xe8", i)
            if i < 0 or i + 5 > n:
                break
            rel = struct.unpack_from("<i", chunk, i + 1)[0]
            # call site vaddr:
            site = vaddr + i
            tgt = site + 5 + rel
            if tgt in targets:
                hits.append((site, tgt))
            i += 1
    for site, tgt in sorted(hits):
        print("call@0x%x -> 0x%x" % (site, tgt))
    print("TOTAL", len(hits))

main()

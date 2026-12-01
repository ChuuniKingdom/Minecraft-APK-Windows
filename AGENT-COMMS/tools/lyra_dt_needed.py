"""Print DT_NEEDED / DT_SONAME / DT_RUNPATH of an ELF64 shared object.

Usage: python -I lyra_dt_needed.py <path-to-.so>
"""
import struct
import sys


def main() -> int:
    if len(sys.argv) != 2:
        sys.stderr.write("usage: lyra_dt_needed.py <elf64-so>\n")
        return 2
    path = sys.argv[1]
    with open(path, "rb") as handle:
        data = handle.read()

    if data[:4] != b"\x7fELF":
        sys.stderr.write("not an ELF file\n")
        return 2
    if data[4] != 2 or data[5] != 1:
        sys.stderr.write("only ELF64 little-endian is supported\n")
        return 2

    e_phoff = struct.unpack_from("<Q", data, 0x20)[0]
    e_phentsize = struct.unpack_from("<H", data, 0x36)[0]
    e_phnum = struct.unpack_from("<H", data, 0x38)[0]

    loads = []
    dyn_off = None
    dyn_sz = None
    for i in range(e_phnum):
        base = e_phoff + i * e_phentsize
        p_type = struct.unpack_from("<I", data, base)[0]
        p_offset = struct.unpack_from("<Q", data, base + 8)[0]
        p_vaddr = struct.unpack_from("<Q", data, base + 16)[0]
        p_filesz = struct.unpack_from("<Q", data, base + 32)[0]
        p_memsz = struct.unpack_from("<Q", data, base + 40)[0]
        if p_type == 1:  # PT_LOAD
            loads.append((p_vaddr, p_filesz, p_offset))
        elif p_type == 2:  # PT_DYNAMIC
            dyn_off = p_offset
            dyn_sz = p_filesz

    if dyn_off is None:
        sys.stderr.write("no PT_DYNAMIC\n")
        return 2

    def vaddr_to_off(vaddr):
        for seg_vaddr, seg_filesz, seg_off in loads:
            if seg_vaddr <= vaddr < seg_vaddr + seg_filesz:
                return seg_off + (vaddr - seg_vaddr)
        return None

    entries = []
    for i in range(dyn_sz // 16):
        off = dyn_off + i * 16
        tag, val = struct.unpack_from("<qQ", data, off)
        if tag == 0:
            break
        entries.append((tag, val))

    strtab_vaddr = None
    for tag, val in entries:
        if tag == 5:  # DT_STRTAB
            strtab_vaddr = val
    if strtab_vaddr is None:
        sys.stderr.write("no DT_STRTAB\n")
        return 2
    strtab_off = vaddr_to_off(strtab_vaddr)
    if strtab_off is None:
        sys.stderr.write("DT_STRTAB is not inside a PT_LOAD\n")
        return 2

    def read_str(offset):
        end = data.index(b"\x00", strtab_off + offset)
        return data[strtab_off + offset:end].decode("utf-8", "replace")

    for tag, val in entries:
        if tag == 1:  # DT_NEEDED
            print("NEEDED %s" % read_str(val))
        elif tag == 14:  # DT_SONAME
            print("SONAME %s" % read_str(val))
        elif tag == 29:  # DT_RUNPATH
            print("RUNPATH %s" % read_str(val))
        elif tag == 15:  # DT_RPATH
            print("RPATH %s" % read_str(val))
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Parse ELF64 dynamic section: print DT_NEEDED, DT_SONAME and exported JNI/entry symbols of interest."""
import struct, sys

def elf_dyn(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF":
        raise SystemExit("not ELF")
    ei_class, ei_data = data[4], data[5]
    assert ei_class == 2, "only ELF64"
    e_phoff, = struct.unpack_from("<Q", data, 0x20)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 0x36)
    dyn_off = dyn_sz = strtab_va = None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, p_flags, p_offset, p_vaddr, _pa, p_filesz, _m, _a = struct.unpack_from("<IIQQQQQQ", data, off)
        if p_type == 2:  # PT_DYNAMIC
            dyn_off, dyn_sz = p_offset, p_filesz
        if p_type == 3:  # PT_INTERP
            print("INTERP:", data[p_offset:p_offset+p_filesz].split(b"\0")[0].decode())
    if dyn_off is None:
        raise SystemExit("no PT_DYNAMIC")
    needed, soname, strtab, strsz, rpath = [], None, None, 0, []
    i = dyn_off
    end = dyn_off + dyn_sz
    while i + 16 <= end:
        tag, val = struct.unpack_from("<qQ", data, i)
        i += 16
        if tag == 0: break
        if tag == 1: needed.append(val)
        elif tag == 14: soname = val
        elif tag == 5: strtab = val
        elif tag == 10: strsz = val
        elif tag == 15: rpath.append(val)
        elif tag == 29: rpath.append(val)  # DT_RUNPATH
    # map strtab vaddr -> file offset via program headers
    strtab_off = None
    for i2 in range(e_phnum):
        off = e_phoff + i2 * e_phentsize
        p_type, _f, p_offset, p_vaddr, _pa, p_filesz, _m, _a = struct.unpack_from("<IIQQQQQQ", data, off)
        if p_type == 1 and strtab is not None and p_vaddr <= strtab < p_vaddr + p_filesz:
            strtab_off = p_offset + (strtab - p_vaddr)
            break
    def getstr(idx):
        if strtab_off is None: return f"<strtab@0x{strtab:x}#{idx}>"
        s = data[strtab_off+idx : strtab_off+strsz]
        return s.split(b"\0")[0].decode(errors="replace")
    print(f"== {path}")
    if soname is not None: print("  SONAME:", getstr(soname))
    for n in needed: print("  NEEDED:", getstr(n))
    for r in rpath: print("  RUNPATH:", getstr(r))

for p in sys.argv[1:]:
    elf_dyn(p)

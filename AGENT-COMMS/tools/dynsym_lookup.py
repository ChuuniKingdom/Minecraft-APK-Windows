"""Dump the .dynsym / .rela.plt record for one or more symbol names.

Usage: python -I dynsym_lookup.py <elf> <name> [<name> ...]

For each name it prints every .dynsym entry (value, size, bind, type,
shndx), whether a .rela.plt / .rela.dyn relocation references it, and the
first bytes at the symbol's value (so a locally-defined thunk is visible).

NOTE on addresses: a symbol's `st_value` is a *virtual address*.  It is
NOT necessarily the file offset.  In the Minecraft PE APK's
`libminecraftpe.so` the first PT_LOAD is off=0/va=0 (so text is
1:1), but the second PT_LOAD is off=0x17a3df30/va=0x17a41f30 -- a
0x4000 vaddr/file-offset skew.  This tool therefore converts every
vaddr through the PT_LOAD table before reading bytes.
"""
import struct
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

SO = sys.argv[1]
NAMES = set(sys.argv[2:])
blob = open(SO, "rb").read()

e_shoff = struct.unpack_from("<Q", blob, 40)[0]
e_shentsize = struct.unpack_from("<H", blob, 58)[0]
e_shnum = struct.unpack_from("<H", blob, 60)[0]
e_shstrndx = struct.unpack_from("<H", blob, 62)[0]
sections = []
for i in range(e_shnum):
    off = e_shoff + i * e_shentsize
    (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
     sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from("<IIQQQQIIQQ", blob, off)
    sections.append(dict(name=sh_name, type=sh_type, offset=sh_offset, size=sh_size,
                         link=sh_link, info=sh_info, entsize=sh_entsize, addr=sh_addr))
shstr = sections[e_shstrndx]
for s in sections:
    s["sname"] = blob[shstr["offset"] + s["name"]:].split(b"\x00")[0].decode("ascii", "replace")
dynsym = next(s for s in sections if s["sname"] == ".dynsym")
dynstr = next(s for s in sections if s["sname"] == ".dynstr")

# ---- PT_LOAD table (for vaddr -> file offset) ----
e_phoff = struct.unpack_from("<Q", blob, 32)[0]
e_phentsize = struct.unpack_from("<H", blob, 54)[0]
e_phnum = struct.unpack_from("<H", blob, 56)[0]
loads = []
for i in range(e_phnum):
    off = e_phoff + i * e_phentsize
    (p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz,
     p_memsz, p_align) = struct.unpack_from("<IIQQQQQQ", blob, off)
    if p_type == 1 and p_filesz:
        loads.append((p_vaddr, p_offset, p_filesz))


def vaddr_to_offset(vaddr):
    """Return the file offset of `vaddr`, or None if it is not mapped."""
    for (va, po, fsz) in loads:
        if va <= vaddr < va + fsz:
            return po + (vaddr - va)
    return None


SHN = {0: "UND", 1: "ABS"}


def name_at(idx):
    start = dynstr["offset"] + idx
    return blob[start:blob.find(b"\x00", start)].decode("ascii", "replace")


BIND = {0: "LOCAL", 1: "GLOBAL", 2: "WEAK"}
TYPE = {0: "NOTYPE", 1: "OBJECT", 2: "FUNC", 3: "SECTION", 10: "GNU_IFUNC"}

entsize = dynsym["entsize"] or 24
idx_of = {}
for i in range(dynsym["size"] // entsize):
    off = dynsym["offset"] + i * entsize
    st_name, st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from("<IBBHQQ", blob, off)
    nm = name_at(st_name)
    if nm in NAMES:
        idx_of.setdefault(nm, []).append((i, st_value, st_size, st_info, st_shndx))

relocs = {}
for rs in [s for s in sections if s["sname"] in (".rela.plt", ".rela.dyn", ".rela.text", ".rela.data")]:
    e = rs["entsize"] or 24
    for i in range(rs["size"] // e):
        off = rs["offset"] + i * e
        r_offset, r_info, r_addend = struct.unpack_from("<QQq", blob, off)
        symidx = r_info >> 32
        rtype = r_info & 0xffffffff
        nm = name_at(struct.unpack_from("<I", blob, dynsym["offset"] + symidx * entsize)[0])
        relocs.setdefault(nm, []).append((rs["sname"], r_offset, rtype, symidx))

for nm in sorted(NAMES):
    print("=" * 76)
    print(nm)
    ent = idx_of.get(nm)
    if not ent:
        print("   NOT in .dynsym")
    for (i, st_value, st_size, st_info, st_shndx) in ent or []:
        shn = SHN.get(st_shndx, "sec#%d" % st_shndx)
        print("   dynsym[%d] value=0x%x size=0x%x bind=%s type=%s shndx=%s"
              % (i, st_value, st_size, BIND.get(st_info >> 4, str(st_info >> 4)),
                 TYPE.get(st_info & 0xf, str(st_info & 0xf)), shn))
        if st_value and st_shndx not in (0,):
            fo = vaddr_to_offset(st_value)
            if fo is None:
                print("      bytes@value: <vaddr 0x%x is not in any PT_LOAD>" % st_value)
            else:
                raw = blob[fo:fo + 16]
                print("      bytes@value (fo=0x%x): %s" % (fo, " ".join("%02x" % b for b in raw)))
    for (sec, r_offset, rtype, symidx) in relocs.get(nm, []):
        print("   %s: got=0x%x type=%d symidx=%d" % (sec, r_offset, rtype, symidx))
    if nm not in relocs:
        print("   NO relocation references this name")

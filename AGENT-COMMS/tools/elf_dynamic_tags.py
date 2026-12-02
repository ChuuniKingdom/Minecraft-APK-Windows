"""Print the ELF dynamic tags of a 64-bit little-endian shared object.

Small, dependency-free, and safe for the 400 MB+ guest libraries: it reads the
program headers (PT_DYNAMIC) and the dynamic string table only -- it never
maps the whole file.

Usage:
    python -I AGENT-COMMS/tools/elf_dynamic_tags.py <file.so> [--names]

With --names it also prints the DT_NEEDED list and the DT_SONAME.
"""

import struct
import sys

DT_NAMES = {
    0: "DT_NULL",
    1: "DT_NEEDED",
    2: "DT_PLTRELSZ",
    3: "DT_PLTGOT",
    4: "DT_HASH",
    5: "DT_STRTAB",
    6: "DT_SYMTAB",
    7: "DT_RELA",
    8: "DT_RELASZ",
    9: "DT_RELAENT",
    10: "DT_STRSZ",
    11: "DT_SYMENT",
    12: "DT_INIT",
    13: "DT_FINI",
    14: "DT_SONAME",
    15: "DT_RPATH",
    20: "DT_PLTREL",
    21: "DT_DEBUG",
    23: "DT_JMPREL",
    24: "DT_BIND_NOW",
    25: "DT_INIT_ARRAY",
    26: "DT_FINI_ARRAY",
    27: "DT_INIT_ARRAYSZ",
    28: "DT_FINI_ARRAYSZ",
    30: "DT_FLAGS",
    0x6ffffef5: "DT_GNU_HASH",
    0x6ffffff0: "DT_VERSYM",
    0x6ffffffc: "DT_VERDEF",
    0x6ffffffd: "DT_VERDEFNUM",
    0x6ffffffe: "DT_VERNEED",
    0x6fffffff: "DT_VERNEEDNUM",
    0x6ffffff9: "DT_RELACOUNT",
    0x6ffffffa: "DT_RELCOUNT",
    0x6ffffffb: "DT_FLAGS_1",
}

DF_1 = {
    0x00000001: "DF_1_NOW",
    0x00000002: "DF_1_GLOBAL",
    0x00000004: "DF_1_GROUP",
    0x00000008: "DF_1_NODELETE",
    0x00000010: "DF_1_LOADFLTR",
    0x00000020: "DF_1_ORIGIN",
    0x00000040: "DF_1_DIRECT",
    0x00000080: "DF_1_TRANSL",
    0x00000100: "DF_1_INTERPOSE",
    0x00000200: "DF_1_NODEFLIB",
    0x00000400: "DF_1_NODUMP",
    0x00000800: "DF_1_CONFALT",
    0x00001000: "DF_1_ENDFILTEE",
    0x00002000: "DF_1_DISPRELPND",
    0x00004000: "DF_1_DISPRELDNE",
    0x00008000: "DF_1_NODIRECT",
    0x00010000: "DF_1_IGNMDEF",
    0x00020000: "DF_1_NOKSYMS",
    0x00040000: "DF_1_NOHDR",
    0x00080000: "DF_1_FILTERED",
    0x00100000: "DF_1_EXPORTS",
    0x00200000: "DF_1_NOSUID",
    0x00400000: "DF_1_FORCE_RUNPATH",
    0x00800000: "DF_1_PIE",
}


def read_elf(path):
    fh = open(path, "rb")
    try:
        head = fh.read(64)
        if head[:4] != b"\x7fELF":
            raise SystemExit("%s: not an ELF file" % path)
        if head[4] != 2:
            raise SystemExit("%s: not ELFCLASS64" % path)
        if head[5] != 1:
            raise SystemExit("%s: not little-endian" % path)

        (e_phoff,) = struct.unpack_from("<Q", head, 0x20)
        (e_phentsize, e_phnum) = struct.unpack_from("<HH", head, 0x36)

        fh.seek(e_phoff)
        phdrs = fh.read(e_phentsize * e_phnum)

        loads = []
        dyn = None
        for i in range(e_phnum):
            off = i * e_phentsize
            p_type, p_flags = struct.unpack_from("<II", phdrs, off)
            p_offset, p_vaddr, p_paddr = struct.unpack_from("<QQQ", phdrs, off + 8)
            p_filesz, p_memsz, p_align = struct.unpack_from("<QQQ", phdrs, off + 32)
            if p_type == 1:  # PT_LOAD
                loads.append((p_vaddr, p_memsz, p_offset, p_filesz))
            elif p_type == 2:  # PT_DYNAMIC
                dyn = (p_offset, p_filesz)

        if dyn is None:
            raise SystemExit("%s: no PT_DYNAMIC" % path)

        def vaddr_to_off(vaddr):
            for pv, pm, po, pf in loads:
                if pv <= vaddr < pv + pm:
                    return po + (vaddr - pv)
            raise SystemExit("vaddr 0x%x is not in any PT_LOAD" % vaddr)

        fh.seek(dyn[0])
        raw = fh.read(dyn[1])

        tags = []
        for i in range(0, len(raw) - 15, 16):
            d_tag, d_val = struct.unpack_from("<qQ", raw, i)
            tags.append((d_tag, d_val))
            if d_tag == 0:
                break

        by_tag = {}
        for t, v in tags:
            by_tag.setdefault(t, v)

        # DT_STRTAB is a vaddr; read the string table from the file
        strtab_off = None
        if 5 in by_tag:
            strtab_off = vaddr_to_off(by_tag[5])
        strsz = by_tag.get(10, 0)

        def getstr(idx):
            if strtab_off is None:
                return "<no strtab>"
            # The file handle above is closed by the time the caller asks for a
            # name, so re-open it here instead of touching the closed handle.
            with open(path, "rb") as sfh:
                sfh.seek(strtab_off + idx)
                out = b""
                while True:
                    c = sfh.read(1)
                    if not c or c == b"\x00":
                        break
                    out += c
            return out.decode("utf-8", "replace")

        return tags, by_tag, getstr
    finally:
        fh.close()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    want_names = "--names" in sys.argv
    if len(args) != 1:
        raise SystemExit(__doc__)
    path = args[0]

    tags, by_tag, getstr = read_elf(path)

    print("# %s" % path)
    for t, v in tags:
        name = DT_NAMES.get(t)
        extra = ""
        if t == 1 and want_names:
            extra = "  -> %s" % getstr(v)
        if t == 14 and want_names:
            extra = "  -> %s" % getstr(v)
        if t == 0x6ffffffb:
            flags = [n for bit, n in DF_1.items() if v & bit]
            extra = "  -> %s" % (", ".join(flags) if flags else "(none)")
        if t == 30:
            extra = "  -> 0x%x" % v
        if name is None:
            name = "0x%x" % (t & 0xffffffffffffffff)
        print("  %-18s 0x%016x%s" % (name, v, extra))


if __name__ == "__main__":
    main()

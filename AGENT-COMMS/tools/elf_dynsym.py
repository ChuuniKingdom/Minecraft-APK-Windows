#!/usr/bin/env python3
"""ARGUS - list the dynamic symbols of an ELF64 shared object.

Why: the guest is an Android x86_64 .so, and the question "does the guest
import this symbol, or does it define it itself" decides whether the port has
to provide it.  A name that only appears as a string in the file says
nothing; the dynamic symbol table says who owns it.

  UND  (st_shndx == 0)  the guest imports it -> the port must provide it
  defined                the guest carries its own copy

Usage:
    python -I elf_dynsym.py <file.so> [--grep PATTERN] [--und] [--defined]

No external dependencies, so it works where readelf/nm are not installed.
"""

import struct
import sys


def read_elf_sections(data):
    if data[:4] != b"\x7fELF":
        raise SystemExit("not an ELF file")
    if data[4] != 2:
        raise SystemExit("not ELF64")
    (e_shoff,) = struct.unpack_from("<Q", data, 0x28)
    (e_shentsize,) = struct.unpack_from("<H", data, 0x3A)
    (e_shnum,) = struct.unpack_from("<H", data, 0x3C)
    sections = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_addralign, sh_entsize) = struct.unpack_from(
            "<IIQQQQIIQQ", data, off)
        sections.append(dict(name=sh_name, type=sh_type, offset=sh_offset,
                             size=sh_size, link=sh_link, entsize=sh_entsize))
    return sections


def cstring(data, off):
    end = data.index(b"\0", off)
    return data[off:end].decode("utf-8", "replace")


def dynsyms(path):
    data = open(path, "rb").read()
    sections = read_elf_sections(data)
    out = []
    for sec in sections:
        if sec["type"] != 11:  # SHT_DYNSYM
            continue
        strtab = sections[sec["link"]]
        strbase = strtab["offset"]
        count = sec["size"] // sec["entsize"] if sec["entsize"] else 0
        for i in range(count):
            off = sec["offset"] + i * sec["entsize"]
            (st_name, st_info, st_other, st_shndx, st_value,
             st_size) = struct.unpack_from("<IBBHQQ", data, off)
            name = cstring(data, strbase + st_name)
            out.append(dict(name=name, info=st_info, shndx=st_shndx,
                            value=st_value, size=st_size,
                            bind=st_info >> 4, type=st_info & 0xF))
    return out


def main(argv):
    grep = None
    und = "--und" in argv
    defined = "--defined" in argv
    args = []
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--grep":
            grep = argv[i + 1]
            i += 2
            continue
        if a.startswith("--"):
            i += 1
            continue
        args.append(a)
        i += 1
    if not args:
        sys.stderr.write(__doc__)
        return 2
    for path in args:
        syms = dynsyms(path)
        if grep:
            syms = [s for s in syms if grep in s["name"]]
        for s in syms:
            if und and s["shndx"] != 0:
                continue
            if defined and s["shndx"] == 0:
                continue
            kind = "UND " if s["shndx"] == 0 else "def "
            print("%s %-40s bind=%d type=%d shndx=%d" %
                  (kind, s["name"], s["bind"], s["type"], s["shndx"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

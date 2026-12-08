#!/usr/bin/env python3
"""Read ELF dynamic symbols straight out of an APK zip entry.

No extraction of the (multi-hundred-MB) .so is needed: the zip entry is
streamed and only the ELF header, section table, .dynsym and .dynstr are
read.  Used to diff the import surface of several Minecraft PE APK
versions so the Win32 shim can be checked against the union of them.

Usage:
    python apk_elf_syms.py <apk> [more.apk ...] [--lib lib/x86_64/libminecraftpe.so]
                            [--json out.json] [--und-only]
"""
import argparse
import json
import os
import struct
import sys
import zipfile

SHT_DYNSYM = 11
SHN_UNDEF = 0


class ElfError(Exception):
    pass


class ZipReader:
    """Random-access reader over a single zip entry.

    The entry is inflated once into memory: a zip stream cannot seek without
    re-inflating from the start, and the ELF section table sits at the very
    end of a 360 MB .so, so seeking would decompress the file repeatedly.
    """

    def __init__(self, path, entry):
        self.zf = zipfile.ZipFile(path)
        with self.zf.open(entry, "r") as fp:
            self.buf = fp.read()

    def read_at(self, off, size):
        return self.buf[off:off + size]

    def close(self):
        self.buf = b""
        try:
            self.zf.close()
        except Exception:
            pass


def _read_cstr(buf, off):
    end = buf.find(b"\x00", off)
    if end < 0:
        return ""
    return buf[off:end].decode("utf-8", "replace")


def parse_dynsym(reader):
    """Return (undefined_names, defined_names, needed, soname)."""
    hdr = reader.read_at(0, 64)
    if hdr[:4] != b"\x7fELF":
        raise ElfError("not an ELF file")
    if hdr[4] != 2:
        raise ElfError("not ELF64")
    (e_shoff,) = struct.unpack_from("<Q", hdr, 0x28)
    (e_shentsize,) = struct.unpack_from("<H", hdr, 0x3A)
    (e_shnum,) = struct.unpack_from("<H", hdr, 0x3C)
    (e_shstrndx,) = struct.unpack_from("<H", hdr, 0x3E)

    if e_shoff == 0 or e_shnum == 0:
        raise ElfError("no section table")

    shdrs = reader.read_at(e_shoff, e_shentsize * e_shnum)

    def sh(i):
        o = i * e_shentsize
        (name, typ, flags, addr, offset, size, link, info, align,
         entsize) = struct.unpack_from("<IIQQQQIIQQ", shdrs, o)
        return dict(name_off=name, type=typ, offset=offset, size=size,
                    link=link, entsize=entsize)

    sections = [sh(i) for i in range(e_shnum)]

    # section names (for .dynsym / .dynstr discovery)
    shstr = sections[e_shstrndx]
    shstrbuf = reader.read_at(shstr["offset"], shstr["size"])

    def sname(s):
        return _read_cstr(shstrbuf, s["name_off"])

    dynsym = dynstr = None
    for s in sections:
        n = sname(s)
        if n == ".dynsym":
            dynsym = s
        elif n == ".dynstr":
            dynstr = s
    if dynsym is None or dynstr is None:
        raise ElfError("no .dynsym/.dynstr")

    symbuf = reader.read_at(dynsym["offset"], dynsym["size"])
    strbuf = reader.read_at(dynstr["offset"], dynstr["size"])

    undef, defined = [], []
    entsize = dynsym["entsize"] or 24
    for off in range(0, len(symbuf), entsize):
        st_name, st_info, st_other, st_shndx, st_value, st_size = \
            struct.unpack_from("<IBBHQQ", symbuf, off)
        if st_name == 0:
            continue
        name = _read_cstr(strbuf, st_name)
        if not name:
            continue
        if st_shndx == SHN_UNDEF:
            if (st_other & 0x3) not in (1,):  # skip versioned-hidden
                pass
            undef.append(name)
        else:
            defined.append(name)
    return undef, defined


def parse_dynamic(reader):
    """Return DT_NEEDED list and DT_SONAME from .dynamic (best effort)."""
    hdr = reader.read_at(0, 64)
    (e_phoff,) = struct.unpack_from("<Q", hdr, 0x20)
    (e_phentsize,) = struct.unpack_from("<H", hdr, 0x36)
    (e_phnum,) = struct.unpack_from("<H", hdr, 0x38)
    needed, soname = [], None
    for i in range(e_phnum):
        ph = reader.read_at(e_phoff + i * e_phentsize, e_phentsize)
        p_type, = struct.unpack_from("<I", ph, 0)
        if p_type != 2:  # PT_DYNAMIC
            continue
        p_offset, p_vaddr, p_paddr, p_filesz = struct.unpack_from("<QQQQ", ph, 8)
        dyn = reader.read_at(p_offset, p_filesz)
        i2 = 0
        while i2 + 16 <= len(dyn):
            d_tag, d_val = struct.unpack_from("<qQ", dyn, i2)
            i2 += 16
            if d_tag == 0:
                break
            if d_tag == 1:  # DT_NEEDED
                needed.append(d_val)
            elif d_tag == 14:  # DT_SONAME
                soname = d_val
        break
    return needed, soname


def dynstr_names(reader, needed_offsets, soname_off):
    """Resolve DT_NEEDED / DT_SONAME string-table offsets."""
    hdr = reader.read_at(0, 64)
    (e_shoff,) = struct.unpack_from("<Q", hdr, 0x28)
    (e_shentsize,) = struct.unpack_from("<H", hdr, 0x3A)
    (e_shnum,) = struct.unpack_from("<H", hdr, 0x3C)
    (e_shstrndx,) = struct.unpack_from("<H", hdr, 0x3E)
    shdrs = reader.read_at(e_shoff, e_shentsize * e_shnum)

    def sh(i):
        o = i * e_shentsize
        (name, typ, flags, addr, offset, size, link, info, align,
         entsize) = struct.unpack_from("<IIQQQQIIQQ", shdrs, o)
        return dict(name_off=name, type=typ, offset=offset, size=size)

    sections = [sh(i) for i in range(e_shnum)]
    shstr = sections[e_shstrndx]
    shstrbuf = reader.read_at(shstr["offset"], shstr["size"])
    dynstr = None
    for s in sections:
        o = s["name_off"]
        if _read_cstr(shstrbuf, o) == ".dynstr":
            dynstr = s
            break
    if dynstr is None:
        return [str(x) for x in needed_offsets], soname_off
    strbuf = reader.read_at(dynstr["offset"], dynstr["size"])
    return ([_read_cstr(strbuf, o) for o in needed_offsets],
            _read_cstr(strbuf, soname_off) if soname_off is not None else None)


def analyze(apk, lib_entry):
    out = {"apk": os.path.basename(apk), "path": apk, "lib": lib_entry}
    zf = zipfile.ZipFile(apk)
    names = set(zf.namelist())
    out["has_lib"] = lib_entry in names
    if lib_entry not in names:
        zf.close()
        return out
    zf.close()

    r = ZipReader(apk, lib_entry)
    try:
        undef, defined = parse_dynsym(r)
        need_off, soname_off = parse_dynamic(r)
        needed, soname = dynstr_names(r, need_off, soname_off)
    finally:
        r.close()
    out["undefined"] = sorted(set(undef))
    out["defined"] = sorted(set(defined))
    out["needed"] = needed
    out["soname"] = soname
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apks", nargs="+")
    ap.add_argument("--lib", default="lib/x86_64/libminecraftpe.so")
    ap.add_argument("--json", default=None)
    ap.add_argument("--und-only", action="store_true")
    args = ap.parse_args()

    results = []
    for a in args.apks:
        try:
            res = analyze(a, args.lib)
        except (ElfError, KeyError, zipfile.BadZipFile) as e:
            res = {"apk": os.path.basename(a), "path": a, "lib": args.lib,
                   "error": str(e)}
        results.append(res)
        if "error" in res:
            print("ERROR %s: %s" % (res["apk"], res["error"]))
            continue
        print("%-34s undef=%-5d defined=%-5d needed=%s" % (
            res["apk"], len(res["undefined"]), len(res["defined"]),
            ",".join(res["needed"]) or "-"))

    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(results, f, indent=1, ensure_ascii=False)
        print("wrote", args.json)

    if len(results) > 1 and all("undefined" in r for r in results):
        union = set()
        for r in results:
            union |= set(r["undefined"])
        print("\nUND union across %d APKs: %d" % (len(results), len(union)))
        for i, r in enumerate(results):
            only = set(r["undefined"]) - set().union(
                *[set(x["undefined"]) for j, x in enumerate(results) if j != i])
            if only:
                print("  only in %s: %d" % (r["apk"], len(only)))
                if args.und_only:
                    for s in sorted(only):
                        print("     ", s)


if __name__ == "__main__":
    main()

"""Attribute every AV in a crash log to the guest module that contains it,
and print the faulting instruction bytes read from that module's file.

Module bases come from the "linker: mcpelauncher_linker_notifylldb <path> <base>"
lines in the log, so no base has to be passed in by hand.

Usage: python -I attribute_sites.py <log.txt>
"""
import os
import re
import struct
import sys


def read_elf_segments(path):
    segs = []
    with open(path, "rb") as f:
        ehdr = f.read(64)
        if ehdr[:4] != b"\x7fELF":
            return segs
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
            p_memsz = struct.unpack_from("<Q", ph, off + 40)[0]
            segs.append((p_vaddr, p_memsz, p_offset, p_filesz))
    return segs


def main():
    log_path = sys.argv[1]
    base_re = re.compile(r"linker: mcpelauncher_linker_notifylldb\s+(.+?)\s+(0x[0-9a-fA-F]+)\s*$")
    crash_re = re.compile(
        r"EXCEPTION_ACCESS_VIOLATION.*rip=(0x[0-9a-fA-F]+)\s+fault=(0x[0-9a-fA-F]+)\s+"
        r"fs_base=(0x[0-9a-fA-F]+)")

    modules = []  # (name, path, base)
    crashes = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = base_re.search(line.strip())
            if m:
                path = m.group(1)
                modules.append((os.path.basename(path), path, int(m.group(2), 16)))
            m = crash_re.search(line)
            if m:
                crashes.append((int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16)))

    segcache = {}
    counts = {}
    unknown = 0
    for name, path, base in modules:
        if path not in segcache:
            segcache[path] = read_elf_segments(path)
    for rip, fault, fs_base in crashes:
        hit = None
        for name, path, base in modules:
            segs = segcache[path]
            for p_vaddr, p_memsz, p_offset, p_filesz in segs:
                if base + p_vaddr <= rip < base + p_vaddr + p_filesz:
                    hit = (name, path, base, p_vaddr, p_offset, p_filesz)
                    break
            if hit:
                break
        if not hit:
            unknown += 1
            counts[("UNATTRIBUTED", "?", 0, "?")] = counts.get(("UNATTRIBUTED", "?", 0, "?"), 0) + 1
            continue
        name, path, base, p_vaddr, p_offset, p_filesz = hit
        vaddr = rip - base
        fo = p_offset + (vaddr - p_vaddr)
        with open(path, "rb") as f:
            f.seek(fo)
            b = f.read(9)
        key = (name, " ".join("%02x" % c for c in b), fault, "fs_base=%s" % ("0" if fs_base == 0 else "nonzero"))
        counts[key] = counts.get(key, 0) + 1

    print("LOG %s" % log_path)
    print("MODULES %d   AV_LINES %d   UNATTRIBUTED %d" % (len(modules), len(crashes), unknown))
    print("module | bytes | fault | fs_base | count")
    for k in sorted(counts, key=lambda x: -counts[x]):
        print("%-28s | %-26s | %-6s | %-12s | %d" % (k[0], k[1], k[2], k[3], counts[k]))


if __name__ == "__main__":
    main()

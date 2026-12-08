# NIMBUS - resolve the guest symbols behind a TLS fs-base fault storm.
#
# The port's crash reporter prints one line per fault:
#   [crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=15016 rip=0x252ebc6d277
#          fault=0x28 fs_base=0x0 tcb=... repairs=3
# and the linker prints "notifylldb <path> <base>" for every image it maps.
#
# This script joins the two: every faulting rip is turned into a
# library-relative offset and then into the nearest exported symbol, so the
# storm can be reported as "this function, in this library" instead of a bare
# address.  The offsets are ASLR independent.
#
# Usage:
#     python3 -I resolve-fault-symbols.py <logfile> [--nm <llvm-nm>] [--libdir <dir>]

import bisect
import collections
import os
import re
import struct
import subprocess
import sys

NM = "C:/msys64/clang64/bin/llvm-nm"
LIBDIR = None


def load_libs(path):
    libs = []
    seen = set()
    with open(path, "rb") as fh:
        text = fh.read().decode("utf-8", "replace")
    for line in text.splitlines():
        m = re.search(r"notifylldb (.+) (0x[0-9a-fA-F]+)", line)
        if not m:
            continue
        lib = m.group(1).strip()
        base = int(m.group(2), 16)
        key = (lib, base)
        if key in seen:
            continue
        seen.add(key)
        libs.append((lib, base))
    return libs


def load_symbols(lib):
    """Return (sorted addresses, names) for the exported symbols of one lib."""
    try:
        out = subprocess.run([NM, "-D", "--defined-only", "-n", lib],
                             capture_output=True, text=True, errors="replace").stdout
    except OSError:
        return [], []
    addrs = []
    names = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 3:
            continue
        try:
            addr = int(parts[0], 16)
        except ValueError:
            continue
        addrs.append(addr)
        names.append(parts[2])
    return addrs, names


def elf_range(path):
    """Return (lo, hi) of the ELF virtual address range, or None.

    The linker maps a guest library at the base it prints in "notifylldb",
    and the guest code addresses are "base + ELF vaddr".  Using the program
    headers gives the exact extent of the mapping.  A fixed containment
    window (0x40000000) is wrong here: with several libraries mapped next to
    each other it attributes an address to whichever library was loaded
    first, which silently mislabels every fault site.
    """
    try:
        with open(path, "rb") as fh:
            data = fh.read(4096)
    except OSError:
        return None
    if data[:4] != b"\x7fELF" or data[4] != 2:  # ELF64 only
        return None
    e_phoff = struct.unpack_from("<Q", data, 0x20)[0]
    e_phentsize = struct.unpack_from("<H", data, 0x36)[0]
    e_phnum = struct.unpack_from("<H", data, 0x38)[0]
    if e_phnum == 0 or e_phnum > 512:
        return None
    lo = None
    hi = None
    try:
        with open(path, "rb") as fh:
            for i in range(e_phnum):
                off = e_phoff + i * e_phentsize
                fh.seek(off)
                ph = fh.read(e_phentsize)
                if len(ph) < 56:
                    break
                p_type = struct.unpack_from("<I", ph, 0)[0]
                if p_type != 1:  # PT_LOAD
                    continue
                p_vaddr = struct.unpack_from("<Q", ph, 16)[0]
                p_memsz = struct.unpack_from("<Q", ph, 40)[0]
                if p_memsz == 0:
                    continue
                lo = p_vaddr if lo is None else min(lo, p_vaddr)
                hi = p_vaddr + p_memsz if hi is None else max(hi, p_vaddr + p_memsz)
    except OSError:
        return None
    if lo is None or hi is None or hi <= lo:
        return None
    return lo, hi



def nearest(addrs, names, offset):
    if not addrs:
        return "?"
    i = bisect.bisect_right(addrs, offset) - 1
    if i < 0:
        return "?"
    delta = offset - addrs[i]
    name = names[i]
    if delta:
        return "%s+0x%x" % (name, delta)
    return name


def main():
    args = sys.argv[1:]
    if len(args) < 1:
        print(__doc__)
        return 2
    logfile = args[0]
    rest = args[1:]
    for i, a in enumerate(rest):
        if a == "--nm":
            NM = rest[i + 1]
        elif a == "--libdir":
            LIBDIR = rest[i + 1]

    libs = load_libs(logfile)
    libdir = LIBDIR or os.path.dirname(os.path.abspath(logfile))

    with open(logfile, "rb") as fh:
        text = fh.read().decode("utf-8", "replace")

    faults = []
    for line in text.splitlines():
        if "[crash]" not in line:
            continue
        m = re.search(r"rip=(0x[0-9a-fA-F]+)", line)
        if not m:
            continue
        rip = int(m.group(1), 16)
        tid = re.search(r"tid=(\d+)", line)
        fault = re.search(r"fault=(0x[0-9a-fA-F]+)", line)
        fsb = re.search(r"fs_base=(0x[0-9a-fA-F]+)", line)
        tcb = re.search(r"tcb=([0-9a-fA-Fx]+)", line)
        rep = re.search(r"repairs=(\d+)", line)
        faults.append({
            "rip": rip,
            "tid": tid.group(1) if tid else "?",
            "fault": fault.group(1) if fault else "?",
            "fs_base": fsb.group(1) if fsb else "?",
            "tcb": tcb.group(1) if tcb else "?",
            "repairs": rep.group(1) if rep else "?",
            "line": line.strip(),
        })

    print("fault lines: %d" % len(faults))
    tids = collections.Counter(f["tid"] for f in faults)
    print("faulting threads: %s" % ", ".join("%s x%d" % (t, c) for t, c in tids.most_common()))
    fsb = collections.Counter(f["fs_base"] for f in faults)
    print("fs_base values: %s" % ", ".join("%s x%d" % (v, c) for v, c in fsb.most_common()))
    faults_off = collections.Counter(f["fault"] for f in faults)
    print("fault offsets: %s" % ", ".join("%s x%d" % (v, c) for v, c in faults_off.most_common()))
    print()

    symcache = {}
    pathcache = {}

    def path_for(lib):
        if lib not in pathcache:
            path = lib
            if not os.path.isabs(path) or not os.path.exists(path):
                cand = os.path.join(libdir, os.path.basename(lib))
                path = cand if os.path.exists(cand) else lib
            pathcache[lib] = path
        return pathcache[lib]

    def syms_for(lib):
        if lib not in symcache:
            symcache[lib] = load_symbols(path_for(lib))
        return symcache[lib]

    hits = collections.Counter()
    detail = {}
    for f in faults:
        hit = None
        for lib, base in libs:
            rng = elf_range(path_for(lib))
            if rng is None:
                # No usable ELF headers: fall back to the next mapped image
                # above this one, which is the tightest bound available.
                continue
            lo, hi = rng
            if base + lo <= f["rip"] < base + hi:
                hit = (lib, base)
                break
        if not hit:
            key = ("<unmapped>", 0, "?")
            hits[key] += 1
            detail.setdefault(key, f)
            continue
        lib, base = hit
        off = f["rip"] - base
        addrs, names = syms_for(lib)
        sym = nearest(addrs, names, off)
        key = (os.path.basename(lib), off, sym)
        hits[(os.path.basename(lib), off, sym)] += 1
        detail.setdefault(key, f)

    print("=== fault sites (library, offset, symbol, count) ===")
    for (lib, off, sym), count in hits.most_common():
        f = detail[(lib, off, sym)]
        print("%3dx %-28s +0x%-9x %-60s tid=%s fault=%s fs_base=%s tcb=%s" %
              (count, lib, off, sym, f["tid"], f["fault"], f["fs_base"], f["tcb"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

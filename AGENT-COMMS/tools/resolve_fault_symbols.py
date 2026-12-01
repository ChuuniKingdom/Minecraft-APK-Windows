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

    def syms_for(lib):
        if lib not in symcache:
            path = lib
            if not os.path.isabs(path) or not os.path.exists(path):
                cand = os.path.join(libdir, os.path.basename(lib))
                path = cand if os.path.exists(cand) else lib
            symcache[lib] = load_symbols(path)
        return symcache[lib]

    hits = collections.Counter()
    detail = {}
    for f in faults:
        hit = None
        for lib, base in libs:
            if base <= f["rip"] < base + 0x40000000:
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

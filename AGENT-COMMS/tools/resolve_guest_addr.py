# NIMBUS - resolve a guest address from a crash backtrace to a library + offset.
#
# The linker's notifylldb trace prints "<path> <base>" for every library it
# maps, so the guest address in a backtrace can be turned back into a
# library-relative offset (which is ASLR independent and therefore
# comparable between runs and between agents).
#
# Usage:
#     python3 -I resolve-guest-addr.py <logfile> <addr> [addr ...]

import os
import re
import struct
import sys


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


def elf_range(path):
    """Return (lo, hi) of the ELF virtual address range, or None.

    The linker maps a guest library at the base it prints in "notifylldb",
    and the guest code addresses are "base + ELF vaddr".  The program
    headers give the exact extent of that mapping.  A fixed containment
    window (0x40000000) is wrong here: the guest libraries are mapped next
    to each other, so the window attributes an address to whichever library
    was loaded first and silently mislabels it (observed: a heap pointer in
    libMediaDecoders_Android.so reported as libPlayFabMultiplayer.so).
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
                fh.seek(e_phoff + i * e_phentsize)
                ph = fh.read(e_phentsize)
                if len(ph) < 56:
                    break
                if struct.unpack_from("<I", ph, 0)[0] != 1:  # PT_LOAD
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


def find_library(libs, addr, libdirs):
    """Return (lib, base, lo, hi) of the library whose mapping holds addr."""
    for lib, base in libs:
        path = lib
        if not os.path.isabs(path) or not os.path.exists(path):
            for d in libdirs:
                cand = os.path.join(d, os.path.basename(lib))
                if os.path.exists(cand):
                    path = cand
                    break
        rng = elf_range(path)
        if rng is None:
            continue
        lo, hi = rng
        if base + lo <= addr < base + hi:
            return (lib, base, lo, hi)
    return None


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    logfile = sys.argv[1]
    libs = load_libs(logfile)
    libdirs = [os.path.dirname(os.path.abspath(logfile)),
               os.path.abspath("."),
               r"C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\android-root\game\lib\x86_64"]
    print("libraries mapped in %s: %d" % (os.path.basename(logfile), len(libs)))
    for lib, base in libs:
        print("  0x%-14x %s" % (base, os.path.basename(lib)))
    print()
    for raw in sys.argv[2:]:
        addr = int(raw, 16)
        hit = find_library(libs, addr, libdirs)
        if hit:
            lib, base, lo, hi = hit
            print("0x%x -> %s + 0x%x (base 0x%x)" %
                  (addr, os.path.basename(lib), addr - base, base))
        else:
            print("0x%x -> no mapped library contains it" % addr)
    return 0


if __name__ == "__main__":
    sys.exit(main())

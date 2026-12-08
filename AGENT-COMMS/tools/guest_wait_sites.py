"""ARGENT - census of the guest's blocking-wait call sites (static).

Why this exists:
  A runtime thread census (ARGUS, `argus_thread_census.py`) reports a guest
  return address on a parked thread's stack.  To decide whether that address
  is a *live* return address of a wait call, we need the exhaustive list of
  the guest's wait call sites.  This tool produces exactly that list, with
  the enclosing function and the return address each call site would push.

  It also answers the reverse question for a given address:
    "is 0xXXXXXXXX a return address of a wait call, and does the function
     that contains it call a wait at all?"

Usage:
    python -I guest_wait_sites.py <elf>                       # table
    python -I guest_wait_sites.py <elf> 0x8e5f575             # explain address

Everything printed is ASCII (the Windows console here is CP932).
"""

import importlib.util
import os
import struct
import sys


def _find_fsx():
    here = os.path.dirname(os.path.abspath(__file__))
    candidates = [os.path.join(here, "find_string_xrefs.py")]
    d = here
    for _ in range(6):
        d = os.path.dirname(d)
        if not d:
            break
        candidates.append(os.path.join(d, "AGENT-COMMS", "tools", "find_string_xrefs.py"))
    for c in candidates:
        if os.path.isfile(c):
            return c
    raise SystemExit("find_string_xrefs.py not found near %s" % __file__)


spec = importlib.util.spec_from_file_location("fsx", _find_fsx())
fsx = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fsx)

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

WAIT_SYMBOLS = ("pthread_cond_wait", "pthread_cond_timedwait")


def exec_ranges(segs):
    out = []
    for v, memsz, off, filesz, flags in segs:
        if flags & 1:  # PF_X
            out.append((v, off, filesz))
    return out


def plt_stub(plt, name):
    for addr, sym in plt.items():
        if sym == name:
            return addr
    return None


def call_sites(blob, ranges, targets):
    """Every `call rel32` whose destination is in `targets` (one pass).

    The guest image is ~400 MiB, so the scan is done once for all targets
    instead of once per target.
    """
    want = set(targets)
    hits = {t: [] for t in want}
    for v, off, filesz in ranges:
        for i in range(filesz - 5):
            if blob[off + i] != 0xE8:
                continue
            rel = struct.unpack_from("<i", blob, off + i + 1)[0]
            site = v + i
            dst = site + 5 + rel
            if dst in want:
                hits[dst].append(site)
    return {t: sorted(v) for t, v in hits.items()}


def enclosing(blob, segs, addr):
    try:
        start = fsx.find_function_start(blob, segs, addr)
    except Exception:
        start = None
    return start


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    elf = sys.argv[1]
    blob, segs = fsx.read_elf_segments(elf)
    plt = {}
    try:
        plt = fsx.read_plt_symbols(elf, blob, segs)
    except Exception as exc:
        print("note: no PLT symbols (%s)" % exc)
    ranges = exec_ranges(segs)

    table = []
    stubs = {}
    for name in WAIT_SYMBOLS:
        stub = plt_stub(plt, name)
        if stub is None:
            print("note: %s is not imported by this ELF" % name)
            continue
        stubs[name] = stub

    probe = int(sys.argv[2], 0) if len(sys.argv) > 2 else None
    extra = set()
    if probe is not None:
        pf = enclosing(blob, segs, probe)
        if pf is not None:
            extra.add(pf)

    all_sites = call_sites(blob, ranges, set(stubs.values()) | extra)
    for name, stub in stubs.items():
        for site in all_sites.get(stub, []):
            table.append((name, site, site + 5, enclosing(blob, segs, site)))
    table.sort(key=lambda row: row[1])

    print("ELF: %s" % elf)
    print("wait call sites: %d" % len(table))
    print()
    print("%-24s %-12s %-12s %s" % ("api", "call site", "ret addr", "enclosing fn (prologue scan)"))
    for name, site, ret, fn in table:
        print("%-24s 0x%-10x 0x%-10x %s" % (name, site, ret, hex(fn) if fn else "?"))

    if probe is not None:
        print()
        print("=== probe 0x%x ===" % probe)
        matched = [row for row in table if row[2] == probe]
        if matched:
            for name, site, ret, fn in matched:
                print("  IS a live return address of %s called at 0x%x (fn %s)" % (name, site, hex(fn) if fn else "?"))
        else:
            print("  NOT a return address of any wait call site")
        # Which functions contain a wait site, and does the probe live in one?
        wait_fns = sorted({row[3] for row in table if row[3] is not None})
        fn = enclosing(blob, segs, probe)
        print("  enclosing fn of probe: %s" % (hex(fn) if fn else "?"))
        if fn is not None and fn in wait_fns:
            print("  -> that function DOES contain a wait call site")
        elif fn is not None:
            print("  -> that function contains NO wait call site")
        # Direct callers of the probe's function (E8 rel32 only).
        if fn is not None:
            callers = all_sites.get(fn, [])
            print("  direct `call` sites of that function: %s" % ([hex(c) for c in callers] or "none (indirect only)"))


if __name__ == "__main__":
    main()

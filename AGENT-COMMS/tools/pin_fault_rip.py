#!/usr/bin/env python3
"""Pin a faulting rip to a guest module and a fixed file offset.

The client logs two kinds of information that are enough to localise a fatal
fault without a debugger:

    linker: mcpelauncher_linker_notifylldb <path to .so> <load base>
    [crash] EXCEPTION_ACCESS_VIOLATION ... rip=0x... fault=0x... acc=N ...

The first gives the load base of every guest library, the second the faulting
instruction pointer. Combining them maps a runtime rip to

  * the guest module that contains it,
  * the ELF virtual address (rip - base), and
  * the file offset of those bytes -- which is the thing that is stable
    across runs, because ASLR moves the base but not the offset.

The virtual-address -> file-offset conversion goes through the program headers,
never through the raw vaddr: a guest library can have p_vaddr != p_offset, so
reading the file at the vaddr yields the wrong bytes.

Three shapes of fault are distinguished:

    rip != fault   a data access through a bad pointer (the faulting
                   instruction is the one at rip)
    rip == fault   control was transferred to an address that is not mapped
                   (the instruction at rip never ran)
    rip in host    the address is above 0x7ff000000000, i.e. Windows user-mode
                   address space, so the guest jumped into the host image

A fourth shape is reported when the faulting page cannot even be read and the
address is absent from the backtrace: the module was unloaded (its pages were
released) while a pointer into it was still live, so the guest jumped into a
stale function pointer rather than a corrupt one.

Usage:
    python -I pin_fault_rip.py <log.txt>
    python -I pin_fault_rip.py <log.txt> --lib <path>:<load base>   # extra module
    python -I pin_fault_rip.py <log.txt> --disasm 40
"""

import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from find_string_xrefs import (  # noqa: E402
    read_elf_segments,
    read_elf_symbols,
    nearest_symbol,
    vaddr_to_offset,
    disasm_at,
    has_capstone,
    raw_bytes_at,
    find_function_start,
)

# The library path contains spaces (the workspace is under "...\Minecraft emulator"),
# so the path is everything up to the last whitespace-separated token, which is
# the load base.
NOTIFY_RE = re.compile(
    r"mcpelauncher_linker_notifylldb\s+(?P<path>.*?)\s+(?P<base>0x[0-9a-fA-F]+)\s*$")
CRASH_RE = re.compile(
    r"\[crash\]\s+(?P<code>EXCEPTION_[A-Z_]+)\s+code=(?P<value>0x[0-9a-fA-F]+)"
    r".*?rip=(?P<rip>0x[0-9a-fA-F]+)"
    r"(?:.*?fault=(?P<fault>0x[0-9a-fA-F]+))?"
    r"(?:.*?acc=(?P<acc>-?\d+))?"
    r"(?:.*?fs_base=(?P<fsbase>0x[0-9a-fA-F]+))?"
)
BACKTRACE_RE = re.compile(
    r"\[crash\]\s+#\d+\s+0x(?P<addr>[0-9a-fA-F]+)\s+(?P<module>.*?)\s*$")
# The linker's own trace of a module it released.  PHOENIX_TRACE soinfo_free
# prints the load base, so a freed module can be matched against the fault
# address without guessing.
FREED_RE = re.compile(
    r"soinfo_free:\s+(?P<path>.*?)\s+base=(?P<base>0x[0-9a-fA-F]+)"
    r"\s+size=(?P<size>0x[0-9a-fA-F]+)")
# The crash handler reports the memory state of the fault address:
# "free"     the address was never mapped
# "reserve"  the pages are reserved but NOT committed -> something decommitted
#             them (VirtualFree(MEM_DECOMMIT)), which is what a Windows
#             munmap leaves behind
# "commit"   the pages are mapped and readable
# "guard"    a guard page
MEM_RE = re.compile(r"\bmem=(?P<mem>free|reserve|commit|guard|other|unknown)\b")
NO_MODULE = "<no module>"

HOST_SPACE_BASE = 0x7FF000000000


def parse_log(path):
    """Return (modules, crashes, freed) found in a client log.

    Each crash also carries the two facts the crash handler prints next to it:
    the instruction bytes it managed to read at the fault site (empty when the
    page is unreadable) and the backtrace (which names "<no module>" when the
    address is not in any module the linker still knows about).

    "freed" is the list of modules the linker released during the run, with
    the load base it had, taken from the linker's own soinfo_free trace.
    """
    modules = []
    crashes = []
    freed = []
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m = NOTIFY_RE.search(line)
        if m:
            modules.append((m.group("path"), int(m.group("base"), 16)))
            i += 1
            continue
        fm = FREED_RE.search(line)
        if fm:
            freed.append((fm.group("path").strip(),
                          int(fm.group("base"), 16),
                          int(fm.group("size"), 16)))
        m = CRASH_RE.search(line)
        if not m:
            i += 1
            continue
        crash = {
            "code": m.group("code"),
            "value": int(m.group("value"), 16),
            "rip": int(m.group("rip"), 16),
            "fault": int(m.group("fault"), 16) if m.group("fault") else None,
            "acc": int(m.group("acc")) if m.group("acc") else None,
            "fs_base": int(m.group("fsbase"), 16) if m.group("fsbase") else None,
            "mem": MEM_RE.search(line).group("mem") if MEM_RE.search(line) else None,
            "line": line.strip(),
            "insn_bytes": None,
            "backtrace": [],
        }
        j = i + 1
        while j < len(lines):
            nxt = lines[j]
            if CRASH_RE.search(nxt) or NOTIFY_RE.search(nxt):
                break
            # The linker's own trace of a module it released.  It has to be
            # picked up here too: the scan below walks over these lines while
            # looking for the crash handler's own output.
            fm = FREED_RE.search(nxt)
            if fm:
                freed.append((fm.group("path").strip(),
                              int(fm.group("base"), 16),
                              int(fm.group("size"), 16)))
            if "instruction bytes:" in nxt:
                crash["insn_bytes"] = nxt.split("instruction bytes:", 1)[1].strip()
            mb = BACKTRACE_RE.search(nxt)
            if mb:
                crash["backtrace"].append(
                    (int(mb.group("addr"), 16), mb.group("module")))
            j += 1
        crashes.append(crash)
        i = j
    return modules, crashes, freed


def module_of(modules, addr):
    """Return (path, base, offset) for the module containing addr, else None."""
    best = None
    for path, base in modules:
        if base <= addr and (best is None or base > best[1]):
            best = (path, base, addr - base)
    return best


def copies_of(modules, path):
    """Every load base at which this module was loaded.

    A library that is loaded twice has two live addresses, and a pointer into
    the copy that was unloaded later dangles. The tool numbers the copies so
    the two can be told apart in the log.
    """
    base_name = os.path.basename(path)
    return [(p, b) for p, b in modules if os.path.basename(p) == base_name]


def describe_shape(crash):
    """Classify the exception.

    Only the access violations are interesting here.  EXCEPTION_OTHER with code
    0x20474343 is the C++ throw that the guest's own abort path produces; it
    is reported by the same handler but is not a memory fault.
    """
    if crash["code"] != "EXCEPTION_ACCESS_VIOLATION":
        return ("%s code=0x%x -- not a memory fault" % (crash["code"], crash["value"]))
    rip = crash["rip"]
    fault = crash["fault"]
    if fault is None:
        return "unknown"
    if rip != fault:
        return "data access through a bad pointer (rip != fault)"
    if crash.get("insn_bytes") == "":
        return ("control transfer to an unmapped address (rip == fault),"
                " and the faulting page could not even be read")
    return "control transfer to an unmapped address (rip == fault)"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--lib", action="append", default=[],
                    help="extra module as <path>:<load base hex>")
    ap.add_argument("--disasm", type=int, default=0,
                    help="instructions to disassemble at the fault site")
    args = ap.parse_args()

    modules, crashes, freed = parse_log(args.log)
    for spec in args.lib:
        path, _, base = spec.rpartition(":")
        modules.append((path, int(base, 16)))

    print("log            : %s" % args.log)
    print("modules logged : %d" % len(modules))
    for path, base in modules:
        dup = copies_of(modules, path)
        tag = ""
        if len(dup) > 1:
            tag = "   (copy %d of %d)" % (dup.index((path, base)) + 1, len(dup))
        print("  0x%x  %s%s" % (base, os.path.basename(path), tag))
    if freed:
        print("modules freed  : %d" % len(freed))
        for path, base, size in freed:
            print("  0x%x  %s  size 0x%x" % (base, os.path.basename(path), size))
    print("crashes        : %d" % len(crashes))

    for crash in crashes:
        rip = crash["rip"]
        print("\n== rip 0x%x ==" % rip)
        print("  shape    : %s" % describe_shape(crash))
        if crash["code"] != "EXCEPTION_ACCESS_VIOLATION":
            continue
        print("  fault    : %s" % ("0x%x" % crash["fault"] if crash["fault"] is not None else "?"))
        print("  acc      : %s" % crash["acc"])
        print("  fs_base  : %s" % ("0x%x" % crash["fs_base"] if crash["fs_base"] is not None else "?"))
        if crash["mem"]:
            print("  mem      : %s" % crash["mem"])
            if crash["mem"] == "reserve":
                print("  => the pages are reserved but NOT committed: something")
                print("     decommitted them (VirtualFree(MEM_DECOMMIT)), which is")
                print("     what a Windows munmap leaves behind.  The address was")
                print("     mapped once and released afterwards.")
        if rip >= HOST_SPACE_BASE:
            print("  -> host address space: the guest jumped into the host image")
            print("     (no guest module can contain it; a host callback pointer was used)")
            continue
        hit = module_of(modules, rip)
        if hit is None:
            print("  -> not inside any logged guest module")
            near = sorted(modules, key=lambda m: abs(m[1] - rip))[:3]
            for path, base in near:
                print("     nearest module base 0x%x (%+d)  %s"
                      % (base, rip - base, os.path.basename(path)))
            continue
        path, base, off = hit
        dup = copies_of(modules, path)
        print("  module   : %s" % os.path.basename(path))
        if len(dup) > 1:
            print("  copy     : %d of %d loads of this library"
                  % (dup.index((path, base)) + 1, len(dup)))
            for other, obase in dup:
                print("     copy %d  base 0x%x%s"
                      % (dup.index((other, obase)) + 1, obase,
                         "   <== the faulting copy" if obase == base else ""))
        print("  base     : 0x%x" % base)
        print("  vaddr    : 0x%x" % off)
        for fpath, fbase, fsize in freed:
            if fbase == base:
                print("  freed    : the linker released this module before the fault")
                print("             (soinfo_free base=0x%x size=0x%x)" % (fbase, fsize))
        try:
            blob, segs = read_elf_segments(path)
        except SystemExit as exc:
            print("  cannot read the module: %s" % exc)
            continue
        file_off = vaddr_to_offset(segs, off)
        if file_off is None:
            print("  vaddr is not in a file-backed PT_LOAD range")
            continue
        print("  file off : 0x%x" % file_off)
        try:
            symbols = read_elf_symbols(path, blob)
        except SystemExit:
            symbols = []
        hit_sym = nearest_symbol(symbols, off) if symbols else None
        if hit_sym is not None:
            name, sym_vaddr, size, delta = hit_sym
            if delta == 0:
                print("  symbol   : %s" % name)
            else:
                print("  symbol   : %s + 0x%x (symbol at 0x%x, size 0x%x)"
                      % (name, delta, sym_vaddr, size))
        unloaded = any(addr == rip and mod.strip() == NO_MODULE
                       for addr, mod in crash["backtrace"])
        if unloaded:
            print("  state    : gone from the linker's module list"
                  " (backtrace says %s)" % NO_MODULE)
            print("  => the pages of this module were released while a pointer"
                  " into it was still live:")
            print("     a stale function pointer, not a corrupt one.")
        if args.disasm:
            start = off
            fs = find_function_start(blob, segs, off)
            if fs is not None:
                start = fs
                print("  prologue : 0x%x" % fs)
            lines, _fo = disasm_at(blob, segs, start, args.disasm, off - start)
            if lines is None:
                if vaddr_to_offset(segs, start) is None:
                    print("  0x%x is not in a file-backed PT_LOAD range" % start)
                elif not has_capstone():
                    print("  (capstone not installed -- pip install capstone)")
                    print("  bytes at 0x%x: %s" % (start, raw_bytes_at(blob, segs, start)))
                else:
                    print("  capstone produced no instructions for 0x%x" % start)
            else:
                for line in lines:
                    print(line)


if __name__ == "__main__":
    main()

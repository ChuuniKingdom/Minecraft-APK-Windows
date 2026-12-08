#!/usr/bin/env python3
"""LYRA - self test for the module attribution helpers.

Checks (a) that the toolhelp module snapshot reports base+size for every
module of the *current* process and (b) that a known address resolves to
"module+offset (export+delta)".  Run it with `python -I`.
"""
import ctypes
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "lyra_rip_map", os.path.join(HERE, "lyra_rip_map.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)

hp = m.k32.OpenProcess(m.PROCESS_QUERY_INFORMATION | m.PROCESS_VM_READ,
                       False, os.getpid())
mods = m.module_list(hp, os.getpid())
mods.sort()
print("modules: %d" % len(mods))
for base, size, name in mods[:8]:
    print("  %-20s base=0x%X size=0x%X" % (name, base, size))

by_name = {name: (base, size) for base, size, name in mods}
for name in ("ntdll.dll", "kernel32.dll", "kernelbase.dll"):
    if name in by_name:
        base, size = by_name[name]
        print("%s base=0x%X size=0x%X" % (name, base, size))
        for off in (0x10, 0x1000, 0x10000):
            hit = m.export_at(name, off)
            print("   +0x%05X -> %s" % (off, hit))
m.k32.CloseHandle(hp)

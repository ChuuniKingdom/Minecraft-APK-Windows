#!/usr/bin/env python3
"""LYRA - dump the guest's Java_* export table and disassemble selected ones.

Why: the port calls the guest's AGS entry point
Java_com_google_androidgamesdk_GameActivity_initializeNativeCode through a
hand-written C function pointer type (jni_support.cpp:308-312).  Whether that
cast matches the guest's real ABI decides if the entry point is being called
with the arguments the guest expects.  This reads the guest's .dynsym to get
the address and disassembles it.
"""
import struct, subprocess, sys, os

OBJDUMP = r"C:\msys64\clang64\bin\llvm-objdump.exe"

def read_elf_sections(data):
    (e_shoff,) = struct.unpack_from("<Q", data, 0x28)
    (e_shentsize,) = struct.unpack_from("<H", data, 0x3A)
    (e_shnum,) = struct.unpack_from("<H", data, 0x3C)
    (e_shstrndx,) = struct.unpack_from("<H", data, 0x3E)
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_addralign, sh_entsize) = struct.unpack_from("<IIQQQQIIQQ", data, off)
        secs.append(dict(name=sh_name, type=sh_type, offset=sh_offset, size=sh_size,
                         link=sh_link, entsize=sh_entsize, addr=sh_addr))
    base = secs[e_shstrndx]["offset"]
    for s in secs:
        end = data.index(b"\0", base + s["name"])
        s["sname"] = data[base + s["name"]:end].decode("utf-8", "replace")
    return secs

def dynsyms(path):
    data = open(path, "rb").read()
    secs = read_elf_sections(data)
    out = []
    for sec in secs:
        if sec["type"] != 11:
            continue
        strbase = secs[sec["link"]]["offset"]
        entsize = sec["entsize"] or 24
        for i in range(sec["size"] // entsize):
            off = sec["offset"] + i * entsize
            (st_name, st_info, st_other, st_shndx, st_value, st_size) = struct.unpack_from("<IBBHQQ", data, off)
            end = data.index(b"\0", strbase + st_name)
            out.append((data[strbase + st_name:end].decode("utf-8", "replace"),
                        st_value, st_size, st_info >> 4, st_shndx))
    return out

def main(argv):
    path = argv[1]
    mode = argv[2] if len(argv) > 2 else "list"
    syms = dynsyms(path)
    if mode == "list":
        js = sorted(s for s in syms if s[0].startswith("Java_"))
        print("total dynsym: %d   Java_* exports: %d" % (len(syms), len(js)))
        for n, v, sz, bind, shndx in js:
            print("  %#012x  sz=%-6d %s" % (v, sz, n))
        return 0
    # mode == "dis <name> [count]"
    name = argv[3]
    count = int(argv[4]) if len(argv) > 4 else 120
    hit = [s for s in syms if s[0] == name]
    if not hit:
        print("NOT FOUND: %s" % name); return 1
    n, v, sz, bind, shndx = hit[0]
    print("=== %s  addr=%#x size=%d bind=%d shndx=%d ===" % (n, v, sz, bind, shndx))
    res = subprocess.run([OBJDUMP, "-d", "--x86-asm-syntax=intel",
                          "--start-address=%#x" % v, "--stop-address=%#x" % (v + 0x400), path],
                         capture_output=True, text=True, errors="replace")
    lines = [l for l in res.stdout.splitlines() if l.strip() and not l.strip().startswith(("/","file format","Disassembly","0 "))]
    for l in lines[:count]:
        print(l)
    if res.stderr.strip():
        print("STDERR:", res.stderr.strip()[:500])
    return 0

sys.exit(main(sys.argv))

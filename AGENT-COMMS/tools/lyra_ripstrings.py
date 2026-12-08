#!/usr/bin/env python3
"""LYRA - list every RIP-relative string literal referenced by a guest function.

Why: the guest's AGS glue (GameActivity_register / initializeNativeCode) does
FindClass + GetMethodID on the port's fake Java classes.  Every
`lea reg, [rip+disp]` that points at a printable string is one of the names the
guest asks the port for, so this list is exactly the "Java surface the guest
needs" contract - the thing the port has to satisfy.
"""
import struct, subprocess, sys, re

OBJDUMP = r"C:\msys64\clang64\bin\llvm-objdump.exe"

def load_segments(data):
    (e_phoff,) = struct.unpack_from("<Q", data, 0x20)
    (e_phentsize,) = struct.unpack_from("<H", data, 0x36)
    (e_phnum,) = struct.unpack_from("<H", data, 0x38)
    segs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        (p_type,) = struct.unpack_from("<I", data, off)
        (p_offset, p_vaddr, p_paddr, p_filesz, p_memsz) = struct.unpack_from("<QQQQQ", data, off + 8)
        if p_type == 1:
            segs.append((p_vaddr, p_filesz, p_offset))
    return segs

def v2o(segs, vaddr):
    for v, fsz, off in segs:
        if v <= vaddr < v + fsz:
            return off + (vaddr - v)
    return None

def cstr(data, segs, vaddr):
    o = v2o(segs, vaddr)
    if o is None:
        return None
    try:
        end = data.index(b"\0", o)
    except ValueError:
        return None
    s = data[o:end]
    if not s or len(s) > 200:
        return None
    try:
        t = s.decode("ascii")
    except UnicodeDecodeError:
        return None
    if not t or any(ord(c) < 0x20 or ord(c) > 0x7E for c in t):
        return None
    return t

def main(argv):
    path, name = argv[1], argv[2]
    data = open(path, "rb").read()
    if name.startswith("0x"):
        lo = int(name, 16)
        hi = int(argv[3], 16) if len(argv) > 3 else lo + 0x800
        segs = load_segments(data)
        print("=== range %#x..%#x ===" % (lo, hi))
        res = subprocess.run([OBJDUMP, "-d", "--x86-asm-syntax=intel",
                              "--start-address=%#x" % lo, "--stop-address=%#x" % hi, path],
                             capture_output=True, text=True, errors="replace")
        seen = []
        for line in res.stdout.splitlines():
            m = re.search(r"#\s*0x([0-9a-f]+)\s*$", line)
            if not m:
                continue
            target = int(m.group(1), 16)
            sv = cstr(data, segs, target)
            if sv:
                seen.append((target, sv))
        for target, sv in seen:
            print("  %#012x  %r" % (target, sv))
        print("total string refs: %d" % len(seen))
        return 0
    segs = load_segments(data)
    # find symbol
    (e_shoff,) = struct.unpack_from("<Q", data, 0x28)
    (e_shentsize,) = struct.unpack_from("<H", data, 0x3A)
    (e_shnum,) = struct.unpack_from("<H", data, 0x3C)
    (e_shstrndx,) = struct.unpack_from("<H", data, 0x3E)
    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_addralign, sh_entsize) = struct.unpack_from("<IIQQQQIIQQ", data, off)
        secs.append(dict(type=sh_type, offset=sh_offset, size=sh_size, link=sh_link, entsize=sh_entsize))
    addr = size = None
    for sec in secs:
        if sec["type"] != 11:
            continue
        strbase = secs[sec["link"]]["offset"]
        for i in range(sec["size"] // (sec["entsize"] or 24)):
            off = sec["offset"] + i * (sec["entsize"] or 24)
            (st_name, st_info, st_other, st_shndx, st_value, st_size) = struct.unpack_from("<IBBHQQ", data, off)
            end = data.index(b"\0", strbase + st_name)
            nm = data[strbase + st_name:end].decode("utf-8", "replace")
            if nm == name:
                addr, size = st_value, st_size
                break
        if addr: break
    if addr is None:
        print("symbol not found: %s" % name); return 1
    print("=== %s @ %#x size %d ===" % (name, addr, size))
    res = subprocess.run([OBJDUMP, "-d", "--x86-asm-syntax=intel",
                          "--start-address=%#x" % addr, "--stop-address=%#x" % (addr + size + 16), path],
                         capture_output=True, text=True, errors="replace")
    seen = []
    for line in res.stdout.splitlines():
        m = re.search(r"#\s*0x([0-9a-f]+)\s*$", line)
        if not m:
            continue
        target = int(m.group(1), 16)
        s = cstr(data, segs, target)
        if s:
            seen.append((target, s))
    for target, sv in seen:
        print("  %#012x  %r" % (target, sv))
    print("total string refs: %d" % len(seen))
    return 0

sys.exit(main(sys.argv))

"""Verify the faulting instruction bytes for every AV in a crash log.

Decides, from the actual file, whether the faulting instruction at
  %fs:0x28 is a READ (mov %fs:0x28,%reg) or a WRITE (mov %reg,%fs:0x28).

The ELF program headers are used for the vaddr -> file offset mapping, so
this does not assume p_vaddr == p_offset.

Usage: python -I verify_fault_bytes.py <log.txt> <module.so>[:<base_hex>] ...
"""
import re
import struct
import sys


def read_elf_segments(path):
    """Return [(vaddr, memsz, offset, filesz)] for every PT_LOAD segment."""
    segs = []
    with open(path, "rb") as f:
        ehdr = f.read(64)
        if ehdr[:4] != b"\x7fELF":
            raise SystemExit("not an ELF: " + path)
        is64 = ehdr[4] == 2
        if not is64:
            raise SystemExit("only ELF64 is supported")
        e_phoff = struct.unpack_from("<Q", ehdr, 32)[0]
        e_phentsize = struct.unpack_from("<H", ehdr, 54)[0]
        e_phnum = struct.unpack_from("<H", ehdr, 56)[0]
        f.seek(e_phoff)
        ph = f.read(e_phentsize * e_phnum)
        for i in range(e_phnum):
            off = i * e_phentsize
            p_type = struct.unpack_from("<I", ph, off)[0]
            if p_type != 1:  # PT_LOAD
                continue
            p_offset = struct.unpack_from("<Q", ph, off + 8)[0]
            p_vaddr = struct.unpack_from("<Q", ph, off + 16)[0]
            p_filesz = struct.unpack_from("<Q", ph, off + 32)[0]
            p_memsz = struct.unpack_from("<Q", ph, off + 40)[0]
            segs.append((p_vaddr, p_memsz, p_offset, p_filesz))
    return segs


def vaddr_to_offset(segs, vaddr):
    for p_vaddr, p_memsz, p_offset, p_filesz in segs:
        if p_vaddr <= vaddr < p_vaddr + p_filesz:
            return p_offset + (vaddr - p_vaddr)
    return None


def main():
    log_path = sys.argv[1]
    specs = sys.argv[2:]

    # module bases seen in the log
    base_re = re.compile(r"linker: mcpelauncher_linker_notifylldb\s+(\S+)\s+(0x[0-9a-fA-F]+)")
    # "Minecraft is at offset 0x..." form used by NIMBUS's harness
    off_re = re.compile(r"Minecraft is at offset\s+(0x[0-9a-fA-F]+)")

    bases = {}
    crashes = []
    with open(log_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = base_re.search(line)
            if m:
                bases[m.group(1)] = int(m.group(2), 16)
            m = off_re.search(line)
            if m:
                bases.setdefault("__offset_form__", int(m.group(1), 16))
            m = re.search(
                r"EXCEPTION_ACCESS_VIOLATION.*rip=(0x[0-9a-fA-F]+)\s+fault=(0x[0-9a-fA-F]+)", line)
            if m:
                crashes.append((int(m.group(1), 16), int(m.group(2), 16)))

    if not crashes:
        print("NO_CRASH_LINES")

    lib = None
    base = None
    for spec in specs:
        if ":" in spec:
            path, b = spec.rsplit(":", 1)
            base = int(b, 16)
        else:
            path = spec
        lib = path
    segs = read_elf_segments(lib)
    file_size = None
    with open(lib, "rb") as f:
        f.seek(0, 2)
        file_size = f.tell()

    print("LIB %s" % lib)
    print("LIB_SIZE %d (0x%x)" % (file_size, file_size))
    print("BASE 0x%x" % (base or 0))
    print("SEGMENTS")
    for p_vaddr, p_memsz, p_offset, p_filesz in segs:
        print("  vaddr=0x%-10x memsz=0x%-10x offset=0x%-10x filesz=0x%x  same=%s"
              % (p_vaddr, p_memsz, p_offset, p_filesz, p_vaddr == p_offset))
    print("BASES_IN_LOG %d" % len(bases))
    for k in sorted(bases):
        print("  %s -> 0x%x" % (k, bases[k]))
    print("AV_LINES %d" % len(crashes))

    counts = {}
    distinct = {}
    unresolved = 0
    with open(lib, "rb") as f:
        for rip, fault in crashes:
            if base is None:
                break
            vaddr = rip - base
            fo = vaddr_to_offset(segs, vaddr)
            if fo is None:
                unresolved += 1
                continue
            f.seek(fo)
            b = f.read(12)
            key = b[:9].hex(" ")
            counts[key] = counts.get(key, 0) + 1
            distinct.setdefault(key, vaddr)
    print("UNRESOLVED %d" % unresolved)
    print("BYTE_PATTERNS (count, first vaddr, bytes)")
    for k in sorted(counts, key=lambda x: -counts[x]):
        print("  %5d  vaddr=0x%-10x  %s" % (counts[k], distinct[k], k))


if __name__ == "__main__":
    main()

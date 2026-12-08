#!/usr/bin/env python3
"""Find the code that references a string inside a guest ELF.

The guest libraries are stripped, so a string is often the only handle on the
code that uses it. This finds the string's virtual address and then every
instruction in an executable segment that refers to it.

Two encodings are recognised, because a string is normally handed to a call as
a RIP-relative `lea`:

    48/4c 8d <modrm=..05> <disp32>     lea  reg, [rip+disp32]
    48/4c b8 <imm64>                   movabs reg, imm64

The `lea` length is fixed at 7 bytes (REX, opcode, ModRM, disp32), so the
target address can be computed without a full disassembly.

Vaddr -> file offset uses the program headers, not the raw vaddr: a guest
library can have p_vaddr != p_offset (libminecraftpe.so does above
0x17a3df30), so a raw read at the vaddr yields the wrong bytes.

Usage:
    python -I find_string_xrefs.py <elf> <string>
    python -I find_string_xrefs.py <elf> --vaddr 0x256970f
    python -I find_string_xrefs.py <elf> <string> --disasm 40
    python -I find_string_xrefs.py <elf> --grep "License verification"
"""

import argparse
import struct
import sys


def read_elf_segments(path):
    """Return [(vaddr, memsz, offset, filesz, flags)] for every PT_LOAD."""
    with open(path, "rb") as fh:
        blob = fh.read()
    if blob[:4] != b"\x7fELF":
        raise SystemExit("not an ELF: %s" % path)
    e_phoff = struct.unpack_from("<Q", blob, 32)[0]
    e_phentsize = struct.unpack_from("<H", blob, 54)[0]
    e_phnum = struct.unpack_from("<H", blob, 56)[0]
    segs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type = struct.unpack_from("<I", blob, off)[0]
        if p_type != 1:  # PT_LOAD
            continue
        p_flags = struct.unpack_from("<I", blob, off + 4)[0]
        p_offset = struct.unpack_from("<Q", blob, off + 8)[0]
        p_vaddr = struct.unpack_from("<Q", blob, off + 16)[0]
        p_filesz = struct.unpack_from("<Q", blob, off + 32)[0]
        p_memsz = struct.unpack_from("<Q", blob, off + 40)[0]
        segs.append((p_vaddr, p_memsz, p_offset, p_filesz, p_flags))
    return blob, segs


def vaddr_to_offset(segs, vaddr):
    for v, memsz, off, filesz, _flags in segs:
        if v <= vaddr < v + memsz:
            delta = vaddr - v
            if delta < filesz:
                return off + delta
            return None  # in .bss: no file bytes
    return None


def read_elf_symbols(path, blob=None):
    """Return [(vaddr, size, name, bind, type)] from .symtab and .dynsym.

    The guest libraries are usually stripped, but libc++_shared.so and the
    other runtime libraries still keep a .dynsym, so a fault address can be
    turned into a function name.  A stripped library yields an empty list
    rather than an error.
    """
    if blob is None:
        with open(path, "rb") as fh:
            blob = fh.read()
    if blob[:4] != b"\x7fELF":
        raise SystemExit("not an ELF: %s" % path)
    e_shoff = struct.unpack_from("<Q", blob, 40)[0]
    e_shentsize = struct.unpack_from("<H", blob, 58)[0]
    e_shnum = struct.unpack_from("<H", blob, 60)[0]
    if e_shoff == 0 or e_shnum == 0:
        return []

    def section(idx):
        base = e_shoff + idx * e_shentsize
        return {
            "type": struct.unpack_from("<I", blob, base + 4)[0],
            "offset": struct.unpack_from("<Q", blob, base + 24)[0],
            "size": struct.unpack_from("<Q", blob, base + 32)[0],
            "link": struct.unpack_from("<I", blob, base + 40)[0],
            "entsize": struct.unpack_from("<Q", blob, base + 56)[0],
        }

    def string_at(strtab_off, name_off):
        start = strtab_off + name_off
        end = blob.find(b"\x00", start)
        if end < 0:
            return ""
        return blob[start:end].decode("utf-8", "replace")

    out = []
    seen = set()
    for idx in range(e_shnum):
        sec = section(idx)
        if sec["type"] not in (2, 11):  # SHT_SYMTAB / SHT_DYNSYM
            continue
        if sec["entsize"] == 0 or sec["size"] == 0:
            continue
        strtab = section(sec["link"])
        count = sec["size"] // sec["entsize"]
        for i in range(count):
            off = sec["offset"] + i * sec["entsize"]
            st_name, st_info = struct.unpack_from("<IB", blob, off)
            st_value = struct.unpack_from("<Q", blob, off + 8)[0]
            st_size = struct.unpack_from("<Q", blob, off + 16)[0]
            if st_value == 0 or st_info & 0xF not in (1, 2):  # OBJECT or FUNC
                continue
            name = string_at(strtab["offset"], st_name)
            if not name:
                continue
            key = (st_value, name)
            if key in seen:
                continue
            seen.add(key)
            out.append((st_value, st_size, name, st_info >> 4, st_info & 0xF))
    out.sort()
    return out


def nearest_symbol(symbols, vaddr):
    """Return (name, vaddr, size, delta) for the symbol covering vaddr.

    A symbol covers vaddr when vaddr lies in [sym_vaddr, sym_vaddr+size).
    When no symbol covers it, the closest one below is returned with its
    distance, so a report can still say "just past X".
    """
    best = None
    for sym_vaddr, size, name, _bind, _typ in symbols:
        if sym_vaddr <= vaddr and (size == 0 or vaddr < sym_vaddr + size):
            delta = vaddr - sym_vaddr
            if best is None or size == 0 or best[2] == 0 or delta < best[3]:
                best = (name, sym_vaddr, size, delta)
    if best is not None:
        return best
    below = [s for s in symbols if s[0] <= vaddr]
    if not below:
        return None
    sym_vaddr, size, name, _bind, _typ = below[-1]
    return (name, sym_vaddr, size, vaddr - sym_vaddr)


def offset_to_vaddr(segs, file_off):
    """Return the virtual address of a file offset, or None if unmapped.

    The inverse of vaddr_to_offset.  Needed because a scan that works on the
    file (looking for a prologue, for instance) naturally yields a file
    offset, while the disassembler works on virtual addresses.
    """
    for v, memsz, off, filesz, _flags in segs:
        if off <= file_off < off + filesz:
            return v + (file_off - off)
    return None


def find_string(blob, needle):
    """Return [(file_offset, vaddr)] for every occurrence of needle."""
    out = []
    start = 0
    while True:
        i = blob.find(needle, start)
        if i < 0:
            break
        out.append(i)
        start = i + 1
    return out


def scan_lea(blob, segs, target_vaddr):
    """Every RIP-relative lea that lands on target_vaddr."""
    hits = []
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):  # PF_X
            continue
        chunk = blob[off:off + filesz]
        i = 0
        n = len(chunk)
        while True:
            i = chunk.find(b"\x8d", i)
            if i < 0:
                break
            # REX prefix immediately before the opcode, ModRM right after.
            if i >= 1 and chunk[i - 1] in (0x48, 0x4C, 0x49, 0x4D) and i + 6 <= n:
                modrm = chunk[i + 1]
                if (modrm & 0xC7) == 0x05:  # mod=00, rm=101 (RIP-relative)
                    disp = struct.unpack_from("<i", chunk, i + 2)[0]
                    insn_vaddr = vaddr + i - 1
                    if insn_vaddr + 7 + disp == target_vaddr:
                        hits.append((insn_vaddr, off + i - 1, disp))
            i += 1
    return hits


def scan_movabs(blob, segs, target_vaddr):
    """Every movabs reg, imm64 whose immediate is target_vaddr."""
    hits = []
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):
            continue
        chunk = blob[off:off + filesz]
        i = 0
        n = len(chunk)
        while True:
            i = chunk.find(b"\xb8", i)
            if i < 0:
                break
            if i >= 1 and chunk[i - 1] in (0x48, 0x49) and i + 9 <= n:
                imm = struct.unpack_from("<Q", chunk, i + 1)[0]
                if imm == target_vaddr:
                    hits.append((vaddr + i - 1, off + i - 1, 0))
            i += 1
    return hits


def disasm_window(blob, segs, file_off, count):
    """Disassemble `count` instructions from file_off, if capstone is there."""
    try:
        from capstone import Cs, CS_ARCH_X86, CS_MODE_64
    except ImportError:
        return None
    vaddr = None
    for v, memsz, off, filesz, flags in segs:
        if off <= file_off < off + filesz:
            vaddr = v + (file_off - off)
            break
    if vaddr is None:
        return None
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = False
    window = blob[file_off:file_off + 96]
    lines = []
    for idx, ins in enumerate(md.disasm(window, vaddr)):
        if idx >= count:
            break
        raw = " ".join("%02x" % b for b in ins.bytes)
        lines.append("  0x%x: %-28s %-8s %s" % (ins.address, raw, ins.mnemonic, ins.op_str))
    return lines


def has_capstone():
    """True when the capstone disassembler can be imported."""
    try:
        import capstone  # noqa: F401
    except ImportError:
        return False
    return True


def raw_bytes_at(blob, segs, vaddr, count=16):
    """Return the file bytes at a virtual address as a hex string.

    Used as a fallback when capstone is not installed, so the tool still says
    what the instruction looks like.
    """
    file_off = vaddr_to_offset(segs, vaddr)
    if file_off is None:
        return None
    return " ".join("%02x" % b for b in blob[file_off:file_off + count])


def disasm_at(blob, segs, vaddr, count, before=0):
    """Disassemble from a virtual address, optionally including bytes before."""
    try:
        from capstone import Cs, CS_ARCH_X86, CS_MODE_64
    except ImportError:
        return None, None
    file_off = vaddr_to_offset(segs, vaddr)
    if file_off is None:
        return None, None
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = False
    start = file_off - before
    window = blob[start:file_off + 512]
    lines = []
    for ins in md.disasm(window, vaddr - before):
        raw = " ".join("%02x" % b for b in ins.bytes)
        lines.append("  0x%x: %-28s %-8s %s" % (ins.address, raw, ins.mnemonic, ins.op_str))
        if ins.address >= vaddr and len([l for l in lines if l.strip()]) >= count:
            break
    return lines, file_off


PROLOGUES = (
    b"\x55\x48\x89\xe5",          # push rbp; mov rbp, rsp
    b"\x41\x54\x55\x48\x89\xe5",  # push r12; push rbp; mov rbp, rsp
    b"\x41\x55\x41\x54\x55\x48\x89\xe5",
    b"\x41\x56\x41\x55\x41\x54\x55\x48\x89\xe5",
)


def scan_callers(blob, segs, target_vaddr):
    """Every direct `call rel32` whose destination is target_vaddr."""
    hits = []
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):
            continue
        chunk = blob[off:off + filesz]
        i = 0
        n = len(chunk)
        while True:
            i = chunk.find(b"\xe8", i)
            if i < 0:
                break
            if i + 5 <= n:
                disp = struct.unpack_from("<i", chunk, i + 1)[0]
                if vaddr + i + 5 + disp == target_vaddr:
                    hits.append((vaddr + i, off + i))
            i += 1
    return hits


def find_function_start(blob, segs, vaddr):
    """Scan backwards for a frame-setup prologue, to bound the function.

    Returns a *virtual address*, like its vaddr argument, so the result can
    be handed straight to disasm_at.  The scan itself runs on file bytes,
    because a prologue is a byte pattern, so the file offset it finds is
    converted back to a virtual address before it is returned.
    """
    file_off = vaddr_to_offset(segs, vaddr)
    if file_off is None:
        return None
    lo = max(0, file_off - 0x8000)
    chunk = blob[lo:file_off]
    best = None
    for pro in PROLOGUES:
        i = chunk.rfind(pro)
        if i >= 0 and (best is None or i > best):
            best = i
    if best is None:
        return None
    return offset_to_vaddr(segs, lo + best)


def read_dynamic(blob):
    """Return {tag: value} from the PT_DYNAMIC segment."""
    out = {}
    e_phoff = struct.unpack_from("<Q", blob, 32)[0]
    e_phentsize = struct.unpack_from("<H", blob, 54)[0]
    e_phnum = struct.unpack_from("<H", blob, 56)[0]
    for i in range(e_phnum):
        p = e_phoff + i * e_phentsize
        if struct.unpack_from("<I", blob, p)[0] != 2:  # PT_DYNAMIC
            continue
        p_off = struct.unpack_from("<Q", blob, p + 8)[0]
        p_filesz = struct.unpack_from("<Q", blob, p + 32)[0]
        for j in range(p_filesz // 16):
            tag, val = struct.unpack_from("<qQ", blob, p_off + j * 16)
            if tag == 0:
                break
            out[tag] = val
    return out


def read_plt_symbols(path, blob=None, segs=None):
    """Return {vaddr: symbol_name} for every PLT stub in a guest ELF.

    A stripped shared library still has to import its libc/libm/liblog
    functions, and those imports are the only named anchors left for the
    library's own code.  Each x86-64 PLT stub is

        ff 25 <disp32>        jmp qword ptr [rip+disp32]

    so the GOT slot it jumps through can be computed from the stub address
    alone.  The GOT slot is then matched against .rela.plt, whose entries
    name the imported symbol.

    DT_JMPREL / DT_PLTRELSZ give the relocation table, DT_SYMTAB and
    DT_STRTAB give the symbol and string tables (both as virtual
    addresses, so they need the program-header conversion like everything
    else in a guest library).
    """
    if blob is None or segs is None:
        blob, segs = read_elf_segments(path)
    dyn = read_dynamic(blob)
    if 23 not in dyn or 6 not in dyn or 5 not in dyn:  # DT_JMPREL/DT_SYMTAB/DT_STRTAB
        return {}

    strtab_off = vaddr_to_offset(segs, dyn[5])
    symtab_off = vaddr_to_offset(segs, dyn[6])
    jmprel_off = vaddr_to_offset(segs, dyn[23])
    relsz = dyn.get(2, 0)  # DT_PLTRELSZ
    if None in (strtab_off, symtab_off, jmprel_off):
        return {}

    def sym_name(index):
        base = symtab_off + index * 24
        if base + 4 > len(blob):
            return None
        name_off = struct.unpack_from("<I", blob, base)[0]
        start = strtab_off + name_off
        end = blob.find(b"\x00", start)
        if end < 0:
            return None
        return blob[start:end].decode("utf-8", "replace")

    # GOT slot -> symbol name
    got_to_name = {}
    for i in range(relsz // 24):
        r_offset, r_info = struct.unpack_from("<QQ", blob, jmprel_off + i * 24)
        name = sym_name(r_info >> 32)
        if name:
            got_to_name[r_offset] = name

    # PLT stub address -> GOT slot -> symbol name
    out = {}
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):  # PF_X
            continue
        chunk = blob[off:off + filesz]
        i = 0
        while True:
            i = chunk.find(b"\xff\x25", i)
            if i < 0:
                break
            if i + 6 <= len(chunk):
                disp = struct.unpack_from("<i", chunk, i + 2)[0]
                stub = vaddr + i
                got = stub + 6 + disp
                if got in got_to_name:
                    out[stub] = got_to_name[got]
            i += 1
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("needle", nargs="?", default=None)
    ap.add_argument("--vaddr", default=None)
    ap.add_argument("--grep", default=None, help="list every occurrence of this substring")
    ap.add_argument("--disasm", type=int, default=0, help="instructions to disassemble per hit")
    ap.add_argument("--at", default=None, help="disassemble at this guest vaddr")
    ap.add_argument("--count", type=int, default=60, help="instructions to emit for --at")
    ap.add_argument("--before", type=int, default=0, help="bytes before --at to include")
    ap.add_argument("--prologue", action="store_true",
                    help="with --at, start at the enclosing function prologue")
    ap.add_argument("--cstring", default=None, help="print the NUL-terminated string at this vaddr")
    ap.add_argument("--count-bytes", type=int, default=0,
                    help="with --cstring, also print this many raw bytes")
    ap.add_argument("--callers", default=None,
                    help="list the direct calls to this guest vaddr")
    ap.add_argument("--plt", default=None,
                    help="name the import a PLT stub resolves to (guest vaddr)")
    ap.add_argument("--plt-list", action="store_true",
                    help="list every PLT stub and the import it resolves to")
    args = ap.parse_args()

    blob, segs = read_elf_segments(args.elf)
    exec_segs = [s for s in segs if s[4] & 1]
    print("ELF: %s" % args.elf)
    print("  PT_LOAD segments: %d (executable: %d)" % (len(segs), len(exec_segs)))

    if args.plt or args.plt_list:
        plt = read_plt_symbols(args.elf, blob, segs)
        if args.plt_list:
            print("== %d PLT stubs ==" % len(plt))
            for addr in sorted(plt):
                print("  0x%x  %s" % (addr, plt[addr]))
            return
        va = int(args.plt, 0)
        name = plt.get(va)
        if name is None:
            print("  0x%x is not a PLT stub with a known import" % va)
            near = sorted(plt)
            close = [a for a in near if abs(a - va) < 0x40]
            for a in close:
                print("    nearby 0x%x -> %s" % (a, plt[a]))
            return
        print("  0x%x -> %s" % (va, name))
        return

    if args.callers:
        va = int(args.callers, 0)
        hits = scan_callers(blob, segs, va)
        print("== direct calls to 0x%x: %d ==" % (va, len(hits)))
        for insn_vaddr, file_off in hits:
            print("  0x%x (file 0x%x)" % (insn_vaddr, file_off))
        return

    if args.cstring:
        va = int(args.cstring, 0)
        fo = vaddr_to_offset(segs, va)
        if fo is None:
            print("  vaddr 0x%x is not in a file-backed PT_LOAD range" % va)
            return
        end = blob.find(b"\x00", fo)
        raw = blob[fo:end if end > 0 else fo + 4096]
        print("  cstring at vaddr 0x%x (file 0x%x), %d bytes:" % (va, fo, len(raw)))
        print("  %r" % raw)
        try:
            print("  text: %s" % raw.decode("utf-8"))
        except UnicodeDecodeError:
            print("  (not valid utf-8)")
        if args.count_bytes:
            start = max(0, fo - args.count_bytes)
            chunk = blob[start:fo + args.count_bytes]
            print("  raw bytes from 0x%x:" % start)
            for i in range(0, len(chunk), 16):
                row = chunk[i:i + 16]
                print("    0x%x: %s" % (start + i, " ".join("%02x" % b for b in row)))
        return

    if args.at:
        va = int(args.at, 0)
        start = va
        if args.prologue:
            fs = find_function_start(blob, segs, va)
            if fs is None:
                print("  no prologue found before 0x%x" % va)
            else:
                start = fs
                print("  function prologue at 0x%x" % fs)
        before = args.before if not args.prologue else (va - start)
        lines, _fo = disasm_at(blob, segs, start, args.count, before)
        if lines is None:
            if vaddr_to_offset(segs, start) is None:
                print("  0x%x is not in a file-backed PT_LOAD range" % start)
            elif not has_capstone():
                print("  capstone not installed -- pip install capstone")
                print("  bytes at 0x%x: %s" % (start, raw_bytes_at(blob, segs, start)))
            else:
                print("  capstone produced no instructions for 0x%x" % start)
            return
        print("  disassembly from 0x%x:" % start)
        for line in lines:
            print(line)
        return

    if args.grep:
        offsets = find_string(blob, args.grep.encode("utf-8", "replace"))
        print("  grep %r -> %d occurrence(s)" % (args.grep, len(offsets)))
        for fo in offsets:
            va = None
            for v, memsz, off, filesz, _f in segs:
                if off <= fo < off + filesz:
                    va = v + (fo - off)
                    break
            end = blob.find(b"\x00", fo)
            text = blob[fo:end if end > 0 else fo + 120]
            print("    file 0x%x  vaddr %s  %r" % (
                fo, hex(va) if va is not None else "?", text[:100]))
        return

    targets = []
    if args.vaddr:
        targets.append(("vaddr", int(args.vaddr, 0)))
    elif args.needle is not None:
        offsets = find_string(blob, args.needle.encode("utf-8", "replace"))
        if not offsets:
            print("  string not found: %r" % args.needle)
            return
        for fo in offsets:
            va = None
            for v, memsz, off, filesz, _f in segs:
                if off <= fo < off + filesz:
                    va = v + (fo - off)
                    break
            if va is None:
                print("  found at file 0x%x but not inside a PT_LOAD file range" % fo)
                continue
            targets.append(("string", va))
        print("  string %r -> %d occurrence(s): %s" % (
            args.needle, len(offsets),
            ", ".join("vaddr %s" % hex(t[1]) for t in targets)))
    else:
        ap.error("need a string or --vaddr")

    for kind, va in targets:
        print("\n== target %s vaddr 0x%x (file 0x%x) ==" % (
            kind, va, vaddr_to_offset(segs, va) or -1))
        hits = scan_lea(blob, segs, va) + scan_movabs(blob, segs, va)
        hits.sort()
        if not hits:
            print("  no code reference found")
            continue
        print("  %d code reference(s):" % len(hits))
        for insn_vaddr, file_off, disp in hits:
            print("    0x%x (file 0x%x)%s" % (
                insn_vaddr, file_off, "  disp=%d" % disp if disp else ""))
            if args.disasm:
                lines = disasm_window(blob, segs, file_off, args.disasm)
                if lines is None:
                    print("      (capstone not installed -- pip install capstone)")
                else:
                    for line in lines:
                        print(line)


if __name__ == "__main__":
    main()

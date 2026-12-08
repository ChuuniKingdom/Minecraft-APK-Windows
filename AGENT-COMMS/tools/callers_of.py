"""Find every `call rel32` / `jmp rel32` to the PLT stub of one named import.

One pass over the executable segments, so it stays fast even for very
common symbols (`write`, `read`, ...).

Usage: python -I callers_of.py <elf> <symbol> [<symbol> ...]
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


try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

spec = importlib.util.spec_from_file_location("fsx", _find_fsx())
fsx = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fsx)

SO = sys.argv[1]
WANT = set(sys.argv[2:])
blob, segs = fsx.read_elf_segments(SO)

e_shoff = struct.unpack_from("<Q", blob, 40)[0]
e_shentsize = struct.unpack_from("<H", blob, 58)[0]
e_shnum = struct.unpack_from("<H", blob, 60)[0]
e_shstrndx = struct.unpack_from("<H", blob, 62)[0]
sections = []
for i in range(e_shnum):
    off = e_shoff + i * e_shentsize
    (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
     sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from("<IIQQQQIIQQ", blob, off)
    sections.append(dict(name=sh_name, offset=sh_offset, size=sh_size,
                         link=sh_link, info=sh_info, entsize=sh_entsize, addr=sh_addr))
shstr = sections[e_shstrndx]
for s in sections:
    s["sname"] = blob[shstr["offset"] + s["name"]:].split(b"\x00")[0].decode("ascii", "replace")
dynsym = next(s for s in sections if s["sname"] == ".dynsym")
dynstr = next(s for s in sections if s["sname"] == ".dynstr")


def name_at(idx):
    start = dynstr["offset"] + idx
    return blob[start:blob.find(b"\x00", start)].decode("ascii", "replace")


symnames = {}
entsize = dynsym["entsize"] or 24
for i in range(dynsym["size"] // entsize):
    off = dynsym["offset"] + i * entsize
    symnames[i] = name_at(struct.unpack_from("<I", blob, off)[0])

got_by_name = {}
for rs in [s for s in sections if s["sname"] in (".rela.plt", ".rela.dyn")]:
    e = rs["entsize"] or 24
    for i in range(rs["size"] // e):
        off = rs["offset"] + i * e
        r_offset, r_info, r_addend = struct.unpack_from("<QQq", blob, off)
        nm = symnames.get(r_info >> 32, "?")
        if nm in WANT:
            got_by_name.setdefault(nm, []).append((rs["sname"], r_offset))


def read_at(vaddr, n):
    off = fsx.vaddr_to_offset(segs, vaddr)
    if off is None:
        return None
    return blob[off:off + n]


def plt_stubs(got):
    out = []
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):
            continue
        chunk = blob[off:off + filesz]
        i = 0
        while True:
            i = chunk.find(b"\xff\x25", i)
            if i < 0:
                break
            if i + 6 <= len(chunk):
                disp = struct.unpack_from("<i", chunk, i + 2)[0]
                if vaddr + i + 6 + disp == got:
                    out.append(vaddr + i)
            i += 1
    return out


for nm in sorted(WANT):
    print("=" * 76)
    print(nm)
    for sec, got in got_by_name.get(nm, []):
        print("  %s got=0x%x" % (sec, got))
        for stub in plt_stubs(got):
            print("   plt stub 0x%x" % stub)
            for prefix, tag in ((b"\xe8", "call"), (b"\xe9", "jmp")):
                for vaddr, memsz, off, filesz, flags in segs:
                    if not (flags & 1):
                        continue
                    chunk = blob[off:off + filesz]
                    i = 0
                    while True:
                        i = chunk.find(prefix, i)
                        if i < 0:
                            break
                        if i + 5 <= len(chunk):
                            rel = struct.unpack_from("<i", chunk, i + 1)[0]
                            if vaddr + i + 5 + rel == stub:
                                fn = fsx.find_function_start(blob, segs, vaddr + i)
                                print("     %s 0x%-10x  (fn start 0x%x)"
                                      % (tag, vaddr + i, fn if fn is not None else vaddr + i))
                        i += 1
    if nm not in got_by_name:
        print("  (no relocation for this name)")

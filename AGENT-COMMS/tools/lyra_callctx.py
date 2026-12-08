"""Find the call sites of a guest function address and show the strings the caller loaded.

The guest libraries are stripped, so a function is only reachable through its
address.  This finds every `call rel32` to that address and, for each call site,
walks the instructions just before it, resolving every RIP-relative `lea` into the
C string it points at.  That is how the method name / signature arguments of a
JNI lookup helper are recovered.

Usage:
    python -I lyra_callctx.py <elf> <target_addr> [--window 160] [--max 20]
"""

import struct
import sys


def read_elf(path):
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
        if struct.unpack_from("<I", blob, off)[0] != 1:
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
            return None
    return None


def cstring(blob, segs, vaddr, limit=120):
    off = vaddr_to_offset(segs, vaddr)
    if off is None:
        return None
    end = blob.find(b"\x00", off, off + limit)
    if end < 0:
        return None
    raw = blob[off:end]
    if not raw:
        return None
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError:
        return None
    if not all(32 <= ord(c) < 127 for c in text):
        return None
    return text


def find_calls(blob, segs, target):
    hits = []
    for vaddr, memsz, off, filesz, flags in segs:
        if not (flags & 1):  # PF_X
            continue
        data = blob[off:off + filesz]
        i = 0
        while True:
            i = data.find(b"\xe8", i)
            if i < 0:
                break
            if i + 5 <= len(data):
                rel = struct.unpack_from("<i", data, i + 1)[0]
                if vaddr + i + 5 + rel == target:
                    hits.append(vaddr + i)
            i += 1
    return sorted(hits)


def strings_before(blob, segs, call_addr, window):
    start = max(0, call_addr - window)
    base_off = vaddr_to_offset(segs, start)
    if base_off is None:
        return []
    out = []
    pos = start
    end = call_addr
    while pos < end - 6:
        off = vaddr_to_offset(segs, pos)
        if off is None:
            break
        rex = blob[off]
        if rex in (0x48, 0x4c) and blob[off + 1] == 0x8d:
            modrm = blob[off + 2]
            if (modrm & 0xC7) == 0x05:  # mod=00, rm=101 => RIP-relative
                disp = struct.unpack_from("<i", blob, off + 3)[0]
                target = pos + 7 + disp
                text = cstring(blob, segs, target)
                if text:
                    out.append((pos, target, text))
        pos += 1
    return out


def main():
    args = sys.argv[1:]
    if len(args) < 2:
        sys.stderr.write(__doc__)
        return 2
    elf = args[0]
    target = int(args[1], 0)
    window = 160
    limit = 20
    if "--window" in args:
        window = int(args[args.index("--window") + 1], 0)
    if "--max" in args:
        limit = int(args[args.index("--max") + 1], 0)
    blob, segs = read_elf(elf)
    calls = find_calls(blob, segs, target)
    print("target 0x%x: %d call site(s)" % (target, len(calls)))
    for call in calls[:limit]:
        print("\n== call at 0x%x ==" % call)
        for insn, str_addr, text in strings_before(blob, segs, call, window):
            print("   0x%x  ->  0x%x  %s" % (insn, str_addr, text))
    return 0


if __name__ == "__main__":
    sys.exit(main())

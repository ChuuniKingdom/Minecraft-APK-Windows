"""Resolve every JNI GetMethodID / GetStaticMethodID / GetFieldID /
GetStaticFieldID call site in the guest to the (name, signature) pair it
looks up.

Usage:
    python -I guest_jni_resolve_ids.py <lib> [--grep TEXT] [--limit N]
    python -I guest_jni_resolve_ids.py <lib> --site 0x885aa88 [--window 96]

How it works
------------
The guest reaches the JNI function table through the JNIEnv* pointer, so
every lookup is an indirect call with the table slot as a byte offset:

    call qword ptr [rax + 0x108]   ; GetMethodID        (index 33)
    call qword ptr [rax + 0x388]   ; GetStaticMethodID  (index 113)
    call qword ptr [rax + 0x2f0]   ; GetFieldID         (index 94)
    call qword ptr [rax + 0x480]   ; GetStaticFieldID   (index 144)

The slot offsets are the standard JNINativeInterface_ indices times 8.

For each call site we scan backwards for the RIP-relative LEA that last
wrote rdx (the *name*) and rcx (the *signature*), then read the
NUL-terminated string at each target.

Caveat: this is a *syntactic* resolution.  If the caller materialises the
name or the signature more than --window bytes earlier, that operand prints
as '?'.  Cross-check anything you publish with guest_jni_surface.py, which
matches whole NUL-delimited strings exactly.
"""
import struct
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

# (table slot offset, label, human-readable argument layout)
SLOTS = {
    0x108: ("GetMethodID", "rdx=name rcx=sig"),
    0x388: ("GetStaticMethodID", "rdx=name rcx=sig"),
    0x2F0: ("GetFieldID", "rdx=name rcx=sig"),
    0x480: ("GetStaticFieldID", "rdx=name rcx=sig"),
}

ARG_REGS = {2: "rdx", 1: "rcx"}


def load_segments(blob):
    """Return [(vaddr, filesz, offset, memsz)] for every PT_LOAD."""
    if blob[:4] != b"\x7fELF":
        raise SystemExit("not an ELF file")
    is64 = blob[4] == 2
    e_phoff = struct.unpack_from("<Q", blob, 0x20)[0]
    e_phentsize = struct.unpack_from("<H", blob, 0x36)[0]
    e_phnum = struct.unpack_from("<H", blob, 0x38)[0]
    segs = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type = struct.unpack_from("<I", blob, off)[0]
        if p_type != 1:  # PT_LOAD
            continue
        if is64:
            p_offset, p_vaddr = struct.unpack_from("<QQ", blob, off + 0x08)
            p_filesz, p_memsz = struct.unpack_from("<QQ", blob, off + 0x20)
        else:
            p_offset, p_vaddr = struct.unpack_from("<II", blob, off + 0x04)
            p_filesz, p_memsz = struct.unpack_from("<II", blob, off + 0x10)
        segs.append((p_vaddr, p_filesz, p_offset, p_memsz))
    return segs


def vaddr_to_offset(segs, va):
    for vaddr, filesz, offset, _memsz in segs:
        if vaddr <= va < vaddr + filesz:
            return offset + (va - vaddr)
    return None


def read_cstring(blob, segs, va, limit=200):
    off = vaddr_to_offset(segs, va)
    if off is None:
        return None
    end = blob.find(b"\x00", off, off + limit)
    if end < 0:
        return None
    raw = blob[off:end]
    if not raw:
        return ""
    try:
        text = raw.decode("ascii")
    except UnicodeDecodeError:
        return None
    if not all(32 <= ord(c) < 127 for c in text):
        return None
    return text


def find_calls(blob):
    """Yield (site, slot) for every indirect JNIEnv table call we know.

    `FF /2` is the indirect near call, so the ModRM reg field is 010 for
    every one of these.  The JNI table slot is the displacement.
    """
    hits = []
    n = len(blob)
    i = 0
    while True:
        i = blob.find(b"\xff", i)
        if i < 0:
            break
        if i + 6 <= n:
            modrm = blob[i + 1]
            mod = modrm & 0xC0
            reg = (modrm & 0x38) >> 3
            rm = modrm & 0x07
            if reg == 2 and mod in (0x80, 0x40, 0x00):
                if mod == 0x80:
                    disp = struct.unpack_from("<i", blob, i + 2)[0]
                elif mod == 0x40:
                    disp = struct.unpack_from("<b", blob, i + 2)[0]
                elif rm == 5:
                    disp = struct.unpack_from("<i", blob, i + 2)[0]
                else:
                    disp = 0
                if disp in SLOTS:
                    hits.append((i, disp))
        i += 1
    return hits


def scan_leas(blob, start, end, segs):
    """Return {reg_index: (target_vaddr, insn_addr)} for RIP-relative LEAs."""
    found = {}
    i = start
    while i + 7 <= end:
        rex = blob[i]
        if rex in (0x48, 0x4C) and blob[i + 1] == 0x8D:
            modrm = blob[i + 2]
            if modrm & 0xC7 == 0x05:  # mod=00, rm=101 -> RIP-relative
                reg = ((modrm & 0x38) >> 3) | (0x8 if rex & 0x04 else 0)
                disp = struct.unpack_from("<i", blob, i + 3)[0]
                found[reg] = (i + 7 + disp, i)
                i += 7
                continue
        i += 1
    return found


def main():
    args = sys.argv[1:]
    path = None
    grep = None
    limit = 0
    site = None
    window = 96
    while args:
        a = args.pop(0)
        if a == "--grep":
            grep = args.pop(0)
        elif a == "--limit":
            limit = int(args.pop(0), 0)
        elif a == "--site":
            site = int(args.pop(0), 0)
        elif a == "--window":
            window = int(args.pop(0), 0)
        else:
            path = a
    if not path:
        raise SystemExit(__doc__)

    blob = open(path, "rb").read()
    segs = load_segments(blob)

    hits = find_calls(blob)
    if site is not None:
        hits = [h for h in hits if h[0] == site]
    print("# %d lookup call site(s) in %s" % (len(hits), path))

    shown = 0
    for addr, slot in hits:
        label = SLOTS[slot][0]
        leas = scan_leas(blob, max(0, addr - window), addr, segs)
        name = sig = "?"
        naddr = saddr = None
        if 2 in leas:
            naddr, _ = leas[2]
            name = read_cstring(blob, segs, naddr) or "?"
        if 1 in leas:
            saddr, _ = leas[1]
            sig = read_cstring(blob, segs, saddr) or "?"
        if grep and grep not in (name, sig) and grep not in (name or "") \
                and grep not in (sig or ""):
            continue
        shown += 1
        if limit and shown > limit:
            break
        print("0x%08x  %-18s name=%-28r sig=%-28r%s" % (
            addr, label, name, sig,
            "" if naddr is None else "  [name@0x%08x]" % naddr))
    print("# shown: %d" % shown)


if __name__ == "__main__":
    main()

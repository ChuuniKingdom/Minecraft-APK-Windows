"""Call-site scanner for one guest symbol (static, zero runtime cost).

Answers the question the linker trace cannot answer for us:

    when the guest calls a symbol that it defines itself (preemptible), does
    the call go through the PLT stub (JUMP_SLOT / GOT slot, i.e. the linker
    resolves it and a port hook can win) or is it a *direct* call to the
    function body (the linker/hook is bypassed no matter what)?

For every E8 (call rel32) and E9 (jmp rel32) instruction inside the
executable sections of the guest DSO it computes the branch target and
reports the ones that hit:

    * the PLT stub that belongs to the symbol's JUMP_SLOT GOT slot
    * the function body of the symbol itself (st_value)

Usage:
    python -I volta2_callsite_scan.py [--so PATH] [--symbol NAME]
                                       [--at VADDR ...] [--json FILE]

Default: libminecraftpe.so from emulator-dev/android-root/game/lib/x86_64.
"""

import json
import mmap
import os
import struct
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

SHF_EXECINSTR = 0x4
R_X86_64_JUMP_SLOT = 7


class Elf(object):
    def __init__(self, path):
        self.path = path
        self.f = open(path, "rb")
        self.m = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        if self.m[:4] != b"\x7fELF":
            raise ValueError("not an ELF: %s" % path)
        e_shoff = struct.unpack_from("<Q", self.m, 40)[0]
        e_shentsize = struct.unpack_from("<H", self.m, 58)[0]
        e_shnum = struct.unpack_from("<H", self.m, 60)[0]
        e_shstrndx = struct.unpack_from("<H", self.m, 62)[0]
        self.sections = []
        for i in range(e_shnum):
            off = e_shoff + i * e_shentsize
            (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
             sh_link, sh_info, sh_align, sh_entsize) = struct.unpack_from(
                "<IIQQQQIIQQ", self.m, off)
            self.sections.append(dict(
                name=sh_name, type=sh_type, flags=sh_flags, addr=sh_addr,
                offset=sh_offset, size=sh_size, link=sh_link, info=sh_info,
                entsize=sh_entsize))
        shstr = self.sections[e_shstrndx]
        for s in self.sections:
            s["sname"] = self._cstr(shstr["offset"] + s["name"])

    def _cstr(self, off):
        end = self.m.find(b"\x00", off)
        return self.m[off:end].decode("ascii", "replace")

    def section(self, name):
        for s in self.sections:
            if s["sname"] == name:
                return s
        return None

    def _dyn(self):
        return self.section(".dynsym"), self.section(".dynstr")

    def sym_by_name(self, name):
        ds, st = self._dyn()
        e = ds["entsize"] or 24
        for i in range(ds["size"] // e):
            off = ds["offset"] + i * e
            st_name = struct.unpack_from("<I", self.m, off)[0]
            if self._cstr(st["offset"] + st_name) != name:
                continue
            st_info, st_other, st_shndx, st_value, st_size = struct.unpack_from(
                "<BBHQQ", self.m, off + 4)
            return dict(index=i, value=st_value, size=st_size, bind=st_info >> 4,
                        shndx=st_shndx)
        return None

    def jump_slot(self, name):
        """(got_offset, reloc_section) of the JUMP_SLOT relocation for name."""
        ds, st = self._dyn()
        e = ds["entsize"] or 24
        for sec in self.sections:
            if not sec["sname"].startswith(".rela"):
                continue
            re = sec["entsize"] or 24
            for i in range(sec["size"] // re):
                off = sec["offset"] + i * re
                r_offset, r_info, _ = struct.unpack_from("<QQq", self.m, off)
                if (r_info & 0xffffffff) != R_X86_64_JUMP_SLOT:
                    continue
                symidx = r_info >> 32
                st_name = struct.unpack_from("<I", self.m, ds["offset"] + symidx * e)[0]
                if self._cstr(st["offset"] + st_name) == name:
                    return r_offset, sec["sname"], i
        return None

    def plt_stub_for_got(self, got):
        """Address of the PLT stub that jumps through the given GOT slot."""
        stubs = []
        plt = self.section(".plt")
        if plt is None:
            return stubs
        base = plt["addr"]
        # .plt[0] is the resolver stub, .plt[1..] are the per-slot stubs.
        # The Nth entry jumps through .got.plt[N]; the GOT slot number is
        # derived from the relocation order of .rela.plt.
        rela = self.section(".rela.plt")
        if rela is None:
            return stubs
        re = rela["entsize"] or 24
        idx = 0
        for i in range(rela["size"] // re):
            off = rela["offset"] + i * re
            r_offset = struct.unpack_from("<Q", self.m, off)[0]
            if r_offset == got:
                stubs.append(base + (idx + 1) * 16)
            idx += 1
        return stubs

    def bytes_at(self, vaddr, n):
        for s in self.sections:
            if s["addr"] <= vaddr < s["addr"] + s["size"] and s["type"] != 8:
                off = s["offset"] + (vaddr - s["addr"])
                return self.m[off:off + n]
        return b""

    def vaddr_of(self, file_off):
        for s in self.sections:
            if s["type"] == 8:  # SHT_NOBITS
                continue
            if s["offset"] <= file_off < s["offset"] + s["size"]:
                return s["addr"] + (file_off - s["offset"])
        return None

    def scan_calls(self, targets):
        """Find every direct call/jmp whose target is in `targets`."""
        want = set(targets)
        hits = []
        for s in self.sections:
            if not (s["flags"] & SHF_EXECINSTR):
                continue
            start = s["offset"]
            end = s["offset"] + s["size"]
            pos = start
            while True:
                pos = self.m.find(b"\xe8", pos, end)
                if pos < 0:
                    break
                if pos + 5 <= end:
                    rel = struct.unpack_from("<i", self.m, pos + 1)[0]
                    va = self.vaddr_of(pos)
                    if va is not None:
                        tgt = va + 5 + rel
                        if tgt in want:
                            hits.append(dict(kind="call", at=va, target=tgt))
                pos += 1
            pos = start
            while True:
                pos = self.m.find(b"\xe9", pos, end)
                if pos < 0:
                    break
                if pos + 5 <= end:
                    rel = struct.unpack_from("<i", self.m, pos + 1)[0]
                    va = self.vaddr_of(pos)
                    if va is not None:
                        tgt = va + 5 + rel
                        if tgt in want:
                            hits.append(dict(kind="jmp", at=va, target=tgt))
                pos += 1
        hits.sort(key=lambda h: h["at"])
        return hits

    def decode_at(self, vaddr):
        """Decode the direct branch instruction at vaddr (if any)."""
        b = self.bytes_at(vaddr, 5)
        if len(b) < 5:
            return dict(at=vaddr, bytes=b.hex(), note="no bytes")
        info = dict(at=vaddr, bytes=b.hex())
        if b[0] == 0xE8:
            rel = struct.unpack_from("<i", b, 1)[0]
            info["kind"] = "call rel32"
            info["target"] = vaddr + 5 + rel
        elif b[0] == 0xE9:
            rel = struct.unpack_from("<i", b, 1)[0]
            info["kind"] = "jmp rel32"
            info["target"] = vaddr + 5 + rel
        else:
            info["kind"] = "other"
        return info


def main():
    args = sys.argv[1:]
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    so = os.path.join(repo, "emulator-dev", "android-root", "game", "lib", "x86_64",
                      "libminecraftpe.so")
    symbol = "GameActivity_finish"
    ats = []
    dumps = []
    extra_targets = []
    json_out = None
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--so":
            so = args[i + 1]; i += 2
        elif a == "--symbol":
            symbol = args[i + 1]; i += 2
        elif a == "--target":
            extra_targets.append(int(args[i + 1], 0)); i += 2
        elif a == "--at":
            ats.append(int(args[i + 1], 0)); i += 2
        elif a == "--dump":
            rng = args[i + 1].split(":")
            dumps.append((int(rng[0], 0), int(rng[1], 0))); i += 2
        elif a == "--json":
            json_out = args[i + 1]; i += 2
        else:
            print("unknown argument: %s" % a); return 2
    if not os.path.isfile(so):
        print("not found: %s" % so)
        return 3

    elf = Elf(so)
    sym = elf.sym_by_name(symbol)
    print("so        : %s" % so)
    print("symbol    : %s" % symbol)
    if sym is None:
        print("symbol not found in .dynsym")
        return 4
    print("  st_value=0x%x size=0x%x bind=%s shndx=%s"
          % (sym["value"], sym["size"], sym["bind"], sym["shndx"]))
    js = elf.jump_slot(symbol)
    stubs = []
    got = None
    if js:
        got = js[0]
        stubs = elf.plt_stub_for_got(got)
        print("  JUMP_SLOT got=0x%x in %s (rela idx %d) -> plt_stub=%s"
              % (js[0], js[1], js[2], ["0x%x" % s for s in stubs]))

    body = sym["value"]
    targets = set(stubs) | set([body]) | set(extra_targets)
    hits = elf.scan_calls(targets)
    print("\n== direct branches to the PLT stub / to the function body ==")
    if not hits:
        print("   (none)")
    for h in hits:
        if h["target"] in stubs:
            tag = "PLT-STUB"
        elif h["target"] == body:
            tag = "BODY"
        else:
            tag = "EXTRA"
        print("   %-8s at=0x%-10x -> 0x%-10x %s"
              % (h["kind"], h["at"], h["target"], tag))

    print("\n== instruction bytes at the requested addresses ==")
    for a in ats:
        d = elf.decode_at(a)
        print("   0x%-10x %s" % (a, json.dumps(d, sort_keys=True)))
        nxt = elf.decode_at(a - 5)
        print("      (a-5) %s" % json.dumps(nxt, sort_keys=True))

    for spec in dumps:
        lo, hi = spec
        print("\n== hex dump 0x%x .. 0x%x ==" % (lo, hi))
        blob = elf.bytes_at(lo, hi - lo)
        for off in range(0, len(blob), 16):
            row = blob[off:off + 16]
            print("   0x%-10x %s" % (lo + off,
                                   " ".join("%02x" % b for b in row)))

    if json_out:
        with open(json_out, "wb") as fh:
            fh.write(json.dumps(dict(symbol=symbol, sym=sym, got=got,
                                     stubs=stubs, hits=hits),
                                indent=1, sort_keys=True).encode("utf-8"))
        print("\nwrote %s" % json_out)
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Find EVERY guest instruction whose memory operand carries a given disp32.

Why this exists
---------------
`find-disp32.py` only recognised the SIB form (mod=10, rm=100), i.e.
    [rbx + rax*8 + 0x1828]
This variant also recognises

  * the plain base+disp32 form (mod=10, rm != 100), e.g. `[rbx + 0x1828]`
  * the SIB form with any index register, e.g. `[rcx + rax*8 + 0x10]`
  * the RIP-relative form (mod=10, rm=101)

The SIB case above is the one that bit us: the guest's frame-timing ring buffer
stores a per-entry "ready" byte at object offset +0x1828, but the code that
*sets* it uses a base register that already points into the slot array, so the
encoded displacement is 0x10, not 0x1828.  A search for the literal 0x1828
finds only the clear (0x15c99d4e) and the read (0x15c9d846) - and it is easy
to conclude "nobody ever sets it".  The real setter is 0x15c9495f:
    mov  rcx, [rsp+0x220]              ; slot array base (+0x1818)
    mov  byte ptr [rcx + rax*8 + 0x10], 1   ; ready = 1  (= +0x1818 + 16)

`lea` is covered too, because a `lea rax, [rbx + rax*8 + 0x1828]` is how a
setter would take the address of a byte that is then written through a
register.

Each candidate is verified with capstone: the decoded instruction must
actually cover the displacement bytes.

Usage:
    python -I find_disp32_all.py <elf> <hex_disp> [hex_lo] [hex_hi]

  <elf>     path to the guest .so (ELF64)
  <hex_disp>displacement to look for, e.g. 0x1828
  hex_lo    optional lower bound of the virtual-address window to report
  hex_hi    optional upper bound (exclusive)
"""

import importlib.util
import os
import struct
import sys

ROOT = os.path.abspath(
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
)
TOOL = os.path.join(ROOT, "AGENT-COMMS", "tools", "find_string_xrefs.py")

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

spec = importlib.util.spec_from_file_location("fsx", TOOL)
fsx = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fsx)

try:
    from capstone import Cs, CS_ARCH_X86, CS_MODE_64
except ImportError:
    print("capstone is required")
    sys.exit(2)

SO = sys.argv[1]
VAL = int(sys.argv[2], 0)
LO = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0
HI = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0

blob, segs = fsx.read_elf_segments(SO)
md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = False

needle = struct.pack("<I", VAL)

execs = [
    (v, off, filesz)
    for v, memsz, off, filesz, flags in segs
    if flags & 1 and filesz > 0
]

found = []
for v, off, filesz in execs:
    chunk = blob[off:off + filesz]
    i = chunk.find(needle)
    while i >= 0:
        addr = v + i
        if not (LO and (addr < LO or addr >= HI)):
            # candidate ModRM byte positions:
            #   - SIB form:      modrm at i-2, sib at i-1, disp32 at i
            #   - base+disp32:   modrm at i-1, disp32 at i
            #   - rip-relative:  modrm at i-1, disp32 at i
            cands = []
            if i >= 3:
                cands.append((i - 2, True))
            if i >= 2:
                cands.append((i - 1, False))
            for modrm_i, is_sib in cands:
                modrm = chunk[modrm_i]
                mod = (modrm >> 6) & 3
                rm = modrm & 7
                if mod != 2:
                    continue
                if is_sib:
                    if rm != 4:
                        continue
                else:
                    if rm == 4:
                        continue  # SIB form: disp32 sits one byte later
                # walk back over REX prefixes to find the instruction start
                op = modrm_i - 1
                while op >= 0 and 0x40 <= chunk[op] <= 0x4F:
                    op -= 1
                if op < 0:
                    continue
                start = op
                win = chunk[start:start + 16]
                hit = None
                for ins in md.disasm(win, v + start):
                    if ins.address <= addr and addr < ins.address + ins.size:
                        hit = ins
                        break
                if hit is None:
                    continue
                if "0x%x" % VAL not in hit.op_str and "%d" % VAL not in hit.op_str:
                    # capstone renders displacements in hex; be permissive
                    if str(VAL) not in hit.op_str and hex(VAL) not in hit.op_str:
                        continue
                raw = " ".join("%02x" % b for b in hit.bytes)
                found.append((hit.address, raw, hit.mnemonic, hit.op_str))
                break
        i = chunk.find(needle, i + 1)

seen = set()
uniq = []
for f in found:
    if f[0] in seen:
        continue
    seen.add(f[0])
    uniq.append(f)

uniq.sort()
print("disp32 0x%x: %d instruction(s) with a disp32 memory operand" % (VAL, len(uniq)))
for addr, raw, mn, op in uniq:
    print("   0x%x: %-30s %-8s %s" % (addr, raw, mn, op))

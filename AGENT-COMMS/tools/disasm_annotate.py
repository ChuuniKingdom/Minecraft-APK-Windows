"""Disassemble one guest function and annotate its rip-relative references.

Prints, for every instruction, the resolved target of a `lea reg,[rip+d]`
(a string when the target holds one) and the resolved target of a `call`
(a PLT import name when the callee is an imported symbol).

This is the tool that recovers a JNI call sequence out of a stripped
`libminecraftpe.so`: the `lea` annotations turn the raw offsets back into
`"com/mojang/minecraftpe/MainActivity"` / `"getClassLoader"` /
`"()Ljava/lang/ClassLoader;"`, and the PLT annotations name the imported
libc/liblog/libc++ functions the guest calls.

Requires `capstone`.  Imports `find_string_xrefs.py` from this directory by
path (not by name) so that it also works under `python -I`, where the
script directory is not on `sys.path`.

Usage:
    python -I AGENT-COMMS/tools/disasm_annotate.py <elf> <vaddr> [count]

Example (the guest's JNI_OnLoad):
    python -I AGENT-COMMS/tools/disasm_annotate.py \
        emulator-dev/android-root/lib/arm64-v8a/libminecraftpe.so 0x8e53910 200
"""
import importlib.util
import os
import struct
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TOOL = os.path.join(ROOT, "AGENT-COMMS", "tools", "find_string_xrefs.py")

# The Windows console here is CP932; emit UTF-8 so guest strings survive.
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
TARGET = int(sys.argv[2], 0)
COUNT = int(sys.argv[3]) if len(sys.argv) > 3 else 120

blob, segs = fsx.read_elf_segments(SO)
md = Cs(CS_ARCH_X86, CS_MODE_64)
md.detail = False


def cstr(vaddr, limit=90):
    off = fsx.vaddr_to_offset(segs, vaddr)
    if off is None:
        return "<unmapped>"
    end = blob.find(b"\x00", off)
    if end < 0:
        end = off + limit
    text = blob[off:end].decode("utf-8", "replace")
    if not text:
        return "<empty>"
    return repr(text)


def readable(vaddr):
    """True when the address is in a loaded, file-backed segment."""
    for v, memsz, off, filesz, flags in segs:
        if v <= vaddr < v + memsz:
            return filesz > (vaddr - v)
    return False


plt = {}
try:
    plt = fsx.read_plt_symbols(SO, blob, segs)
except Exception as exc:  # a .so without a PLT is not an error here
    print("note: no PLT symbols (%s)" % exc)

start = fsx.find_function_start(blob, segs, TARGET)
if start is None:
    start = TARGET
print("ELF: %s" % SO)
print("function start: 0x%x (target 0x%x)" % (start, TARGET))
print()

off = fsx.vaddr_to_offset(segs, start)
if off is None:
    sys.exit("target not mapped")

window = blob[off:off + 4096]
cur = off
for ins in md.disasm(window, start):
    note = ""
    if ins.mnemonic == "lea" and "rip" in ins.op_str:
        disp = struct.unpack_from("<i", blob, cur + ins.size - 4)[0]
        tgt = ins.address + ins.size + disp
        note = "  ; -> 0x%x %s" % (tgt, cstr(tgt) if readable(tgt) else "<data>")
    elif ins.mnemonic == "call":
        if ins.op_str.startswith("0x"):
            tgt = int(ins.op_str, 16)
            note = "  ; -> %s" % plt.get(tgt, "internal 0x%x" % tgt)
    raw = " ".join("%02x" % b for b in ins.bytes)
    mark = ">>" if ins.address == TARGET else "  "
    print("%s 0x%x: %-30s %-8s %s%s" % (mark, ins.address, raw, ins.mnemonic, ins.op_str, note))
    cur += ins.size
    if ins.address >= TARGET + COUNT:
        break
    if ins.mnemonic == "ret" and ins.address > TARGET:
        print("   (ret)")
        break

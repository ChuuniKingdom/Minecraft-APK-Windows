"""Map rip-relative references in an llvm-objdump listing to the strings they point at.

Usage: python -I lyra_asm_refs.py <asm-listing> <binary> [rodata_addr] [rodata_size]
"""
import re
import sys


def main() -> int:
    if len(sys.argv) < 3:
        sys.stderr.write("usage: lyra_asm_refs.py <asm> <binary> [rodata_addr] [rodata_size]\n")
        return 2
    asm_path = sys.argv[1]
    bin_path = sys.argv[2]
    ro_addr = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0
    ro_size = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0

    with open(bin_path, "rb") as handle:
        blob = handle.read()

    ref_re = re.compile(r"^\s*([0-9a-f]+):\s+.*#\s*0x([0-9a-f]+)")
    with open(asm_path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            match = ref_re.match(line)
            if not match:
                continue
            insn = match.group(1)
            target = int(match.group(2), 16)
            if ro_addr and not (ro_addr <= target < ro_addr + ro_size):
                continue
            if target >= len(blob):
                continue
            end = blob.find(b"\x00", target)
            if end < 0:
                end = target + 80
            text = blob[target:end]
            try:
                decoded = text.decode("ascii")
            except UnicodeDecodeError:
                decoded = repr(text[:60])
            if not decoded.strip():
                continue
            print("%s\t0x%x\t%s" % (insn, target, decoded))
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Print an ASCII/hex window around a byte offset in a file.

Usage: python -I dump_around.py <file> <offset> [width]
"""
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

blob = open(sys.argv[1], "rb").read()
off = int(sys.argv[2], 0)
width = int(sys.argv[3]) if len(sys.argv) > 3 else 160

start = max(0, off - width // 2)
end = min(len(blob), off + width // 2)
win = blob[start:end]

print("offset 0x%08x .. 0x%08x (centre 0x%08x)" % (start, end, off))
for i in range(0, len(win), 32):
    chunk = win[i:i + 32]
    hexs = " ".join("%02x" % b for b in chunk)
    txt = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
    print("  0x%08x  %-96s  %s" % (start + i, hexs, txt))

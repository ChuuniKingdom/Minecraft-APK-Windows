"""List every whole NUL-terminated ASCII string inside a file-offset range.

Usage: python -I strings_in_range.py <file> <lo> <hi>
"""
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

blob = open(sys.argv[1], "rb").read()
lo = int(sys.argv[2], 0)
hi = int(sys.argv[3], 0)

start = None
for i in range(lo, min(hi, len(blob))):
    b = blob[i]
    if b == 0:
        if start is not None and i - start >= 3:
            print("  0x%08x  %s" % (start, blob[start:i].decode("ascii", "replace")))
        start = None
    elif 32 <= b < 127:
        if start is None:
            start = i
    else:
        start = None

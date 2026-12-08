"""Print the printable ASCII strings that sit next to a needle inside a binary.

The guest libraries are stripped, but JNI keeps the class name and the method
descriptors as plain strings in .rodata, usually close to each other.  Dumping
the neighbourhood of a class name is a cheap way to recover the API surface the
guest expects from that class.

Usage:
    python -I lyra_near.py <file> "<needle>" [--window 1024] [--min 3]
"""

import re
import sys

PRINTABLE = re.compile(rb"[\x20-\x7e]{3,}")


def main():
    args = sys.argv[1:]
    path = args[0]
    needle = args[1].encode("utf-8", "replace")
    window = 1024
    if "--window" in args:
        window = int(args[args.index("--window") + 1], 0)
    minlen = 3
    if "--min" in args:
        minlen = int(args[args.index("--min") + 1], 0)

    with open(path, "rb") as fh:
        data = fh.read()
    pos = data.find(needle)
    if pos < 0:
        print("needle not found")
        return 1
    print("needle at 0x%x" % pos)
    start = max(0, pos - window)
    end = min(len(data), pos + len(needle) + window)
    for match in PRINTABLE.finditer(data, start, end):
        if len(match.group(0)) < minlen:
            continue
        text = match.group(0).decode("ascii")
        print("  0x%-8x %s" % (match.start(), text))
    return 0


if __name__ == "__main__":
    sys.exit(main())

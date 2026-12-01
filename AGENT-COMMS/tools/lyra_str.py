"""Print printable strings with byte offsets from a binary file.

Usage: python -I lyra_str.py <file> [start_offset] [end_offset] [min_len]
"""
import re
import sys


def main() -> int:
    if len(sys.argv) < 2:
        sys.stderr.write("usage: lyra_str.py <file> [start] [end] [min_len]\n")
        return 2
    path = sys.argv[1]
    start = int(sys.argv[2]) if len(sys.argv) > 2 else 0
    end = int(sys.argv[3]) if len(sys.argv) > 3 else 1 << 62
    min_len = int(sys.argv[4]) if len(sys.argv) > 4 else 4
    pattern = re.compile(rb"[\x20-\x7e]{%d,}" % min_len)
    with open(path, "rb") as handle:
        handle.seek(start)
        data = handle.read(end - start)
    for match in pattern.finditer(data):
        text = match.group().decode("ascii", "replace")
        print("%d\t%s" % (start + match.start(), text))
    return 0


if __name__ == "__main__":
    sys.exit(main())

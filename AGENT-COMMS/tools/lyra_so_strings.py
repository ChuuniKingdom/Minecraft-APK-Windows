"""LYRA - scan a guest .so for printable ASCII strings and grep them.

The .so is untrusted data: it is only read as bytes, never imported, and no
code from its directory is executed.  Run with `python -I`.

Usage:
    python -I lyra_so_strings.py <file.so> [--grep SUBSTR] [--min N] [--ctx N]
"""

import re
import sys


def main():
    args = sys.argv[1:]
    path = None
    grep = None
    minlen = 4
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--grep":
            i += 1
            grep = args[i]
        elif a == "--min":
            i += 1
            minlen = int(args[i])
        elif a == "--ctx":
            i += 1
        elif not a.startswith("--"):
            path = a
        i += 1
    if not path:
        sys.stderr.write(__doc__)
        return 2

    with open(path, "rb") as fh:
        data = fh.read()

    out = []
    for m in re.finditer(rb"[\x20-\x7e]{%d,}" % minlen, data):
        s = m.group().decode("ascii", "replace")
        if grep and grep.lower() not in s.lower():
            continue
        out.append((m.start(), s))

    limit = 400
    for off, s in out[:limit]:
        print("0x%x  %s" % (off, s))
    print("--- total matches: %d" % len(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())

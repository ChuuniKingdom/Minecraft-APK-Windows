#!/usr/bin/env python3
"""peek_string_at - print the NUL terminated string at given file offsets.

Written by LYRA (linker/core lane) for reading the string tables of the
stripped guest libraries, where `llvm-objdump -s` prints the section header
string table instead of the range that was asked for.

Note on addresses: in libminecraftpe.so the first LOAD segment maps file
offset 0 to vaddr 0, so a file offset and a virtual address are the same
number below 0x17a3df30. Above that they differ and the offset has to be
converted. `find_string_xrefs.py` (ARGUS) does the program-header aware
conversion; use it when the address is above that boundary.

The scanned file is untrusted data (an extracted Android library), so the
script is kept in its own directory, takes the path as an argument and never
imports anything from the scanned file's directory.

Usage:
    python -I peek_string_at.py <binary> <offset_hex> [offset_hex ...]
"""

import sys


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    path = sys.argv[1]
    with open(path, "rb") as handle:
        data = handle.read()
    for arg in sys.argv[2:]:
        offset = int(arg, 16)
        end = data.find(b"\x00", offset)
        raw = data[offset:end if end != -1 else offset + 64]
        printable = "".join(chr(b) if 32 <= b < 127 else "." for b in raw[:120])
        print("0x%08x  %s" % (offset, printable))
    return 0


if __name__ == "__main__":
    sys.exit(main())

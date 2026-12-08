"""LYRA - list DEX classes / strings matching a substring.

Companion to AGENT-COMMS/tools/lyra_dex.py (which dumps one class's methods).
The DEX files are untrusted data: they are only read, never imported, and no
code from their directory is executed.  Run with `python -I`.

Usage:
    python -I lyra_dex_find.py <classes.dex> ... --classes SUBSTR
    python -I lyra_dex_find.py <classes.dex> ... --strings SUBSTR
"""

import struct
import sys


def uleb128(data, pos):
    result = 0
    shift = 0
    while True:
        byte = data[pos]
        pos += 1
        result |= (byte & 0x7F) << shift
        if not byte & 0x80:
            return result, pos
        shift += 7


def mutf8(data, pos):
    out = []
    while True:
        byte = data[pos]
        pos += 1
        if byte == 0:
            break
        if byte < 0x80:
            out.append(chr(byte))
        elif byte & 0xE0 == 0xC0:
            out.append(chr(((byte & 0x1F) << 6) | (data[pos] & 0x3F)))
            pos += 1
        else:
            out.append(chr(((byte & 0x0F) << 12) | ((data[pos] & 0x3F) << 6)
                           | (data[pos + 1] & 0x3F)))
            pos += 2
    return "".join(out), pos


class Dex:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as fh:
            self.data = fh.read()
        d = self.data
        if d[:4] != b"dex\n":
            raise ValueError("not a dex: %s" % path)
        self.string_ids_size, self.string_ids_off = struct.unpack_from("<II", d, 56)
        self.type_ids_size, self.type_ids_off = struct.unpack_from("<II", d, 64)
        self.proto_ids_size, self.proto_ids_off = struct.unpack_from("<II", d, 72)
        self.field_ids_size, self.field_ids_off = struct.unpack_from("<II", d, 80)
        self.method_ids_size, self.method_ids_off = struct.unpack_from("<II", d, 88)
        self.class_defs_size, self.class_defs_off = struct.unpack_from("<II", d, 96)

    def string(self, idx):
        d = self.data
        off = struct.unpack_from("<I", d, self.string_ids_off + 4 * idx)[0]
        _size, pos = uleb128(d, off)
        return mutf8(d, pos)[0]

    def type_name(self, idx):
        d = self.data
        str_idx = struct.unpack_from("<I", d, self.type_ids_off + 4 * idx)[0]
        return self.string(str_idx)

    def classes(self):
        d = self.data
        for i in range(self.class_defs_size):
            off = self.class_defs_off + 32 * i
            type_idx, access, _super, _ifaces, _src, _ann, _data, _stat = \
                struct.unpack_from("<IIIIIIII", d, off)
            yield self.type_name(type_idx), access, _data


def main():
    args = sys.argv[1:]
    paths = []
    mode = "classes"
    needle = ""
    i = 0
    while i < len(args):
        a = args[i]
        if a in ("--classes", "--strings"):
            mode = a[2:]
            i += 1
            needle = args[i]
        elif not a.startswith("--"):
            paths.append(a)
        i += 1
    if not paths or not needle:
        sys.stderr.write(__doc__)
        return 2

    for path in paths:
        dex = Dex(path)
        if mode == "classes":
            for descriptor, access, _off in dex.classes():
                if needle in descriptor:
                    print("%s  %s" % (path, descriptor))
        else:
            for idx in range(dex.string_ids_size):
                try:
                    s = dex.string(idx)
                except Exception:
                    continue
                if needle in s and len(s) < 200:
                    print("%s  [%d] %r" % (path, idx, s))
    return 0


if __name__ == "__main__":
    sys.exit(main())

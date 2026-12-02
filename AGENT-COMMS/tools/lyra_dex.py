"""Parse a DEX file and list the methods of a class with their exact descriptors.

Why: the guest's exported `Java_*` symbols do not carry a JNI descriptor, and the
port's registration table needs the exact `(...)R` string.  The DEX is the only
place that states the real signature, so parse it directly instead of guessing
from disassembly.

The DEX files are treated as untrusted data: they are only read, never imported,
and no code from their directory is executed.  Run with `python -I`.

Usage:
    python -I lyra_dex.py <classes.dex> [<classes.dex> ...] [--class Lcom/x/Foo;]
                                                  [--native] [--all]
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
    """Decode a NUL-terminated MUTF-8 string; returns (text, next_pos)."""
    out = []
    while True:
        byte = data[pos]
        pos += 1
        if byte == 0:
            break
        if byte < 0x80:
            out.append(chr(byte))
        elif byte & 0xE0 == 0xC0:
            b2 = data[pos]
            pos += 1
            out.append(chr(((byte & 0x1F) << 6) | (b2 & 0x3F)))
        elif byte & 0xF0 == 0xE0:
            b2, b3 = data[pos], data[pos + 1]
            pos += 2
            out.append(chr(((byte & 0x0F) << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F)))
        else:
            out.append("?")
    return "".join(out), pos


class Dex(object):
    def __init__(self, path):
        with open(path, "rb") as fh:
            self.data = fh.read()
        d = self.data
        if d[:4] != b"dex\n":
            raise SystemExit("not a dex file: %s" % path)
        self.path = path
        (self.string_ids_size, self.string_ids_off) = struct.unpack_from("<II", d, 0x38)
        (self.type_ids_size, self.type_ids_off) = struct.unpack_from("<II", d, 0x40)
        (self.proto_ids_size, self.proto_ids_off) = struct.unpack_from("<II", d, 0x48)
        (self.method_ids_size, self.method_ids_off) = struct.unpack_from("<II", d, 0x58)
        (self.class_defs_size, self.class_defs_off) = struct.unpack_from("<II", d, 0x60)
        self._strings = {}

    def string(self, idx):
        cached = self._strings.get(idx)
        if cached is not None:
            return cached
        off = struct.unpack_from("<I", self.data, self.string_ids_off + 4 * idx)[0]
        _size, pos = uleb128(self.data, off)
        text, _ = mutf8(self.data, pos)
        self._strings[idx] = text
        return text

    def type_name(self, idx):
        desc_idx = struct.unpack_from("<I", self.data, self.type_ids_off + 4 * idx)[0]
        return self.string(desc_idx)

    def proto(self, idx):
        _shorty, return_type, params_off = struct.unpack_from(
            "<III", self.data, self.proto_ids_off + 12 * idx)
        ret = self.type_name(return_type)
        params = []
        if params_off:
            # type_list: uint size, then `size` ushort type indices.
            size = struct.unpack_from("<I", self.data, params_off)[0]
            for i in range(size):
                p = struct.unpack_from("<H", self.data, params_off + 4 + 2 * i)[0]
                params.append(self.type_name(p))
        return "(%s)%s" % ("".join(params), ret)

    def method_id(self, idx):
        class_idx, proto_idx, name_idx = struct.unpack_from(
            "<HHI", self.data, self.method_ids_off + 8 * idx)
        return self.type_name(class_idx), self.string(name_idx), self.proto(proto_idx)

    def classes(self):
        for i in range(self.class_defs_size):
            (class_idx, access, _super, _iface, _src, _ann, class_data_off,
             _static) = struct.unpack_from("<IIIIIIII", self.data,
                                           self.class_defs_off + 32 * i)
            yield self.type_name(class_idx), access, class_data_off

    def methods_of(self, class_data_off):
        if not class_data_off:
            return []
        pos = class_data_off
        static_fields, pos = uleb128(self.data, pos)
        instance_fields, pos = uleb128(self.data, pos)
        direct_methods, pos = uleb128(self.data, pos)
        virtual_methods, pos = uleb128(self.data, pos)
        for _ in range(static_fields):
            _diff, pos = uleb128(self.data, pos)
            _flags, pos = uleb128(self.data, pos)
        for _ in range(instance_fields):
            _diff, pos = uleb128(self.data, pos)
            _flags, pos = uleb128(self.data, pos)
        out = []
        for count in (direct_methods, virtual_methods):
            idx = 0
            for _ in range(count):
                diff, pos = uleb128(self.data, pos)
                flags, pos = uleb128(self.data, pos)
                _code, pos = uleb128(self.data, pos)
                idx += diff
                cls, name, desc = self.method_id(idx)
                out.append((name, desc, flags, cls))
        return out

    def find_class(self, descriptor):
        for name, access, class_data_off in self.classes():
            if name == descriptor:
                return access, self.methods_of(class_data_off)
        return None, []


ACC_NATIVE = 0x100
ACC_STATIC = 0x8
ACC_PUBLIC = 0x1


def main():
    args = sys.argv[1:]
    paths = []
    wanted = []
    only_native = False
    show_all = False
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--class":
            i += 1
            wanted.append(args[i])
        elif a == "--native":
            only_native = True
        elif a == "--all":
            show_all = True
        elif not a.startswith("--"):
            paths.append(a)
        i += 1
    if not paths:
        sys.stderr.write(__doc__)
        return 2

    for path in paths:
        dex = Dex(path)
        for descriptor, access, class_data_off in dex.classes():
            if wanted and descriptor not in wanted:
                continue
            methods = dex.methods_of(class_data_off)
            if only_native:
                methods = [m for m in methods if m[2] & ACC_NATIVE]
            if not methods and not show_all:
                continue
            flags = []
            if access & ACC_PUBLIC:
                flags.append("public")
            if access & 0x10:
                flags.append("final")
            if access & 0x200:
                flags.append("interface")
            if access & 0x400:
                flags.append("abstract")
            print("== %s  [%s]  (%s)  methods=%d" % (
                descriptor, " ".join(flags) or "package", dex.path, len(methods)))
            for name, desc, mflags, owner in methods:
                tags = []
                if mflags & ACC_NATIVE:
                    tags.append("native")
                if mflags & ACC_STATIC:
                    tags.append("static")
                if mflags & ACC_PUBLIC:
                    tags.append("public")
                print("   %-40s %-70s %s" % (name, desc, " ".join(tags)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

# NIMBUS - dump the declared methods of dex classes (with ACC_NATIVE flags).
#
# Why (issue #16): the guest's Java layer owns com.xbox.httpclient.* classes.
# The port registers *fake* native implementations of some of them.  For the
# fake to be reachable, the dex class and the registered native method must
# match by (class, name, signature) exactly - ART resolves a native method by
# that triple.  This script lists, for the classes we care about, every
# declared method with its descriptor and whether it is native, so the JNI
# lane gets a concrete "register exactly this" list.
#
# Usage: python -I dex-class-dump.py <classes.dex> [prefix ...]
#        e.g. python -I dex-class-dump.py classes3.dex com/xbox/httpclient
#
# The dex is untrusted guest data: read as bytes only, never imported, and the
# script lives outside the guest data directory.

import struct
import sys


def uleb128(data, off):
    result = 0
    shift = 0
    while True:
        byte = data[off]
        off += 1
        result |= (byte & 0x7F) << shift
        if not (byte & 0x80):
            return result, off
        shift += 7


class Dex(object):
    def __init__(self, path):
        with open(path, "rb") as handle:
            self.data = handle.read()
        d = self.data
        if d[:4] != b"dex\n":
            raise ValueError("not a dex file: %s" % path)
        self.counts = {}
        self.offsets = {}
        for name, index in (("string", 0), ("type", 1), ("proto", 2),
                            ("field", 3), ("method", 4), ("class", 5)):
            # dex header: string_ids_size @0x38, string_ids_off @0x3c, and each
            # following pair is 8 bytes further (size, off).
            self.counts[name] = struct.unpack_from("<I", d, 0x38 + 8 * index)[0]
            self.offsets[name] = struct.unpack_from("<I", d, 0x3c + 8 * index)[0]
        self.strings = [self._string(i) for i in range(self.counts["string"])]
        self.types = [self.strings[struct.unpack_from("<I", d, self.offsets["type"] + 4 * i)[0]]
                      for i in range(self.counts["type"])]

    def _string(self, index):
        d = self.data
        off = struct.unpack_from("<I", d, self.offsets["string"] + 4 * index)[0]
        _, off = uleb128(d, off)
        end = d.index(b"\x00", off)
        return d[off:end].decode("utf-8", "replace")

    def proto(self, index):
        d = self.data
        base = self.offsets["proto"] + 12 * index
        shorty_idx = struct.unpack_from("<I", d, base)[0]
        return_type_idx = struct.unpack_from("<I", d, base + 4)[0]
        params_off = struct.unpack_from("<I", d, base + 8)[0]
        params = []
        if params_off:
            size = struct.unpack_from("<I", d, params_off)[0]
            for i in range(size):
                type_idx = struct.unpack_from("<H", d, params_off + 4 + 2 * i)[0]
                params.append(self.types[type_idx])
        return "(%s)%s" % ("".join(params), self.types[return_type_idx])

    def method(self, index):
        d = self.data
        base = self.offsets["method"] + 8 * index
        class_idx, proto_idx, name_idx = struct.unpack_from("<HHI", d, base)
        return self.types[class_idx], self.strings[name_idx], self.proto(proto_idx)

    def classes(self):
        d = self.data
        for i in range(self.counts["class"]):
            base = self.offsets["class"] + 32 * i
            class_idx, access_flags, superclass_idx = struct.unpack_from(
                "<III", d, base)
            class_data_off = struct.unpack_from("<I", d, base + 24)[0]
            yield self.types[class_idx], access_flags, superclass_idx, class_data_off

    def class_methods(self, class_data_off):
        if not class_data_off:
            return []
        d = self.data
        off = class_data_off
        static_fields, off = uleb128(d, off)
        instance_fields, off = uleb128(d, off)
        direct_methods, off = uleb128(d, off)
        virtual_methods, off = uleb128(d, off)
        for _ in range(static_fields + instance_fields):
            _, off = uleb128(d, off)
            _, off = uleb128(d, off)
        out = []
        for count in (direct_methods, virtual_methods):
            method_idx = 0
            for _ in range(count):
                diff, off = uleb128(d, off)
                access_flags, off = uleb128(d, off)
                _, off = uleb128(d, off)
                method_idx += diff
                out.append((method_idx, access_flags))
        return out


ACC_FLAGS = ((0x0001, "public"), (0x0002, "private"), (0x0004, "protected"),
             (0x0008, "static"), (0x0010, "final"), (0x0020, "synchronized"),
             (0x0100, "native"), (0x0400, "abstract"), (0x0800, "strictfp"))


def flags_text(value):
    parts = [name for bit, name in ACC_FLAGS if value & bit]
    return " ".join(parts) if parts else "-"


def main():
    args = sys.argv[1:]
    if not args:
        print("usage: dex-class-dump.py <classes.dex> [type-prefix ...]")
        return 2
    path = args[0]
    prefixes = args[1:]
    dex = Dex(path)
    print("### %s" % path)
    print("strings=%d types=%d protos=%d methods=%d classes=%d" % (
        dex.counts["string"], dex.counts["type"], dex.counts["proto"],
        dex.counts["method"], dex.counts["class"]))
    for type_name, access_flags, superclass_idx, class_data_off in dex.classes():
        if prefixes and not any(type_name.startswith(p) for p in prefixes):
            continue
        print("")
        print("CLASS %s  [%s]  super=%s" % (
            type_name, flags_text(access_flags),
            dex.types[superclass_idx] if superclass_idx != 0xFFFFFFFF else "-"))
        for method_idx, method_flags in dex.class_methods(class_data_off):
            cls, name, sig = dex.method(method_idx)
            print("   %-52s %-24s %s" % (name, sig, flags_text(method_flags)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

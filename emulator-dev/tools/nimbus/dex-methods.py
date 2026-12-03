#!/usr/bin/env python3
"""Dump the method table of a DEX file (read-only static analysis).

The guest APK's DEX is the ground truth for the Java-side contract that the
guest's native code calls into.  The port re-implements those Java classes in
C++ ("fake JNI"), so diffing the DEX method list against the port's
descriptor list shows which guest->Java calls the port cannot satisfy.

Usage:
    python -I dex-methods.py <file.dex> [--class com/mojang/minecraftpe/MainActivity]
                              [--all-classes] [--grep SUBSTR]
"""
import struct
import sys


def uleb128(buf, off):
    result = 0
    shift = 0
    while True:
        b = buf[off]
        off += 1
        result |= (b & 0x7F) << shift
        if not (b & 0x80):
            return result, off
        shift += 7


class Dex:
    def __init__(self, path):
        self.buf = open(path, "rb").read()
        if self.buf[:4] != b"dex\n":
            raise SystemExit("not a dex file: %s" % path)
        h = self.buf
        (self.string_ids_size, self.string_ids_off) = struct.unpack_from("<II", h, 56)
        (self.type_ids_size, self.type_ids_off) = struct.unpack_from("<II", h, 64)
        (self.proto_ids_size, self.proto_ids_off) = struct.unpack_from("<II", h, 72)
        (self.field_ids_size, self.field_ids_off) = struct.unpack_from("<II", h, 80)
        (self.method_ids_size, self.method_ids_off) = struct.unpack_from("<II", h, 88)
        (self.class_defs_size, self.class_defs_off) = struct.unpack_from("<II", h, 96)
        self._strings = None
        self._types = None

    def string(self, idx):
        if self._strings is None:
            self._strings = []
            for i in range(self.string_ids_size):
                (off,) = struct.unpack_from("<I", self.buf, self.string_ids_off + 4 * i)
                _size, off = uleb128(self.buf, off)
                end = self.buf.index(b"\x00", off)
                self._strings.append(self.buf[off:end].decode("utf-8", "replace"))
        return self._strings[idx]

    def type_str(self, idx):
        if self._types is None:
            self._types = []
            for i in range(self.type_ids_size):
                (sidx,) = struct.unpack_from("<I", self.buf, self.type_ids_off + 4 * i)
                self._types.append(self.string(sidx))
        return self._types[idx]

    def method(self, idx):
        off = self.method_ids_off + 8 * idx
        cls, proto, name = struct.unpack_from("<HHI", self.buf, off)
        return self.type_str(cls), self.string(name), proto

    def proto_str(self, idx):
        off = self.proto_ids_off + 12 * idx
        (shorty_idx,) = struct.unpack_from("<I", self.buf, off)
        (ret_idx,) = struct.unpack_from("<I", self.buf, off + 4)
        (params_off,) = struct.unpack_from("<I", self.buf, off + 8)
        params = []
        if params_off:
            (psize,) = struct.unpack_from("<I", self.buf, params_off)
            for i in range(psize):
                (tidx,) = struct.unpack_from("<H", self.buf, params_off + 4 + 2 * i)
                params.append(self.type_str(tidx))
        return "(%s)%s" % ("".join(params), self.type_str(ret_idx))

    def classes(self):
        for i in range(self.class_defs_size):
            off = self.class_defs_off + 32 * i
            cls_idx, access, _sup, _intf, _src, _ann, cdata_off, _sv = struct.unpack_from(
                "<IIIIIIII", self.buf, off)
            name = self.type_str(cls_idx)
            methods = []
            if cdata_off:
                methods = self._class_data(cdata_off)
            yield name, access, methods

    def _class_data(self, off):
        out = []
        o = off
        sf, o = uleb128(self.buf, o)
        inf, o = uleb128(self.buf, o)
        dm, o = uleb128(self.buf, o)
        vm, o = uleb128(self.buf, o)
        # fields
        idx = 0
        for _ in range(sf + inf):
            d, o = uleb128(self.buf, o)
            idx += d
            _acc, o = uleb128(self.buf, o)
        for count in (dm, vm):
            idx = 0
            for _ in range(count):
                d, o = uleb128(self.buf, o)
                idx += d
                acc, o = uleb128(self.buf, o)
                code_off, o = uleb128(self.buf, o)
                cls, name, proto = self.method(idx)
                out.append((name, self.proto_str(proto), acc, code_off))
        return out


def main(argv):
    path = None
    want_class = None
    show_all = False
    grep = None
    names_only = False
    diff_cpp = None
    diff_class = None
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--class":
            i += 1
            want_class = argv[i]
        elif a == "--all-classes":
            show_all = True
        elif a == "--names":
            names_only = True
        elif a == "--diff-cpp":
            i += 1
            diff_cpp = argv[i]
        elif a == "--diff-class":
            i += 1
            diff_class = argv[i]
        elif a == "--grep":
            i += 1
            grep = argv[i]
        elif not a.startswith("-"):
            path = a
        i += 1
    if not path:
        raise SystemExit(__doc__)
    dex = Dex(path)
    if diff_cpp:
        import re
        src = open(diff_cpp, encoding="utf-8").read()
        if not diff_class:
            raise SystemExit("--diff-cpp needs --diff-class")
        blk = re.search(r"BEGIN_NATIVE_DESCRIPTOR\(%s\)(.*?)END_NATIVE_DESCRIPTOR" % re.escape(diff_class),
                        src, re.S)
        if not blk:
            raise SystemExit("descriptor block not found: %s" % diff_class)
        port = set(re.findall(r'"([A-Za-z_$][A-Za-z0-9_$]*)"', blk.group(1)))
        for cname, access, methods in dex.classes():
            if cname != want_class:
                continue
            dexnames = set(n for n, _p, _a, _c in methods)
            missing = sorted(dexnames - port)
            extra = sorted(port - dexnames)
            print("== %s: dex=%d port=%d" % (cname, len(dexnames), len(port)))
            print("-- in DEX but NOT implemented by the port (%d):" % len(missing))
            for n in missing:
                print("   %s" % n)
            print("-- in port but not in DEX (%d):" % len(extra))
            for n in extra:
                print("   %s" % n)
        return
    for cname, access, methods in dex.classes():
        if want_class and cname != want_class:
            continue
        if not show_all and not want_class:
            continue
        if grep and grep not in cname:
            continue
        print("== class %s (access 0x%x) methods=%d" % (cname, access, len(methods)))
        for name, proto, acc, code_off in methods:
            if names_only:
                print("%s %s %s" % (cname, name, proto))
                continue
            kind = "native" if (acc & 0x100) else ("static" if (acc & 0x8) else "virtual")
            print("   %-40s %-44s %-7s code=0x%x" % (name, proto, kind, code_off))


if __name__ == "__main__":
    main(sys.argv)

#!/usr/bin/env python3
"""LYRA - compare the port's fake-JNI descriptors against the guest DEX, both ways.

The port registers a Java method as *static* only when its descriptor entry
carries JMethodID::STATIC (fake-jni.h:183-207).  The guest however looks the
method up with whatever modifier the DEX declares:

  * DEX-static, port-instance  -> the guest's GetStaticMethodID() returns null
    and the guest keeps working with a null object.
  * DEX-instance, port-static  -> the guest's GetMethodID() fails; JNIVM logs
    "Unresolved symbol, Class=..., Method=<name>" (the "Method=" prefix, i.e.
    *without* "Static", is the exact runtime signature of a failed *instance*
    lookup - see jnivm/src/jnivm/internal/method.cpp:57).

Both directions are a contract hole.  This tool reports both.

The DEX files are untrusted data: they are only read, never imported, and no
code from their directory is executed.  Run with `python -I`.

Usage:
    python -I lyra_dex_static_audit.py <classes.dex> [<classes.dex> ...] --jni <jni dir>
"""
import re
import struct
import sys
from pathlib import Path

ACC_STATIC = 0x8


def uleb128(data, pos):
    result = 0
    shift = 0
    while True:
        byte = data[pos]
        pos += 1
        result |= (byte & 0x7F) << shift
        shift += 7
        if not byte & 0x80:
            return result, pos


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
            b1 = byte & 0x0F
            b2 = data[pos]
            b3 = data[pos + 1]
            pos += 2
            out.append(chr(((b1 << 12) | ((b2 & 0x3F) << 6) | (b3 & 0x3F))))
        else:
            out.append("?")
    return "".join(out), pos


class Dex:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        (self.string_ids_size, self.string_ids_off,
         self.type_ids_size, self.type_ids_off,
         self.proto_ids_size, self.proto_ids_off,
         self.field_ids_size, self.field_ids_off,
         self.method_ids_size, self.method_ids_off,
         self.class_defs_size, self.class_defs_off) = struct.unpack_from("<IIIIIIIIIIII", self.data, 56)
        self.string_data = self.string_ids_off
        self.type_data = self.type_ids_off
        self.proto_data = self.proto_ids_off
        self.field_data = self.field_ids_off
        self.method_data = self.method_ids_off

    def string(self, idx):
        # string_ids_item is an offset to a string_data_item (uleb128 utf16_size
        # followed by the NUL-terminated MUTF-8 bytes).
        off = struct.unpack_from("<I", self.data, self.string_data + 4 * idx)[0]
        _n, pos = uleb128(self.data, off)
        return mutf8(self.data, pos)[0]

    def type_name(self, idx):
        str_idx = struct.unpack_from("<I", self.data, self.type_data + 4 * idx)[0]
        return self.string(str_idx)

    def proto(self, idx):
        # proto_id_item = { shorty_idx, return_type_idx, parameters_off }
        # parameters_off is an offset to a type_list (NOT a count).
        _shorty, ret, params_off = struct.unpack_from("<III", self.data, self.proto_data + 12 * idx)
        params = []
        if params_off:
            size = struct.unpack_from("<I", self.data, params_off)[0]
            for k in range(size):
                p = struct.unpack_from("<H", self.data, params_off + 4 + 2 * k)[0]
                params.append(self.type_name(p))
        return self.type_name(ret), params

    def method_id(self, idx):
        cls, proto, name = struct.unpack_from("<HHI", self.data, self.method_data + 8 * idx)
        return self.type_name(cls), self.string(name), proto

    @staticmethod
    def signature(ret, params):
        """Build a JNI method descriptor out of a proto_id."""
        return "(" + "".join(params) + ")" + ret

    def field_id(self, idx):
        cls, type_idx, name_idx = struct.unpack_from("<HHI", self.data, self.field_data + 8 * idx)
        return self.type_name(cls), self.type_name(type_idx), self.string(name_idx)

    def fields_of(self, class_data_off):
        """Returns [(name, type, access_flags, is_static)] for one class."""
        if not class_data_off:
            return []
        pos = class_data_off
        static_fields, pos = uleb128(self.data, pos)
        instance_fields, pos = uleb128(self.data, pos)
        _direct_methods, pos = uleb128(self.data, pos)
        _virtual_methods, pos = uleb128(self.data, pos)
        out = []
        for count, is_static in ((static_fields, True), (instance_fields, False)):
            idx = 0
            for _ in range(count):
                diff, pos = uleb128(self.data, pos)
                flags, pos = uleb128(self.data, pos)
                idx += diff
                _cls, ftype, fname = self.field_id(idx)
                out.append((fname, ftype, flags, is_static))
        return out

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
            _d, pos = uleb128(self.data, pos)
            _f, pos = uleb128(self.data, pos)
        for _ in range(instance_fields):
            _d, pos = uleb128(self.data, pos)
            _f, pos = uleb128(self.data, pos)
        out = []
        for count in (direct_methods, virtual_methods):
            idx = 0
            for _ in range(count):
                diff, pos = uleb128(self.data, pos)
                flags, pos = uleb128(self.data, pos)
                _code, pos = uleb128(self.data, pos)
                idx += diff
                cls, name, proto = self.method_id(idx)
                ret, params = self.proto(proto)
                out.append((name, self.signature(ret, params), flags, cls))
        return out


def main():
    args = sys.argv[1:]
    dex_paths = []
    jni_dir = None
    dump_fields = None
    dump_class = None
    i = 0
    while i < len(args):
        if args[i] == "--jni":
            jni_dir = Path(args[i + 1])
            i += 2
            continue
        if args[i] == "--fields":
            dump_fields = args[i + 1]
            i += 2
            continue
        if args[i] == "--class":
            dump_class = args[i + 1]
            i += 2
            continue
        dex_paths.append(args[i])
        i += 1

    # --class <class descriptor>: dump one class's methods *and* fields with the
    # exact JNI descriptors, so a stub can be written to match the DEX byte for
    # byte instead of guessing.
    if dump_class:
        for p in dex_paths:
            d = Dex(p)
            for name, access, class_data_off in d.classes():
                if name != dump_class:
                    continue
                print(f"== {name}  ({p})")
                for fname, ftype, flags, is_static in d.fields_of(class_data_off):
                    print(f"   F {fname:<30} {ftype:<34} {'static' if is_static else 'instance'}")
                for mname, mdesc, mflags, mcls in d.methods_of(class_data_off):
                    kind = "static " if (mflags & ACC_STATIC) else "instance"
                    native = " native" if (mflags & 0x100) else ""
                    print(f"   M {mname:<30} {mdesc:<40} {kind}{native}")
        return

    # --fields <class descriptor>: dump one class's fields (name, type, static?)
    if dump_fields:
        for p in dex_paths:
            d = Dex(p)
            for name, access, class_data_off in d.classes():
                if name != dump_fields:
                    continue
                print(f"== {name}  fields ({p})")
                for fname, ftype, flags, is_static in d.fields_of(class_data_off):
                    print(f"   {fname:<32} {ftype:<28} {'static' if is_static else 'instance'}")
        return

    jni_dir = jni_dir.resolve()

    # 1. DEX: (class descriptor, method name) -> flags
    dex_methods = {}
    for p in dex_paths:
        d = Dex(p)
        for name, access, class_data_off in d.classes():
            for mname, mdesc, mflags, mcls in d.methods_of(class_data_off):
                dex_methods[(name, mname)] = mflags
    print(f"DEX methods indexed: {len(dex_methods)}")

    # 2. C++ class -> Java class name (DEFINE_CLASS_NAME)
    #    The base class may be indirect (MainActivity -> JGameActivity ->
    #    GameActivity -> ... -> JObject), so accept any base class here.
    cpp_to_java = {}
    for header in jni_dir.glob("*.h"):
        text = header.read_text(encoding="utf-8", errors="replace")
        current = None
        for line in text.splitlines():
            m = re.match(r"^\s*class\s+(\w+)\s*:\s*public\s+[\w:]+", line)
            if m:
                current = m.group(1)
                continue
            m = re.search(r'DEFINE_CLASS_NAME\("([^"]+)"', line)
            if m and current:
                cpp_to_java[current] = "L" + m.group(1).replace(".", "/") + ";"
                current = None
    print(f"C++ classes with a Java name: {len(cpp_to_java)}")

    # 3. descriptor entries
    desc = jni_dir / "jni_descriptors.cpp"
    entry_re = re.compile(r"Function<&\s*(\w+)::(\w+)\s*>\s*\{\}")
    dex_static_missing = []     # DEX says static, port registers instance
    port_static_wrong = []      # DEX says instance, port registers static
    total = 0
    checked = 0
    for lineno, line in enumerate(desc.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        m = entry_re.search(line)
        if not m:
            continue
        cpp_cls, cpp_name = m.group(1), m.group(2)
        jm = re.search(r'"([^"]+)"', line)
        if not jm:
            continue
        java_name = jm.group(1)
        has_static = "STATIC" in line
        java_cls = cpp_to_java.get(cpp_cls)
        if not java_cls:
            continue
        total += 1
        flags = dex_methods.get((java_cls, java_name))
        if flags is None:
            continue
        checked += 1
        dex_static = bool(flags & ACC_STATIC)
        if dex_static and not has_static:
            dex_static_missing.append((java_cls, cpp_cls, java_name, lineno))
        elif not dex_static and has_static:
            port_static_wrong.append((java_cls, cpp_cls, java_name, lineno))

    print(f"descriptor entries cross-checked: {total}  (found in DEX: {checked})")
    print()
    print(f"[A] DEX-static but registered as instance in the port : {len(dex_static_missing)}")
    for java_cls, cpp_cls, java_name, lineno in dex_static_missing:
        print(f"    {java_cls:<55} {java_name:<30} ({cpp_cls}, jni_descriptors.cpp:{lineno})")
    print()
    print(f"[B] DEX-instance but registered as static in the port  : {len(port_static_wrong)}")
    for java_cls, cpp_cls, java_name, lineno in port_static_wrong:
        print(f"    {java_cls:<55} {java_name:<30} ({cpp_cls}, jni_descriptors.cpp:{lineno})")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Find JNI contract holes: Java methods the guest calls that the port lacks.

Method
------
1.  The guest's native code reaches Java through string-named calls; the
    method names it uses appear as ASCII strings in libminecraftpe.so.
2.  The APK's DEX is the ground truth for those classes: it lists every
    method with its access flags (native = Java->native, otherwise
    Java method the guest's native code may call).
3.  The port re-implements the Java side in C++ (jni_descriptors.cpp) and
    binds the Java->native side to the guest's exported symbols
    (jni_support.cpp).

The intersection of (1) and (2), minus (3), is the set of calls the guest
makes that the port cannot satisfy.

Usage:
    python -I jni-holes.py --dex <classes*.dex> --guest <libminecraftpe.so>
                            --descriptors <jni_descriptors.cpp>
                            --support <jni_support.cpp>
                            [--class-prefix com/mojang/minecraftpe/]
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dex_methods_lib import Dex  # noqa: E402

STR_RE = re.compile(rb"[ -~]{4,}")


def guest_strings(path):
    out = set()
    tail = b""
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1 << 24)
            if not chunk:
                break
            buf = tail + chunk
            for m in STR_RE.finditer(buf):
                out.add(m.group().decode("ascii", "replace"))
            tail = buf[-32:]
    return out


def port_implemented(descriptors_cpp, support_cpp):
    """All method names the port implements or binds."""
    src = open(descriptors_cpp, encoding="utf-8").read()
    impl = set()
    per_class = {}
    for m in re.finditer(r"BEGIN_NATIVE_DESCRIPTOR\((\w+)\)(.*?)END_NATIVE_DESCRIPTOR", src, re.S):
        names = set(re.findall(r'"([A-Za-z_$][A-Za-z0-9_$]*)"', m.group(2)))
        per_class[m.group(1)] = names
        impl |= names
    if support_cpp and os.path.exists(support_cpp):
        s = open(support_cpp, encoding="utf-8").read()
        for m in re.finditer(r"registerNatives\(\s*(\w+)::getDescriptor\(\)\s*,\s*\{(.*?)\}\s*,", s, re.S):
            names = set(re.findall(r'"([A-Za-z_$][A-Za-z0-9_$]*)"', m.group(2)))
            per_class.setdefault("natives:" + m.group(1), set())
            per_class["natives:" + m.group(1)] |= names
            impl |= names
    return impl, per_class


def out(line):
    """Print safely on a CP932 console."""
    print(line.encode("ascii", "backslashreplace").decode("ascii"))


def main(argv):
    dex_paths = []
    guest = desc = sup = None
    prefix = None
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--dex":
            i += 1
            dex_paths.append(argv[i])
        elif a == "--guest":
            i += 1
            guest = argv[i]
        elif a == "--descriptors":
            i += 1
            desc = argv[i]
        elif a == "--support":
            i += 1
            sup = argv[i]
        elif a == "--class-prefix":
            i += 1
            prefix = argv[i]
        i += 1
    if not (dex_paths and guest and desc):
        raise SystemExit(__doc__)

    impl, per_class = port_implemented(desc, sup)
    strings = guest_strings(guest)

    def called(name):
        if name in ("<init>", "<clinit>"):
            return False
        if len(name) < 4 or not (name[0].isalpha() or name[0] == "_"):
            return False
        return name in strings

    rows = []
    seen = set()
    for dex_path in dex_paths:
        dex = Dex(dex_path)
        for cname, access, methods in dex.classes():
            if prefix and not cname.startswith(prefix):
                continue
            for name, proto, acc, code_off in methods:
                is_native = bool(acc & 0x100)
                if not called(name):
                    continue
                key = (cname, name, proto)
                if key in seen:
                    continue
                seen.add(key)
                rows.append((cname, name, proto, is_native, name in impl))

    holes = [r for r in rows if not r[4]]
    g2j = [r for r in holes if not r[3]]
    j2n = [r for r in holes if r[3]]
    out("guest strings: %d" % len(strings))
    out("port implemented/bound names: %d" % len(impl))
    out("DEX methods whose name appears in the guest binary: %d" % len(rows))
    out("== guest->java holes (port has no implementation): %d" % len(g2j))
    for cname, name, proto, is_native, _ in g2j:
        out("   %-52s %-34s %s" % (cname, name, proto))
    out("== java->native not bound by the port: %d" % len(j2n))
    for cname, name, proto, is_native, _ in j2n:
        out("   %-52s %-34s %s" % (cname, name, proto))
    out("== covered: %d" % (len(rows) - len(holes)))


if __name__ == "__main__":
    main(sys.argv)

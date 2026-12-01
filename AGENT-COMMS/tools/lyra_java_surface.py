#!/usr/bin/env python3
"""LYRA - the guest's Java class surface vs the port's fake-JNI registrations.

The guest carries an Android Games SDK DEX (its type-descriptor string table is
visible in .rodata).  Every L<class>; descriptor in that table is a class the
guest's AGS runtime expects the JVM to know about.  This compares that set with
the classes the port actually registers in fake-jni, so the gap is a table
rather than a guess.
"""
import os, re, sys

def guest_descriptors(path):
    data = open(path, "rb").read()
    out = set()
    for m in re.finditer(rb"L[A-Za-z0-9_/$]+;", data):
        try:
            out.add(m.group().decode("ascii")[1:-1])
        except UnicodeDecodeError:
            pass
    return out

def port_classes(root):
    out = set()
    for dp, _, fs in os.walk(root):
        for f in fs:
            if not f.endswith((".cpp", ".h", ".hpp")):
                continue
            try:
                s = open(os.path.join(dp, f), encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            for m in re.finditer(r'DEFINE_CLASS_NAME\(\s*"([^"]+)"', s):
                out.add(m.group(1))
    return out

def main(argv):
    guest, portdir = argv[1], argv[2]
    gd = guest_descriptors(guest)
    pc = port_classes(portdir)
    # keep only the app-relevant namespaces
    keep = re.compile(r"^(com/google/androidgamesdk|androidx|android/(view|os|content|app|hardware|display|util)|java/lang|java/util|java/nio)/")
    interesting = sorted(d for d in gd if keep.match(d))
    missing = [d for d in interesting if d not in pc]
    print("port registers %d fake classes" % len(pc))
    print("guest carries %d app-relevant type descriptors" % len(interesting))
    print("")
    print("=== MISSING from the port (%d) ===" % len(missing))
    for d in missing:
        print("   ", d)
    print("")
    print("=== present (%d) ===" % len([d for d in interesting if d in pc]))
    for d in sorted(d for d in interesting if d in pc):
        print("   ", d)
    return 0

sys.exit(main(sys.argv))

#!/usr/bin/env python3
"""LYRA - the guest's Java class surface vs the port's fake-JNI registrations.

The guest carries an Android Games SDK DEX.  Two independent signals describe
the classes it expects the JVM to know about:

  1. DEX type descriptors   "Lcom/google/androidgamesdk/SwappyDisplayManager;"
  2. FindClass-style names  "dalvik/system/InMemoryDexClassLoader"

The port implements its Java surface with DEFINE_CLASS_NAME() registrations, so
comparing both signals against those registrations turns "the guest asked for a
class we do not have" from a guess into a table.

Usage:
    python -I lyra_java_surface.py <guest .so> <port src dir> [<port src dir> ...]

Pass every source root that can hold a DEFINE_CLASS_NAME() registration, e.g.
both emulator-dev/mcpelauncher-client/src and emulator-dev/jnivm/src.  jnivm
itself registers the java/lang core classes, and omitting it produces false
"missing" entries for java/lang/Object, java/lang/String, java/lang/Class, ...
The examples/ and tests/ trees of jnivm are skipped: they register test-only
classes and would produce false "present" entries.
"""
import os, re, sys

# jnivm's own built-in classes (internal/codegen/class.cpp blacklist).
JNIVM_BUILTIN = {
    "java/lang/Object", "java/lang/String", "java/lang/Class", "java/nio/ByteBuffer",
    "java/lang/Throwable", "java/lang/reflect/Method", "java/lang/reflect/Field",
    "java/lang/ref/WeakReference", "internal/lang/Global",
}

KEEP = re.compile(
    r"^(com/google/androidgamesdk|androidx|android/(view|os|content|app|hardware|display|util|webkit|net|provider|graphics|animation|appwidget)|"
    r"dalvik/|java/lang|java/util|java/nio|java/net|java/io|java/security|javax/net)/")

SLASH_NAME = re.compile(rb"(?<![A-Za-z0-9_$])([a-z][a-zA-Z0-9_$]*(?:/[a-zA-Z0-9_$]+)+)(?![A-Za-z0-9_$/;])")


def guest_descriptors(path):
    """Lcom/foo/Bar; type descriptors."""
    data = open(path, "rb").read()
    out = set()
    for m in re.finditer(rb"L[A-Za-z0-9_/$]+;", data):
        try:
            out.add(m.group().decode("ascii")[1:-1])
        except UnicodeDecodeError:
            pass
    return out


def guest_findclass_names(path):
    """com/foo/Bar slash names, as passed to JNI FindClass."""
    data = open(path, "rb").read()
    out = set()
    for m in SLASH_NAME.finditer(data):
        try:
            out.add(m.group(1).decode("ascii"))
        except UnicodeDecodeError:
            pass
    return out


def port_classes(roots):
    out = set()
    if isinstance(roots, str):
        roots = [roots]
    for root in roots:
        for dp, dirs, fs in os.walk(root):
            dirs[:] = [d for d in dirs if d not in ("examples", "tests", "third_party", ".git")]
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


def report(title, wanted, pc):
    interesting = sorted(d for d in wanted if KEEP.match(d) and d not in JNIVM_BUILTIN)
    missing = [d for d in interesting if d not in pc]
    print("=== %s: %d relevant, %d missing ===" % (title, len(interesting), len(missing)))
    for d in missing:
        print("   ", d)
    print()
    return missing


def main(argv):
    guest = argv[1]
    portdirs = argv[2:]
    pc = port_classes(portdirs)
    print("port registers %d fake classes" % len(pc))
    print()
    miss_desc = report("DEX type descriptors (L...;)", guest_descriptors(guest), pc)
    miss_find = report("FindClass names (a/b/C)", guest_findclass_names(guest), pc)
    print("=== summary ===")
    print("missing descriptors: %d   missing FindClass names: %d" % (len(miss_desc), len(miss_find)))
    return 0


sys.exit(main(sys.argv))

"""Count occurrences of Java-ish strings inside the guest binary.

*** WARNING: THIS TOOL MATCHES SUBSTRINGS AND WILL PRODUCE FALSE POSITIVES. ***
In `libminecraftpe.so` a substring hit for `getResources` is the mangled
C++ symbol `ResourcePackLoader::getResourcesOfGroup(...)`, and `getLocales`
is part of `GameActivity_getLocalesCount`.  Both look like JNI method
names and neither is one.  Use this tool only to find *where* to look;
use `guest_jni_surface.py` (exact, NUL-delimited) for any claim about
what the guest actually calls.

Usage: python -I guest_java_strings.py <path-to-libminecraftpe.so> [needle ...]

Each needle is reported with its byte count and the first few offsets, so
we can tell "the guest never mentions this name" (0) from "the guest
mentions it" (>0) without guessing.
"""
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

blob = open(sys.argv[1], "rb").read()
print("file size = 0x%x (%d bytes)" % (len(blob), len(blob)))

for needle in sys.argv[2:]:
    nb = needle.encode("utf-8", "replace")
    offs = []
    start = 0
    while True:
        i = blob.find(nb, start)
        if i < 0:
            break
        offs.append(i)
        start = i + 1
        if len(offs) >= 12:
            break
    print("%-46s count>=%d%s" % (
        needle, len(offs),
        "" if len(offs) < 12 else " (capped)"))
    for o in offs[:6]:
        print("      0x%08x" % o)

"""Exact (NUL-delimited) string search + JNI class-surface enumeration.

Usage:
    python -I guest_jni_surface.py <lib> exact <needle> [...]
    python -I guest_jni_surface.py <lib> prefix <prefix> [...]
    python -I guest_jni_surface.py <lib> methods <prefix> [...]

"exact"  = whole NUL-terminated string equals the needle.
"prefix" = every whole NUL-terminated string starting with the prefix.
"methods"= every whole NUL-terminated string that looks like a bare JNI
           method name (no '/' and no '.') that starts with the prefix.
"""
import sys

try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except Exception:
    pass

blob = open(sys.argv[1], "rb").read()
mode = sys.argv[2]
args = sys.argv[3:]


def strings():
    """Yield (offset, text) for every NUL-terminated ASCII string."""
    start = None
    for i, b in enumerate(blob):
        if b == 0:
            if start is not None and i - start >= 3:
                yield start, blob[start:i].decode("ascii", "replace")
            start = None
        elif 32 <= b < 127:
            if start is None:
                start = i
        else:
            start = None
    if start is not None and len(blob) - start >= 3:
        yield start, blob[start:].decode("ascii", "replace")


if mode == "exact":
    table = {}
    for off, s in strings():
        table.setdefault(s, []).append(off)
    for needle in args:
        hits = table.get(needle, [])
        print("%-46s %s" % (needle, ("MISS" if not hits
                                     else "%d hit(s) %s" % (len(hits),
                                        ", ".join("0x%08x" % o for o in hits[:8])))))
elif mode == "prefix":
    for pref in args:
        hits = [(o, s) for o, s in strings() if s.startswith(pref)]
        print("=== prefix %r : %d whole strings ===" % (pref, len(hits)))
        for o, s in hits:
            print("   0x%08x  %s" % (o, s))
elif mode == "contains":
    for frag in args:
        hits = [(o, s) for o, s in strings() if frag in s]
        print("=== whole strings containing %r : %d ===" % (frag, len(hits)))
        for o, s in hits:
            print("   0x%08x  %s" % (o, s))
elif mode == "methods":
    for pref in args:
        hits = [(o, s) for o, s in strings()
                if s.startswith(pref) and "/" not in s and "." not in s
                and " " not in s]
        print("=== bare method names starting with %r : %d ===" % (pref, len(hits)))
        for o, s in hits:
            print("   0x%08x  %s" % (o, s))

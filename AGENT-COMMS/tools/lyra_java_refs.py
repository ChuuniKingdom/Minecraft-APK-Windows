"""Extract Java class names that a native library references (JNI FindClass/GetMethodID style).

Android games keep their JNI class names as plain ASCII strings inside the .so.
Listing them shows exactly which Java classes the *native* code expects to exist at
runtime - which is the set that a fake-JNI port must provide.

The port never executes DEX bytecode, so only classes referenced from native code
can matter at runtime.  Classes that only the DEX references are irrelevant unless
the port itself calls them.

Usage:
    python -I lyra_java_refs.py <file.so> [<file.so> ...] [--prefix com/xbox]
"""

import re
import sys

# A JNI class name looks like "com/xbox/httpclient/HttpClientRequest" or
# "java/net/URL".  Require a lowercase first segment (package) and at least one
# separator; also keep simple inner-class forms ("a/b/C$D").
CLASS_RE = re.compile(rb"^[a-z][a-zA-Z0-9_$]*(?:/[a-zA-Z0-9_$]+)+$")
PRINTABLE = re.compile(rb"[\x20-\x7e]{4,}")


def scan(path):
    found = {}
    with open(path, "rb") as f:
        data = f.read()
    for match in PRINTABLE.finditer(data):
        token = match.group(0)
        if CLASS_RE.match(token):
            found.setdefault(token.decode("ascii"), 0)
            found[token.decode("ascii")] += 1
    return found


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    prefix = None
    for a in sys.argv[1:]:
        if a.startswith("--prefix"):
            prefix = a.split("=", 1)[1] if "=" in a else None
    if not args:
        sys.stderr.write(__doc__)
        return 2
    merged = {}
    for path in args:
        for name, count in scan(path).items():
            merged[name] = merged.get(name, 0) + count
    for name in sorted(merged):
        if prefix and not name.startswith(prefix):
            continue
        print("%-60s %d" % (name, merged[name]))
    print("# total unique: %d" % len(merged))
    return 0


if __name__ == "__main__":
    sys.exit(main())

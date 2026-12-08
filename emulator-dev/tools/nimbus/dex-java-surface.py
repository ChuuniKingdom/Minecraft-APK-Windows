# NIMBUS - enumerate the Java surface the guest needs from the port.
#
# Why (issue #16, the 39% stall): the port registers 99 Java classes and none
# of them is in java/net/* or javax/net/*, while the guest dex references
# HttpURLConnection / HttpsURLConnection / okhttp.  This script lists the
# exact type descriptors the guest dex mentions, so the JNI lane gets a
# concrete "classes you must provide" list instead of a vague gap.
#
# Usage: python -I nimbus-dex-java-surface.py <classes.dex> [classes2.dex ...]
#
# The dex files are untrusted guest data: they are only read as bytes here,
# never imported, and this script lives outside the guest data directory.

import re
import sys
from collections import Counter

TYPE_RE = re.compile(rb"L(?:java|javax)/net/[A-Za-z0-9_$/]+;")
OKHTTP_RE = re.compile(rb"Lokhttp3/[A-Za-z0-9_$/]+;")
MOJANG_RE = re.compile(rb"Lcom/mojang/[A-Za-z0-9_$/]+;")

# guest-side classes that plausibly drive a content download
MOJANG_KEYS = (b"ResourcePack", b"Download", b"Http", b"HTTP", b"Market",
               b"Store", b"Pack", b"Server")


def main():
    paths = sys.argv[1:]
    if not paths:
        print("usage: nimbus-dex-java-surface.py <classes.dex> [...]")
        return 2

    counts = Counter()
    total = 0
    for path in paths:
        try:
            with open(path, "rb") as handle:
                data = handle.read()
        except OSError as exc:
            print("SKIP %s (%s)" % (path, exc))
            continue
        total += len(data)
        for regex, bucket in ((TYPE_RE, "java"), (OKHTTP_RE, "okhttp"),
                              (MOJANG_RE, "mojang")):
            for match in regex.finditer(data):
                counts[(bucket, match.group().decode("ascii", "replace"))] += 1

    print("scanned %d files, %d bytes" % (len(paths), total))
    print("")

    for bucket in ("java", "okhttp"):
        rows = sorted((name, n) for (b, name), n in counts.items() if b == bucket)
        print("== %s/* descriptors: %d distinct ==" % (bucket, len(rows)))
        for name, n in rows:
            print("  %-70s %d" % (name, n))
        print("")

    print("== com/mojang/* descriptors mentioning download/pack/http ==")
    rows = sorted((name, n) for (b, name), n in counts.items()
                  if b == "mojang" and any(k in name.encode("ascii", "replace")
                                          for k in MOJANG_KEYS))
    for name, n in rows:
        print("  %-70s %d" % (name, n))
    print("")
    print("total com/mojang/* distinct: %d" %
          len([1 for (b, _) in counts if b == "mojang"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

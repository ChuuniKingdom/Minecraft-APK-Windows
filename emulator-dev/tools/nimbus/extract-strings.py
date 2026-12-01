# NIMBUS - extract printable URL-like strings from guest binaries.
#
# Purpose: find out what the guest tries to fetch during the
# "Downloading resources" phase (39% stall, issue #16).
#
# Usage: python -I nimbus-extract-strings.py <file> [file ...]
#        [--grep SUBSTR]   (case-insensitive substring filter on the hit)

import re
import sys

URL_RE = re.compile(rb"https?://[A-Za-z0-9._~:/?#\[\]@!$&'()*+,;=%-]{6,200}")
ASCII_RE = re.compile(rb"[ -~]{6,160}")


def main():
    args = sys.argv[1:]
    needle = None
    if "--grep" in args:
        i = args.index("--grep")
        needle = args[i + 1].lower()
        args = args[:i] + args[i + 2:]

    seen = set()
    for path in args:
        try:
            with open(path, "rb") as f:
                data = f.read()
        except OSError as e:
            print("SKIP %s (%s)" % (path, e))
            continue
        hits = set()
        for m in URL_RE.finditer(data):
            hits.add(m.group().decode("ascii", "replace"))
        for m in ASCII_RE.finditer(data):
            s = m.group().decode("ascii", "replace")
            low = s.lower()
            if any(k in low for k in ("resourcepack", "resource_pack", ".mcpack",
                                      "downloadmanifest", "download_manifest",
                                      "version_manifest", "versionmanifest")):
                hits.add(s)
        for h in sorted(hits):
            low = h.lower()
            if needle and needle not in low:
                continue
            if h in seen:
                continue
            seen.add(h)
            print(h)
    return 0


if __name__ == "__main__":
    sys.exit(main())

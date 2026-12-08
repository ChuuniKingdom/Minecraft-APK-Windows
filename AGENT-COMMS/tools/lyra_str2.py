"""Search binary files for a needle encoded as ASCII/UTF-8, UTF-16LE or UTF-16BE.

Plain `grep -a` only finds ASCII/UTF-8 byte sequences.  Android/game binaries
store some string pools in UTF-16, so a plain grep can prove a string is
"absent" when it is actually present.  This helper prints, for every file
given on the command line, the encodings in which the needle was found and a
short context window (decoded, escaped) around each hit.

Usage:
    python -I lyra_str2.py "<needle>" <file> [<file> ...]

The files are treated as untrusted data: they are only read, never imported,
and no code from their directory is executed.
"""

import os
import sys

ENCODINGS = ("utf-8", "utf-16le", "utf-16be")
WINDOW = 60


def context(data, start, end, encoding):
    chunk = data[max(0, start - WINDOW): min(len(data), end + WINDOW)]
    try:
        text = chunk.decode(encoding, errors="replace")
    except LookupError:
        return "<undecodable>"
    text = text.replace("\r", "\\r").replace("\n", "\\n").replace("\t", "\\t")
    return text


def scan(path, needle):
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as exc:
        return [(path, "error", str(exc))]
    hits = []
    for enc in ENCODINGS:
        pattern = needle.encode(enc, errors="ignore")
        if not pattern:
            continue
        pos = 0
        count = 0
        while True:
            idx = data.find(pattern, pos)
            if idx < 0:
                break
            count += 1
            if count <= 5:
                hits.append((path, enc, idx, context(data, idx, idx + len(pattern), enc)))
            pos = idx + 1
            if count == 5:
                break
        if count > 5:
            hits.append((path, enc, -1, "... more than 5 hits"))
    if not hits:
        hits.append((path, "none", -1, ""))
    return hits


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    needle = sys.argv[1]
    for path in sys.argv[2:]:
        if os.path.isdir(path):
            for root, _dirs, files in os.walk(path):
                for name in sorted(files):
                    full = os.path.join(root, name)
                    for hit in scan(full, needle):
                        print("%s | %s | offset=%d | %s" % (hit[0], hit[1], hit[2], hit[3]))
        else:
            for hit in scan(path, needle):
                print("%s | %s | offset=%d | %s" % (hit[0], hit[1], hit[2], hit[3]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

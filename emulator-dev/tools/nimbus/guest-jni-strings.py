# NIMBUS - extract the JNI lookup contract of a guest .so (strings + offsets).
#
# Purpose: the guest's libHttpClient.Android.so is the authority on what the
# guest asks the JNI layer for.  The port's fake classes are the answer side.
# Printing every NUL-terminated ASCII string with its file offset lets us
# reconstruct the *order* of the lookups (rodata is usually laid out in the
# order the code references it) and the exact JNI signatures.
#
# Usage: python -I guest-jni-strings.py <file.so> [--grep SUBSTR]
#
# The input file is untrusted data: this script only reads bytes and prints
# them, and it is run with -I so no local module can shadow its imports.

import re
import sys

ASCII_RUN = re.compile(rb"[ -~]{2,200}")


def main():
    args = sys.argv[1:]
    needle = ""
    if "--grep" in args:
        i = args.index("--grep")
        needle = args[i + 1]
        args = args[:i] + args[i + 2:]

    for path in args:
        with open(path, "rb") as handle:
            data = handle.read()
        print("### %s (%d bytes)" % (path, len(data)))
        for match in ASCII_RUN.finditer(data):
            text = match.group().decode("ascii", "replace")
            if needle and needle not in text:
                continue
            print("%08x  %s" % (match.start(), text))


if __name__ == "__main__":
    main()

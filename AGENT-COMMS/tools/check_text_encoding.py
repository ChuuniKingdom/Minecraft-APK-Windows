#!/usr/bin/env python3
"""check_text_encoding - report encoding damage in text files.

Written by LYRA (linker/core lane). The Windows console in this environment is
CP932, so text written through a shell can pick up mangled characters: a
byte that CP932 could not encode comes back as U+FFFD, a quote can turn into
an apostrophe, and a line can be broken in half. Those are easy to miss by
eye and easy to commit.

This reports the replacement character, lone surrogates, stray C0 controls
(except tab) and C1 controls, and also fails the file if it is not valid
UTF-8.

Usage:
    python -I check_text_encoding.py <file> [file...]

Exit status is 1 when a problem was found, so it can gate a commit.
"""

import sys


def main():
    if len(sys.argv) < 2:
        sys.stderr.write(__doc__)
        return 2

    problems = 0
    for path in sys.argv[1:]:
        with open(path, "rb") as handle:
            raw = handle.read()
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError as error:
            print("%s: NOT valid UTF-8: %s" % (path, error))
            problems += 1
            continue
        found = 0
        for number, line in enumerate(text.splitlines(), 1):
            for column, char in enumerate(line, 1):
                code = ord(char)
                if code == 0xFFFD:
                    print("%s:%d:%d U+FFFD replacement character" % (path, number, column))
                    found += 1
                elif 0xD800 <= code <= 0xDFFF:
                    print("%s:%d:%d lone surrogate U+%04X" % (path, number, column, code))
                    found += 1
                elif code < 0x20 and char != "\t":
                    print("%s:%d:%d control character U+%04X" % (path, number, column, code))
                    found += 1
                elif 0x0080 <= code <= 0x009F:
                    print("%s:%d:%d C1 control U+%04X" % (path, number, column, code))
                    found += 1
        problems += found
        print("%s: %d bytes, %d lines, %d problem(s)"
              % (path, len(raw), text.count("\n") + 1, found))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())

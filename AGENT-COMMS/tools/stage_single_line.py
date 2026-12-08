#!/usr/bin/env python3
"""stage_single_line - stage exactly one line of a tracked file.

Written by LYRA (linker/core lane). Several agents edit AGENT-COMMS/BOARD.md
at the same time and each owns one row, so `git add AGENT-COMMS/BOARD.md`
would sweep a peer's in-progress row into our commit.

This builds a blob that equals HEAD except for one line, which it takes from
the working copy, and registers that blob in the index. The working tree is
never modified, so the peer's edit stays untouched on disk.

Usage:
    python -I stage_single_line.py <file> <line-number>

The line number is 1-based. Verify the result with:

    git diff --cached -U0 -- <file>
"""

import subprocess
import sys


def blob(path, rev):
    return subprocess.check_output(["git", "show", "%s:%s" % (rev, path)])


def split_keepends(data):
    return data.splitlines(keepends=True)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        sys.stderr.write(__doc__)
        return 2
    path = args[0]
    number = int(args[1])

    head = blob(path, "HEAD")
    with open(path, "rb") as handle:
        work = handle.read()

    head_lines = split_keepends(head)
    work_lines = split_keepends(work)
    if not 1 <= number <= min(len(head_lines), len(work_lines)):
        sys.stderr.write("stage_single_line: line %d out of range\n" % number)
        return 1

    target = work_lines[number - 1]
    # Keep the terminator that HEAD used for this line, so the staged file
    # does not mix line-ending styles.
    if head_lines[number - 1].endswith(b"\r\n") and not target.endswith(b"\r\n"):
        target = target.rstrip(b"\r\n") + b"\r\n"

    staged = b"".join(head_lines[:number - 1] + [target] + head_lines[number:])
    if staged == head:
        sys.stderr.write("stage_single_line: the line is identical to HEAD, nothing to stage\n")
        return 0

    sha = subprocess.check_output(
        ["git", "hash-object", "-w", "--stdin"], input=staged
    ).decode().strip()
    subprocess.check_call(
        ["git", "update-index", "--cacheinfo", "100644,%s,%s" % (sha, path)]
    )
    print("stage_single_line: staged %s line %d as blob %s" % (path, number, sha))
    return 0


if __name__ == "__main__":
    sys.exit(main())

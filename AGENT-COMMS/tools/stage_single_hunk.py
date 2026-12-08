#!/usr/bin/env python3
"""stage_single_hunk - stage exactly one diff hunk of a tracked file.

Written by LYRA (linker/core lane). Several agents edit the same source file
at the same time and each owns a different region, so `git add <file>` would
sweep a peer's in-progress hunk into our commit.

This builds a blob that equals HEAD with *one* hunk of the working copy's diff
applied to it, and registers that blob in the index. The working tree is never
modified, so the peer's edit stays untouched on disk.

Usage:
    python -I stage_single_hunk.py <file> <old-start-line>

<old-start-line> is the line number of the hunk's first line in HEAD, i.e. the
number the unified diff prints after the '@@ -'. Verify the result with:

    git diff --cached -U0 -- <file>
"""

import re
import subprocess
import sys


def blob(path, rev):
    return subprocess.check_output(["git", "show", "%s:%s" % (rev, path)])


def parse_hunks(diff_text):
    """Return [(old_start, old_lines, new_lines), ...] for every hunk."""
    hunks = []
    current = None
    for line in diff_text.splitlines():
        if line.startswith("@@"):
            match = re.match(r"@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@", line)
            if match is None:
                raise SystemExit("stage_single_hunk: cannot parse %r" % line)
            current = [int(match.group(1)), [], []]
            hunks.append(current)
            continue
        if current is None:
            continue
        if line.startswith("+"):
            current[2].append(line[1:])
        elif line.startswith("-"):
            current[1].append(line[1:])
        elif line.startswith(" ") or line == "":
            current[1].append(line[1:])
            current[2].append(line[1:])
        elif line.startswith("\\"):
            continue
        else:
            current = None
    return hunks


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 2:
        sys.stderr.write(__doc__)
        return 2
    path = args[0]
    wanted = int(args[1])

    head = blob(path, "HEAD")
    diff = subprocess.check_output(
        ["git", "diff", "-U3", "--", path], stderr=subprocess.DEVNULL
    ).decode("utf-8", "replace")

    hunks = parse_hunks(diff)
    matches = [h for h in hunks if h[0] == wanted]
    if not matches:
        available = ", ".join(str(h[0]) for h in hunks)
        sys.stderr.write(
            "stage_single_hunk: no hunk starting at line %d in %s (have: %s)\n"
            % (wanted, path, available or "none")
        )
        return 1
    if len(matches) > 1:
        sys.stderr.write("stage_single_hunk: more than one hunk at line %d\n" % wanted)
        return 1

    _, old_lines, new_lines = matches[0]
    old_text = "\n".join(old_lines)
    new_text = "\n".join(new_lines)

    head_text = head.decode("utf-8")
    count = head_text.count(old_text)
    if count != 1:
        sys.stderr.write(
            "stage_single_hunk: the hunk's context matches %d times in HEAD\n" % count
        )
        return 1

    staged = head_text.replace(old_text, new_text, 1).encode("utf-8")
    if staged == head:
        sys.stderr.write("stage_single_hunk: the hunk is identical to HEAD\n")
        return 0

    sha = subprocess.check_output(
        ["git", "hash-object", "-w", "--stdin"], input=staged
    ).decode().strip()
    subprocess.check_call(
        ["git", "update-index", "--cacheinfo", "100644,%s,%s" % (sha, path)]
    )
    print(
        "stage_single_hunk: staged %s hunk at line %d as blob %s"
        % (path, wanted, sha)
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

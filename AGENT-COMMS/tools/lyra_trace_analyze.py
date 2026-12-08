"""LYRA - analyse a JNI_TRACE acceptance run.

The JNI_TRACE build of jnivm logs, for every guest method lookup / call:

    [JNIVM]: Found symbol, Class=`X', ...Method=`Y', Signature=`Z'
    [JNIVM]: Constructed Unresolved symbol, Class=`X', ...
    [JNIVM]: Unresolved symbol, Class=`X', ...
    [JNIVM]: Call Member Function Class=`X' Method=`Y' Signature=`Z'
    [JNIVM]: Call Unknown Member Function Class=`X' Method=`Y' Signature=`Z'

"Call Unknown ..." is the smoking gun: the guest called a method that has no
port implementation at all, so jnivm returns the default value and the guest
carries on as if the call had succeeded (silent no-op).

Usage:
    python -I lyra_trace_analyze.py <run.out.txt> [--tail N]
"""

import re
import sys
from collections import Counter

CATEGORIES = [
    ("found", "Found symbol"),
    ("unresolved_ctor", "Constructed Unresolved symbol"),
    ("unresolved", "Unresolved symbol"),
    ("call_member", "Call Member Function"),
    ("call_unknown_member", "Call Unknown Member Function"),
    ("call_static", "Call Static Function"),
    ("call_unknown_static", "Call Unknown Static Function"),
    ("call_nonvirtual", "Call NonVirtual Member Function"),
    ("call_unknown_nonvirtual", "Call Unknown NonVirtual Member Function"),
    ("class_null", "GetMethodID class is null"),
    ("call_null_obj", "CallMethod object is null"),
    ("call_null_field", "CallMethod field is null"),
    ("exception", "Exception with Message"),
]


def classify(line):
    for name, needle in CATEGORIES:
        if needle in line:
            return name
    return None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    tail_n = 40
    for a in sys.argv[1:]:
        if a.startswith("--tail"):
            tail_n = int(a.split("=", 1)[1]) if "=" in a else 40
    if len(args) != 1:
        sys.stderr.write(__doc__)
        return 2

    path = args[0]
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().split("\n")

    counts = Counter()
    buckets = {}
    jnivm_total = 0
    for idx, line in enumerate(lines):
        cat = classify(line)
        if cat is None:
            continue
        counts[cat] += 1
        buckets.setdefault(cat, []).append((idx, line))
        if "[JNIVM]:" in line:
            jnivm_total += 1

    print("file: %s" % path)
    print("total lines: %d   JNIVM lines: %d" % (len(lines), jnivm_total))
    print("")
    print("=== category counts ===")
    for name, _ in CATEGORIES:
        if counts.get(name):
            print("  %-26s %d" % (name, counts[name]))

    for name in ("unresolved_ctor", "unresolved", "call_unknown_member",
                 "call_unknown_static", "call_unknown_nonvirtual",
                 "class_null"):
        items = buckets.get(name)
        if not items:
            continue
        print("")
        print("=== last %d: %s ===" % (tail_n, name))
        for idx, line in items[-tail_n:]:
            print("  line %-7d %s" % (idx, line.strip()[:200]))

    # Where does the trace stop?  The last JNIVM line before the file ends is
    # the newest thing jnivm did; everything after it is the port/guest
    # talking about something else.
    last = None
    for idx, line in enumerate(lines):
        if "[JNIVM]:" in line:
            last = idx
    print("")
    print("=== last JNIVM line at index %s ===" % last)
    if last is not None:
        for line in lines[max(0, last - 5):last + 6]:
            print("  %s" % line.strip()[:200])

    print("")
    print("=== keyword hits (resource pack / download / progress) ===")
    kw = re.compile(r"(?i)(resource ?pack|downloading|download|WorldResource|"
                    r"ReportProgress|ProgressUpdate|marketplace|offer)")
    hits = 0
    for idx, line in enumerate(lines):
        if kw.search(line):
            hits += 1
            if hits <= 60:
                print("  line %-7d %s" % (idx, line.strip()[:200]))
    print("  total keyword hits: %d" % hits)
    return 0


if __name__ == "__main__":
    sys.exit(main())

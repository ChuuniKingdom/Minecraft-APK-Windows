"""scan_garble.py - detect silent text corruption in the shared team documents.

Why this tool exists
--------------------
The Japanese text-output pipeline of this agent family occasionally corrupts a
character without raising any error: a Hangul syllable or a Cyrillic/Greek
letter can appear inside Japanese text, a kanji can be substituted for a near
neighbour (keep/hold, late, collision, judge), or a kanji can be duplicated
(XY -> XX).  None of it is visible in a normal read, but it damages the shared
coordination files that other agents parse.

The source of this file is deliberately pure ASCII.  Every non-ASCII literal is
built from chr() codes rather than typed, so the tool itself can never be
corrupted while it is being written.  The Chinese-only word list lives in the
sibling file cn_words.txt (UTF-8) so that no non-ASCII literal has to live in
the source at all.

Usage
-----
    python scan_garble.py FILE [FILE ...]
        Report per-file suspects: foreign scripts (Hangul / Cyrillic / Greek),
        U+FFFD, Chinese-only words, Latin glued onto Japanese, duplicated kanji.

    python scan_garble.py --corpus FILE_OR_DIR [...]
        Additionally compute the CJK character frequency over the whole corpus
        and report characters that occur exactly once in it ("rare kanji" - the
        signature of a substituted character).  Point it at the tree:

        python scan_garble.py --corpus AGENT-COMMS SHARED

    python scan_garble.py --json FILE [FILE ...]
        Machine-readable output.

Exit status: always 0 - this is a report, not a gate.
"""

import io
import json
import os
import re
import sys


def _ranges(*ranges):
    """Build the body of a regex character class from codepoint ranges."""
    parts = []
    for lo, hi in ranges:
        parts.append(chr(lo) + "-" + chr(hi))
    return "".join(parts)


def _cls(*ranges):
    """Build a regex character class from codepoint ranges (ASCII source)."""
    return "[" + _ranges(*ranges) + "]"


# --------------------------------------------------------------------------
# detectors
# --------------------------------------------------------------------------

REPL = re.compile(chr(0xFFFD))
HANGUL = re.compile(_cls((0xAC00, 0xD7AF), (0x1100, 0x11FF), (0x3130, 0x318F)))
CYRILLIC = re.compile(_cls((0x0400, 0x04FF)))
GREEK = re.compile(_cls((0x0370, 0x03FF)))
CJK = re.compile(_cls((0x4E00, 0x9FFF), (0x3400, 0x4DBF)))

# A Latin word glued straight onto a Japanese character (no space) is the
# shape of a marker-style corruption.
LATIN_WORD = re.compile("[A-Za-z]{3,}")

# Latin words that legitimately appear glued to Japanese in these documents.
ALLOWED_LATIN = set("""
fs gs tls tcb pe veh av rip fsgsbase wrfsbase rdfsbase sleep main init array
slot slots bionic android win api http url json png gl lib dll exe obj log
cpp py sh gcc clang msys uefi ueh gpr bp xmm
""".split())

# Japanese punctuation that may sit between a Latin word and a kanji.
JP_PUNCT = "".join(chr(c) for c in (
    0x300C, 0x300D, 0xFF08, 0xFF09, 0x3014, 0x3015, 0x3010, 0x3011, 0x300E, 0x300F))

# Ranges of Japanese/CJK ideographs, used by the "Latin glued onto Japanese"
# detector.  Body only - it is embedded in a character class by the caller.
IDEO = _ranges((0x3040, 0x309F), (0x30A0, 0x30FF), (0x3400, 0x4DBF), (0x4E00, 0x9FFF))

# A duplicated CJK ideograph is a corruption signature (XX instead of XY).
DOUBLED = re.compile("([" + chr(0x4E00) + "-" + chr(0x9FFF) + "])" + chr(92) + "1")

_HERE = os.path.dirname(os.path.abspath(__file__))


def _load_cn_words():
    path = os.path.join(_HERE, "cn_words.txt")
    words = []
    try:
        with io.open(path, encoding="utf-8") as f:
            for line in f:
                w = line.strip()
                if w:
                    words.append(w)
    except Exception:
        pass
    return words


CN_WORDS = _load_cn_words()


def esc(s):
    """Escape to pure ASCII so the report can never itself look garbled."""
    return s.encode("unicode_escape").decode("ascii")


def _read(path):
    with io.open(path, encoding="utf-8") as f:
        return f.read()


def scan(path, use_cn=False, use_latin=False):
    """Return a list of (line_no, kind, context) suspects for one file.

    The high-signal detectors (foreign scripts, U+FFFD, duplicated kanji) are
    always on.  The two noisy detectors are opt-in:

      use_cn    - Chinese-only word list.  Most of those words are also
                  ordinary Japanese, so it drowns the real findings.
      use_latin - Latin word glued onto Japanese.  The house style of these
                  documents does this constantly (e.g. "realprobe blocker"),
                  so it is only useful when hunting for a specific pattern.
    """
    text = _read(path)
    out = []
    for i, line in enumerate(text.split("\n"), 1):
        for m in REPL.finditer(line):
            out.append((i, "replacement-char", line[max(0, m.start() - 30):m.start() + 30]))
        for rx, kind in ((HANGUL, "hangul"), (CYRILLIC, "cyrillic"), (GREEK, "greek")):
            for m in rx.finditer(line):
                out.append((i, kind, line[max(0, m.start() - 30):m.start() + 30]))
        if use_cn:
            for w in CN_WORDS:
                if w in line:
                    at = line.find(w)
                    out.append((i, "cn:" + esc(w),
                                line[max(0, at - 30):at + len(w) + 30]))
        if use_latin:
            for m in LATIN_WORD.finditer(line):
                start, end = m.span()
                if start == 0:
                    continue
                last = line[start - 1]
                if re.match("[" + IDEO + "]", last) and last not in JP_PUNCT:
                    if m.group(0).lower() in ALLOWED_LATIN:
                        continue
                    out.append((i, "latin-glue:" + m.group(0),
                                line[max(0, start - 30):end + 30]))
        for m in DOUBLED.finditer(line):
            out.append((i, "doubled:" + esc(m.group(0)),
                        line[max(0, m.start() - 30):m.end() + 30]))
    return out


def scan_corpus(paths):
    """Report CJK characters that occur exactly once across the whole corpus.

    A substituted kanji is almost always a hapax: the correct character is
    common, the wrong one appears exactly once in the whole corpus.
    """
    freq = {}
    where = {}
    for p in paths:
        try:
            text = _read(p)
        except Exception:
            continue
        for i, line in enumerate(text.split("\n"), 1):
            for ch in CJK.findall(line):
                freq[ch] = freq.get(ch, 0) + 1
                if ch not in where:
                    where[ch] = (p, i, line.strip()[:80])
    rare = []
    for ch, n in freq.items():
        if n == 1:
            p, i, ctx = where[ch]
            rare.append((p, i, "rare-kanji:U+%04X" % ord(ch), ctx))
    return rare


def expand(paths):
    """Expand directories into the list of .md files underneath them."""
    out = []
    for p in paths:
        if os.path.isdir(p):
            for root, _dirs, files in os.walk(p):
                for fn in sorted(files):
                    if fn.endswith(".md"):
                        out.append(os.path.join(root, fn))
        else:
            out.append(p)
    return out


def main(argv):
    args = list(argv[1:])
    if not args:
        print(__doc__)
        return 0
    as_json = False
    corpus = False
    use_cn = False
    use_latin = False
    paths = []
    for a in args:
        if a == "--json":
            as_json = True
        elif a == "--corpus":
            corpus = True
        elif a == "--cn":
            use_cn = True
        elif a == "--latin":
            use_latin = True
        else:
            paths.append(a)
    if not paths:
        print(__doc__)
        return 0

    paths = expand(paths)
    results = {}
    total = 0
    for p in paths:
        try:
            probs = scan(p, use_cn=use_cn, use_latin=use_latin)
        except Exception:
            continue
        results[p] = [{"line": a, "kind": b, "context": esc(c)} for (a, b, c) in probs]
        total += len(probs)

    rare = []
    if corpus:
        for (p, i, kind, ctx) in scan_corpus(paths):
            rare.append({"file": p, "line": i, "kind": kind, "context": esc(ctx)})
            total += 1

    if as_json:
        print(json.dumps({"files": results, "rare": rare}, ensure_ascii=True, indent=1))
        return 0

    for p in sorted(results):
        if not results[p]:
            continue
        print("== %s: %d suspect line(s)" % (p, len(results[p])))
        for h in results[p]:
            print("   line %-5d [%s]  ...%s..." % (h["line"], h["kind"], h["context"]))
    if rare:
        print("== corpus: %d rare kanji (occur exactly once)" % len(rare))
        for h in rare:
            print("   %s:%-5d [%s]  ...%s..." % (h["file"], h["line"], h["kind"], h["context"]))
    print("TOTAL suspects:", total)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

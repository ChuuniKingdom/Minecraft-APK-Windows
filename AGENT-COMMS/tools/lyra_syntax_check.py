"""Syntax-check a source file with the project's real compile flags.

The build system's compile command cannot be reused verbatim from a shell: it
contains quoted paths with spaces, and cmd.exe mangles the nested quotes.  This
script tokenises the ninja command properly, drops the dependency/output
arguments and runs the compiler with -fsyntax-only.

Usage:
    python -I lyra_syntax_check.py <cmd-file> <source.cpp> [<source.cpp> ...]
"""

import shlex
import subprocess
import sys


def tokenize(line):
    """Split a command line on whitespace, honouring double quotes."""
    tokens = []
    current = []
    in_quotes = False
    for ch in line:
        if ch == '"':
            in_quotes = not in_quotes
            continue
        if ch.isspace() and not in_quotes:
            if current:
                tokens.append("".join(current))
                current = []
            continue
        current.append(ch)
    if current:
        tokens.append("".join(current))
    return tokens


def build_args(tokens, source):
    args = []
    skip_next = False
    for i, tok in enumerate(tokens):
        if skip_next:
            skip_next = False
            continue
        if tok in ("-MD",):
            continue
        if tok in ("-MT", "-MF", "-o"):
            skip_next = True
            continue
        if tok == "-c":
            # the source file comes right after -c
            args.append("-c")
            args.append(source)
            continue
        if tok.endswith(".cpp") and tok != source and source not in tok:
            # the original -c argument
            continue
        args.append(tok)
    args.append("-fsyntax-only")
    return args


def main():
    if len(sys.argv) < 3:
        sys.stderr.write(__doc__)
        return 2
    cmd_file = sys.argv[1]
    with open(cmd_file, "r", encoding="utf-8", errors="replace") as fh:
        lines = [ln.strip() for ln in fh if ln.strip()]
    # the compile line is the one that mentions the jni sources
    line = None
    for ln in lines:
        if "-c" in ln and ".cpp" in ln and "mcpelauncher-client.dir" in ln:
            line = ln
    if line is None:
        for ln in lines:
            if "-c" in ln and ".cpp" in ln:
                line = ln
    if line is None:
        sys.stderr.write("no compile command found\n")
        return 2

    tokens = tokenize(line)
    failures = 0
    for source in sys.argv[2:]:
        args = build_args(tokens, source)
        proc = subprocess.run(args, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        status = "OK" if proc.returncode == 0 else "FAIL(rc=%d)" % proc.returncode
        print("=== %s : %s" % (source, status))
        out = (proc.stdout or "").strip()
        err = (proc.stderr or "").strip()
        if out:
            print(out)
        if err:
            print(err)
        if proc.returncode != 0:
            failures += 1
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

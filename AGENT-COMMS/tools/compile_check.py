#!/usr/bin/env python3
"""Compile-check a single source file of this repo without touching the
shared build tree.

Why this exists
---------------
Several agents work on the same checkout and share one CMake/Ninja build
directory (`emulator-dev/build-stage5`). Running the real build to check one
file would either fight over the shared tree or leave stale objects behind
that make the next measurement unreproducible.

The flags are read straight out of the generated Ninja files, so the command
this script runs is the same one the real build runs. Only the object file and
the dependency file are redirected into a temporary directory, which is
removed again when the script exits.

Stale build trees
-----------------
A build tree whose `build.ninja` is older than the `CMakeLists.txt` that
governs the file carries outdated flags. `emulator-dev/build-stage5` was in
that state on 2026-12-01: its Ninja file predated the change that adds
`-include guest_errno_cell.h` and the `libc-shim/win32` include directory, so
a command copied from it failed with "use of undeclared identifier
'guest_errno'". This script therefore prefers a build tree whose Ninja file
is at least as new as the governing `CMakeLists.txt`, and says which tree it
used.

Usage
-----
    python -I AGENT-COMMS/tools/compile_check.py <source> [<source> ...]
    python -I AGENT-COMMS/tools/compile_check.py --full <source> ...
    python -I AGENT-COMMS/tools/compile_check.py --build-dir <dir> <source> ...
    python -I AGENT-COMMS/tools/compile_check.py --list-build-dirs

    --full           Do a real object compile instead of -fsyntax-only.
    --build-dir      Use only this build directory (repeatable). Without it
                     the trees are discovered and the freshest one wins.
    --list-build-dirs  Print every discovered build tree with its age
                     relative to the governing CMakeLists.txt.
    --verbose        Print the exact command for every file.

Exit code is 0 when every requested file compiled, 1 otherwise.

The output is kept ASCII-only on purpose: the Windows console of this
machine runs CP932 and mangles anything else.
"""

import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

DEFAULT_BUILD_ROOT = os.path.join("emulator-dev")
# Patterns for the build trees under the source root. The depth is bounded
# on purpose: `emulator-dev/external` holds full upstream checkouts and must
# not be walked.
BUILD_DIR_PATTERNS = (
    os.path.join(DEFAULT_BUILD_ROOT, "build.ninja"),
    os.path.join(DEFAULT_BUILD_ROOT, "*", "build.ninja"),
    os.path.join(DEFAULT_BUILD_ROOT, "*", "*", "build.ninja"),
)


def unescape_ninja(text):
    """Undo Ninja's path escaping: a dollar sign makes the next character
    literal ($ plus a space is a space, $: is a colon, $$ is a dollar)."""
    out = []
    index = 0
    while index < len(text):
        char = text[index]
        if char == "$" and index + 1 < len(text):
            out.append(text[index + 1])
            index += 2
        else:
            out.append(char)
            index += 1
    return "".join(out)


def split_ninja_paths(text):
    """Split a Ninja input list into paths.

    A path may contain an escaped space, so a plain whitespace split would
    cut it in half."""
    tokens = []
    current = []
    index = 0
    while index < len(text):
        char = text[index]
        if char == "$" and index + 1 < len(text):
            current.append(text[index + 1])
            index += 2
            continue
        if char.isspace():
            if current:
                tokens.append("".join(current))
                current = []
            index += 1
            continue
        current.append(char)
        index += 1
    if current:
        tokens.append("".join(current))
    return tokens


def split_flags(text):
    """Split a flag string into argv tokens, honouring double quotes.

    The generated Ninja variables already quote the paths that contain a
    space (`-I"C:/some dir/..."`), so the quotes are removed here and the
    token keeps its spaces."""
    tokens = []
    current = []
    in_quote = False
    for char in text:
        if char == '"':
            in_quote = not in_quote
            continue
        if char.isspace() and not in_quote:
            if current:
                tokens.append("".join(current))
                current = []
            continue
        current.append(char)
    if current:
        tokens.append("".join(current))
    return tokens


def split_outputs(text):
    """Split `outputs: rule inputs` at the first colon that is not escaped."""
    index = 0
    while index < len(text):
        char = text[index]
        if char == "$" and index + 1 < len(text):
            index += 2
            continue
        if char == ":":
            return text[:index], text[index + 1:].strip()
        index += 1
    return None, None


class Stanza(object):
    def __init__(self, rule, sources, variables):
        self.rule = rule
        self.sources = sources
        self.variables = variables


def read_stanzas(build_ninja):
    """Every `build <output>: <rule> <inputs>` statement with its variables."""
    with open(build_ninja, "r", encoding="utf-8", errors="replace") as handle:
        lines = handle.read().splitlines()

    stanzas = []
    current = None
    for line in lines:
        if line.startswith("build "):
            body = line[len("build "):]
            outputs, rest = split_outputs(body)
            if outputs is None:
                current = None
                continue
            # Order-only dependencies are separated by " || ". A path can
            # never contain an unescaped space, so this split is safe.
            rest = rest.split(" || ")[0]
            parts = split_ninja_paths(rest)
            rule = parts[0] if parts else ""
            current = Stanza(rule, parts[1:], {})
            stanzas.append(current)
            continue
        if current is None:
            continue
        stripped = line.strip()
        if not stripped:
            current = None
            continue
        if "=" not in stripped:
            current = None
            continue
        key, _, value = stripped.partition("=")
        current.variables[key.strip()] = value.strip()
    return stanzas


def read_rules(rules_ninja):
    """Every `rule <name>` block with its variables."""
    rules = {}
    name = None
    with open(rules_ninja, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if line.startswith("rule "):
                name = line[len("rule "):].strip()
                rules[name] = {}
            elif name is not None and "=" in line:
                key, _, value = line.strip().partition("=")
                rules[name][key.strip()] = value.strip()
    return rules


def normalize(path):
    return os.path.normcase(os.path.abspath(path))


class BuildTree(object):
    def __init__(self, directory):
        self.directory = directory
        self.build_ninja = os.path.join(directory, "build.ninja")
        self.rules_ninja = os.path.join(directory, "CMakeFiles", "rules.ninja")
        self.stanzas = None
        self.rules = None

    @property
    def usable(self):
        return os.path.isfile(self.build_ninja) and os.path.isfile(self.rules_ninja)

    @property
    def mtime(self):
        return os.path.getmtime(self.build_ninja)

    def load(self):
        if self.stanzas is None:
            self.stanzas = read_stanzas(self.build_ninja)
            self.rules = read_rules(self.rules_ninja)
        return self

    def find(self, source):
        wanted = normalize(source)
        matches = []
        for stanza in self.stanzas:
            for candidate in stanza.sources:
                if normalize(candidate) == wanted:
                    matches.append(stanza)
                    break
        return matches


def discover_build_trees(root=DEFAULT_BUILD_ROOT):
    trees = []
    for pattern in BUILD_DIR_PATTERNS:
        for path in glob.glob(pattern):
            directory = os.path.dirname(path)
            tree = BuildTree(directory)
            if tree.usable and tree.directory not in [t.directory for t in trees]:
                trees.append(tree)
    return sorted(trees, key=lambda t: t.mtime, reverse=True)


def governing_cmakelists(source):
    """The nearest CMakeLists.txt at or above the source file."""
    directory = os.path.dirname(os.path.abspath(source))
    while True:
        candidate = os.path.join(directory, "CMakeLists.txt")
        if os.path.isfile(candidate):
            return candidate
        parent = os.path.dirname(directory)
        if parent == directory:
            return None
        directory = parent


def choose_tree(trees, source, explicit):
    """Pick the build tree whose flags are most likely to be current.

    A tree is preferred when its `build.ninja` is not older than the
    `CMakeLists.txt` that governs the source. Among the usable ones the
    newest wins."""
    candidates = []
    for tree in trees:
        matches = tree.load().find(source)
        if matches:
            candidates.append((tree, matches))
    if not candidates:
        return None, None

    reference = governing_cmakelists(source)
    reference_mtime = os.path.getmtime(reference) if reference else None

    fresh = []
    stale = []
    for tree, matches in candidates:
        if reference_mtime is None or tree.mtime >= reference_mtime:
            fresh.append((tree, matches))
        else:
            stale.append((tree, matches))

    pool = fresh if fresh else stale
    pool.sort(key=lambda item: item[0].mtime, reverse=True)
    return pool[0][0], pool[0][1]


def build_command(stanza, rules, source, obj_path, dep_path, defines, includes, flags):
    """Rebuild the compile command from the Ninja rule and the stanza.

    The rule's own command line is reused so that anything the build adds
    beyond DEFINES/INCLUDES/FLAGS (-MD, -MT, -MF, the compiler path) is kept.
    """
    rule = rules.get(stanza.rule, {})
    template = rule.get("command")
    if not template:
        return None

    template = template.replace("${LAUNCHER}", "").replace("${CODE_CHECK}", "")
    template = template.replace("$DEFINES", defines)
    template = template.replace("$INCLUDES", includes)
    template = template.replace("$FLAGS", flags)
    template = template.replace("$out", '"' + obj_path + '"')
    template = template.replace("$DEP_FILE", '"' + dep_path + '"')
    template = template.replace("$in", '"' + source + '"')
    return split_flags(template)


def compiler_of(argv):
    for token in argv:
        if token.lower().endswith(".exe"):
            return token
    return None


def describe_age(tree, source):
    reference = governing_cmakelists(source)
    if not reference:
        return "unknown"
    delta = tree.mtime - os.path.getmtime(reference)
    if delta >= 0:
        return "fresh"
    return "STALE by %.1f h" % (-delta / 3600.0)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("sources", nargs="*", help="source files to check")
    parser.add_argument("--full", action="store_true",
                        help="do a real object compile instead of -fsyntax-only")
    parser.add_argument("--build-dir", action="append", default=[],
                        help="use only this build directory (repeatable)")
    parser.add_argument("--list-build-dirs", action="store_true",
                        help="print every discovered build tree with its age")
    parser.add_argument("--verbose", action="store_true",
                        help="print the exact command for every file")
    args = parser.parse_args()

    if args.build_dir:
        trees = []
        for directory in args.build_dir:
            tree = BuildTree(os.path.abspath(directory)).load()
            if not tree.usable:
                print("error: %s is not a usable build tree" % directory)
                return 1
            trees.append(tree)
    else:
        trees = discover_build_trees()

    if args.list_build_dirs:
        print("discovered build trees (newest first):")
        for tree in trees:
            print("  %s  build.ninja %s"
                  % (os.path.relpath(tree.directory), _timestamp(tree.mtime)))
        return 0

    if not args.sources:
        parser.error("no source files given")

    temp_dir = tempfile.mkdtemp(prefix="compile-check-")
    failures = 0
    try:
        for source in args.sources:
            if not os.path.isfile(source):
                print("FAIL %s: file not found" % source)
                failures += 1
                continue

            tree, matches = choose_tree(trees, source, args.build_dir)
            if tree is None:
                print("FAIL %s: no build statement in any discovered build tree"
                      % source)
                print("      (the file is not part of the current build)")
                failures += 1
                continue
            if len(matches) > 1:
                print("note %s: %d build statements match, using the first"
                      % (source, len(matches)))

            age = describe_age(tree, source)
            print("tree: %s  [%s]"
                  % (os.path.relpath(tree.directory), age))
            if age.startswith("STALE"):
                print("warning: the flags of that tree predate %s;"
                      " the compile below may not match the real build"
                      % os.path.basename(governing_cmakelists(source) or "CMakeLists.txt"))

            stanza = matches[0]
            variables = stanza.variables
            defines = variables.get("DEFINES", "")
            includes = variables.get("INCLUDES", "")
            flags = variables.get("FLAGS", "")

            stem = os.path.splitext(os.path.basename(source))[0]
            obj_path = os.path.join(temp_dir, stem + ".obj")
            dep_path = os.path.join(temp_dir, stem + ".obj.d")

            argv = build_command(stanza, tree.rules, os.path.abspath(source),
                                 obj_path, dep_path, defines, includes, flags)
            if argv is None:
                print("FAIL %s: rule %r has no command" % (source, stanza.rule))
                failures += 1
                continue

            if args.full:
                command = argv
            else:
                compiler = compiler_of(argv) or "c++"
                command = ([compiler]
                           + split_flags(defines)
                           + split_flags(includes)
                           + split_flags(flags)
                           + ["-fsyntax-only", os.path.abspath(source)])

            if args.verbose:
                print("  cmd: %s" % subprocess.list2cmdline(command))

            result = subprocess.run(command, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT)
            output = result.stdout.decode("utf-8", errors="replace")
            if output.strip():
                print(output.rstrip())
            if result.returncode == 0:
                print("PASS %s (%s)" % (source,
                                        "object compile" if args.full
                                        else "syntax only"))
            else:
                print("FAIL %s: compiler exit code %d" % (source, result.returncode))
                failures += 1
    finally:
        shutil.rmtree(temp_dir, ignore_errors=True)

    if failures:
        print("%d file(s) failed" % failures)
        return 1
    print("all files passed")
    return 0


def _timestamp(value):
    import time
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(value))


if __name__ == "__main__":
    sys.exit(main())

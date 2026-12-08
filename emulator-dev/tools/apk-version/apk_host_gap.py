#!/usr/bin/env python3
"""Per-APK host gap analysis.

For every native library in an APK:

  * collect the library's undefined (imported) symbols
  * collect the symbols exported by every *other* library in the same APK
  * whatever is still undefined after that has to come from the host
    (mcpelauncher client exports + libc-shim + win32 libs)

Output per APK: the host-required set, plus the union/diff across APKs so
the shim can be checked against every supported Minecraft version at once.

Usage:
    python apk_host_gap.py --out DIR apk1.apk [apk2.apk ...]
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from apk_elf_syms import analyze  # noqa: E402

# Symbols the host always provides outside the APK (bionic/libc internals that
# the shim publishes, plus the guest runtime's own resolution rules).
# Populated from the measured host-provider set when available.
def load_host_providers(path):
    if path and os.path.exists(path):
        with open(path, encoding="utf-8", errors="replace") as f:
            return {ln.strip() for ln in f if ln.strip()}
    return set()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("apks", nargs="+")
    ap.add_argument("--out", default=None)
    ap.add_argument("--host", default=None,
                    help="file with host-provided symbol names (one per line)")
    args = ap.parse_args()

    host = load_host_providers(args.host)

    report = {}
    for apk in args.apks:
        import zipfile
        zf = zipfile.ZipFile(apk)
        libs = [n for n in zf.namelist()
                if n.startswith("lib/") and n.endswith(".so")]
        zf.close()

        per_lib = {}
        exports = {}
        for lib in libs:
            res = analyze(apk, lib)
            if "error" in res:
                print("  ERROR %s: %s" % (lib, res["error"]))
                continue
            per_lib[lib] = res
            exports[lib] = set(res["defined"])

        apk_exports = set().union(*exports.values()) if exports else set()

        host_needed = {}
        for lib, res in per_lib.items():
            # what the other libs in this APK provide
            others = set()
            for other, ex in exports.items():
                if other != lib:
                    others |= ex
            need = set(res["undefined"]) - others
            host_needed[lib] = sorted(need)

        all_host_needed = set()
        for v in host_needed.values():
            all_host_needed |= set(v)

        name = os.path.basename(apk)
        report[name] = {
            "apk": apk,
            "libs": per_lib,
            "host_needed_per_lib": host_needed,
            "host_needed_union": sorted(all_host_needed),
            "host_needed_not_in_host_set": sorted(all_host_needed - host),
        }
        print("== %s" % name)
        for lib in sorted(host_needed):
            print("   %-42s host-needed %d" % (lib, len(host_needed[lib])))
        print("   union host-needed: %d ; not covered by host set: %d"
              % (len(all_host_needed), len(all_host_needed - host)))

    names = list(report)
    if len(names) > 1:
        unions = {n: set(report[n]["host_needed_union"]) for n in names}
        u = set().union(*unions.values())
        inter = set.intersection(*unions.values())
        print("\nhost-needed union across %d APKs: %d (common to all: %d)"
              % (len(names), len(u), len(inter)))
        for n in names:
            only = unions[n] - set().union(
                *[unions[m] for m in names if m != n])
            if only:
                print("  only in %s: %d -> %s" % (n, len(only), sorted(only)[:40]))

    if args.out:
        os.makedirs(args.out, exist_ok=True)
        for n, rep in report.items():
            with open(os.path.join(args.out, n + ".json"), "w",
                      encoding="utf-8") as f:
                json.dump(rep, f, indent=1, ensure_ascii=False)
        # plain text union for easy diffing
        u = set()
        for rep in report.values():
            u |= set(rep["host_needed_union"])
        with open(os.path.join(args.out, "host-needed-union.txt"), "w",
                  encoding="utf-8") as f:
            f.write("\n".join(sorted(u)) + "\n")
        print("wrote", args.out)


if __name__ == "__main__":
    main()

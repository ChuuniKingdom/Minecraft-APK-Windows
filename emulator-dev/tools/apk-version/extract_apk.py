#!/usr/bin/env python3
"""Extract an APK into its own (new, empty) directory.

Guards against zip-slip: every entry must resolve inside the destination.

Usage:
    python extract_apk.py <apk> <dest-dir>
"""
import os
import shutil
import sys
import zipfile


def safe_join(dest_root, name):
    dest = os.path.abspath(os.path.join(dest_root, name.replace("/", os.sep)))
    root = os.path.abspath(dest_root) + os.sep
    if not dest.startswith(root):
        raise ValueError("zip-slip: %s" % name)
    return dest


def extract(apk, dest_root):
    if os.path.exists(dest_root):
        shutil.rmtree(dest_root)
    os.makedirs(dest_root, exist_ok=True)
    with zipfile.ZipFile(apk) as zf:
        total = len(zf.infolist())
        for i, info in enumerate(zf.infolist()):
            name = info.filename
            if name.endswith("/"):
                safe_join(dest_root, name[:-1])
                continue
            dest = safe_join(dest_root, name)
            d = os.path.dirname(dest)
            if d and not os.path.isdir(d):
                os.makedirs(d, exist_ok=True)
            with zf.open(info, "r") as src, open(dest, "wb") as out:
                shutil.copyfileobj(src, out, 1024 * 1024)
            if (i + 1) % 5000 == 0:
                print("  %d/%d" % (i + 1, total), flush=True)
    print("extracted %s -> %s (%d entries)" % (os.path.basename(apk), dest_root,
                                               total))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    extract(sys.argv[1], sys.argv[2])

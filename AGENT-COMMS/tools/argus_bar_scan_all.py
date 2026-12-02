#!/usr/bin/env python3
"""ARGUS - scan every acceptance capture and report the loading-bar fraction.

WHY
---
The bar fraction is the team's primary progress metric, and the acceptance
harness writes TWO captures per shot:

  acc-<label>.shot-<n>-print.png    PrintWindow() of the game window - the
                                    game and nothing else.  This is the only
                                    ground truth.
  acc-<label>.shot-<n>-screen.png   a screen grab of the window rectangle, so
                                    whatever else was on top of the game
                                    window is baked into the picture.

`measure_progress_bar.py` measures the *ratio* fill/frame of the bar's frame
row.  When another agent's console overlaps the game window, the frame row is
clipped (the overlapping window hides the right part of the bar outline) while
the filled part of the bar is untouched - so the RATIO jumps even though the
game never moved.  Measured on the repository's own captures:

  acc-nimbus-acc26-watchdog.shot-02-print.png   frame=396 fill=157 frac=0.3975
  acc-nimbus-acc26-watchdog.shot-02-screen.png  frame=212 fill=156 frac=0.7393

i.e. the very same frame reads "73.9 %" on the screen capture and "39.75 %"
on the print capture, because a Windows PowerShell window was on top of the
game window in the screen grab.

This tool makes that check reproducible: it measures every capture of a
directory and prints the distribution, plus every capture whose fraction is
above the long-standing 0.3975 baseline.

WHAT IT FOUND (2026-12-02, whole acceptance dir)
------------------------------------------------
  print  captures: 1508 measured, 1462 exactly 0.3975, max 0.4030, min 0.3646,
                    **0 captures above 0.45**
  screen captures:  686 measured, 56 above 0.45, values up to 1.0000, and three
                    captures at exactly 0.7393 ("about 70 %")

So a reported "70 %" is a screen-capture artefact (or a console window
covering the game), not the guest's progress.  The guest's own on-screen label
reads "39%".

USAGE
-----
    python -I argus_bar_scan_all.py <acceptance-dir> [<glob> [<method>]]

    <dir>     directory that holds the acc-*.png captures
    <glob>    default "acc-*.png"
    <method>  "print" (default, ground truth) | "screen" | "both"

Shared file:
    AGENT-COMMS/tools/argus_bar_scan_all.py
"""

import collections
import importlib.util
import os
import sys

TOOL = os.path.join("AGENT-COMMS", "tools", "measure_progress_bar.py")
BASELINE = 0.3975
ABOVE = 0.45


def load_tool():
    """Import the shared measuring tool by path (it is not a package)."""
    spec = importlib.util.spec_from_file_location("mpb", TOOL)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    directory = argv[1]
    pattern = argv[2] if len(argv) > 2 else "acc-*.png"
    method = argv[3] if len(argv) > 3 else "print"
    mpb = load_tool()

    paths = mpb.pick_paths(directory, pattern, method)
    fracs = []
    above = []
    unreadable = []
    by_label = collections.defaultdict(list)
    for path in paths:
        try:
            info = mpb.measure(path)
        except Exception as exc:  # truncated PNG (captured while the client died)
            unreadable.append((path, type(exc).__name__))
            continue
        f = info.get("fraction")
        if f is None:
            continue
        fracs.append(f)
        label = mpb.label_of(path)
        by_label[label].append((f, os.path.basename(path)))
        if f > ABOVE:
            above.append((f, path, info))

    print("method                = %s" % method)
    print("measured_with_bar     = %d of %d captures" % (len(fracs), len(paths)))
    print("unreadable_png        = %d" % len(unreadable))
    for path, why in unreadable:
        print("   unreadable: %s (%s)" % (os.path.basename(path), why))
    if fracs:
        s = sorted(fracs)
        print("frac min              = %.4f" % s[0])
        print("frac max              = %.4f" % s[-1])
        hist = collections.Counter(round(f, 4) for f in fracs)
        print("frac histogram        = %s" % sorted(hist.items(), key=lambda kv: -kv[1]))
    print("captures_above_%.2f    = %d" % (ABOVE, len(above)))
    for f, path, info in sorted(above, reverse=True):
        print("   %.4f  %s  frame_row=%s frame=%s fill=%s size=%s"
              % (f, os.path.basename(path), info["frame_row"], info["frame"],
                 info["fill"], info["size"]))
    print("per-label:")
    for label in sorted(by_label):
        vals = by_label[label]
        print("   %-40s n=%3d  min=%.4f  max=%.4f"
              % (label, len(vals), min(v[0] for v in vals), max(v[0] for v in vals)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

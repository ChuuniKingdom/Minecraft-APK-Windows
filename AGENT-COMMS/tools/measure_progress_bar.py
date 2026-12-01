#!/usr/bin/env python3
"""ARGUS - measure the Minecraft loading progress bar in a captured frame.

The guest draws its own loading progress bar on the title screen (MINECRAFT
logo + spinner + a bar that reads "39%"). The frame row of the bar is a bright
horizontal line; two rows below it the *filled* part of the bar is a bright
block whose width is the progress. The ratio of the two is the number the team
compares across builds.

CINDER fixed the geometry for their captures (frame at y=332, fill at y=336,
x in 150..570). This tool finds the bar instead of assuming it, so a capture
with a different window size still measures, and it prints the geometry it
used so two runs can be compared.

IMPORTANT - which capture to measure
------------------------------------
The acceptance harness writes two captures per shot:

  acc-<label>.shot-<n>-screen.png   a screen grab of the window rectangle.
                                    This includes whatever ELSE is on top of
                                    the game window, so another agent's console
                                    can be baked into the picture.
  acc-<label>.shot-<n>-print.png    a PrintWindow() of the game window itself.
                                    This is the game and nothing else.

Measuring the *screen* capture can therefore report a bar that is not the
game's.  Measured on acc-argus-summary: the screen capture read
frac=0.9866 (frame_row=104, frame=599) from shots 08..12 while the print
capture of the very same frames read frac=0.3975 (frame_row=332, frame=396)
- the game never moved, the screen shot was showing a different window.

Default is therefore --method print.  Use --method screen only when there is
no print capture, and treat a disagreement between the two as a warning that
the screen capture is contaminated.

Usage:
    python -I measure_progress_bar.py <shot.png> [<shot.png> ...]
    python -I measure_progress_bar.py --dir <directory> [--glob "acc-*.png"]
                                       [--method print|screen|auto]
                                       [--summary]

--summary groups the shots by run label and prints, per label, the number of
shots, the first and last fraction and whether the fraction ever changed.

Shared file:
    AGENT-COMMS/tools/measure_progress_bar.py
"""

import glob
import os
import re
import sys

from PIL import Image

BRIGHT = 600  # sum of the RGB triple above this counts as "painted"


def bright_rows(path, x_from=100, x_to=760):
    """The count of bright pixels per row, plus the image size."""
    im = Image.open(path).convert("RGB")
    px = im.load()
    width, height = im.size
    x_to = min(x_to, width)
    counts = []
    for y in range(height):
        n = 0
        for x in range(x_from, x_to):
            r, g, b = px[x, y]
            if r + g + b > BRIGHT:
                n += 1
        counts.append(n)
    return width, height, counts


def measure(path):
    width, height, counts = bright_rows(path)
    # The frame of the bar is the row with the most bright pixels.
    frame_row = max(range(height), key=lambda y: counts[y])
    frame = counts[frame_row]
    if frame < 40:
        return {"path": path, "size": (width, height), "frame_row": frame_row,
                "frame": frame, "fill_row": None, "fill": 0, "fraction": None}
    # The filled block sits just below the frame. Take the widest row within
    # the next six rows that is still bright, but narrower than the frame.
    fill_row = None
    fill = 0
    for y in range(frame_row + 1, min(frame_row + 7, height)):
        if counts[y] > fill and counts[y] < frame:
            fill = counts[y]
            fill_row = y
    fraction = None
    if fill_row is not None and frame > 1:
        fraction = fill / float(frame - 1)
    return {"path": path, "size": (width, height), "frame_row": frame_row,
            "frame": frame, "fill_row": fill_row, "fill": fill,
            "fraction": fraction}


def pick_paths(directory, pattern, method):
    """Select the captures of one method out of the harness output.

    "auto" prefers the print capture and falls back to the screen capture.
    """
    found = sorted(glob.glob(os.path.join(directory, pattern)))
    if method == "both":
        return found
    wanted = "-print.png" if method == "print" else "-screen.png"
    other = "-screen.png" if method == "print" else "-print.png"
    picked = []
    for path in found:
        if path.endswith(wanted):
            picked.append(path)
        elif path.endswith(other) and method == "auto":
            picked.append(path)
    return picked


def label_of(path):
    """acc-<label>.shot-<n>-<method>.png -> <label>"""
    name = os.path.basename(path)
    m = re.match(r"^(.*)\.shot-(\d+)-", name)
    return m.group(1) if m else name


def main(argv):
    paths = []
    method = "print"
    summary = False
    if len(argv) > 2 and argv[1] == "--dir":
        pattern = "acc-*.png"
        if "--glob" in argv:
            pattern = argv[argv.index("--glob") + 1]
        if "--method" in argv:
            method = argv[argv.index("--method") + 1]
        summary = "--summary" in argv
        paths = pick_paths(argv[2], pattern, method)
    else:
        paths = argv[1:]
        summary = "--summary" in argv
    if not paths:
        sys.stderr.write(__doc__)
        return 2
    results = []
    for path in paths:
        info = measure(path)
        frac = info["fraction"]
        print("%-46s %dx%d frame_row=%d frame=%d fill_row=%s fill=%d frac=%s" %
              (os.path.basename(path), info["size"][0], info["size"][1],
               info["frame_row"], info["frame"], info["fill_row"], info["fill"],
               ("%.4f" % frac) if frac is not None else "n/a"))
        results.append(info)
    if summary:
        groups = {}
        for path, info in zip(paths, results):
            groups.setdefault(label_of(path), []).append(info)
        print("")
        print("%-30s %6s %10s %10s %10s  %s" %
              ("label", "shots", "first", "last", "min..max", "moved"))
        for label in sorted(groups):
            fr = [i["fraction"] for i in groups[label] if i["fraction"] is not None]
            if not fr:
                print("%-30s %6d %10s" % (label, len(groups[label]), "n/a"))
                continue
            moved = "yes" if (max(fr) - min(fr)) > 0.005 else "no"
            print("%-30s %6d %10.4f %10.4f %10.4f  %s" %
                  (label, len(groups[label]), fr[0], fr[-1],
                   max(fr) - min(fr), moved))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

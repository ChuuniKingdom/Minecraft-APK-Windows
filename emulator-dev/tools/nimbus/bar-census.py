#!/usr/bin/env python3
"""Splash progress-bar census for the acceptance captures.

Why this exists
---------------
ARGUS's `AGENT-COMMS/tools/measure_progress_bar.py` measures the fill ratio of
the Minecraft splash bar, but it has two blind spots that produced a phantom
"70 %" reading:

  1. It measures a `screen` capture as if the guest window were the only thing
     on screen.  The `screen` capture is a BitBlt of the *desktop* DC at the
     guest window's rect (`emulator-dev/tools/acceptance/nimbus-capture.cs`,
     CaptureTo(), the `usePrint == false` branch), so any other window that is
     on top of the guest (e.g. another agent's PowerShell console) is baked
     into the PNG.  When such a window covers the right-hand end of the bar,
     the empty track is clipped but the bright fill is not, and the ratio
     comes out far too high (observed: 73.93 % for a bar the guest itself
     renders as "39 %").

  2. Its window is hard-coded to the 720x480 splash layout
     (`x_from = 100`, `x_to = min(760, w)`), so it clips a wider capture and
     reports a wrong ratio (observed: 0.4030 for a 991 px wide capture whose
     real ratio is 217/545 = 0.3982).

This tool re-measures every capture with the geometry derived from the image
itself and flags occluded frames instead of reporting a ratio for them.

Layout model
------------
The splash bar scales linearly with the capture width W:

    frame row (top outline)  x0 = round(0.225 * W)  ..  x0 + round(0.55 * W)
    fill rows                the bright prefix of the frame row
    percentage text          ~13 rows below the frame row

  720 px  -> x0 = 162, frame width 396, fill 157 (39.75 %)
  991 px  -> x0 = 223, frame width 545, fill 217 (39.82 %)

A frame row that is shorter than the expected width (or that does not start at
the expected x0) means the capture is occluded: the number is not a progress
value and is reported as OCCLUDED, never as a fraction.

Usage
-----
    python -I bar-census.py <dir> [<dir> ...] [--method print|screen|all]
                             [--min-diff 0.005] [--text]

`--text` additionally crops the guest's own percentage text (rows frame_row+25
.. frame_row+42) so that the rendered digits can be read by eye; the crop is
written next to the report as <stem>-text.png.
"""

import os
import re
import sys

from PIL import Image
import numpy as np

BRIGHT = 600
BASELINE = 0.3975
FRAME_TOP = 0.225      # frame row left edge / capture width
FRAME_W = 0.55         # frame row width / capture width
MIN_DIFF = 0.005


def load(path):
    im = Image.open(path).convert("RGB")
    return np.asarray(im, dtype=np.int16)


def measure(path):
    """Return a dict describing the bar in `path`, or None if there is no bar."""
    a = load(path)
    h, w = a.shape[0], a.shape[1]
    bright = a.sum(axis=2) > BRIGHT
    counts = bright.sum(axis=1)
    frame_row = int(counts.argmax())
    frame = int(counts[frame_row])
    if frame < 40:
        return None

    xs = np.nonzero(bright[frame_row])[0]
    x0, x1 = int(xs.min()), int(xs.max())
    row_width = x1 - x0 + 1

    fill = 0
    fill_row = None
    for y in range(frame_row + 1, min(frame_row + 8, h)):
        c = int(counts[y])
        if c > fill and c < frame:
            fill = c
            fill_row = y

    exp_x0 = int(round(FRAME_TOP * w))
    exp_w = int(round(FRAME_W * w))
    # The fill must be a bright prefix that starts at the bar's left edge.
    fill_x0 = None
    if fill_row is not None:
        fxs = np.nonzero(bright[fill_row])[0]
        fill_x0 = int(fxs.min())

    occluded = (row_width < exp_w * 0.98) or (x0 > exp_x0 + 2) or \
               (fill_x0 is not None and fill_x0 > exp_x0 + 2)

    frac = (fill / float(row_width - 1)) if fill_row is not None and row_width > 1 else None
    return {
        "path": path,
        "w": w, "h": h,
        "frame_row": frame_row, "frame": frame,
        "x0": x0, "x1": x1, "row_width": row_width,
        "exp_x0": exp_x0, "exp_w": exp_w,
        "fill_row": fill_row, "fill": fill, "fill_x0": fill_x0,
        "frac": frac,
        "occluded": occluded,
    }


def crop_text(m, out_dir):
    """Write the guest's percentage text to a PNG next to the report."""
    y0 = m["frame_row"] + 24
    y1 = min(m["h"], m["frame_row"] + 44)
    x0 = max(0, m["exp_x0"] + 100)
    x1 = min(m["w"], x0 + 60)
    if y1 - y0 < 4 or x1 - x0 < 10:
        return None
    im = Image.open(m["path"]).convert("RGB").crop((x0, y0, x1, y1))
    if not os.path.isdir(out_dir):
        os.makedirs(out_dir)
    out = os.path.join(out_dir, os.path.basename(m["path"]) + "-text.png")
    im.resize((im.width * 6, im.height * 6), Image.NEAREST).save(out)
    return out


def main(argv):
    method = "all"
    min_diff = MIN_DIFF
    want_text = False
    roots = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--method":
            i += 1
            method = argv[i]
        elif a == "--min-diff":
            i += 1
            min_diff = float(argv[i])
        elif a == "--text":
            want_text = True
        else:
            roots.append(a)
        i += 1

    files = []
    for root in roots:
        for dirpath, _dirs, names in os.walk(root):
            for fn in names:
                if fn.lower().endswith(".png"):
                    files.append(os.path.join(dirpath, fn))
    files.sort()

    rows = []
    bad = 0
    for p in files:
        try:
            m = measure(p)
        except Exception:
            bad += 1
            continue
        if m is None:
            continue
        base = os.path.basename(p)
        mm = re.match(r"^(.*)\.shot-(\d+)-(print|screen)\.png$", base)
        m["label"] = mm.group(1) if mm else base
        m["shot"] = int(mm.group(2)) if mm else 0
        m["method"] = mm.group(3) if mm else "?"
        rows.append(m)

    print("images measured: %d (unreadable: %d)" % (len(rows), bad))

    # 1. occluded captures: a frame that does not have the canonical geometry
    occ = [m for m in rows if m["occluded"]]
    print("\n=== occluded captures (frame geometry broken -> no valid fraction) ===")
    for m in occ:
        print("  %-72s row_width=%d expected=%d x0=%d expected=%d fill=%d"
              % (os.path.basename(m["path"])[:72], m["row_width"], m["exp_w"],
                 m["x0"], m["exp_x0"], m["fill"]))
    print("  occluded: %d / %d" % (len(occ), len(rows)))

    # 2. valid fractions, per label/method
    print("\n=== valid fractions (not occluded) ===")
    groups = {}
    for m in rows:
        if m["occluded"] or m["frac"] is None:
            continue
        groups.setdefault((m["label"], m["method"]), []).append(m)

    mx = 0.0
    mx_rec = None
    for key in sorted(groups):
        vals = groups[key]
        fr = [v["frac"] for v in vals]
        moved = max(fr) - min(fr)
        tag = "  <== MOVED" if moved > min_diff else ""
        if key[1] == "print" and max(fr) > mx:
            mx = max(fr)
            mx_rec = (key, vals)
        print("  %-46s %-6s n=%2d first=%.4f last=%.4f min=%.4f max=%.4f%s"
              % (key[0][:46], key[1], len(vals), fr[0], fr[-1], min(fr), max(fr), tag))

    if mx_rec:
        print("\n  max fraction in a *print* capture (guest pixels only): %.4f  [%s %s]"
              % (mx, mx_rec[0][0], mx_rec[0][1]))

    if want_text:
        out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                               "bar-text-crops")
        for m in rows:
            if m["method"] == "print" and not m["occluded"] and m["frac"] is not None:
                p = crop_text(m, out_dir)
                if p:
                    print("  text crop: %s" % p)

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

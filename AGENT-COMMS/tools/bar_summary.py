#!/usr/bin/env python3
"""Summarise every acceptance capture's progress-bar fill fraction.

Uses the shared tool AGENT-COMMS/tools/measure_progress_bar.py but tolerates
unreadable captures (some runs left 0-byte PNGs behind).
"""
import glob
import importlib.util
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TOOL = os.path.join(ROOT, "AGENT-COMMS", "tools", "measure_progress_bar.py")
ACC = os.path.join(ROOT, "emulator-dev", "tools", "acceptance")

spec = importlib.util.spec_from_file_location("mpb", TOOL)
mpb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mpb)

rows = []
bad = 0
for path in sorted(glob.glob(os.path.join(ACC, "acc-*.png"))):
    if not path.endswith("-print.png"):
        continue
    try:
        info = mpb.measure(path)
    except Exception:
        bad += 1
        continue
    label = mpb.label_of(path)
    frac = info["fraction"]
    rows.append((label, os.path.basename(path), frac, info["frame"], info["fill"]))

groups = {}
for label, name, frac, frame, fill in rows:
    groups.setdefault(label, []).append((name, frac))

print("unreadable captures skipped: %d" % bad)
print("%-34s %5s %8s %8s %6s" % ("label", "shots", "first", "last", "moved"))
interesting = []
for label in sorted(groups):
    vals = [f for _, f in groups[label] if f is not None]
    if not vals:
        continue
    moved = "yes" if (max(vals) - min(vals)) > 0.005 else "no"
    print("%-34s %5d %8.4f %8.4f %6s" % (label, len(vals), vals[0], vals[-1], moved))
    if max(vals) > 0.5 or (max(vals) - min(vals)) > 0.005:
        interesting.append((label, vals))

print("")
print("=== labels whose bar is above 50%% or moved ===")
for label, vals in interesting:
    print("%-34s min=%.4f max=%.4f  shots=%d" % (label, min(vals), max(vals), len(vals)))
    for name, frac in groups[label]:
        if frac is not None:
            print("    %-46s %.4f" % (name, frac))

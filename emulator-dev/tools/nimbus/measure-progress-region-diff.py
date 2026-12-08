# NIMBUS - region-level pixel diff for the 39% bar.
#
# The bar strip and the spinner are two separate regions of the PE
# "Downloading resources" splash.  If the spinner animates while the bar
# strip is byte-identical, the render loop and the animation clock are alive
# and only the progress VALUE is frozen.
#
# Usage: python -I nimbus-region-diff.py <shot1.png> [shot2.png ...]

import sys
from PIL import Image

BAR = (140, 318, 580, 350)     # progress bar + "39 %" text
SPIN = (330, 240, 395, 290)    # spinner arc (sweeps the area above the bar)


def load(path):
    return Image.open(path).convert("RGB")


def diff_count(a, b, box):
    ca = a.crop(box)
    cb = b.crop(box)
    if ca.size != cb.size:
        return -1
    pa = ca.load()
    pb = cb.load()
    n = 0
    for y in range(ca.size[1]):
        for x in range(ca.size[0]):
            if pa[x, y] != pb[x, y]:
                n += 1
    return n


def main():
    paths = sys.argv[1:]
    if len(paths) < 2:
        print("need >= 2 shots")
        return 2
    base = load(paths[0])
    print("base=%s size=%dx%d" % (paths[0], base.size[0], base.size[1]))
    print("shot  bar_changed  spin_changed  (vs base)")
    prev = None
    for p in paths:
        im = load(p)
        if im.size != base.size:
            print("%s size-mismatch" % p)
            continue
        b = diff_count(base, im, BAR)
        s = diff_count(base, im, SPIN)
        print("%-46s %6d  %6d" % (p.rsplit("\\", 1)[-1].rsplit("/", 1)[-1], b, s))
        if prev is not None:
            print("   prev-vs-this: bar=%d spin=%d" %
                  (diff_count(prev, im, BAR), diff_count(prev, im, SPIN)))
        prev = im
    return 0


if __name__ == "__main__":
    sys.exit(main())

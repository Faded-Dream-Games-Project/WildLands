#!/usr/bin/env python3
"""Screenshot regression for WildLands (stdlib + Pillow optional).

Compares a rendered screenshot with a committed baseline. Exact pixels differ
between machines and GL drivers, so both images are downscaled to a small
grayscale grid and compared by mean absolute difference; a real regression
(missing UI, black screen, wrong scene) far exceeds the threshold while
driver noise and small animation phase shifts stay under it.

    tools/compare_shots.py BASELINE SHOT [THRESHOLD]   compare, exit 1 on fail
    tools/compare_shots.py --stats A B                 print the diff only

Threshold: mean absolute difference per pixel, 0..255. The default (12) was
calibrated between two renders of the same scenes (<= 3) and renders of
different scenes (>= 60).
"""
import sys

GRID = 64  # comparison grid width; height follows the aspect ratio


def load(path):
    try:
        import PIL.Image
    except ImportError:  # pragma: no cover - CI images carry Pillow
        sys.exit("compare_shots.py needs Pillow (python3-pil)")
    img = PIL.Image.open(path).convert("L")
    h = max(1, round(img.height * GRID / img.width))
    small = img.resize((GRID, h), PIL.Image.BILINEAR)
    return list(small.getdata()), GRID, h


HOT = 48  # a cell this different is a real change, not driver noise


def diff(a, b):
    (da, wa, ha), (db, wb, hb) = load(a), load(b)
    if wa != wb or ha != hb:
        return 255.0, 1.0, "size mismatch"
    cells = [abs(x - y) for x, y in zip(da, db)]
    mean = sum(cells) / len(cells)
    hot = sum(1 for c in cells if c > HOT) / len(cells)
    return mean, hot, None


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    quiet = "--stats" in sys.argv
    if len(args) < 2:
        sys.exit(__doc__)
    mean, hot, why = diff(args[0], args[1])
    if quiet:
        print(f"{mean:.2f} hot={hot:.3f}")
        return
    limit = float(args[2]) if len(args) > 2 else 12.0
    name = args[1].rsplit("/", 1)[-1]
    if why:
        print(f"FAIL {name}: {why}")
        return 1
    # A scene passes when the average difference is small AND almost no cell
    # changed hard: a missing or moved widget trips the second even when the
    # first stays low.
    ok = mean <= limit and hot <= 0.02
    verdict = "ok" if ok else "FAIL"
    print(f"{verdict} {name}: difference {mean:.2f} (limit {limit:.0f}), "
          f"{hot:.1%} of cells changed hard (limit 2%)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

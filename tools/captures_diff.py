#!/usr/bin/env python3
"""Compares two folders of captures (tools/captures.sh) by the rule for a change of renderer.

    python3 tools/captures_diff.py A B
    python3 tools/captures_diff.py --self-test

A picture passes if no channel is off by more than 2 of 255, except in at most 0.1% of its pixels. For each PPM of A
or B it prints the name, the largest difference of a channel, how many pixels are over 2, their percentage, and ok or
LOOK. A picture that only one folder has is a LOOK too. Exits 1 if any says LOOK. Between two builds of one renderer,
use captures.sh: they must match byte for byte.
"""
import contextlib
import io
import os
import sys
import tempfile

from ppm2png import read_ppm

OFF = 2        # of 255: any channel may be off by this much
ONE_IN = 1000  # and one pixel in this many by more


def difference(a, b):
    """The largest difference of a channel, and how many pixels have one over OFF."""
    largest = over = 0
    for at in range(0, len(a), 3 * 1024):
        part_a, part_b = a[at:at + 3 * 1024], b[at:at + 3 * 1024]
        if part_a == part_b:
            continue  # nearly all of them are, and the loop below is slow
        off = [abs(p - q) for p, q in zip(part_a, part_b)]
        largest = max(largest, max(off))
        over += sum(max(pixel) > OFF for pixel in zip(off[0::3], off[1::3], off[2::3]))
    return largest, over


def compare(folder_a, folder_b):
    """Prints a line for each picture of A or B. True if there are any and all pass."""
    in_a, in_b = ({n for n in os.listdir(f) if n.endswith(".ppm")} for f in (folder_a, folder_b))
    names = sorted(in_a | in_b)
    passed = 0
    for name in names:
        if name not in in_a or name not in in_b:
            print(f"{name:28} only in the {'first' if name in in_a else 'second'} folder  LOOK")
            continue
        w, h, a = read_ppm(os.path.join(folder_a, name))
        w_b, h_b, b = read_ppm(os.path.join(folder_b, name))
        if (w, h) != (w_b, h_b):
            print(f"{name:28} {w}x{h} against {w_b}x{h_b}  LOOK")
            continue
        largest, over = difference(a, b)
        ok = over * ONE_IN <= w * h
        passed += ok
        print(f"{name:28} {largest:3} {over:8} {100 * over / (w * h):8.4f}%  {'ok' if ok else 'LOOK'}")
    print(f"{passed} of {len(names)} pass")
    return passed == len(names) > 0


def self_test():
    w, h = 40, 25  # 1000 pixels
    grey = b"\x64" * (w * h * 3)

    def changed(pixels, by):
        rgb = bytearray(grey)
        for p in range(pixels):
            rgb[p * 7 * 3 + 1] += by  # one channel, in pixels apart from each other
        return bytes(rgb)

    def run(b, only_b=None):  # what compare says of b, a picture or None, against the grey one
        with tempfile.TemporaryDirectory() as top:
            for name, picture in (("a", (w, h, grey)), ("b", b)):
                os.mkdir(os.path.join(top, name))
                if picture:
                    with open(os.path.join(top, name, "x.ppm"), "wb") as f:
                        f.write(b"P6\n%d %d\n255\n" % picture[:2] + picture[2])
            if only_b:
                open(os.path.join(top, "b", only_b), "wb").close()
            with contextlib.redirect_stdout(io.StringIO()):
                return compare(os.path.join(top, "a"), os.path.join(top, "b"))

    assert run((w, h, grey)), "identical"
    assert run((w, h, changed(1, 2))), "one channel off by 2"
    assert run((w, h, changed(100, -2))), "many channels off by 2"
    assert run((w, h, changed(1, 50))), "1 pixel in 1000 off by 50"
    assert not run((w, h, changed(2, 50))), "2 pixels in 1000 off by 50"
    assert not run((w, h, changed(2, -3))), "2 pixels in 1000 off by 3, darker"
    assert not run((h, w, grey)), "another size"
    assert not run(None), "a missing picture"
    assert not run((w, h, grey), only_b="y.ppm"), "a picture that only the second folder has"
    assert run((w, h, grey), only_b="y.txt"), "another file there"
    with tempfile.TemporaryDirectory() as empty, contextlib.redirect_stdout(io.StringIO()):
        assert not compare(empty, empty), "nothing to compare"
    print("captures_diff: self-test ok")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
    elif len(sys.argv) != 3:
        sys.exit("usage: captures_diff.py A B | --self-test")
    elif not compare(sys.argv[1], sys.argv[2]):
        sys.exit(1)


if __name__ == "__main__":
    main()

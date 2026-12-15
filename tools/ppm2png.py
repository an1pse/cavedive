#!/usr/bin/env python3
"""Convert a binary P6 PPM (as written by CAVEDIVE_SHOT) to an RGBA PNG."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png import write_png


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    pos = 0
    fields = []
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos)
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    pos += 1  # single whitespace byte after maxval
    if fields[0] != b"P6" or int(fields[3]) != 255:
        raise ValueError("expected 8-bit P6 PPM")
    w, h = int(fields[1]), int(fields[2])
    rgb = data[pos:pos + w * h * 3]
    if len(rgb) != w * h * 3:
        raise ValueError("truncated PPM")
    return w, h, rgb


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: ppm2png.py IN.ppm OUT.png")
    w, h, rgb = read_ppm(sys.argv[1])
    rgba = bytearray(w * h * 4)
    rgba[0::4] = rgb[0::3]
    rgba[1::4] = rgb[1::3]
    rgba[2::4] = rgb[2::3]
    rgba[3::4] = b"\xff" * (w * h)
    write_png(sys.argv[2], w, h, bytes(rgba))


if __name__ == "__main__":
    main()

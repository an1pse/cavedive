#!/usr/bin/env python3
"""Box models and their painted art. gen_atlas.py runs this: paint() draws the art into the atlas, and write_headers()
writes src/models_data.h and src/model_bounds.h. Never edit those headers by hand.

A model is a list of boxes in model units (1/16 of a block, 1 texel per unit for the world models). Each box face names
a texture (Tex), and the generator paints one patch of the atlas for every (texture, face size) pair, then packs them.
Boxes may share patches, so a row of keycaps costs one keycap's texels.

Where the art goes in the 256 x 256 atlas (x, y in pixels), outside everything gen_atlas.py draws:
  * x 128 to 255, y 0 to 255: the world models' region, packed in rows from the top by pack(). Their patches share it.
  * x 0 to 95, y 192 to 195: the gems of the beacon, one 16 px wide column per colour (MODEL_GEM_STRIDE), each with the
    patches gem_top, gem_side and gem_bottom of 4 px in a row. Colour 0 is the one the model's UVs name.
  * HELD_REGIONS: the held models' patches, 2 texels per model unit, packed into these rectangles in turn: x 0 to 127 below
    the font (y 96 to 191), the same width under the gems (y 196 to 255), the part of the world region that the world
    models leave free, and the 32 x 32 where the ladder sprite once sat.
Everything else, the blocks and the font above y 96, belongs to gen_atlas.py.

Held models are written in the mockup's frame, with y up and +z along the bit, and held() mirrors z: in the game the grip is
at the origin and the model points down -z, away from the viewer.
"""
import math
import os
import random
import zlib

LIT = 255
EMISSIVE = 200

BE = (217, 203, 168)
LB = (236, 226, 198)
SHD = (180, 166, 134)
RO = (196, 69, 44)
RD = (150, 48, 30)
GR = (150, 156, 164)
DG = (96, 100, 108)
DK = (46, 44, 42)
DM = (74, 77, 82)
STL = (120, 126, 134)
GN = (93, 255, 154)
AG = (220, 40, 30)
WD = (120, 82, 46)
SCR = (8, 22, 12)
BEACON_RGB = [(230, 80, 200), (80, 220, 230), (240, 220, 70), (150, 110, 255), (240, 240, 240), (255, 120, 90)]  # BEACON_RGB in vixx.h

REGION = 128, 0, 256, 248  # the model region: x0, y0, x1, y1. Under it is the strip of icons that gen_atlas.py draws.
HELD_REGIONS = [(0, 96, 128, 192), (0, 196, 128, 256), (64, 32, 96, 64)]  # where held art may go, besides what the world leaves
GEM_ORIGIN = 0, 192
GEM_STRIDE = 16
GEM_PATCH = 4
GEM_KINDS = {"gem_top": 0, "gem_side": 4, "gem_bottom": 8}  # x offsets inside a colour's column

FACES = ["nz", "pz", "nx", "px", "ny", "py"]  # the mesher's cube_faces order


def shade(c, k):
    return tuple(min(255, max(0, v * k)) for v in c[:3]) + tuple(c[3:])


# ---------------------------------------------------------------- painting

GLYPHS = {  # 3 x 5
    "A": ".#.|#.#|###|#.#|#.#", "B": "##.|#.#|##.|#.#|##.", "C": ".##|#..|#..|#..|.##", "D": "##.|#.#|#.#|#.#|##.",
    "E": "###|#..|##.|#..|###", "G": ".##|#..|#.#|#.#|.##", "I": "###|.#.|.#.|.#.|###", "K": "#.#|#.#|##.|#.#|#.#",
    "L": "#..|#..|#..|#..|###", "M": "#.#|###|###|#.#|#.#", "N": "##.|#.#|#.#|#.#|#.#", "O": ".#.|#.#|#.#|#.#|.#.",
    "R": "##.|#.#|##.|#.#|#.#", "S": ".##|#..|.#.|..#|##.", "T": "###|.#.|.#.|.#.|.#.", "V": "#.#|#.#|#.#|#.#|.#.",
    "0": "###|#.#|#.#|#.#|###", "3": "###|..#|.##|..#|###", "1": ".#.|##.|.#.|.#.|###", "2": "##.|..#|.#.|#..|###", "-": "...|...|###|...|...",
    ">": "#..|.#.|..#|.#.|#..", "_": "...|...|...|...|###", " ": "...|...|...|...|...", ".": "...|...|...|...|.#.",
}


class Canvas:
    def __init__(self, w, h, base):
        self.w, self.h = w, h
        self.px = [[tuple(base) + (LIT,) if len(base) == 3 else tuple(base) for _ in range(w)] for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = tuple(c) if len(c) == 4 else tuple(c) + (LIT,)

    def rect(self, x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.set(xx, yy, c)

    def mul(self, x, y, k):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = shade(self.px[y][x], k)

    def noise(self, rng, amount):
        for y in range(self.h):
            for x in range(self.w):
                self.mul(x, y, 1 + (rng.random() - 0.5) * 2 * amount)

    def bevel(self):
        for x in range(self.w):
            if self.h > 1:
                self.mul(x, 0, 1.1)
                self.mul(x, self.h - 1, 0.84)
        for y in range(self.h):
            if self.w > 1:
                self.mul(0, y, 1.06)
                self.mul(self.w - 1, y, 0.88)

    def seam(self, horizontal, at):
        if horizontal:
            if 0 < at < self.h - 1:
                for x in range(self.w):
                    self.mul(x, at, 0.68)
                    self.mul(x, at + 1, 1.07)
        elif 0 < at < self.w - 1:
            for y in range(self.h):
                self.mul(at, y, 0.68)
                self.mul(at + 1, y, 1.07)

    def screws(self):
        """2 x 2 screws in the corners of big faces, a pixel in each corner of small ones, a pixel at each end of thin ones."""
        screw = (58, 56, 52)
        if self.w >= 8 and self.h >= 8:
            for x, y in ((1, 1), (self.w - 3, 1), (1, self.h - 3), (self.w - 3, self.h - 3)):
                self.set(x, y, (200, 196, 180))
                self.set(x + 1, y, (118, 114, 102))
                self.set(x, y + 1, (118, 114, 102))
                self.set(x + 1, y + 1, (66, 62, 56))
        elif self.w >= 3 and self.h >= 3:
            for x, y in ((0, 0), (self.w - 1, 0), (0, self.h - 1), (self.w - 1, self.h - 1)):
                self.set(x, y, screw)
        elif self.w >= 4:  # a thin face: a bright and a dark pixel make a screw, two of them when there is room
            xs = (1, self.w - 3) if self.w >= 6 else ((self.w - 2) // 2,)
            for x in xs:
                self.set(x, self.h // 2, (200, 196, 180))
                self.set(x + 1, self.h // 2, screw)

    def scuffs(self, rng, density, chip):
        for _ in range(max(1, int(self.w * self.h * density))):
            x, y = rng.randrange(self.w), rng.randrange(self.h)
            if rng.random() < 0.6:  # worn edges first
                if rng.random() < 0.5:
                    x = 0 if x < self.w / 2 else self.w - 1
                else:
                    y = 0 if y < self.h / 2 else self.h - 1
            if rng.random() < 0.55:  # a chip shows the metal under the paint, half blended in so it doesn't speckle
                old = self.px[y][x]
                self.set(x, y, tuple((old[i] + chip[i]) / 2 for i in range(3)) + (old[3],))
            else:
                self.set(x, y, shade(self.px[y][x], 0.72))
        if self.w >= 6 and self.h >= 6:  # a scratch
            x, y = rng.randrange(self.w - 4), rng.randrange(self.h - 3)
            for i in range(4):
                self.set(x + i, y + i // 2, shade(self.px[y + i // 2][x + i], 1.22))

    def grime(self, amount):
        for y in range(self.h):
            k = 1 - amount * (y / max(1, self.h - 1)) ** 2
            for x in range(self.w):
                self.mul(x, y, k)

    def frame(self, x, y, w, h, c):
        """A recessed hatch: a dark outline with a light lip under it, and a latch pixel."""
        for i in range(w):
            self.set(x + i, y, c)
            self.set(x + i, y + h - 1, shade(c, 1.6))
        for j in range(h):
            self.set(x, y + j, c)
            self.set(x + w - 1, y + j, shade(c, 1.6))
        self.set(x, y, c)
        self.set(x + w - 2, y + h // 2, (190, 186, 170))

    def vent(self, x, y, w, h):
        for i in range(h):
            for xx in range(x, x + w):
                self.mul(xx, y + i, 0.5 if i % 2 == 0 else 1.08)

    def text(self, x, y, s, c):
        for i, ch in enumerate(s):
            for r, row in enumerate(GLYPHS[ch].split("|")):
                for q, bit in enumerate(row):
                    if bit == "#":
                        self.set(x + i * 4 + q, y + r, c)


def at(v, size):
    return v if v >= 0 else size + v


def k_panel(w, h, rng, base=BE, screws=False, seams=(), scuff=0.05, grime=0.0, chip=STL, bevel=True, noise=0.035,
            ops=()):
    c = Canvas(w, h, base)
    c.noise(rng, noise)
    for direction, f in seams:
        c.seam(direction == "h", int((h if direction == "h" else w) * f))
    if bevel:
        c.bevel()
    for op in ops:  # what the wear may cover: grilles and rivets
        kind = op[0]
        if kind == "vent":
            c.vent(at(op[1], w), at(op[2], h), op[3], op[4])
        elif kind == "rivets":  # a row of rivets along the top and bottom edges, every op[1] texels
            for x in range(2, w - 1, op[1]):
                for y in (1, h - 2):
                    c.set(x, y, (206, 200, 186))
                    c.set(x + 1, y, (58, 54, 50))
    c.scuffs(rng, scuff, chip)
    if grime:
        c.grime(grime)
    for op in ops:  # what stays crisp over the wear: stencils, lamps and hatches
        kind = op[0]
        if kind == "text":
            c.text(at(op[1], w), at(op[2], h), op[3], op[4])
        elif kind == "led":
            c.set(at(op[1], w), at(op[2], h), op[3])
        elif kind == "rect":
            c.rect(at(op[1], w), at(op[2], h), op[3], op[4], op[5])
        elif kind == "frame":
            c.frame(at(op[1], w), at(op[2], h), op[3], op[4], op[5])
    if screws:  # last, so that no chip eats a one-pixel screw
        c.screws()
    return c


def k_plate(w, h, rng):
    """A blank dark plate on beige. The owner wants no words on it."""
    c = k_panel(w, h, rng, BE, seams=(), scuff=0.03)
    c.rect(3, 0, w - 6, h, DM)
    c.rect(4, 1, w - 8, h - 2, DK)
    for x in (1, w - 2):
        c.set(x, h // 2, (60, 58, 54))
    return c


def k_screen(w, h, rng):
    """Lines of glowing dashes for text, and a cursor. The owner wants no words on it."""
    c = Canvas(w, h, SCR)
    for y in range(1, h, 2):
        for x in range(w):
            c.mul(x, y, 0.8)
    y = 1
    while y < h - 1:
        x = 2
        while x < w - 3:
            run = rng.randint(2, 5)
            for i in range(run):
                c.set(x + i, y, GN + (EMISSIVE,))
            x += run + rng.randint(1, 2)
            if rng.random() < 0.12:
                break
        y += 2
    c.rect(w - 4, h - 2, 2, 1, GN + (EMISSIVE,))  # the cursor
    c.set(0, 0, (60, 100, 76))  # a glint
    return c


def k_glass_edge(w, h, rng):
    c = Canvas(w, h, (20, 30, 24))
    c.noise(rng, 0.2)
    c.set(0, 0, (70, 100, 80))
    c.set(w - 1, h - 1, (4, 10, 6))
    return c


def k_tray(w, h, rng):
    """The keyboard's tray, with a dark well under every key."""
    c = k_panel(w, h, rng, SHD, scuff=0.04)
    for col in range(12):
        for row in range(3):
            for dy in range(4):
                for dx in range(4):
                    c.mul(2 + 3 * col - 1 + dx, 2 + 3 * row - 1 + dy, 0.6)
    return c


def k_keytop(w, h, rng, base=LB, v=0):
    """A keycap's top, 4 worn variants: v picks where the finger rubbed it shiny or grimed it. Different keys use different v."""
    c = Canvas(w, h, base)
    c.noise(rng, 0.04)
    c.rect(0, 0, w, 1, shade(base, 1.1))
    c.rect(0, h - 1, w, 1, shade(base, 0.8))
    if w > 1:
        c.rect(w - 1, 0, 1, h, shade(base, 0.86))
    x, y = v % 2, (v // 2) % 2
    if w > 1 and h > 1:
        c.set(x, y, shade(base, 1.2 if v in (0, 3) else 0.62))  # a shiny rub or a dark smudge
        c.set(w - 1 - x, h - 1 - y, shade(base, 0.7 if v != 1 else 1.18))
    return c


def k_keyside(w, h, rng, base=LB, v=0):
    c = Canvas(w, h, shade(base, 0.82))
    c.noise(rng, 0.05)
    if h > 1:
        c.rect(0, 0, w, 1, shade(base, 0.7))
    if w > 1:
        c.rect(w - 1, 0, 1, h, shade(base, 0.62))
    if v >= 2 and w > 1:
        c.set(0, h - 1, shade(base, 0.5))  # grime at the foot
    return c


def k_hazard(w, h, rng):
    """A dark plinth side with a dashed warning stripe and a rivet row."""
    c = k_panel(w, h, rng, DK, scuff=0.06, noise=0.06)
    for x in range(w):
        if (x // 4) % 2 == 0:
            c.set(x, h // 2, RO)
    for x in range(3, w, 8):
        c.set(x, 0, (150, 150, 146))
    return c


def k_base(w, h, rng):
    """The side of the machine's base slab, one texel tall: four foot pads (two show on each side, one at each end, dark steel
    with a bright top edge) and a deep shadowed recess between them."""
    c = Canvas(w, h, DK)
    pad = min(8, w // 4)
    for x in range(w):
        if x < pad or x >= w - pad:
            c.set(x, 0, shade(DM, 1.2 if x in (0, w - 1) else 1.0 + 0.08 * ((x + 1) % 2)))
        else:
            c.set(x, 0, shade((24, 22, 22), 0.9 + 0.2 * rng.random()))
    for x in (2, w - 3):
        c.set(x, 0, (150, 150, 146))  # a bolt in each pad
    c.set(pad, 0, (10, 10, 10))
    c.set(w - 1 - pad, 0, (10, 10, 10))
    return c


def k_hood_in(w, h, rng):
    """The inside of the hood: dark, soot-streaked."""
    c = k_panel(w, h, rng, (88, 84, 74), scuff=0.08, noise=0.08, chip=STL)
    c.grime(0.4)
    return c


def k_post(w, h, rng, base=BE):
    c = k_panel(w, h, rng, base, seams=(("h", 0.5),), scuff=0.18, chip=STL)
    return c


def k_flame(w, h, rng):
    """Emissive: orange at the glass, hotter toward the middle, with a bright wick up the centre and a glint on the glass."""
    c = Canvas(w, h, (255, 135, 45, EMISSIVE))
    for y in range(h):
        for x in range(w):
            d = abs(x - (w - 1) / 2) / max(1, w / 2) + abs(y - (h - 1) * 0.6) / max(1, h / 2)
            c.set(x, y, (235, 165, 70, EMISSIVE) if d < 0.7 else (215, 110, 40, EMISSIVE) if d < 1.1 else (170, 70, 24, EMISSIVE))
    for _ in range(max(1, w * h // 10)):
        c.set(rng.randrange(w), rng.randrange(h), (250, 200, 110, EMISSIVE))
    if w >= 3 and h >= 4:  # the hot core: a white-yellow wick with a blue-white root and a dark stem under it
        for y in range(1, h - 2):
            c.set((w - 1) // 2, y, (255, 214, 120, EMISSIVE))
            if w >= 4:
                c.set(w // 2, y, (255, 190, 90, EMISSIVE))
        c.set((w - 1) // 2, h - 2, (150, 190, 255, EMISSIVE))
        c.set(0, h - 1, (120, 50, 22, EMISSIVE))
        c.set(w - 1, h - 1, (120, 50, 22, EMISSIVE))
    if w >= 3 and h >= 3:
        c.set(0, 0, (255, 235, 200, EMISSIVE))  # a glint on the glass
        c.set(0, 1, (240, 200, 140, EMISSIVE))
        c.set(1, 0, (240, 200, 140, EMISSIVE))
    return c


def k_diffuser(w, h, rng):
    """The ceiling light's panel, emissive and warm: a hot middle, a darker rim and two ribs across it."""
    c = Canvas(w, h, (255, 214, 150, EMISSIVE))
    for y in range(h):
        for x in range(w):
            edge = min(x, y, w - 1 - x, h - 1 - y)
            col = (214, 140, 70) if edge == 0 else (255, 236, 196) if edge >= 2 else (255, 214, 150)
            k = 0.86 if h >= 6 and y in (h // 3, h - 1 - h // 3) else 1 + (rng.random() - 0.5) * 0.06
            c.set(x, y, shade(col + (EMISSIVE,), k)[:3] + (EMISSIVE,))
    return c


def k_soot(w, h, rng):
    c = Canvas(w, h, (40, 34, 30))
    c.noise(rng, 0.25)
    for _ in range(max(1, w * h // 6)):
        c.set(rng.randrange(w), rng.randrange(h), (22, 18, 16))
    return c


def k_ribs(w, h, rng):
    """The beacon's post: a gripped, ribbed dark post."""
    c = Canvas(w, h, (62, 60, 58))
    for y in range(h):
        for x in range(w):
            c.mul(x, y, 1.3 if y % 2 == 0 else 0.85)
    c.noise(rng, 0.06)
    c.set(0, 0, (110, 112, 120))
    return c


def k_wood(w, h, rng, plank=2, base=WD):
    c = Canvas(w, h, base)
    for y in range(h):
        k = 1 + ((y // plank) % 3 - 1) * 0.08
        for x in range(w):
            c.mul(x, y, k)
        if y % plank == plank - 1 and y < h - 1:
            for x in range(w):
                c.mul(x, y, 0.62)
    c.noise(rng, 0.05)
    for _ in range(max(2, w * h // 12)):  # grain
        x, y = rng.randrange(w), rng.randrange(h)
        for i in range(rng.randint(2, 4)):
            c.mul(x + i, y, 0.8)
    for y in range(0, h, plank):  # nails
        c.set(0, y, (170, 170, 168))
        c.set(w - 1, y, (170, 170, 168))
    return c


def k_crate_in(w, h, rng):
    c = k_wood(w, h, rng, plank=2, base=(70, 52, 36))
    for y in range(1, h - 1):
        for x in range(1, w - 1):
            c.set(x, y, shade((36, 28, 22), 1 + (rng.random() - 0.5) * 0.4))
    for _ in range(w * h // 8):
        c.set(rng.randrange(1, w - 1), rng.randrange(1, h - 1), (96, 76, 48))  # straw
    return c


def k_agate(w, h, rng, seed=0):
    c = Canvas(w, h, (150, 30, 20))
    for y in range(h):
        for x in range(w):
            t = (math.sin(((x + 3 * seed) * 0.9 + (y + seed) * 0.5 + 3 * math.sin((y + seed) * 0.6 + x * 0.3)) * 1.3) + 1) / 2
            c.set(x, y, (70 + 155 * t, 8 + 40 * t, 12 + 20 * t))
    for _ in range(max(1, w * h // 7)):
        c.set(rng.randrange(w), rng.randrange(h), (255, 205, 190))
    c.bevel()
    return c


def k_bracket(w, h, rng):
    c = Canvas(w, h, DM)
    c.noise(rng, 0.08)
    c.bevel()
    c.set(w // 2, h // 2, (170, 172, 176))
    c.set(w // 2, min(h - 1, h // 2 + 1), (30, 30, 32))
    c.scuffs(rng, 0.1, GR)
    return c


def k_slat(w, h, rng):
    c = Canvas(w, h, RO)
    c.noise(rng, 0.05)
    c.bevel()
    c.scuffs(rng, 0.08, shade(RO, 1.3))
    return c



def k_cell(w, h, rng):
    """A glowing green cell: a bright core in a darker rim."""
    c = Canvas(w, h, (60, 205, 120, EMISSIVE))
    c.rect(0, 0, w, 1, (34, 150, 86, EMISSIVE))
    c.rect(0, h - 1, w, 1, (34, 150, 86, EMISSIVE))
    for y in range(h):
        for x in range(w):
            if 0 < x < w - 1 and 0 < y < h - 1 and rng.random() < 0.5:
                c.set(x, y, (180, 255, 210, EMISSIVE))
    c.set(0, 0, (34, 150, 86, EMISSIVE))
    c.set(w - 1, h - 1, (180, 255, 210, EMISSIVE))
    return c


def k_steel(w, h, rng, spiral=True, base=STL):
    """The bit: steel with spiral grooves, a bright edge and a worn tip."""
    c = Canvas(w, h, base)
    c.noise(rng, 0.05)
    if spiral:
        for y in range(h):
            for x in range(w):
                d = (x + y) % 4
                c.mul(x, y, 0.62 if d == 0 else 1.12 if d == 1 else 1.0)
    else:
        c.bevel()
    c.scuffs(rng, 0.08, (200, 206, 214))
    return c


def k_hose(w, h, rng):
    """A ribbed hose, ribs across its long side."""
    c = Canvas(w, h, (40, 40, 40))
    for y in range(h):
        for x in range(w):
            along = y if h >= w else x
            c.mul(x, y, 1.45 if along % 3 == 0 else 0.85)
    c.noise(rng, 0.06)
    return c


def k_warn(w, h, rng):
    """Warning stripes, red-orange on dark."""
    c = Canvas(w, h, DK)
    for y in range(h):
        for x in range(w):
            if ((x + y) // 2) % 2 == 0:
                c.set(x, y, RO)
    c.noise(rng, 0.06)
    c.scuffs(rng, 0.06, GR)
    return c


def k_fin(w, h, rng):
    """A cooling fin, darkened by heat toward one end."""
    c = Canvas(w, h, DM)
    c.noise(rng, 0.07)
    for y in range(h):
        for x in range(w):
            far = (x / max(1, w - 1)) if w >= h else (y / max(1, h - 1))
            c.mul(x, y, 1 - 0.55 * far)
            if rng.random() < 0.06 * far:
                c.set(x, y, (150, 70, 36))
    c.bevel()
    return c


def k_agate_glow(w, h, rng, seed=0):
    """Banded red agate that glows."""
    c = Canvas(w, h, (150, 30, 20, EMISSIVE))
    for y in range(h):
        for x in range(w):
            t = (math.sin(((x + 3 * seed) * 0.9 + (y + seed) * 0.5 + 3 * math.sin((y + seed) * 0.6 + x * 0.3)) * 1.3) + 1) / 2
            c.set(x, y, (110 + 145 * t, 20 + 70 * t, 14 + 40 * t, EMISSIVE))
    for _ in range(max(1, w * h // 7)):
        c.set(rng.randrange(w), rng.randrange(h), (255, 225, 205, EMISSIVE))
    return c


def k_gem_white(w, h, rng):
    """The held beacon's gem: white, glowing, cut in facets. Four triangular facets meet at the centre, each a tone darker as it
    turns from the light in the upper left, with a bright rim on the two lit edges, a bright table at the centre, and a few sparkles."""
    tones = [(255, 255, 255, EMISSIVE), (226, 233, 249, EMISSIVE), (192, 205, 238, EMISSIVE), (150, 168, 214, EMISSIVE)]
    c = Canvas(w, h, tones[1])
    cx, cy = (w - 1) / 2, (h - 1) / 2
    for y in range(h):
        for x in range(w):
            dx, dy = x - cx, y - cy
            if abs(dx) >= abs(dy):
                t = 1 if dx < 0 else 3  # the left facet is lit, the right one is in shade
            else:
                t = 0 if dy < 0 else 2
            c.set(x, y, tones[t])
    for x in range(w):  # the lit rim and the shaded rim
        c.set(x, 0, tones[0])
        c.set(x, h - 1, shade(tones[3], 0.9))
    for y in range(h):
        c.set(0, y, tones[0])
        c.set(w - 1, y, shade(tones[3], 0.9))
    c.set(0, h - 1, tones[2])
    c.set(w - 1, 0, tones[2])
    if w >= 4:
        for x in range(w // 2 - 1, w // 2 + 1):  # the table
            for y in range(h // 2 - 1, h // 2 + 1):
                c.set(x, y, tones[0])
    for _ in range(max(1, w * h // 16)):
        c.set(rng.randrange(1, max(2, w - 1)), rng.randrange(1, max(2, h - 1)), tones[0])
    return c


RUNG_TEXELS = (3, 9, 15, 21)  # where the held ladder's four rungs sit along a 26 texel rail, the same from either end


def k_rail(w, h, rng):
    """A ladder rail: beige, with a seam and a rivet at each rung, worn at the edges. A rail is 26 texels long (the held ladder's)."""
    c = k_panel(w, h, rng, BE, scuff=0.08, chip=STL, grime=0.2)
    along_x = w >= h
    n = w if along_x else h
    if n == 26:
        for p in RUNG_TEXELS:
            for q in (p, p + 1):  # a rivet two texels wide at each rung, in the middle of the rail's width
                if along_x:
                    c.set(q, h // 2, (60, 58, 54) if q == p + 1 else (206, 200, 186))
                else:
                    c.set(w // 2, q, (60, 58, 54) if q == p + 1 else (206, 200, 186))
            if along_x:
                c.mul(p - 1, 0, 0.7)
                c.mul(p - 1, h - 1, 0.7)
            else:
                c.mul(0, p - 1, 0.7)
                c.mul(w - 1, p - 1, 0.7)
    return c


KINDS = {"panel": k_panel, "plate": k_plate, "screen": k_screen, "glass_edge": k_glass_edge, "tray": k_tray,
         "keytop": k_keytop, "keyside": k_keyside, "hazard": k_hazard, "base": k_base, "hood_in": k_hood_in, "post": k_post,
         "flame": k_flame, "soot": k_soot, "ribs": k_ribs, "wood": k_wood, "crate_in": k_crate_in,
         "agate": k_agate, "bracket": k_bracket, "slat": k_slat, "cell": k_cell, "steel": k_steel, "hose": k_hose,
         "warn": k_warn, "fin": k_fin, "agate_glow": k_agate_glow, "gem_white": k_gem_white, "rail": k_rail,
         "diffuser": k_diffuser}


def gem_canvas(kind, rgb):
    """A 4 x 4 facet of a gem, emissive. A gem is lit from the upper left."""
    light = tuple(min(255, c * 1.25 + 30) for c in rgb)
    dark = tuple(c * 0.55 for c in rgb)
    c = Canvas(GEM_PATCH, GEM_PATCH, rgb + (EMISSIVE,))
    for y in range(GEM_PATCH):
        for x in range(GEM_PATCH):
            if kind == "gem_top":
                col = light if x + y < 3 else dark if x + y > 3 else rgb
            elif kind == "gem_side":
                col = light if x == 0 or y == 0 else dark if x == 3 or y == 3 else rgb
            else:
                col = dark if x + y > 2 else shade(rgb, 0.75)
            c.set(x, y, tuple(col) + (EMISSIVE,))
    if kind != "gem_bottom":
        c.set(1, 1, (255, 255, 255, EMISSIVE))
    return c


# ---------------------------------------------------------------- patches and boxes

class Tex:
    def __init__(self, kind, cap=None, exact=False, **kw):
        self.kind, self.cap, self.exact, self.kw = kind, cap, exact, kw
        self.key = (kind, cap, exact, tuple(sorted(kw.items())))


class Patch:
    def __init__(self, tex, w, h):
        self.tex, self.w, self.h = tex, w, h
        self.x = self.y = None
        self.fixed = None
        self.held = texels_per_unit > 1  # held art goes into HELD_REGIONS
        self.late = late


patches = {}
texels_per_unit = 1  # texels per model unit of the model being built: 1 for the world's, 2 for the held ones
late = False  # whether the model being built came after the art was first packed
# Models added since. Their new patches are packed below everything else, so that no older art moves in the atlas.
LATE_MODELS = {"ROOM_LIGHT"}


def patch_for(tex, w, h):
    if tex.cap and tex.exact:
        w, h = tex.cap
    elif tex.cap:
        w, h = min(w, tex.cap[0]), min(h, tex.cap[1])
    key = tex.key + (w, h)
    if key not in patches:
        patches[key] = Patch(tex, w, h)
    return patches[key]


def ceil_units(v):
    return max(1, int(math.ceil(v - 1e-9)))


class Box:
    def __init__(self, lo, size, faces, part="PART_BODY"):
        self.lo = tuple(float(v) for v in lo)
        self.hi = tuple(self.lo[a] + size[a] for a in range(3))
        self.part = part
        sx, sy, sz = (ceil_units(s * texels_per_unit) for s in size)
        dims = [(sx, sy), (sx, sy), (sz, sy), (sz, sy), (sx, sz), (sx, sz)]
        self.faces = []
        for name, (w, h) in zip(FACES, dims):
            tex = faces.get(name) or (faces.get("sides") if name in ("nx", "px", "nz", "pz") else None) or faces["all"]
            self.faces.append(patch_for(tex, w, h))


def box(lo, size, all=None, **faces):
    faces["all"] = all
    return Box(lo, size, faces)


def gem_box(lo, size):
    boxf = Box.__new__(Box)
    boxf.lo = tuple(float(v) for v in lo)
    boxf.hi = tuple(boxf.lo[a] + size[a] for a in range(3))
    boxf.part = "PART_GEM"
    kinds = ["gem_side"] * 4 + ["gem_bottom", "gem_top"]
    boxf.faces = []
    for kind in kinds:
        key = (kind, None, False, ())
        if key not in patches:
            p = Patch(Tex(kind), GEM_PATCH, GEM_PATCH)
            p.fixed = GEM_ORIGIN[0] + GEM_KINDS[kind], GEM_ORIGIN[1]
            patches[key] = p
        boxf.faces.append(patches[key])
    return boxf


UNDER = Tex("panel", cap=(8, 8), exact=True, base=DM, scuff=0.12, bevel=False, noise=0.1)  # faces that look at the floor or at another box


def lamp_def():
    """The lamp as (lo, size, faces): the one definition behind the world's lamp and the held one. y is up, and the origin is the
    middle of the model's footprint."""
    steel_base = Tex("panel", base=DK, screws=True, scuff=0.1, chip=GR)
    frame = (118, 98, 70)  # a deeper beige than the machine's: the lamp lights itself, and a pale paint would clip to white
    plate = Tex("panel", base=frame, screws=True, seams=(("h", 0.5),), scuff=0.14, chip=DK)
    cap = Tex("panel", base=(170, 56, 34), screws=True, scuff=0.14, chip=DK)
    cap2 = Tex("panel", base=RD, scuff=0.12, chip=RO, seams=(("v", 0.5),))
    knob = Tex("panel", base=DG, scuff=0.2, chip=GR)
    post = Tex("post", base=frame)
    out = [
        ((-3, -8, -3), (6, 1, 6), dict(all=steel_base, ny=UNDER)),
        ((-3, -7, -3), (6, 1, 6), dict(all=plate, ny=UNDER)),
        ((-2, -6, -2), (4, 5, 4), dict(all=Tex("flame"))),  # its texture carries the hot core
        ((-3, -1, -3), (6, 1, 6), dict(all=cap, ny=Tex("soot"))),
        ((-2, 0, -2), (4, 1, 4), dict(all=cap2, ny=UNDER)),
        ((-1, 1, -1), (2, 1, 2), dict(all=knob, ny=UNDER)),
    ]
    for x in (-3, 2):
        for z in (-3, 2):
            out.append(((x, -6, z), (1, 5, 1), dict(all=post, ny=UNDER, py=UNDER)))
    return out


def beacon_def():
    """The beacon the same way. The gem is None, since the world's gem is lit in the colour of the beacon and the held one is white."""
    foot = Tex("panel", base=(66, 64, 62), screws=True, scuff=0.3, chip=GR, noise=0.12, ops=(("rivets", 2),))
    collar = Tex("panel", base=(124, 128, 136), screws=True, scuff=0.12, chip=GR, seams=(("h", 0.5),))
    underside = Tex("panel", base=DM, screws=True, scuff=0.12, chip=GR, noise=0.1, grime=0.3)  # the collar's, seen from the floor
    return [
        ((-2.5, -8, -2.5), (5, 1, 5), dict(all=foot, ny=UNDER)),
        ((-1, -7, -1), (2, 3, 2), dict(all=Tex("ribs"), ny=UNDER, py=UNDER)),
        ((-2.5, -4, -2.5), (5, 2, 5), dict(all=collar, ny=underside)),
        ((-2, -2, -2), (4, 4, 4), None),
    ]


def build_lamp():
    return [box(lo, size, **f) for lo, size, f in lamp_def()]


def held_from(defs, dy, dz, gem=None):
    """A held model from the world's definition: raised by dy and pushed out by dz in front of the hand, painted at 2 texels per unit."""
    out = []
    for lo, size, f in defs:
        if f is None:
            out.append(hbox(lo[0], lo[1] + dy, lo[2] + dz, *size, all=gem))
        else:
            out.append(hbox(lo[0], lo[1] + dy, lo[2] + dz, *size, **f))
    return out


def build_cache():
    wood = Tex("wood", plank=2)
    inside = Tex("crate_in")
    bracket = Tex("bracket")
    hinge = Tex("bracket")
    b = [
        box((-4, -8, -3), (8, 4, 6), all=wood, py=inside, ny=UNDER),
        box((-5, -4, 2), (10, 3, 1), all=Tex("wood", plank=3, base=(96, 70, 44)), ny=UNDER),
    ]
    for x in (-5, 3):
        for z in (-4, 2):
            b.append(box((x, -8, z), (2, 3, 2), all=bracket, ny=UNDER))
    for x in (-4, 2):
        b.append(box((x, -5, 3), (2, 2, 1), all=hinge))
    chunks = [((-4, -4, -2), (3, 3, 3)), ((-1, -4, -2), (3, 3, 3)), ((2, -4, -1), (2, 3, 3)), ((-3, -4, 1), (3, 2, 1)),
              ((-2, -1, -1), (3, 2, 3)), ((1, -8, -6), (2, 2, 2))]
    for i, (lo, size) in enumerate(chunks):
        b.append(box(lo, size, all=Tex("agate", seed=i)))
    return b


def build_beacon():
    return [gem_box(lo, size) if f is None else box(lo, size, **f) for lo, size, f in beacon_def()]


def build_machine():
    """Beige terminal on a dark plinth, facing +z. Built in a 48 x 48 x 48 cube with the origin at its low corner, then
    moved so that it spans -8 to 40 units, the cube of 3 cells that starts at the centre of the first."""
    out = []

    def m(lo, size, **faces):
        out.append(box((lo[0] - 8, lo[1] - 8, lo[2] - 8), size, **faces))

    body_front = Tex("panel", base=BE, screws=True, seams=(("v", 0.5),), scuff=0.07, grime=0.35)
    body_back = Tex("panel", base=BE, screws=True, seams=(("h", 0.6),), scuff=0.07, grime=0.3,
                    ops=(("vent", 6, 4, 20, 8), ("text", -14, -6, "MK-1", DK), ("led", -4, 3, RO), ("led", -6, 3, GN + (EMISSIVE,))))
    body_side = Tex("panel", base=BE, seams=(("h", 0.5),), scuff=0.1, grime=0.3)
    beige_top = Tex("panel", base=BE, scuff=0.1)
    bevel = Tex("panel", base=LB, scuff=0.08, noise=0.03)
    bevel_edge = Tex("panel", base=LB, seams=(("v", 0.3),), scuff=0.1)
    dark_top = Tex("panel", base=DK, scuff=0.1, noise=0.07)
    foot = Tex("base")
    back_face = Tex("panel", base=BE, screws=True, seams=(("h", 0.5),), scuff=0.1, grime=0.3, chip=STL,
                    ops=(("vent", 4, 4, 16, 8), ("vent", 28, 4, 16, 8), ("text", 20, 13, "MK-1", DK)))  # seen through the slot behind the monitors

    # The base slab and the back plate close the model's silhouette along y and z. Rock lies flush against the back and the
    # floor, and its faces there are culled, so a gap in the model would show the void behind it. See check_closed.
    m((0, 0, 0), (48, 1, 48), all=UNDER, sides=foot)
    m((2, 1, 0), (44, 29, 1), all=UNDER)  # the part behind the body
    edge = Tex("panel", base=BE, screws=True, scuff=0.1, grime=0.4, chip=STL, seams=(("h", 0.5),))
    for x in (0, 46):  # its ends, which show beside the body
        m((x, 1, 0), (2, 29, 1), all=edge)
    m((0, 30, 0), (48, 18, 1), all=UNDER, pz=back_face)  # the part above it shows through the slot behind the monitors
    m((0, 1, 1), (48, 3, 47), sides=Tex("hazard"), py=dark_top, ny=UNDER)
    m((2, 4, 1), (44, 26, 35), pz=body_front, nz=body_back, nx=body_side, px=body_side, py=beige_top, ny=UNDER)
    m((3, 30, 2), (42, 2, 32), all=bevel_edge, py=bevel, ny=UNDER)

    backing = Tex("panel", base=RD, seams=(("v", 0.5),), scuff=0.08, chip=RO, noise=0.06)
    backing_edge = Tex("panel", base=RD, scuff=0.1)
    slat = Tex("slat")
    for x_back, x_slat, outward in ((1, 0, "nx"), (46, 47, "px")):
        m((x_back, 4, 4), (1, 26, 28), all=backing_edge, **{outward: backing})
        for i in range(5):
            m((x_slat, 7 + 5 * i, 6), (1, 2, 24), all=slat)

    # The hood around the screen, and the bezel and glass in it.
    hood_out = Tex("panel", base=BE, screws=True, scuff=0.1, seams=(("h", 0.5),))
    hood_edge = Tex("panel", base=SHD, scuff=0.12)
    hood_in = Tex("hood_in")
    m((5, 30, 36), (38, 2, 8), all=hood_edge, py=hood_out, pz=hood_out, ny=hood_in)
    m((7, 12, 36), (34, 2, 8), all=hood_edge, pz=hood_out, py=hood_in,
      ny=Tex("panel", base=SHD, screws=True, scuff=0.15, grime=0.4, noise=0.08))  # seen from the keyboard, looking up
    m((5, 12, 36), (2, 18, 8), all=hood_edge, nx=hood_out, px=hood_in, pz=hood_out)
    m((41, 12, 36), (2, 18, 8), all=hood_edge, px=hood_out, nx=hood_in, pz=hood_out)
    bezel = Tex("panel", base=DK, screws=True, scuff=0.07, noise=0.08, ops=(("led", -2, -2, RO),))
    m((7, 14, 36), (34, 16, 1), all=Tex("panel", base=DK, scuff=0.1), pz=bezel)
    m((9, 16, 37), (30, 12, 1), all=Tex("glass_edge"), pz=Tex("screen"))

    # The keyboard shelf, its end blocks and its keys.
    shelf_front = Tex("panel", base=BE, seams=(("v", 0.25), ("v", 0.5), ("v", 0.75)), scuff=0.1, grime=0.3)
    shelf_side = Tex("panel", base=BE, scuff=0.12)
    m((4, 4, 36), (40, 5, 12), all=shelf_side, pz=shelf_front, py=Tex("tray"), ny=UNDER)
    red = Tex("panel", base=RO, screws=True, scuff=0.1, chip=STL, seams=(("h", 0.5),))
    for x in (0, 44):
        m((x, 4, 36), (4, 5, 12), all=red, ny=UNDER)
    for row in range(3):
        for col in range(12):
            base = RO if row == 2 and col >= 9 or (row, col) in ((0, 0), (1, 5)) else LB  # a few keys dyed red-orange
            v = (row * 5 + col * 3) % 4
            m((6 + 3 * col, 9, 38 + 3 * row), (2, 1, 2), all=Tex("keyside", base=base, v=v), py=Tex("keytop", base=base, v=v))

    # The deck over the keyboard, and the twin monitors rising behind it.
    deck_top = Tex("panel", base=BE, screws=True, seams=(("v", 0.5),), scuff=0.07,
                   ops=(("vent", 3, 3, 16, 8), ("led", -5, 3, RO), ("led", -8, 3, GN + (EMISSIVE,)), ("led", -11, 3, AG)))
    m((3, 32, 20), (42, 7, 14), all=Tex("panel", base=BE, scuff=0.1), pz=Tex("plate"), py=deck_top, nz=Tex("panel", base=SHD, screws=True, scuff=0.12, grime=0.3), ny=UNDER)
    mon_front = Tex("panel", base=BE, screws=True, seams=(("h", 0.5),), scuff=0.08, ops=(("led", -3, 1, GN + (EMISSIVE,)),))
    mon_back = Tex("panel", base=BE, scuff=0.08, seams=(("h", 0.4),), ops=(("vent", 3, 3, 12, 6), ("rect", 14, -4, 3, 2, DK)))
    mon_side = Tex("panel", base=BE, seams=(("v", 0.5),), scuff=0.1, ops=(("vent", 3, 3, 10, 6),))
    mon_top = Tex("panel", base=BE, screws=True, scuff=0.07, ops=(("vent", 4, 4, 12, 8),))
    for x in (3, 25):
        m((x, 32, 4), (20, 16, 16), pz=mon_front, nz=mon_back, nx=mon_side, px=mon_side, py=mon_top, ny=UNDER)
        m((x + 2, 39, 20), (16, 8, 1), all=Tex("glass_edge"), pz=Tex("screen"))
    m((23, 34, 8), (2, 5, 8), all=Tex("panel", base=SHD, seams=(("h", 0.5),), scuff=0.15))
    return out



def build_room_light():
    """A flat beige frame against the ceiling and a warm panel below it, in the machine's style. The cell's top is at y = 8."""
    frame = Tex("panel", base=BE, screws=True, scuff=0.07, seams=(("h", 0.5),))
    edge = Tex("panel", base=SHD, scuff=0.1)
    return [
        box((-6, 7, -6), (12, 1, 12), all=edge, ny=frame, py=UNDER),
        box((-4, 6, -4), (8, 1, 8), all=Tex("diffuser"), py=UNDER),
    ]


# ---------------------------------------------------------------- the held models

def hbox(x, y, z, w, h, l, all=None, part="PART_BODY", **faces):
    """A box of a held model, written as in the mockup (y up, +z along the bit) and mirrored in z: the bit end is the nz face."""
    faces["all"] = all
    return Box((x, y, -(z + l)), (w, h, l), faces, part)


def build_drill(t):
    L = [10, 14, 17][t]
    W = [4.5, 5, 5.5][t]
    H = [4, 4.5, 5][t]
    w, h = W / 2, H / 2
    body = (200, 188, 156) if t == 2 else BE
    mark = str(t + 1)  # stencilled where the plates and the cells leave the side bare, near its back end
    out = []

    def P(*a, **kw):
        out.append(hbox(*a, **kw))

    # The receiver, with the tier stencilled on both sides, and its back flush (tier 0) or hidden by the battery.
    side_a = Tex("panel", base=body, screws=True, seams=(("v", 0.62),), scuff=0.1, grime=0.3, chip=STL, ops=(("text", -4, 2, mark, DK), ("frame", 1, 2, 9, 5, DK), ("vent", 11, 4, 3, 3)))
    side_b = Tex("panel", base=body, screws=True, seams=(("v", 0.4),), scuff=0.1, grime=0.3, chip=STL, ops=(("text", 2, 2, mark, DK), ("frame", -10, 2, 9, 5, DK), ("vent", 7, 4, 3, 3)))
    back = Tex("panel", base=body, screws=True, seams=(("h", 0.5),), scuff=0.1, grime=0.25, chip=STL,
               ops=(("text", 1, 1, "CD", DK), ("led", -3, -3, GN + (EMISSIVE,)), ("led", -5, -3, RO)))
    front = Tex("panel", base=SHD, scuff=0.12, chip=STL)
    top = Tex("panel", base=body, scuff=0.12, chip=STL, grime=0.2)
    P(-w, -h, 0, W, H, L, all=side_a, nx=side_a, px=side_b, pz=back, nz=front, py=top, ny=UNDER)

    # The stepped deck, with vents on its upper step.
    deck_lo = Tex("panel", base=body, screws=True, scuff=0.1, seams=(("v", 0.5),), chip=STL)
    vents = tuple(("vent", 1, 3 + 4 * i, int(2 * (W - 2.5)) - 2, 2) for i in range(2 + t))
    deck_hi = Tex("panel", base=(DM if t == 2 else LB), scuff=0.1, chip=STL, ops=vents)
    deck_edge = Tex("panel", base=(DM if t == 2 else SHD), scuff=0.12, chip=STL)
    P(-w + 0.5, h, 1, W - 1, 0.75, L - 2.5, all=deck_edge, py=deck_lo, ny=UNDER)
    P(-w + 1.25, h + 0.75, 1.5, W - 2.5, 0.5, L - 4.5, all=deck_edge, py=deck_hi, ny=UNDER)

    # The stripe band round the body.
    band = Tex("panel", base=RO, scuff=0.12, chip=shade(RO, 1.3), noise=0.05)
    P(-w - 0.25, h - 1, 0.5, W + 0.5, 0.5, L - 1, all=band, ny=UNDER)

    # Plates, fins and the armour of the two upper tiers.
    side_x = (-w, w)
    if t == 1:
        plate = Tex("panel", base=RO, scuff=0.12, chip=shade(RO, 1.3), noise=0.05, ops=(("rivets", 4),), seams=(("v", 0.5),))
        plate_edge = Tex("panel", base=RD, scuff=0.12)
        for x in (-w - 0.5, w):
            P(x, -h + 0.75, 2, 0.5, H - 2, L - 5, all=plate_edge, **{("nx" if x < 0 else "px"): plate})
    if t == 2:
        armour = Tex("panel", base=DM, scuff=0.15, chip=GR, noise=0.06, ops=(("rivets", 4),), seams=(("v", 0.33), ("v", 0.66)))
        armour_edge = Tex("panel", base=DK, scuff=0.15, chip=GR)
        trim = Tex("warn")
        fin = Tex("fin")
        for sgn in (-1, 1):
            x = -w - 0.75 if sgn < 0 else w
            face = "nx" if sgn < 0 else "px"
            P(x, -h + 0.25, 2.5, 0.75, H - 0.5, L - 5.5, all=armour_edge, **{face: armour})
            fx = -w - 1.5 if sgn < 0 else w + 0.75
            for i in range(4):  # cooling fins, heat-darkened toward the bit
                P(fx, -h + 0.75 + i * 1.0, 3.5, 0.75, 0.5, L - 8, all=fin)
            P(x + 0.25 * sgn, h - 1.0, 3, 0.75, 0.5, L - 6.5, all=trim, **{face: trim})

    # Green cells down the left side, as many as the tier says.
    n = [3, 6, 10][t]
    cx = -w - 0.5 - (0.5 if t == 1 else 0) - (1.25 if t == 2 else 0)
    step = (L - 5) / n
    for i in range(n):
        P(cx, h - 1.75, 2 + i * step, 0.5, 0.75, step * 0.6, all=Tex("cell"))

    # The battery pack at the back and the hose from it to the shroud.
    if t >= 1:
        cell = Tex("panel", base=(DM if t == 2 else SHD), screws=True, scuff=0.12, chip=GR, seams=(("h", 0.5),), ops=(("rect", 1, 2, 5, 1, DK), ("led", 1, 4, GN + (EMISSIVE,)), ("led", 3, 4, GN + (EMISSIVE,)), ("led", 5, 4, RO)))
        pack = Tex("panel", base=(DM if t == 2 else SHD), scuff=0.15, chip=GR, seams=(("v", 0.5),), ops=(("vent", 2, 2, 4, 4),))
        P(-w + 0.5, -h - 0.25, -2.5, W - 1, H * 0.8, 2.5, all=pack, pz=cell)
        P(-w + 1, -h + 0.5, -3, W - 2, 1, 0.5, all=Tex("cell"))
        P(w - 0.25, -h - 0.75, -1.75, 0.75, 0.75, L + 1.5, all=Tex("hose"))

    # The grip.
    grip = Tex("ribs")
    P(-0.9, -h - 3.6, 1.5, 1.8, 3.1, 2.2, all=grip, ny=UNDER)
    P(-0.9, -h - 0.5, 0.5, 1.8, 0.5, 4.5, all=Tex("panel", base=DK, scuff=0.15, chip=GR))

    # The shroud: rings round the base of the bit, narrower the further out.
    rings = [1, 2, 3][t]
    for i in range(rings):
        r = w - 0.25 - i * 0.375
        ring = Tex("panel", base=(GR if i % 2 == 0 else SHD), scuff=0.12, chip=STL, seams=(("v", 0.5),), screws=True,
                   ops=(("vent", 1, 1, 3, 2),))
        P(-r, -r, L + i * 1.5, 2 * r, 2 * r, 1.25, all=ring, py=Tex("panel", base=(GR if i % 2 == 0 else SHD), scuff=0.12, chip=STL,
                                                                  ops=(("vent", 1, 1, 6, 2),)))
    z_end = L + (rings - 1) * 1.5 + 1.25

    # The bit: tapering steps and four flutes in turn, turning about the long axis.
    bl = [5, 9, 12][t]
    steps = [3, 4, 5][t]
    ln = bl / steps
    for i in range(steps):
        r = (w - 0.9) * (1 - i / steps) + 0.35
        P(-r, -r, z_end + i * ln, 2 * r, 2 * r, ln, all=Tex("steel", spiral=True, base=(GR if i % 2 == 0 else DG)), part="PART_BIT")
        fr = r + 0.3
        side = i % 4
        fx = -fr if side == 0 else fr - 0.75 if side == 2 else -0.375
        fy = -fr if side == 1 else fr - 0.75 if side == 3 else -0.375
        P(fx, fy, z_end + i * ln + ln * 0.2, 0.75, 0.75, ln * 0.6, all=Tex("steel", spiral=False, base=(160, 168, 178)), part="PART_BIT")
    if t == 2:
        P(-0.75, -0.75, z_end + bl, 1.5, 1.5, 2, all=Tex("agate_glow"), part="PART_BIT")
    else:
        P(-0.5, -0.5, z_end + bl, 1, 1, 1, all=Tex("steel", spiral=False), part="PART_BIT")

    if t == 2:  # the glowing agate core window in the deck, with dark frames either side of it
        P(-1, h + 1.25, 5, 2, 0.5, 3, all=Tex("agate_glow", seed=3), ny=UNDER)
        P(-1.5, h + 1.25, 4.5, 3, 0.75, 0.5, all=Tex("panel", base=DK, scuff=0.1, chip=GR))
        P(-1.5, h + 1.25, 8, 3, 0.75, 0.5, all=Tex("panel", base=DK, scuff=0.1, chip=GR))
    return out


def build_held_lamp():
    return held_from(lamp_def(), 3, 5)


def build_held_ladder():
    """Two beige rails and four red-orange rungs, short and thick."""
    out = []
    rail = Tex("rail")
    rung = Tex("panel", base=RO, scuff=0.15, chip=shade(RO, 1.35), noise=0.06, seams=(("v", 0.5),), screws=True)
    for x in (-1.5, 4):  # held low and to the right, like the drills
        out.append(hbox(x, -3.75, 0, 1.5, 1.5, 13, all=rail))
    for i in range(4):
        out.append(hbox(0, -3.5, 1.5 + i * 3, 4, 1, 1, all=rung, nx=rail, px=rail))
    return out


def build_held_beacon():
    return held_from(beacon_def(), 3, 5, gem=Tex("gem_white"))


# Name, builder, texels per model unit.
MODEL_BUILDERS = [("LAMP", build_lamp, 1), ("CACHE", build_cache, 1), ("BEACON", build_beacon, 1), ("MACHINE", build_machine, 1),
                  ("DRILL0", lambda: build_drill(0), 2), ("DRILL1", lambda: build_drill(1), 2), ("DRILL2", lambda: build_drill(2), 2),
                  ("HELD_LAMP", build_held_lamp, 2), ("HELD_LADDER", build_held_ladder, 2), ("HELD_BEACON", build_held_beacon, 2),
                  ("ROOM_LIGHT", build_room_light, 1)]


# ---------------------------------------------------------------- packing, painting, writing

def shelf_pack(todo, region):
    """Places what fits of todo in region, in shelves from the top, and returns the rest. todo is sorted tallest first."""
    x0, y0, x1, y1 = region
    x, y, row_h = x0, y0, 0
    left = []
    for p in todo:
        if x + p.w > x1:
            x, y, row_h = x0, y + row_h, 0
        if y + p.h > y1 or p.w > x1 - x0:
            left.append(p)
            continue
        p.x, p.y = x, y
        x += p.w
        row_h = max(row_h, p.h)
    return left


def pack():
    """Gives every patch its place, and returns the number of rows that the world models use."""
    x0, y0, x1, y1 = REGION
    key = lambda p: (-p.h, -p.w, repr(p.tex.key))
    world = sorted((p for p in patches.values() if p.fixed is None and not p.held and not p.late), key=key)
    left = shelf_pack(world, REGION)
    assert not left, "the world models' art does not fit its region"
    used = max(p.y + p.h for p in world) - y0
    held = sorted((p for p in patches.values() if p.fixed is None and p.held), key=key)
    for region in HELD_REGIONS + [(x0, y0 + used, x1, y1)]:
        held = shelf_pack(held, region)
    assert not held, f"{len(held)} patches of held art, {sum(p.w * p.h for p in held)} texels, have no room"
    bottom = max(p.y + p.h for p in patches.values() if p.fixed is None and not p.late and p.x >= x0)
    late_art = sorted((p for p in patches.values() if p.fixed is None and p.late), key=key)
    assert not shelf_pack(late_art, (x0, bottom, x1, y1)), "the later models' art does not fit below the rest"
    return used


def check_overlaps():
    """No two patches may share a texel, and the held ones must stay off everything gen_atlas.py draws."""
    taken = {}
    for p in patches.values():
        x, y = p.fixed if p.fixed is not None else (p.x, p.y)
        w, h = (GEM_PATCH, GEM_PATCH) if p.fixed is not None else (p.w, p.h)
        assert x >= 0 and y >= 0 and x + w <= 256 and y + h <= 256
        for i in range(x, x + w):
            for j in range(y, y + h):
                assert (i, j) not in taken, f"two patches share the texel {(i, j)}"
                taken[i, j] = p
                assert not (j < 96 and i < 128), f"a patch at {(i, j)} lies on the blocks or the font"


def patch_canvas(p):
    rng = random.Random(zlib.crc32(repr(p.tex.key + (p.w, p.h)).encode()))
    c = KINDS[p.tex.kind](p.w, p.h, rng, **p.tex.kw)
    assert len({tuple(round(v) for v in px) for row in c.px for px in row}) >= 2, f"a flat patch: {p.tex.key}"
    return c


def paint(put):
    """put(x, y, r, g, b, a) for every texel of every model."""
    if not patches:
        build()
    pack()
    check_overlaps()
    for p in patches.values():
        if p.fixed is not None:
            for colour, rgb in enumerate(BEACON_RGB):
                c = gem_canvas(p.tex.kind, rgb)
                for y in range(c.h):
                    for x in range(c.w):
                        r, g, b, a = c.px[y][x]
                        put(p.fixed[0] + colour * GEM_STRIDE + x, p.fixed[1] + y, r, g, b, a)
            continue
        c = patch_canvas(p)
        for y in range(c.h):
            for x in range(c.w):
                put(p.x + x, p.y + y, *c.px[y][x])


models = {}


def check_coplanar(name, boxes):
    """No two boxes of a model may have faces with the same normal in one plane that overlap in area: they would z-fight."""
    floor = min(b.lo[1] for b in boxes)  # bottoms on the floor are never seen
    for i, a in enumerate(boxes):
        for b in boxes[i + 1:]:
            for axis in range(3):
                u, v = [k for k in range(3) if k != axis]
                for plane in ("lo", "hi"):
                    if abs(getattr(a, plane)[axis] - getattr(b, plane)[axis]) > 1e-9:
                        continue
                    if axis == 1 and plane == "lo" and abs(a.lo[1] - floor) < 1e-9:
                        continue
                    if min(a.hi[u], b.hi[u]) - max(a.lo[u], b.lo[u]) > 1e-9 and min(a.hi[v], b.hi[v]) - max(a.lo[v], b.lo[v]) > 1e-9:
                        raise AssertionError(f"{name}: boxes {a.lo}-{a.hi} and {b.lo}-{b.hi} share a {plane} face on axis {axis}")


def check_closed(name, boxes, axes):
    """The machine's boxes, seen along each axis in `axes`, must cover its whole 48 x 48 cross-section: rock sits against the
    back and the floor with its faces culled, and a line of sight through a gap would end in the void."""
    for axis in axes:
        u, v = [k for k in range(3) if k != axis]
        for i in range(96):
            for j in range(96):
                pu, pv = -8 + (i + 0.5) / 2, -8 + (j + 0.5) / 2
                if not any(b.lo[u] <= pu <= b.hi[u] and b.lo[v] <= pv <= b.hi[v] for b in boxes):
                    raise AssertionError(f"{name}: a line of sight along axis {axis} at ({pu}, {pv}) meets no box")


def build():
    global texels_per_unit, late
    patches.clear()
    for name, builder, per_unit in MODEL_BUILDERS:
        texels_per_unit = per_unit
        late = name in LATE_MODELS
        models[name] = builder()
        check_coplanar(name, models[name])
        if name == "MACHINE":
            check_closed(name, models[name], (1, 2))


def fmt(v):
    s = repr(round(v / 16, 8))
    return s if "." in s or "e" in s else s + ".0"


def write_headers(root):
    if not patches:
        build()
    pack()
    lines = ["// Generated by tools/gen_models.py (run tools/gen_atlas.py). Never edit by hand.", ""]
    bounds = ["// Generated by tools/gen_models.py (run tools/gen_atlas.py). Never edit by hand.", "",
              f"#define MODEL_GEM_STRIDE {GEM_STRIDE} // atlas pixels from one beacon colour's gem art to the next, along x", ""]
    for name, boxes in models.items():
        lines.append(f"static const model_box {name.lower()}_boxes[] = {{")
        for b in boxes:
            uv = []
            for p in b.faces:
                x, y = p.fixed if p.fixed is not None else (p.x, p.y)
                uv.append("{ %d, %d, %d, %d }" % (x, y, x + p.w, y + p.h))
            lo = ", ".join(fmt(v) + "f" for v in b.lo)
            hi = ", ".join(fmt(v) + "f" for v in b.hi)
            lines.append(f"    {{ {{ {lo} }}, {{ {hi} }}, {{ {', '.join(uv)} }}, {b.part} }},")
        lines += ["};", ""]
        lo = [min(b.lo[a] for b in boxes) for a in range(3)]
        hi = [max(b.hi[a] for b in boxes) for a in range(3)]
        for a, axis in enumerate("XYZ"):
            bounds.append(f"#define MODEL_{name}_LO_{axis} {fmt(lo[a])}f")
        for a, axis in enumerate("XYZ"):
            bounds.append(f"#define MODEL_{name}_HI_{axis} {fmt(hi[a])}f")
        bounds.append("")
    with open(os.path.join(root, "src", "models_data.h"), "w") as f:
        f.write("\n".join(lines))
    with open(os.path.join(root, "src", "model_bounds.h"), "w") as f:
        f.write("\n".join(bounds))


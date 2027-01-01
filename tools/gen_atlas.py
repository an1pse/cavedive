#!/usr/bin/env python3
"""Draw the first-pass texture atlas, assets/atlas.png. Its layout is described in CLAUDE.md."""
import functools
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png import write_png
import gen_models

WIDTH = 256
HEIGHT = 256
TILE = 16
TILES_PER_ROW = 8
CELL = 8
CELLS_PER_ROW = 16
FONT_Y = 64
BEACON_TILE = 19  # white gem; the coloured ones are BEACON_COLOUR_TILE + colour
BEACON_COLOUR_TILE = 22
LIT = 255
EMISSIVE = 200
EDGE_SHADE = 0.8
WHITE_TEXEL = 127, 63  # for drawing untextured shapes; ATLAS_WHITE_UV in ui.blood

# 16 glyphs per row, 5x7 each, in ASCII order from the space (32) to the underscore (95).
FONT = [
    """
..... ..#.. .#.#. .#.#. ..#.. ##... .##.. ..#.. ...#. .#... ..... ..... ..... ..... ..... .....
..... ..#.. .#.#. .#.#. .#### ##..# #..#. ..#.. ..#.. ..#.. ..#.. ..#.. ..... ..... ..... ....#
..... ..#.. .#.#. ##### #.#.. ...#. #.#.. ..... .#... ...#. #.#.# ..#.. ..... ..... ..... ...#.
..... ..#.. ..... .#.#. .###. ..#.. .#... ..... .#... ...#. .###. ##### ..... ##### ..... ..#..
..... ..#.. ..... ##### ..#.# .#... #.#.# ..... .#... ...#. #.#.# ..#.. .##.. ..... ..... .#...
..... ..... ..... .#.#. ####. #..## #..#. ..... ..#.. ..#.. ..#.. ..#.. ..#.. ..... .##.. #....
..... ..#.. ..... .#.#. ..#.. ...## .##.# ..... ...#. .#... ..... ..... .#... ..... .##.. .....
""",
    """
.###. ..#.. .###. ##### ...#. ##### ..##. ##### .###. .###. ..... ..... ...#. ..... .#... .###.
#...# .##.. #...# ...#. ..##. #.... .#... ....# #...# #...# .##.. .##.. ..#.. ..... ..#.. #...#
#..## ..#.. ....# ..#.. .#.#. ####. #.... ...#. #...# #...# .##.. .##.. .#... ##### ...#. ....#
#.#.# ..#.. ...#. ...#. #..#. ....# ####. ..#.. .###. .#### ..... ..... #.... ..... ....# ...#.
##..# ..#.. ..#.. ....# ##### ....# #...# .#... #...# ....# .##.. .##.. .#... ##### ...#. ..#..
#...# ..#.. .#... #...# ...#. #...# #...# .#... #...# ...#. .##.. ..#.. ..#.. ..... ..#.. .....
.###. .###. ##### .###. ...#. .###. .###. .#... .###. .##.. ..... .#... ...#. ..... .#... ..#..
""",
    """
.###. .###. ####. .###. ###.. ##### ##### .###. #...# .###. ..### #...# #.... #...# #...# .###.
#...# #...# #...# #...# #..#. #.... #.... #...# #...# ..#.. ...#. #..#. #.... ##.## #...# #...#
....# #...# #...# #.... #...# #.... #.... #.... #...# ..#.. ...#. #.#.. #.... #.#.# ##..# #...#
.##.# #...# ####. #.... #...# ####. ####. #.### ##### ..#.. ...#. ##... #.... #.#.# #.#.# #...#
#.#.# ##### #...# #.... #...# #.... #.... #...# #...# ..#.. ...#. #.#.. #.... #...# #..## #...#
#.#.# #...# #...# #...# #..#. #.... #.... #...# #...# ..#.. #..#. #..#. #.... #...# #...# #...#
.###. #...# ####. .###. ###.. ##### #.... .#### #...# .###. .##.. #...# ##### #...# #...# .###.
""",
    """
####. .###. ####. .#### ##### #...# #...# #...# #...# #...# ##### .###. ..... .###. ..#.. .....
#...# #...# #...# #.... ..#.. #...# #...# #...# #...# #...# ....# .#... #.... ...#. .#.#. .....
#...# #...# #...# #.... ..#.. #...# #...# #...# .#.#. #...# ...#. .#... .#... ...#. #...# .....
####. #...# ####. .###. ..#.. #...# #...# #.#.# ..#.. .#.#. ..#.. .#... ..#.. ...#. ..... .....
#.... #.#.# #.#.. ....# ..#.. #...# #...# #.#.# .#.#. ..#.. .#... .#... ...#. ...#. ..... .....
#.... #..#. #..#. ....# ..#.. #...# .#.#. #.#.# #...# ..#.. #.... .#... ....# ...#. ..... .....
#.... .##.# #...# ####. ..#.. .###. ..#.. .#.#. #...# ..#.. ##### .###. ..... .###. ..... #####
""",
]

rng = random.Random(1337)
# The rims of agate have their own generator: one more draw from `rng` would change every tile after it.
rim_rng = random.Random(1339)
SOFT_RIM_CRUMBS = 0.25  # share of rock in the 2 px inside the soft rim
STONE_FRAME = 2
STONE_SEAM = 0.55, 0.55, 0.6  # the rock's colour times this
HARD_FRAME = 3
HARD_CORNER = 6  # size of the corner wedges, measured along both edges together
HARD_GRAIN = 150, 155, 165


def speckle(dark_share, dark, base, spread, light):
    """A grey level: mostly `base` give or take, with some darker and a few lighter grains."""
    r = rng.random()
    if r < dark_share:
        return dark
    if r > 0.94:
        return light
    return base + (rng.random() - 0.5) * spread


def soft(x, y):
    r = rng.random()
    if r < 0.05:
        return 112, 108, 100
    k = 0.72 if r < 0.15 else 1 + (rng.random() - 0.5) * 0.18
    return 112 * k, 78 * k, 48 * k


def stone(x, y):
    v = speckle(0.08, 72, 104, 26, 138)
    return v, v, v * 1.03


def hard(x, y):
    v = speckle(0.22, 34, 56, 14, 78)
    return v, v, v * 1.08


def agate(x, y):
    if rng.random() < 0.03:
        return 255, 205, 190
    t = (math.sin((x * 0.7 + y * 0.35 + 3 * math.sin(y * 0.4 + x * 0.2)) * 1.3) + 1) / 2
    return 70 + 155 * t, 8 + 40 * t, 12 + 20 * t


# The agate blocks share one inside, pale flecks included: the first tile draws it, the others reuse it.
agate_inside = functools.lru_cache(maxsize=None)(agate)


def soft_rim(x, y, rock):
    """Crumbles in unevenly, with stray bits further in."""
    width = 1 + (2 if (x * 7 + y * 13) % 5 == 0 else 1 if (x * 3 + y * 5) % 3 == 0 else 0)
    depth = edge_distance(x, y)
    if depth < width or depth < width + 2 and rim_rng.random() < SOFT_RIM_CRUMBS:
        return rock
    return None


def stone_rim(x, y, rock):
    """An even frame with a dark seam just inside it."""
    depth = edge_distance(x, y)
    if depth < STONE_FRAME:
        return rock
    if depth == STONE_FRAME:
        return tuple(c * k for c, k in zip(rock, STONE_SEAM))
    return None


def hard_rim(x, y, rock):
    """A thick frame with heavy corners and a few grains of metal."""
    depth = edge_distance(x, y)
    if depth >= HARD_FRAME and min(x, TILE - 1 - x) + min(y, TILE - 1 - y) >= HARD_CORNER:
        return None
    return HARD_GRAIN if (x + y) % 5 == 0 and depth < 2 else rock


def edge_distance(x, y):
    return min(x, y, TILE - 1 - x, TILE - 1 - y)


drawn = {}  # every pixel drawn so far by (draw, x, y), before the darker edge


def agate_in(rock, rim):
    """Agate with a rim made of the pixels of `rock`, whose tile must come earlier in TILES."""
    def draw(x, y):
        inside = agate_inside(x, y)  # before the rim, so that every pixel is drawn in order
        return rim(x, y, drawn[rock, x, y]) or inside
    return draw


def boundary(x, y):
    v = speckle(0.15, 10, 20, 8, 32)
    return v, v, v * 1.1


def lamp(x, y):
    flame = abs(x - 7.5) / 4 + abs(y - 5.5) / 5
    if flame < 0.6:
        return 255, 215, 120, EMISSIVE
    if flame < 1.1:
        return 255, 135, 45, EMISSIVE
    if 6 <= x <= 9 and y > 9:
        return 120, 85, 45
    return 44, 34, 27


def cache(x, y):
    if math.hypot(x - 7.5, y - 7.5) < 5:
        return agate(x, y)
    if x in (0, 15) or y in (0, 15):
        return 74, 55, 38
    return (30, 23, 18) if y % 4 == 0 else (52, 39, 29)


def machine_body(x, y):
    if x >= 13:
        return 180, 166, 134
    return (236, 226, 198) if y == 1 else (217, 203, 168)


SCREEN_LINES = {3: 11, 5: 7, 7: 12, 9: 5, 11: 9, 13: 4}  # row: length


def machine_screen(x, y):
    if 2 <= x < 2 + SCREEN_LINES.get(y, 0):
        return 95, 255, 145, EMISSIVE
    return 8, 22, 12


def machine_panel(x, y):
    return (150, 48, 30) if y % 3 == 0 else (196, 69, 44)


def machine_keys(x, y):
    if x % 3 == 0 or y % 3 == 0:
        return 150, 140, 115
    return (224, 110, 60) if x > 12 and y < 6 else (235, 225, 200)


BEACON_RGB = [(230, 80, 200), (80, 220, 230), (240, 220, 70), (150, 110, 255), (240, 240, 240), (255, 120, 90)]  # BEACON_RGB in state.blood
LADDER_RAIL = (217, 203, 168), (180, 166, 134)  # lit and shaded
LADDER_RUNG = (196, 69, 44), (150, 48, 30)


def ladder(x, y):
    """Two rails with rungs between them, and nothing in the gaps: the voxel shader cuts those out."""
    if x in (2, 3, 12, 13):
        return LADDER_RAIL[x in (3, 13)]
    if 3 < x < 12 and y % 4 in (1, 2):
        return LADDER_RUNG[y % 4 == 2]
    return 0, 0, 0, 0


def ladder_along_x(x, y):
    return ladder(y, x)


# Beacons have a generator of their own, so that no other tile changes with them.
beacon_rng = random.Random(1341)
BEACON_GEM_CENTRE = 7.5, 5.5
BEACON_GEM_RADIUS = 3.5


def beacon_post(gem):
    """A dark post with a gem near its top. The tile wraps all four sides of a 0.3 by 0.5 box, so there are no cut-outs."""
    def draw(x, y):
        grain = beacon_rng.random()
        dx, dy = abs(x - BEACON_GEM_CENTRE[0]), abs(y - BEACON_GEM_CENTRE[1])
        d = dx + dy
        if d <= BEACON_GEM_RADIUS + 0.5:
            if d > BEACON_GEM_RADIUS - 0.5:
                return tuple(c * 0.6 for c in gem) + (EMISSIVE,)  # the gem's rim
            shine = 1.15 if x < BEACON_GEM_CENTRE[0] and y < BEACON_GEM_CENTRE[1] else 1
            return tuple(min(255, c * shine) for c in gem) + (EMISSIVE,)
        if d <= BEACON_GEM_RADIUS + 1.5:
            return 20, 20, 26  # a dark setting round it
        if y >= 11 and x % 5 == 2:
            return 78, 80, 88  # a stripe down the foot of the post
        k = 1 + (grain - 0.5) * 0.12
        return 46 * k, 48 * k, 56 * k
    return draw


BEACON_TILES = [(BEACON_TILE, (255, 255, 255))] + [(BEACON_COLOUR_TILE + i, rgb) for i, rgb in enumerate(BEACON_RGB)]

# (draw, has the darker edge), in block_type order from SOFT: the tile of block b is b - 1.
TILES = [
    (soft, True), (stone, True), (hard, True), (agate_in(soft, soft_rim), True), (boundary, True),
    (lamp, False), (cache, False),
    (machine_body, True), (machine_screen, True), (machine_panel, True), (machine_keys, True),
    (agate_in(stone, stone_rim), True), (agate_in(hard, hard_rim), True),
    (ladder, False), (ladder, False), (ladder, False), (ladder, False), (ladder_along_x, False), (ladder, False),
]


# The interface's icons, 8 x 8 each, side by side at the places of UiIcon.index in ui.blood. gen_models.py keeps their strip free.
ICON_ORIGIN = 128, 248
ICON_COLOURS = {
    "b": (217, 203, 168), "e": (160, 146, 116), "d": (74, 70, 66), "s": (150, 156, 164), "S": (206, 212, 220),
    "r": (214, 80, 50), "g": (93, 255, 154), "a": (200, 36, 28), "A": (255, 120, 90), "y": (255, 224, 130),
    "o": (255, 150, 60), "w": (242, 234, 216), "v": (190, 140, 240), "V": (110, 80, 170), "n": (140, 98, 58),
}
ICONS = [  # the drill, the better one, the best one, the lantern
    """
........ ........ ........ ..dddd..
........ ........ ........ ..d..d..
.bbbb... .rrrr... .dddd... .rrrrrr.
.bgbbsy. .rgrrsy. .dgdasy. .doyyod.
.rrrbs.. .bbbrs.. .rrrds.. .dyyyyd.
.ebee... .ebee... .ebee... .doyyod.
.ee..... .ee..... .ee..... .dddddd.
.ee..... .ee..... .ee..... ........
""",  # the pack, the lamp, the ladder, the beacon
    """
..eeee.. ...yy... .b....b. ...ww...
.e....e. ..oyyo.. .brrrrb. ..wwww..
.nnnnnn. ..oyyo.. .b....b. ..wwww..
.nbbbbn. ...oo... .brrrrb. ...ww...
.nnnnnn. ...nn... .b....b. ..ssss..
.nneenn. ...nn... .brrrrb. ...dd...
.nneenn. ...nn... .b....b. ...ss...
.nnnnnn. ..nnnn.. .brrrrb. ..dddd..
""",  # the blade, the stake, agate, a unit in the pack
    """
......vS .bbbbbb. ........ ........
.....vSv .bggggb. ..aAa... .aAa....
....vSv. .bg..gb. .aAwAa.. aAwAa...
...vSv.. .bggggb. .Aw.wAa. aAAAa...
.VvSv... .bbbbbb. .aAwAaa. .aaa....
..Vv.... .rrrrrr. ..aAaa.. ........
.nVV.... bbrbbrbb ........ ........
n....... eeeeeeee ........ ........
""",
]


def main():
    pixels = bytearray(WIDTH * HEIGHT * 4)

    def put(x, y, r, g, b, a=LIT):
        i = (y * WIDTH + x) * 4
        pixels[i:i + 4] = bytes(min(255, max(0, round(c))) for c in (r, g, b, a))

    for tile, (draw, edged) in enumerate(TILES):
        left, top = tile % TILES_PER_ROW * TILE, tile // TILES_PER_ROW * TILE
        for y in range(TILE):
            for x in range(TILE):
                r, g, b, *alpha = drawn[draw, x, y] = draw(x, y)
                k = EDGE_SHADE if edged and (x in (0, TILE - 1) or y in (0, TILE - 1)) else 1
                put(left + x, top + y, r * k, g * k, b * k, *alpha)

    for tile, gem in BEACON_TILES:
        left, top = tile % TILES_PER_ROW * TILE, tile // TILES_PER_ROW * TILE
        draw = beacon_post(gem)
        for y in range(TILE):
            for x in range(TILE):
                put(left + x, top + y, *draw(x, y))

    for row, block in enumerate(FONT):
        for y, line in enumerate(block.split("\n")[1:-1]):
            glyphs = line.split()
            assert len(glyphs) == CELLS_PER_ROW and all(len(g) == 5 for g in glyphs), line
            for col, bits in enumerate(glyphs):
                for x, bit in enumerate(bits):
                    if bit == "#":
                        put(col * CELL + 1 + x, FONT_Y + row * CELL + y, 255, 255, 255)

    icons = [icon for block in ICONS for icon in zip(*(line.split() for line in block.split("\n")[1:-1]))]
    for i, icon in enumerate(icons):
        assert len(icon) == CELL and all(len(line) == CELL for line in icon), i
        for y, line in enumerate(icon):
            for x, c in enumerate(line):
                if c != ".":
                    put(ICON_ORIGIN[0] + i * CELL + x, ICON_ORIGIN[1] + y, *ICON_COLOURS[c])

    put(*WHITE_TEXEL, 255, 255, 255)
    gen_models.paint(put)

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    write_png(os.path.join(root, "assets", "atlas.png"), WIDTH, HEIGHT, bytes(pixels))
    gen_models.write_blood(root)


if __name__ == "__main__":
    main()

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
SPRITE = 32
SPRITE_Y = 96
LADDER_SPRITE = 64, 32  # the bottom row is full, so this one takes the place of tiles 20, 21, 28 and 29
BEACON_SPRITE = 0, 128  # the first of the rows below, with room for 3 more
BEACON_TILE = 19  # white gem; the coloured ones are BEACON_COLOUR_TILE + colour
BEACON_COLOUR_TILE = 22
LIT = 255
EMISSIVE = 200
EDGE_SHADE = 0.8
WHITE_TEXEL = 127, 63  # for drawing untextured shapes; ATLAS_WHITE_UV in gfx.h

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

# What the player holds, left to right in the atlas; the ladder follows on its own. A dot is transparent,
# and SPRITE_COLORS has the rest. The working end points up and left. Whatever leaves the picture does so at the bottom,
# the only side that lies on the edge of the screen. The light falls from the upper left.
HELD = [
    # Shovel
    """
................................
................................
................................
................................
..hhhhhhhhh.....................
.hhhhlllllhh....................
.hhhlllllllhh...................
.hhmllllllllhh..................
.hmmmllllllllhh.................
.dmmmmllllllllhh................
.dmmmmmdhllllllhh...............
.dmmmmmddhllllllhh..............
.dmmmmmmddhllllllh..............
.ddmmmmmmddhlllllh..............
..ddmmmmmmddhlllh...............
...ddmmmmmmddhllh...............
....ddmmmmmmddllh...............
.....ddmmmmmmmmllh..............
......ddmmmmmmmmllh.............
.......dddmmddmmmllh............
........ddd..ddmmmlld...........
...............ddmmdd...........
................ddddWW..........
.................ddwwWW.........
...................nwwWW........
....................nwwWW.......
.....................nwwWW......
......................nnnWW.....
.......................nnwWW....
........................nwwWW...
.........................nwwWW..
..........................nwwWW.
""",
    # Drill
    """
................................
.hh.............................
.llm............................
..dd............................
...hhhh.........................
...lllmm........................
....dddd........................
......hhhhh.....................
......lllllmmh..................
.......ddddddlhh................
........hhhmddlhhBB.............
........lllmmddlBBBB............
........ddddmmdBBbbbBB..........
.........ddddmBBbbbbbBB.........
..........dddBBbbbbbobBB........
...........dBBbbbbooobBB........
...........bbbbbbooooobBB.......
..........ccbbbbooooooobBB......
..........cccbbOoooooooobBB.....
...........cccbOOooooooobbBB....
............cccbOOooooobbbcBB...
.............cccbOOooobbbccbBB..
..............cccbOOobbbccbbBB..
.............ddcccbObbbccbbbbc..
.............ddOcccbbbccbbbbcc..
.............ddOocccbccbbbbcc...
.............ddOOoccccbbbbcc....
...............OOOOcccbbbcc.....
...............OOoooocccc.......
...............OOoooooooo.......
................OOOOOOOoo.......
................OOooooooo.......
""",
    # Better drill
    """
................................
..pp............................
..RRr...........................
...qq...........................
....pppp........................
....RRRrr.......................
.....qqqq.......................
.....ppppppppp..................
.....RRRRRRrrr..................
......qqqqqqqqLL................
.......LLLLLLMMDLL..............
.......MMMMMMMDDMLLLLLLL........
........DDDDDDDMMLLMMMMLL.......
.........DDDDDMMLLMMMRRLLL......
.........DDDDMMLLMMMRRRRMLL.....
..........DDMMLLMMMRRRRMMMLL....
..........DDMLLMMMRRRRMMMMMLL...
...........DLLMMMRRRRMMMDDMMLL..
...........LLMMMRRRRMMMDDMMMMLD.
...........LMMMRRRRMMMDDMMMMMDD.
...........DMMrRRRMMMDDMMMMDMDD.
...........DDrrRRMMMDDMMMMDDMDD.
...........DDDrrMMMMDMMMMDDMMDD.
............DDDMMMMMMMMMDDMMMDD.
.............DDDMMMMMMMDDMMMMDD.
..............DDDMMMMMDDMMMMDDD.
...............DDDMMMMDMMMMDDDD.
................DDDMMMMMMMDDMDD.
.................DDDMMMMMDDMMDD.
..................DDDMMMMDMMMDD.
...................DDDMMMMMMMDD.
....................DDDMMMMMMDD.
""",
    # Lamp in hand
    """
................................
..........f.....................
.........fff....................
........fffff...................
.......fffFfff..................
.......ffFFFff..................
......fffFFFfff.................
.....fffFFFFFfff................
......fFFFFFFFf.................
......fFFFFFFFf.................
.......fFFFFFf..................
........fFFFf...................
........fFFFf...................
........ggggggggg...............
........ggggggggg...............
........KKKKKSSSK...............
...........WSSSSSSSS............
...........WzssssssSSs..........
...........SSSSSzssssss.........
..........SSsssszzsssss.........
..........zsssszsssssss.........
...........zZZZZsssssss.........
..........SSSSSzsssssszs........
..........Sssssszssssszs........
..........zZZZZZssssszsss.......
...........SSSSSzsssszsss.......
...........Ssssszsssszssss......
...........zZZZZsssszzssss......
............SSSSzsszzvvvvvvvv...
............zssszzzneeCCCCCCCC..
................WwneeeCCCCCCCC..
................WwneeeeCCCCCCCC.
""",
]

# Drawn like those in HELD.
HELD_LADDER = """
................................
................................
..............BBBB..............
..............Bbbc..............
...............Bbbc.............
...............Bbbc.............
................Bbbc............
................Bbbc............
..BBBB..........oBbbc...........
..Bbbc........oooBbbc...........
...Bbbc.....ooooO.Bbbc..........
...Bbbc...ooooOO..Bbbc..........
....BbbcooooOO.....Bbbc.........
....BbbcooOO.......Bbbc.........
.....BbbcO.........oBbbc........
.....Bbbc........oooBbbc........
......Bbbc.....ooooO.Bbbc.......
......Bbbc...ooooOO..Bbbc.......
.......BbbcooooOO.....Bbbc......
.......BbbcooOO.......Bbbc......
........BbbcO.........oBbbc.....
........Bbbc........oooBbbc.....
.........Bbbc.....ooooO.Bbbc....
.........Bbbc...ooooOO..Bbbc....
..........BbbcooooOO.....Bbbc...
..........BbbcooOO.......Bbbc...
...........BbbcO.........oBbbc..
...........Bbbc........oooBbbc..
............Bbbc.....ooooO.Bbbc.
............Bbbc...ooooOO..Bbbc.
.............BbbcooooOO.....Bbbc
.............BbbcooOO.......Bbbc
"""

def beacon_sprite():
    """A post with a white gem on top, in a fist whose sleeve leaves at the bottom. The light falls from the upper left."""
    grid = [["."] * SPRITE for _ in range(SPRITE)]

    def fill(x0, x1, y0, y1, key):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                grid[y][x] = key

    fill(9, 13, 13, 28, "M")  # the post, lit on its left and shaded on its right
    fill(9, 9, 13, 28, "L")
    fill(13, 13, 13, 28, "D")
    fill(8, 14, 13, 14, "g")  # the collar under the gem
    fill(8, 14, 14, 14, "K")
    for y in range(-5, 6):  # the gem, a diamond
        for x in range(-5, 6):
            d = abs(x) + abs(y)
            if d <= 5:
                grid[7 + y][11 + x] = "G" if d >= 4 or x + y < 0 else "J" if d >= 2 or x + y == 0 else "H"
    for y in range(21, 27):  # the fist
        for x in range(7, 16):
            grid[y][x] = "z" if x == 7 or y == 26 else "S" if y < 24 and x < 13 else "s"
    for y in range(27, SPRITE):  # the arm, down and to the right
        k = y - 27
        for x in range(9 + k, min(SPRITE, 17 + 2 * k)):
            grid[y][x] = "s" if y < 29 else "v" if x >= 15 + 2 * k else "e" if y == SPRITE - 1 or x < 11 + k else "C"
    return "\n".join("".join(row) for row in grid)


SPRITE_COLORS = {
    # steel, from light to dark
    "h": (190, 197, 206), "l": (154, 160, 168), "m": (122, 128, 136), "d": (85, 90, 97),
    # wood
    "W": (160, 116, 68), "w": (134, 94, 53), "n": (99, 68, 38),
    # the machine's beige and its red-orange panels
    "B": (236, 226, 198), "b": (217, 203, 168), "c": (180, 166, 134), "o": (196, 69, 44), "O": (150, 48, 30),
    # dark metal
    "L": (118, 123, 131), "M": (74, 77, 82), "D": (50, 53, 58),
    # agate
    "p": (255, 205, 190), "R": (225, 48, 32), "r": (150, 28, 22), "q": (88, 12, 14),
    # skin
    "S": (226, 184, 144), "s": (201, 160, 122), "z": (160, 118, 84), "Z": (112, 78, 56),
    # sleeve
    "C": (92, 104, 74), "e": (70, 80, 57), "v": (48, 55, 40),
    # the lamp's iron collar, and the same flame as its tile
    "g": (86, 80, 73), "K": (50, 46, 43),
    # the beacon's gem, in the white that tile 19 has
    "G": (214, 218, 226, EMISSIVE), "J": (240, 242, 248, EMISSIVE), "H": (255, 255, 255, EMISSIVE),
    "F": (255, 215, 120, EMISSIVE), "f": (255, 135, 45, EMISSIVE),
}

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


BEACON_RGB = [(230, 80, 200), (80, 220, 230), (240, 220, 70), (150, 110, 255), (240, 240, 240), (255, 120, 90)]  # BEACON_RGB in vixx.h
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

    def put_sprite(left, top, art):
        rows = art.split()
        assert len(rows) == SPRITE and all(len(row) == SPRITE for row in rows), f"sprite at {left}, {top}"
        for y, row in enumerate(rows):
            for x, key in enumerate(row):
                if key != ".":
                    put(left + x, top + y, *SPRITE_COLORS[key])

    for i, art in enumerate(HELD):
        put_sprite(i * SPRITE, SPRITE_Y, art)
    put_sprite(*LADDER_SPRITE, HELD_LADDER)
    put_sprite(*BEACON_SPRITE, beacon_sprite())

    put(*WHITE_TEXEL, 255, 255, 255)
    gen_models.paint(put)

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    write_png(os.path.join(root, "assets", "atlas.png"), WIDTH, HEIGHT, bytes(pixels))
    gen_models.write_headers(root)


if __name__ == "__main__":
    main()

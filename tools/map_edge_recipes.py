#!/usr/bin/env python3
"""map_edge_recipes.py: the recipes of the map blocks eidos builds for wide screens (issue #70).

On a wide screen the overworld shows cells of the map grid that hold no block.  sdk/map_edges.c fills them.  Where
no block of the game fits, sdk/map_blocks.c builds one from a recipe: copies of tile rectangles of the game's own
blocks.  Each recipe here is written by hand from the source block's tiles, and says why each part was chosen.

    map_edge_recipes.py --c            the table rows for sdk/map_edges_recipes.inc
    map_edge_recipes.py --env [NAME..] the same recipes as a value of the test switch EIDOS_MAP_EDGES_BUILD

Rules the recipes keep (each was learned from a fault seen in the game):
  - a recipe goes on with what the map shows at its edge, from the block beside it, never turned
  - a coast or cliff piece (rock bands, lip, foam) is pasted as it looks ("G"), moved a whole even number of tiles
  - sea is filled only where no coast piece lies: those bring their own water, and two sheets of water at one
    height show through each other
  - a foam strip is two rows deep: the lip's row and the row south of it
Anville Town's cells are in map_edge_recipes_anville.py.
"""
import sys


def tile(src, sx0, sz0, sw, sh, dx0, dz0, dx1, dz1, dy=0):
    """Cover the new block's tiles [dx0, dx1) x [dz0, dz1) with copies of the source's [sx0, sx0+sw) x
    [sz0, sz0+sh); the last copies of a row or column are cut to fit."""
    out = []
    z = dz0
    while z < dz1:
        h = min(sh, dz1 - z)
        x = dx0
        while x < dx1:
            w = min(sw, dx1 - x)
            out.append("g %d %d %d %d %d %d %d%s" % (src, sx0, sz0, sx0 + w, sz0 + h, x, z,
                                                    " %g" % dy if dy else ""))
            x += w
        z += h
    return out


def route4_nw():
    """Route 4, the cell west of block 29 (11,16): the plateau and the raised road go on west across the cell,
    the low rock goes on 5 tiles past the border and ends (its east side, turned round), the rest is sand."""
    r = ["c 1 0"]
    r += tile(29, 0, 0, 2, 7, 0, 0, 32, 7)              # the north strip (rows 0..6): the rock at the border, which goes on north with no edge
    # Block 29's columns 0..13, rows 7..28, hold the rock ending at column 5 right beside the start of the raised
    # road's south wall: the same arrangement the new cell needs, the other way round.  Copied flipped, the rock
    # meets the border where block 29's rock does, ends, and the wall goes on west from there.
    r += ["g 29 0 7 14 29 18 7 0 4"]
    r += tile(29, 6, 7, 8, 13, 0, 7, 18, 20)            # the raised road and its south wall go on west (columns 6..13, rows 7..19)
    r += tile(29, 7, 20, 7, 4, 0, 20, 18, 29)           # sand beside it (between the fence and the hut, rows 20..23)
    r += tile(29, 7, 20, 7, 3, 0, 29, 32, 32)           # sand south of it (rows 20..22)
    return r


def route4_e(src, x0, w):
    """A cell east of Route 4: the block west of it, its eastern strip [x0, x0+w) of every row, laid across the
    whole cell, so everything that reaches its east border (sand, hill, fence, raised road) goes on."""
    return ["c -1 0"] + tile(src, x0, 0, w, 32, 0, 0, 32, 32)


def keep(parts):
    """The same copies pasted as they look (G): a coast piece's rock, lip and foam keep their own picture."""
    return [p.replace("g ", "G ", 1) for p in parts]


def route4_sw():
    """Route 4, the cell west of block 32 (11,17): the coast the game itself builds where block 32 (the
    hill) meets block 35 under it, copied as it is, nothing turned.
    - Along the top: the hill's south-facing steps (block 32 rows 29..31) with their foam lip under them (block 35
      row 0), and where they bend south, the game's inner corner (block 35 row 0 columns 4..9).
    - Down the middle: the game's staircase.  Block 35 rows 1..4 (columns 0..9) are one stair: west-facing steps
      with their foam lip, then a jog; rows 5..8 are the same stair 2 columns further east.  Stacked 6 times, each
      4 rows lower and 2 columns further east, the coast curves from the top down to the south-east.
    - At the bottom: the game's outer corner and the steps going east (block 35 rows 5..7) meet block 32's own
      steps (rows 29..31) at the border; their foam lip is in the cell below (route4_sw_sea).
    - Land east of the staircase: flat sand (block 35 row 4 columns 13..23, all at 0); the hill's rock (block 32
      rows 19..24) still ends as before."""
    r = ["c 1 1", "f sea_mizu1"]
    # sea west of the coast only (block 35's water).  The coast pieces below bring their own water and foam: a
    # second sheet of water under them at the same height showed through the foam in flecks.
    for z0, z1, x1 in ((6, 9, 10), (9, 13, 12), (13, 17, 14), (17, 21, 16), (21, 25, 18), (25, 32, 20)):
        r += tile(35, 0, 9, 10, 13, 0, z0, x1, z1)
    r += ["f"]
    r += ["c 1 0"]
    r += tile(32, 0, 25, 4, 1, 0, 0, 32, 1)             # row 0: sand, as the cell above ends
    r += keep(tile(32, 0, 29, 4, 3, 0, 1, 10, 4))       # rows 1..3: the hill's steps, west part (columns 0..3 repeated)
    r += ["G 32 0 29 9 32 10 1"]                        # and where they bend south (block 32 columns 0..8: column 9 holds
                                                        # the feet of the road barriers that stand there)
    r += tile(32, 0, 25, 4, 3, 19, 1, 32, 4)            # plain sand east of the bend (the hill's own, rows 25..27)
    r += ["c 1 1"]
    r += keep(tile(35, 0, 0, 4, 2, 0, 4, 10, 6))        # rows 4..5: the lip under the steps with its foam and water
                                                        # (block 35 rows 0..1)
    r += ["G 35 0 0 10 1 10 4"]                         # and the inner corner
    rock = range(19, 25)                                # the hill's rock rows: left to the rock lines below
    for k in range(0, 6):                               # the stairs, bottom one (k = 0) at rows 25..28
        r += ["G 35 0 1 10 5 %d %d" % (20 - 2 * k, 25 - 4 * k)]
    r += ["G 35 0 5 12 8 20 29"]                        # the outer corner and the steps going east (block 35 rows 5..7,
                                                        # columns 0..11), to the border, where block 32's steps go on
    r += ["c 1 0"]
    r += tile(32, 0, 25, 4, 1, 20, 4, 32, 5)            # plain sand east of the inner corner (row 4)
    for k in range(0, 6):                               # plain sand east of each stair, row by row
        x0, z0 = 20 - 2 * k, 25 - 4 * k
        for z in range(z0, z0 + 4):
            x1 = 28 if z in rock else 32
            if x0 + 10 < x1:
                r += tile(32, 0, 25, 4, 1, x0 + 10, z, x1, z + 1)
    r += ["g 32 0 19 3 25 29 19"]                       # the hill's rock (rows 19..24) goes on 3 tiles
    r += ["g 32 4 19 5 25 28 19 0 2"]                   # the rock's end: its east side turned round
    return r


def route4_sw_sea():
    """Route 4, the cell south of route4_sw (11,18): sea, and along its first row the foam lip round the outer
    corner and under the steps going east (block 35 row 8, columns 0..11)."""
    r = ["c 1 0", "f sea_mizu1"]
    r += tile(35, 0, 9, 10, 13, 0, 0, 20, 2)            # sea, but not under the lip's two rows (they bring their own)
    r += tile(35, 0, 9, 10, 13, 0, 2, 32, 32)
    r += ["f"]
    # the lip round the corner and under the steps, with the cliff's foot and the foam south of it: two rows
    # (block 35 rows 8..9, columns 0..10; column 11 there starts the next bend south, so the last tile before the
    # border is the straight lip of column 9 again, the shape block 35's own lip has across the border)
    r += ["G 35 0 8 11 10 20 0"]
    r += ["G 35 9 8 10 10 31 0"]
    return r


def route4_e16():
    """Route 4, the cell east of block 30 (14,16): sand, the fence line and the raised road go on (block 30's
    columns 21..30).  The raised road's shadow ("kage_out") is pasted as it looks: its texture is a picture,
    not a pattern that repeats."""
    r = ["c -1 0", "f !kage_out"]
    r += tile(30, 21, 0, 10, 32, 0, 0, 32, 32)          # everything but the shadow
    r += ["f kage_out"]
    r += [p.replace("g ", "G ", 1) for p in tile(30, 21, 0, 10, 32, 0, 0, 32, 32)]   # the shadow, as it looks
    r += ["f"]
    return r


def route10_e():
    """Route 10, the cell east of block 80 (16,3): the hill's top (176 units high, columns 27..31 of every row)
    goes on across the whole cell."""
    return ["c -1 0"] + tile(80, 27, 0, 5, 32, 0, 0, 32, 32)


def route15_w():
    """Route 15, the cell west of block 100 (17,13): the mountain along block 100's west border goes on.  Rows
    16..23 hold a path just inside the border: there only the border's own mountain column is copied."""
    r = ["c 1 0"]
    r += tile(100, 0, 0, 2, 3, 0, 0, 32, 3)             # its north slope (rows 0..2): the border's two columns (columns 2..5 hold a notch)
    r += tile(100, 0, 3, 5, 13, 0, 3, 32, 16)           # its top (rows 3..15): even across columns 0..4
    r += tile(100, 0, 3, 5, 8, 0, 16, 32, 24, -20)      # beside the path: the even top, 20 lower (the border column there is 76 high)
    r += tile(100, 0, 24, 5, 8, 0, 24, 32, 32)          # the south part
    return r


def route15_top():
    """Route 15, the cells north and south of route15_w (17,12 and 17,14): the mountain's top, from block 100's
    border columns where the top is even (columns 0..1, rows 3..10, all 96 high), over the whole cell."""
    return ["c 1 0"] + tile(100, 0, 3, 2, 8, 0, 0, 32, 32)


def route12_w():
    """Route 12, the cell west of its gate (17,5): what Village Bridge shows on its side of the same gate, trees
    to the north and south and grass between them, from block 81's own west border (rows 0..11 and 18..31:
    trees; rows 12..17: the open ground the gate stands on)."""
    r = ["c 1 0"]
    r += tile(81, 0, 0, 7, 12, 0, 0, 32, 12)            # trees, north
    r += tile(81, 0, 12, 7, 6, 0, 12, 32, 18)           # the open ground west of the gate
    r += tile(81, 0, 18, 7, 14, 0, 18, 32, 32)          # trees, south
    return r


def route8_water(cx, cz):
    """Route 8: a sea cell beside block 69 (cell 7,5), built from block 69's own open water (columns 24..31,
    rows 9..31: river floor and water, 92 units down).  The game's sea block there (251, 8 units down) left a
    gap the sky showed through where the two waters met."""
    # ("f !kawa_fuchi.1": the river edge strips in block 69's water stay in Route 8, not out in the open sea)
    return ["c %d %d" % (7 - cx, 5 - cz), "f !kawa_fuchi.1"] + tile(69, 24, 9, 8, 23, 0, 0, 32, 32) + ["f"]


def route16_e():
    """Route 16, the cell east of block 45 (16,13): the mountain along its east border goes on.  Rows 10..19
    hold the fenced path just inside it: there only the border's own column is copied."""
    r = ["c -1 0"]
    r += tile(45, 24, 0, 8, 10, 0, 0, 32, 10)           # the north part
    r += tile(45, 31, 10, 1, 10, 0, 10, 32, 20)         # beside the path: the border column only
    r += tile(45, 24, 20, 8, 12, 0, 20, 32, 32)         # the south part
    return r


def route4_ne():
    """Route 4, the cell east of block 31 (14,15): the hill's top and its south edge go on."""
    return route4_e(31, 27, 5)


def route4_e17():
    """Route 4, the cell east of block 33 (14,17): sand."""
    return route4_e(33, 21, 10)


def route4_e18():
    """Route 4, the cell east of block 34 (14,18): sand, and the fence along row 15."""
    return route4_e(34, 24, 8)


def route13_east(cz):
    """The south side's rock and beach (block 272, columns 4..11, rows 16..23) turned to face east, down the cell's
    columns 24..31.  The game's own east-facing cliffs squeeze their texture (a repeat every 11 map units: the
    field's camera never sees them from the side); a battle does, and copies of them were streaks."""
    return ["c 0 %d" % cz] + ["G 272 4 16 12 24 24 %d 0 3" % z for z in ((0, 8) if cz == 0 else (0, 8, 16, 24))]


def route13_hill():
    """Route 13, the hill north of the beach (22,5).  The game modelled the west half of the block only: past it a
    battle saw the sky through a hole in the sea, and the hill cut open.  The hill goes on to column 24 and ends there
    with a corner, its beach round it."""
    r = ["c 0 0"]
    for sx, w, dx in ((0, 12, 0), (0, 12, 12)):
        r += ["g 272 %d 0 %d 14 %d 0" % (sx, sx + w, dx), "G 272 %d 14 %d 32 %d 14" % (sx, sx + w, dx)]
    r += route13_east(0)
    r += ["G 272 0 17 1 18 24 17", "G 272 0 18 1 24 24 18"]     # sand and shore under the corner of the bank
    r += ["G 272 4 20 5 21 25 20", "G 272 4 21 11 32 25 21", "G 272 0 24 1 32 24 24"]
    r += ["c -1 1", "G 86 24 12 25 13 24 16"]                   # the corner of the bank: the game's own (block 86)
    r += ["G 86 24 13 31 15 25 18", "G 86 25 15 31 16 26 20"]   # and of the shore
    r += ["c 0 0", "G 272 4 17 6 24 25 16 0 3"]
    return r


def route13_forest(cz):
    """The filler forest north of that hill, (22,4) and (22,3): it ends at the same column, with the same coast."""
    return route13_east(5 - cz) + ["c 0 0", "g 104 0 0 24 32 0 0"]


def route13_sea():
    """The open sea (23,6) without the three hedges the game's makers left standing on it."""
    return ["c 0 0", "g 271 0 0 32 32 0 0"]


# What is seen past a gate.  Behind it lies a town whose blocks have textures of their own, and the route does not load
# them: they stay white.  From the route's zone alone the block takes the route's textures in place of its own ("n"),
# loses what the route has nothing like ("d"), or is the filler forest, with grass where the gate's house stands.
# note, cell, the route's zone, recipe
GATES = [
    ("Route 9, Opelucid City's road behind the gate", (12, 5), 348, "p 75;n c8_michi02b michi02b"),
    ("Route 11, the same road from the east", (13, 5), 365, "p 77;n c8_michi02b michi02b"),
    ("Route 10, the same road from the north", (13, 4), 355, "p 76;n c8_michi02b michi02b"),
    ("Route 1, Route 17's currents", (22, 23), 317, "p 23;d sea_nagare01;d nagare_iwa.1;d sea_asase02"),
    ("Route 2, Accumula Town behind the gate: the route's own ground goes on over it", (23, 20), 319,
     "p 6;" + ";".join("g 6 30 0 32 32 %d 0 1" % x for x in range(32, 48, 2))),
    ("Route 3, Nacrene City behind the gate: the same", (21, 18), 321,
     "p 15;" + ";".join("g 15 0 0 2 32 %d 0 1" % x for x in range(-16, 0, 2))),
    ("Route 5, Nimbasa City behind the gate: forest round the gate's house", (12, 13), 329, "g 104 0 0 32 18 0 0;g 104 6 18 32 28 6 18;g 104 0 28 32 32 0 28;f grass01ax;g 104 0 18 6 28 0 18"),
    ("Route 5, the forest south of that", (12, 14), 329, "g 104 0 0 32 32 0 0"),
    ("Route 16, Nimbasa City from the east", (13, 13), 383, "g 104 0 0 32 18 0 0;g 104 0 18 24 32 0 18;f grass01ax;g 104 24 18 32 32 24 18"),
    ("Route 16, the forest south of that", (13, 14), 383, "g 104 0 0 32 32 0 0"),
]

# name, cell of the overworld's grid, replaces one of the game's filler blocks there, recipe
TABLE = [
    ("route4_nw", (11, 16), False, route4_nw),
    ("route4_sw", (11, 17), False, route4_sw),
    ("route4_sw_sea", (11, 18), True, route4_sw_sea),
    ("route4_ne", (14, 15), False, route4_ne),
    ("route4_e16", (14, 16), False, route4_e16),
    ("route4_e17", (14, 17), False, route4_e17),
    ("route4_e18", (14, 18), False, route4_e18),
    ("route8_e", (8, 5), True, lambda: route8_water(8, 5)),
    ("route8_ne", (8, 4), False, lambda: route8_water(8, 4)),
    ("route8_nee", (9, 4), False, lambda: route8_water(9, 4)),
    ("route8_ee", (9, 5), False, lambda: route8_water(9, 5)),
    ("route10_e", (16, 3), False, route10_e),
    ("route12_w", (17, 5), False, route12_w),
    ("route15_n", (17, 12), False, route15_top),
    ("route15_w", (17, 13), False, route15_w),
    ("route15_s", (17, 14), False, route15_top),
    ("route16_e", (16, 13), False, route16_e),
    ("route13_hill", (22, 5), True, route13_hill),
    ("route13_n1", (22, 4), True, lambda: route13_forest(4)),
    ("route13_n2", (22, 3), True, lambda: route13_forest(3)),
    ("route13_sea", (23, 6), True, route13_sea),
]
NOTES = {
    "route4_nw": "Route 4, west of the hut: the plateau, the raised road and the rock's end, then sand",
    "route4_sw": "Route 4, west of the south-west hill: the game's own coast from the block south of it",
    "route4_sw_sea": "Route 4, south of that cell: sea, and the foam lip under the new coast (in place of block 250)",
    "route4_ne": "Route 4, north-east: the hill's top and its south edge go on",
    "route4_e16": "Route 4, east: sand, the fence line, the raised road and its shadow go on",
    "route4_e17": "Route 4, east: sand",
    "route4_e18": "Route 4, east: sand and the fence",
    "route8_e": "Route 8: open water from block 69's own, at its height (in place of block 251, which sat higher)",
    "route8_ne": "Route 8: the same water",
    "route8_nee": "Route 8: the same water",
    "route8_ee": "Route 8: the same water",
    "route10_e": "Route 10, east: the hill's top goes on",
    "route12_w": "Route 12, west of the gate: trees north and south, open ground between, as Village Bridge's side",
    "route15_n": "Route 15, west: the mountain's top",
    "route15_w": "Route 15, west: the mountain along the border goes on",
    "route15_s": "Route 15, west: the mountain's top",
    "route16_e": "Route 16, east: the mountain along the border goes on",
    "route13_hill": "Route 13, the hill north of the beach: it ends with a corner and its beach (the game left it cut open)",
    "route13_n1": "Route 13, the forest behind that hill, to the same coast",
    "route13_n2": "Route 13, the same, further north",
    "route13_sea": "Route 13, the open sea without the three hedges left on it",
}


def c_rows():
    out = ["/* made by tools/map_edge_recipes.py --c: change the recipes there */"]
    for name, (cx, cz), repl, fn in TABLE:
        text = ";".join(fn())
        out.append("    /* %s */" % NOTES[name])
        parts = []
        while text:
            n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1
            parts.append(text[:n])
            text = text[n:]
        out.append("    { 0, %d, %d, %d," % (cx, cz, 1 if repl else 0))
        for i, p in enumerate(parts):
            out.append('      "%s"%s' % (p, " }," if i == len(parts) - 1 else ""))
    for note, (cx, cz), zone, text in GATES:
        out += ["    /* %s */" % note, "    { 0, %d, %d, 1," % (cx, cz)]
        while text:
            n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1
            out.append('      "%s"%s' % (text[:n], ", %d }," % zone if n == len(text) else ""))
            text = text[n:]
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--c":
        sys.stdout.write(c_rows())
    elif len(sys.argv) > 1 and sys.argv[1] == "--env":
        want = sys.argv[2:] or [t[0] for t in TABLE]
        print("|".join("%d,%d%s:%s" % (cx, cz, "!" if repl else "", ";".join(fn()).replace(" ", "+"))
                       for name, (cx, cz), repl, fn in TABLE if name in want))
    else:
        sys.exit(__doc__)

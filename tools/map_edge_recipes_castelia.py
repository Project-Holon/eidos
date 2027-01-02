#!/usr/bin/env python3
"""map_edge_recipes_castelia.py [--c|switch]: the sky over Castelia City's harbour road, for wide screens.

The harbour road is a map of its own (grid 132, 2 x 2 cells: blocks 635 637 / 636 638), walked on rails.  Block 635
holds no ground: only the sky, in pieces that turn to face the camera.  On the road's sea side the camera looks up at
the city, and a wide screen saw past both ends of that sky, where only the clear colour is.

The patch adds to the game's own block (sdk/map_blocks.c "p"), and takes nothing out.  All places below are the
model's own (map units, before the pieces turn):

  - the clouds (c3_sky2, 128 x 64): one picture each side of the city, x 185 to 764 and x -762 to -183, y 120 to 536.
    The game draws the right one as the left one's mirror image, with the picture's column 0 at the outer end.  One
    more picture goes on at each outer end, from column 0 again: the columns meet, where the picture repeated the same
    way round showed a cut from top to bottom.  A plain mirror image made a face of the clouds, so the picture is
    drawn wider and leans (CLOUDS): the two halves meet at the join and differ away from it;
  - the haze over the horizon (w_gra, a gradient from top to bottom): the block's second shape of that texture, three
    bands each side, x 193 to 768 and x -766 to -191.  The bands go on as they are.

    --c     the table rows for sdk/map_edges_castelia.inc
    switch  the test switch's form: EIDOS_MAP_EDGES_BUILD="132@0,0!:recipe", '+' for spaces
"""
import sys

UP = "21:1ff00000"      # the normal every triangle of the block has


# The clouds past an outer end: the part of the piece's width from the join, the picture's column at four heights
# (the picture's rows 0, 22, 44 and its foot at the join) and the picture's row there.
ROWS = (0, 22, 44, 63.6875)
CLOUDS = ((0.0, (0, 0, 0, 0), ROWS),
          (0.2, (6, 6, 24, 26), (0, 28, 47, 63.6875)),
          (1.0, (40, 60, 92, 92), (0, 32, 48, 63.6875)))


def num(v):
    return ("%.4f" % (round(v * 16.0) / 16.0)).rstrip("0").rstrip(".")


def piece(tex, a, b, c, d):
    """The two triangles of an upright piece, its corners (x y z s t) round from the lower left one, facing the camera
    as the game's do."""
    return ["t %s %s" % (tex, "  ".join(" ".join(num(v) for v in p) + " " + UP for p in tri))
            for tri in ((a, b, c), (a, c, d))]


def quad(tex, x0, x1, y0, y1, z0, z1, s0, s1, t0, t1):
    """A piece from x0 to x1 and from the foot (y0, z0, t0) to the top (y1, z1, t1)."""
    return piece(tex, (x0, y0, z0, s0, t0), (x1, y0, z0, s1, t0), (x1, y1, z1, s1, t1), (x0, y1, z1, s0, t1))


def clouds(x, w):
    """The clouds going on from x over the width w (to the west when it is less than 0)."""
    out = []
    for (f0, s0, t0), (f1, s1, t1) in zip(CLOUDS, CLOUDS[1:]):
        for k in range(3):
            top, foot = (536 - 416 * ROWS[j] / ROWS[3] for j in (k, k + 1))
            near = [(x + w * f0, y, -272, s0[j], t0[j]) for y, j in ((foot, k + 1), (top, k))]
            far = [(x + w * f1, y, -272, s1[j], t1[j]) for y, j in ((foot, k + 1), (top, k))]
            left, right = (near, far) if w > 0 else (far, near)
            out += piece("c3_sky2", left[0], right[0], right[1], left[1])
    return out


def block_635():
    out = ["p 635"]
    w = 763.8125 - 185.375
    out += clouds(763.8125, w) + clouds(-761.8125, -w)
    for x0, x1 in ((768.0, 768.0 + w), (-766.0 - w, -766.0)):
        #                  foot     top      z foot  z top   t foot   t top
        for y0, y1, z0, z1, t0, t1 in ((76, 112, -248, -256, 0.3125, 15.625),
                                       (112, 151.875, -256, -256, 15.625, 15.5625),
                                       (151.875, 264, -256, -256, 15.5625, 0.3125)):
            out += quad("w_gra#1", x0, x1, y0, y1, z0, z1, 3, 3, t0, t1)
    return out


if __name__ == "__main__":
    parts = block_635()
    if (sys.argv[1] if len(sys.argv) > 1 else "switch") == "--c":
        print("/* made by tools/map_edge_recipes_castelia.py --c: change the recipe there */")
        print("    /* Castelia City's harbour road: the sky goes on past both its ends */")
        print("    { 132, 0, 0, 1,")
        for k, part in enumerate(parts):        # (one part a line, a long one cut between two corners)
            last = k == len(parts) - 1
            text = part + ("" if last else ";")
            while len(text) > 108 and "  " in text[:108]:
                n = text.rfind("  ", 0, 108) + 2
                print('      "%s"' % text[:n])
                text = text[n:]
            print('      "%s"%s' % (text, " }," if last else ""))
    else:
        print("132@0,0!:" + ";".join(parts).replace(" ", "+"))

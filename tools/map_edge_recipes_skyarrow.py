#!/usr/bin/env python3
"""map_edge_recipes_skyarrow.py [--c|switch]: the patches of Skyarrow Bridge's south-east blocks (issue #80).

Skyarrow Bridge is a map of its own (grid 133, 2 x 3 cells of 2048 map units: blocks 639 642 / 640 643 / 641 644),
walked on rails.  Its blocks are one model each and no tiles ("NG").  On the south stairs the camera looks east,
and a wide screen sees past what the DS screen shows of block 643: the bay's coast turned north-east at once, so
the sea showed under the band of trees north of the stairs.

The patches change the game's own blocks in place (sdk/map_blocks.c "p"): triangles go ("x") and come ("t").
Nothing new is drawn: every triangle that comes carries a shape's own picture on by that shape's own mapping.

    --c     the table rows for sdk/map_edges_skyarrow.inc
    switch  the test switch's form: EIDOS_MAP_EDGES_BUILD="133@cx,cz!:recipe|...", '+' for spaces

All places below are the model's own: map units from the model's origin, which sits at the grid's (2048, 0, 3072)
for both blocks.  East is +x, south is +z.

Block 643 as the game has it:
  - grass (grass01ax) on a trapezoid whose north edge is the coast, z 704, from x -224 to 800
  - the painted forest (mori01a) east of the line from (608, 1024) through (800, 704), to the block's edge x 1824
  - the coast: straight along z 704 from x -224 to 800, then north-east to (1824, 256): z falls 448 over 1024
  - along the coast a bank (gake1_1: from the ground's edge down 32 and 16 out) and a foam strip (sea_gake02)
  - the band of trees: four columns of crossed sheets, 64 wide, from x 576 to 832, north end z 720.  One tree is
    64 long: a shadow on the ground (ki02c, y 5), two tiers of leaves (ki02bx y 53, ki02dx y 118) and a sheet of
    trunks down the column's middle (ki02ax, y 5 to 143)
"""
import sys

X0 = 288.0              # where the new coast turns north-east (the game's turns at 800)
XC = 800.0              # the game's turn
XE = 1824.0             # the block's east edge
ZS = 704.0              # the straight coast
SLOPE = -448.0 / 1024.0  # the game's slanted coast: the new one runs beside it
UP = "21:7fc00"         # the normal of level ground, as every level triangle of the block has it


def zc(x):
    """The new coast's ground edge east of X0."""
    return ZS + SLOPE * (x - X0)


def r16(v):
    """A place or a texture coordinate on the display list's grid of sixteenths."""
    return round(v * 16.0) / 16.0


def num(v):
    return ("%.4f" % r16(v)).rstrip("0").rstrip(".")


def corner(p, uv, n=None):
    return " ".join(num(c) for c in (p[0], p[1], p[2], uv[0], uv[1])) + (" " + n if n else "")


def tri(op, tex, cs):
    return "%s %s %s" % (op, tex, "  ".join(cs))


def block_643():
    out = []
    # The line between the grass and the painted forest meets the new coast at Q.
    k = 0.6 * -SLOPE
    qx = (XC - k * X0) / (1.0 - k)
    q = (qx, zc(qx))

    # Grass, by the grass's own mapping (2 map units a texel): the triangle between the old coast, the new one
    # and the forest's line.
    def grass(x, z):
        return corner((x, 0.0, z), ((x + 224.0) / 2.0, 416.0 + (z - ZS) / 2.0), UP)

    out.append(tri("t", "grass01ax", [grass(X0, ZS), grass(XC, ZS), grass(*q)]))

    # The coast's bank: 2 triangles along the straight coast, 2 along the slanted one.  The straight part now
    # ends at X0 and the slanted part runs from there: each corner keeps its height, its distance from the
    # ground's edge and its normal, and the picture's length along the coast grows or shrinks with the part.
    bank = [  # (x, y, z, s, t, normal), the game's four triangles
        [(1824, -32, 240, -304, 8, "21:25647000"), (800, -32, 688, 0, 8, "21:25635745"), (800, 0, 704, 0, 0, "21:25635745")],
        [(1824, -32, 240, -304, 8, "21:25647000"), (800, 0, 704, 0, 0, "21:25635745"), (1824, 0, 256, -304, 0, "21:25647000")],
        [(800, -32, 688, -304, 8, "21:25647000"), (-224, -32, 688, 0, 8, "21:23639400"), (-224, 0, 704, 0, 0, "21:23639400")],
        [(800, -32, 688, -304, 8, "21:25647000"), (-224, 0, 704, 0, 0, "21:23639400"), (800, 0, 704, -304, 0, "21:25647000")],
    ]
    # The foam strip: 4 triangles along each part, the same way.
    foam = [
        [(-224, -24, 690, 0, 0, UP), (800, -24, 690, -192, 0, UP), (800, -29, 686, -192, 6, UP)],
        [(-224, -24, 690, 0, 0, UP), (800, -29, 686, -192, 6, UP), (-224, -29, 686, 0, 6, UP)],
        [(-224, -29, 686, 0, 6, UP), (800, -29, 686, -192, 6, UP), (800, -29, 662, -192, 14, UP)],
        [(-224, -29, 686, 0, 6, UP), (800, -29, 662, -192, 14, UP), (-224, -29, 662, 0, 14, UP)],
        [(800, -24, 690, 0, 0, UP), (1824, -24, 242, -240, 0, UP), (1824, -29, 238, -240, 6, UP)],
        [(800, -24, 690, 0, 0, UP), (1824, -29, 238, -240, 6, UP), (800, -29, 686, 0, 6, UP)],
        [(800, -29, 686, 0, 6, UP), (1824, -29, 238, -240, 6, UP), (1824, -29, 214, -240, 14, UP)],
        [(800, -29, 686, 0, 6, UP), (1824, -29, 214, -240, 14, UP), (800, -29, 662, 0, 14, UP)],
    ]
    straight_len = (X0 + 224.0) / (XC + 224.0)      # the straight part's new share of its length
    slant_len = (XE - X0) / (XE - XC)               # the slanted part's new length against the old one
    forest = None
    for tex, tris in (("gake1_1", bank), ("sea_gake02", foam)):
        new = []
        for t in tris:
            out.append(tri("x", tex, [corner(c[:3], c[3:5]) for c in t]))
            slanted = all(c[0] >= XC for c in t)
            moved = []
            for (x, y, z, s, tt, n) in t:
                if not slanted:
                    if x == XC:
                        x, s = X0, s * straight_len
                else:
                    west = x == XC
                    nx = X0 if west else XE
                    z = zc(nx) + (z - (ZS if west else 256.0))
                    x, s = nx, s * slant_len
                moved.append(corner((x, y, z), (s, tt), n))
            new.append(tri("t", tex, moved))
        out += new
        if forest is None:
            # The painted forest, by its own mapping (4 map units a texel): the piece between the old slanted
            # coast and the new one, east of Q.  (Listed after the bank, as the shapes come in the block.)
            def paint(x, z):
                return corner((x, 0.0, z), ((x + 224.0) / 4.0, 96.0 + (z - 256.0) / 4.0), UP)

            forest = [tri("t", "mori01a", [paint(XC, ZS), paint(XE, 256.0), paint(XE, zc(XE))]),
                      tri("t", "mori01a", [paint(XC, ZS), paint(XE, zc(XE)), paint(*q)])]
            out += forest

    # The band of trees: each column goes on north a whole tree (64) at a time while the tree's square is on the
    # new land, 8 in from the coast.  The sheets' pictures repeat every tree, so they go on by their own mapping.
    north = []
    for col in range(4):
        xw = 576.0 + 64.0 * col
        zn = 720.0
        while zn - 64.0 >= zc(xw + 64.0) + 8.0:
            zn -= 64.0
        north.append(zn)
    for tex, y in (("ki02c", 5.0), ("ki02bx", 53.0), ("ki02dx", 118.0)):
        for col, zn in enumerate(north):
            xw, xe = 576.0 + 64.0 * col, 640.0 + 64.0 * col
            if zn == 720.0:
                continue

            def leaf(x, z):
                return corner((x, y, z), ((x - 576.0) / 2.0 - 32.0, 64.0 - (1680.0 - z) / 2.0), UP)

            out.append(tri("t", tex, [leaf(xw, zn), leaf(xw, 720.0), leaf(xe, 720.0)]))
            out.append(tri("t", tex, [leaf(xw, zn), leaf(xe, 720.0), leaf(xe, zn)]))
    for col, zn in enumerate(north):
        x = 608.0 + 64.0 * col
        if zn == 720.0:
            continue

        def trunk(z, y):
            return corner((x, y, z), (-(1680.0 - z) / 2.0, 64.0 if y == 5.0 else 0.0), UP)

        out.append(tri("t", "ki02ax", [trunk(zn, 5.0), trunk(720.0, 5.0), trunk(720.0, 143.0)]))
        out.append(tri("t", "ki02ax", [trunk(zn, 5.0), trunk(720.0, 143.0), trunk(zn, 143.0)]))
    return ["p 643"] + out


def block_644():
    """The forest hill behind (block 644, drawn with the painted forest's picture).  Its north face ran from its
    base (864, 0, 1024) over its peak (1792, 1056, 1024) down to the old coast at (1792, 0, 256).  It keeps its
    height north to z 628 and comes down to the new coast (8 in from it, as the trees), so the hill ends where the
    land does.  The picture goes on as the face maps it: the face's own mapping, carried on off its plane.  The
    model's box grows north by 256 with it (the game draws a block only when its box is in view)."""
    base = ((864.0, 0.0, 1024.0), (144.4375, 160.1875), "21:4a3de45")
    peak = ((1792.0, 1056.0, 1024.0), (207.4375, -106.625), "21:3f551675")
    foot = ((1792.0, 0.0, 256.0), (246.25, 111.6875), "21:2a83eae3")
    e1 = [peak[0][i] - base[0][i] for i in range(3)]
    e2 = [foot[0][i] - base[0][i] for i in range(3)]
    n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]

    def det(a, b, c):
        return (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0])
                + a[2] * (b[0] * c[1] - b[1] * c[0]))

    def at(p):
        # p - base = a e1 + b e2 + c n; the texture moves a times the first edge's step and b times the second's
        d = [p[i] - base[0][i] for i in range(3)]
        m = [[e1[0], e2[0], n[0]], [e1[1], e2[1], n[1]], [e1[2], e2[2], n[2]]]
        dd = det(*m)
        ma = [[d[r] if c == 0 else m[r][c] for c in range(3)] for r in range(3)]
        mb = [[d[r] if c == 1 else m[r][c] for c in range(3)] for r in range(3)]
        a, b = det(*ma) / dd, det(*mb) / dd
        return tuple(base[1][i] + a * (peak[1][i] - base[1][i]) + b * (foot[1][i] - base[1][i]) for i in range(2))

    ridge_p = (1792.0, 1056.0, 628.0)
    foot_p = (1792.0, 0.0, r16(zc(1792.0) + 8.0))

    def c(v):
        return corner(v[0], v[1], v[2])

    ridge = corner(ridge_p, at(ridge_p), peak[2])
    newfoot = corner(foot_p, at(foot_p), foot[2])
    return ["p 644",
            tri("x", "mori01a", [corner(v[0], v[1]) for v in (base, peak, foot)]),
            tri("t", "mori01a", [c(base), c(peak), ridge]),
            tri("t", "mori01a", [c(base), ridge, newfoot]),
            "B -1500 -32 -2048 2300 1344 3072"]


CELLS = [((1, 1), block_643, "block 643: the land north of the south stairs goes on to a coast that turns later"),
         ((1, 2), block_644, "block 644: the forest hill's north face goes on to the new coast")]

if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "switch"
    if mode == "--c":
        print("/* made by tools/map_edge_recipes_skyarrow.py --c: change the recipes there */")
        for (cx, cz), f, note in CELLS:
            parts = f()
            print("    /* Skyarrow Bridge, %s */" % note)
            print("    { 133, %d, %d, 1," % (cx, cz))
            for k, part in enumerate(parts):    # (one part a line, a long one cut between two corners)
                last = k == len(parts) - 1
                text = part + ("" if last else ";")
                while len(text) > 108 and "  " in text[:108]:
                    n = text.rfind("  ", 0, 108) + 2
                    print('      "%s"' % text[:n])
                    text = text[n:]
                print('      "%s"%s' % (text, " }," if last else ""))
    else:
        want = [tuple(int(v) for v in a.split(',')) for a in sys.argv[2:]] or [c for c, _, _ in CELLS]
        print("|".join("133@%d,%d!:%s" % (cx, cz, ";".join(f()).replace(" ", "+")) for (cx, cz), f, _ in CELLS
                       if (cx, cz) in want))

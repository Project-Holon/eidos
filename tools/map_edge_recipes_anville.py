# map_edge_recipes_anville.py [--c|switch]   the recipes of Anville Town's cells outside its grid (issue #70; matrix
# 128, blocks 157 158 / 159 160), chosen tile by tile.  See map_edge_recipes.py for the overworld's.
#   --c     the table rows for sdk/map_edges_anville.inc
#   switch  the test switch's form: EIDOS_MAP_EDGES_BUILD="128@cx,cz:recipe|...", '+' for spaces
#
# The rules the choices follow:
#  - Trees.  Anville's forests are crossed tree pictures: a 32-texel texture (ki03ax, ki03bx, ki03dx, ki02c) per
#    tree, one tree every 2 tiles.  A copy moved by an even number of tiles shows the same trees as the source
#    (its texture goes on with the world, and the world's pattern repeats every 2 tiles).  So every tree part
#    below moves an even number of tiles, and its rectangle ends on the line between two trees: the planes are
#    never cut, and copies side by side meet where two trees meet.
#  - Ground and rock.  Their textures go on with the world (the "c" line), so any width repeats with no seam.
#    Each strip is straight along the copy's direction in the source (no corner, no flower, no shadow in it).
import sys


def row(src, x0, z0, x1, z1, dx_from, dx_to, dz):
    """Copies of the source tiles [x0, x1) x [z0, z1) side by side from dx_from to dx_to (the last cut to fit)."""
    out = []
    w = x1 - x0
    dx = dx_from
    while dx < dx_to:
        n = min(w, dx_to - dx)
        out.append("g %d %d %d %d %d %d %d" % (src, x0, z0, x0 + n, z1, dx, dz))
        dx += n
    return out


def west_top():
    """Cell (-1,0), west of block 157.  157's own forest already goes on 10 tiles past the map (to x = -10, and
    to -12 in rows 0..3: the game draws it), so the cell's east 10 or 12 columns are the game's.  The forest goes
    on west of that: 157's first two columns (x 0..2), the forest's own edge column, copied 2 tiles at a time.
    Rows 0..3 have the road under the trees (michi01a), rows 4..31 grass: both copied as they are.  The copies
    stop where 157's overhang starts (local x 20 and 22: world -12 and -10), on a line between two trees."""
    r = ["c 1 0"]
    r += row(157, 0, 0, 2, 4, 0, 20, 0)
    r += row(157, 0, 4, 2, 32, 0, 22, 4)
    return r


def west_bottom():
    """Cell (-1,1), west of block 159.  At the map's edge (x 0..2) 159 shows, north to south: a rock (its north
    side at row 0, its top at 64, its south face at row 13), a strip of forest (rows 14..19), and a second rock
    (its north side at row 20, its top to the map's south edge).  Each goes on west unchanged: 159's columns
    0..1, which hold no corner (the first rock turns north at x = 2.3)."""
    r = ["c 1 0"]
    r += row(159, 0, 0, 2, 14, 0, 32, 0)
    r += row(159, 0, 14, 2, 20, 0, 32, 14)
    r += row(159, 0, 20, 2, 32, 0, 32, 20)
    return r


def east_top():
    """Cell (2,0), east of block 158.  158 ends at x = 31.5 with a small lip (78 down to 74) and nothing in its
    last half tile, so every part below starts one tile west (local x -1, world 63): it covers the lip and the
    gap, and the ground goes on at 78.  Rows 0..13: the grass top of the raised strip along the map's east edge
    (158's columns 29..30, flat at 78) goes on east.  Rows 14..31: the forest on that raised ground (158's columns
    23..30, all trees, 8 tiles = 4 trees), moved 24, 16, 8 and 0 tiles: even, so its trees stay the source's."""
    r = ["c -1 0"]
    r += row(158, 29, 0, 31, 14, -1, 32, 0)
    r += row(158, 23, 14, 31, 32, -1, 32, 14)
    return r


def east_bottom():
    """Cell (2,1), east of block 160.  As above, the parts start at local x -1 over 160's lip.  Rows 0..19: the
    forest on the raised ground (160's columns 23..30), as in (2,0), so the two cells meet tree to tree.  Row 20:
    the raised ground's south cliff (lip, face, foot; 160's columns 23..30, straight).  Rows 21..23: the low grass
    at the cliff's foot (160's columns 28..30: no tree there).  Rows 24..31: the low forest (160's columns 18..25,
    all trees, its own pattern one tile off the high forest's), moved 18, 10, 2 tiles west and 6 east: even.  It
    starts at local x 0, where 160's own low forest ends on a line between two trees."""
    r = ["c -1 0"]
    r += row(160, 23, 0, 31, 20, -1, 32, 0)
    r += row(160, 23, 20, 31, 21, -1, 32, 20)
    r += row(160, 28, 21, 31, 24, 0, 32, 21)
    r += row(160, 18, 24, 26, 32, 0, 32, 24)
    return r


CELLS = [((-1, 0), west_top), ((-1, 1), west_bottom), ((2, 0), east_top), ((2, 1), east_bottom)]

if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "switch"
    if mode == "--c":
        notes = {(-1, 0): "west, north cell: the forest west of block 157 goes on",
                 (-1, 1): "west, south cell: rock, forest and rock from block 159's west border",
                 (2, 0): "east, north cell: the raised grass and the high forest of block 158 go on",
                 (2, 1): "east, south cell: the high forest, the cliff, the low grass and the low forest of block 160"}
        print("/* made by tools/map_edge_recipes_anville.py --c: change the recipes there */")
        for (cx, cz), f in CELLS:
            text = ";".join(f())
            print("    /* Anville Town, %s */" % notes[(cx, cz)])
            print("    { 128, %d, %d," % (cx, cz))
            while text:
                n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1
                print('      "%s"%s' % (text[:n], " }," if n == len(text) else ""))
                text = text[n:]
    else:
        want = [tuple(int(v) for v in a.split(',')) for a in sys.argv[2:]] or [c for c, _ in CELLS]
        print("|".join("128@%d,%d:%s" % (cx, cz, ";".join(f()).replace(" ", "+")) for (cx, cz), f in CELLS
                       if (cx, cz) in want))

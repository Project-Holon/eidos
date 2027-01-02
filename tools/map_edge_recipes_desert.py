# map_edge_recipes_desert.py [--c|switch]   the recipes of the Desert Resort's cells outside its grid (issue #91;
# matrix 103, 3 x 3 cells: blocks 347 350 353 / 348 351 354 / 349 352 355).  See map_edge_recipes_anville.py.
#   --c     the table rows for sdk/map_edges_desert.inc
#   switch  the test switch's form: EIDOS_MAP_EDGES_BUILD="103@cx,cz:recipe|...", '+' for spaces
#
# Walkable ground comes within 8 tiles of the west edge and 10 of the east, so a 16:9 view sees past both.  At the
# edge the map shows two things, both straight along x there: the rocky plateau round the desert, one flat top, and
# in the north cells the sea with its coast.  Their textures go on with the world (the "c" line), so a strip copied
# side by side shows no seam.
import sys

from map_edge_recipes_anville import row


def west_top():
    """Cell (-1,0), west of block 347: the sea, the coast (rows 22 to 26) and the plateau.  347's columns 0..7: the
    coast turns north at column 8."""
    return ["c 1 0"] + row(347, 0, 0, 8, 32, 0, 32, 0)


def west_middle():
    """Cell (-1,1), west of block 348: the plateau, 348's columns 0..7."""
    return ["c 1 0"] + row(348, 0, 0, 8, 32, 0, 32, 0)


def west_bottom():
    """Cell (-1,2), west of block 349: the plateau, 349's columns 0..5 (the path starts at column 7)."""
    return ["c 1 0"] + row(349, 0, 0, 6, 32, 0, 32, 0)


def east_top():
    """Cell (3,0), east of block 353: as west_top, 353's columns 30..31 (its coast is straight from column 27, the
    cliff south of it from column 30)."""
    return ["c -1 0"] + row(353, 30, 0, 32, 32, 0, 32, 0)


def east_middle():
    """Cell (3,1), east of block 354: the plateau, 354's columns 24..31."""
    return ["c -1 0"] + row(354, 24, 0, 32, 32, 0, 32, 0)


def east_bottom():
    """Cell (3,2), east of block 355: the plateau, 355's columns 24..31, down to its south cliff (row 27)."""
    return ["c -1 0"] + row(355, 24, 0, 32, 32, 0, 32, 0)


CELLS = [((-1, 0), west_top), ((-1, 1), west_middle), ((-1, 2), west_bottom),
         ((3, 0), east_top), ((3, 1), east_middle), ((3, 2), east_bottom)]

if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "switch"
    if mode == "--c":
        notes = {(-1, 0): "west, north cell: the sea, the coast and the plateau of block 347 go on",
                 (-1, 1): "west, middle cell: the plateau of block 348",
                 (-1, 2): "west, south cell: the plateau of block 349",
                 (3, 0): "east, north cell: the sea, the coast and the plateau of block 353",
                 (3, 1): "east, middle cell: the plateau of block 354",
                 (3, 2): "east, south cell: the plateau of block 355"}
        print("/* made by tools/map_edge_recipes_desert.py --c: change the recipes there */")
        for (cx, cz), f in CELLS:
            text = ";".join(f())
            print("    /* Desert Resort, %s */" % notes[(cx, cz)])
            print("    { 103, %d, %d," % (cx, cz))
            while text:
                n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1
                print('      "%s"%s' % (text[:n], " }," if n == len(text) else ""))
                text = text[n:]
    else:
        want = [tuple(int(v) for v in a.split(',')) for a in sys.argv[2:]] or [c for c, _ in CELLS]
        print("|".join("103@%d,%d:%s" % (cx, cz, ";".join(f()).replace(" ", "+")) for (cx, cz), f in CELLS
                       if (cx, cz) in want))

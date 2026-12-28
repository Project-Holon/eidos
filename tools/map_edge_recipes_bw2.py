#!/usr/bin/env python3
"""map_edge_recipes_bw2.py: the map blocks eidos builds past Black 2's map edges for wide screens, place by place.

    map_edge_recipes_bw2.py --c                    the table rows for games/bw2/ui/own/map_edges_recipes.inc
    map_edge_recipes_bw2.py --env [NAME..]         recipes as a value of the test switch EIDOS_MAP_EDGES_BUILD
    map_edge_recipes_bw2.py --list [NAME..]        "NAME<TAB>recipe" lines

Black 2's blocks draw past their own 32 x 32 tiles, about 8 tiles to each side: enough for the DS, not for a wide
screen.  The recipes do the same a little further: each is a patch of one of the game's blocks (sdk/map_blocks.c, "p"),
which then draws some more ground outside its tiles.  So it is loaded with the block, needs no cell of the grid, and
goes on in every direction.  A place is written in the tiles of its whole grid, and what is added starts where the
game's own ground ends.  It goes on with what the map shows there: ground, a cliff, a road from the outermost tiles,
and the game's own filler forest where trees stand.
"""
import sys

WOOD = 204                              # the game's filler forest: a tree every two tiles, the ground at 0
UP = "21:0007fc00"                      # the normal the painted backdrops have
OPAQUE = ("grass01ax", "gake01a", "gake1_0", "gake1_1", "yamagake01", "ki03ax", "ki03bx", "ki03dx", "michi01a", "mizu_sita2")
FAR = 16                                # a block's corners reach 48 tiles from its middle at most: 16 past its edge
LAND = ("grass01ax", "gake01a", "gake1_1", "kisetu_hana", "kisetu_yuki", "C12_isi01", "C12_isi02")


class Place:
    def __init__(self, name, grid, note, blocks):
        """blocks: the blocks that get the parts, {number: its cell}"""
        self.name, self.grid, self.note, self.blocks, self.parts = name, grid, note, blocks, []
        self.drawn = []

    def quad(self, host, tex, a, b, c, d):
        """An upright piece of a painted backdrop, drawn by block host: its corners (x y z s t, map units from the
        block's middle) round from the lower left one."""
        num = lambda v: ("%.4f" % (round(v * 16.0) / 16.0)).rstrip("0").rstrip(".")
        for tri in ((a, b, c), (a, c, d)):
            self.drawn.append((host, "t %s %s" % (tex, "  ".join(" ".join(num(v) for v in q) + " " + UP for q in tri))))

    def object(self, host, model, x, y, z):
        """One more placed object of the building model, in map units from the block's middle."""
        self.drawn.append((host, "o %d %.4f %g %g" % (model, x, y, z)))

    def across(self, host, src, x0, z0, x1, z1, only, dx=0):
        """The tiles of block src where they are, also drawn by block host: what the player sees from host's side while
        src is not loaded.  only: the textures to take, none that is see-through (both blocks draw it when both are
        loaded).  dx: that many tiles further east."""
        self.drawn += [(host, None, src, x0, z0, x1, z1, only, dx)]

    def put(self, src, x0, z0, x1, z1, x, z, dy=0, how="g"):
        """The tiles [x0, x1) x [z0, z1) of the grid, as block src draws them, copied to x, z."""
        self.parts.append((src, x0, z0, x1, z1, x, z, dy, how))

    def carry(self, src, x0, z0, x1, z1, tx0, tz0, tx1, tz1, dy=0, how="g"):
        """The same tiles again and again over [tx0, tx1) x [tz0, tz1), cut to fit, in step with the source."""
        w, h = x1 - x0, z1 - z0
        fx, fz = tx0 - (tx0 - x0) % w, tz0 - (tz0 - z0) % h
        for z in range(fz, tz1, h):
            for x in range(fx, tx1, w):
                a, b, c, d = max(x, tx0), max(z, tz0), min(x + w, tx1), min(z + h, tz1)
                if a < c and b < d:
                    self.put(src, x0 + a - x, z0 + b - z, x0 + c - x, z0 + d - z, a, b, dy, how)

    def wood(self, host, dy, x0, z0, x1, z1, ox=0, oz=0):
        """Forest at height dy, drawn by block `host`.  ox, oz: 1 where its trees stand on odd tiles."""
        self.parts.append((WOOD, x0, z0, x1, z1, host, (ox, oz), dy, "g"))

    def cells(self):
        """{cell: recipe}: one patch for each block that gets parts"""
        out = {}
        for host, text, *of in self.drawn:
            r = out.setdefault(self.blocks[host], ["p %d" % host])
            if text:
                r.append(text)
                continue
            src, x0, z0, x1, z1, only, dx = of
            (hx, hz), (sx, sz) = self.blocks[host], self.blocks[src]
            for tex in only:
                r += ["f " + tex, "g %d %d %d %d %d %d %d" % (src, x0 - sx * 32, z0 - sz * 32, x1 - sx * 32, z1 - sz * 32,
                                                             x0 + dx - hx * 32, z0 - hz * 32)]
            r.append("f")
        for src, x0, z0, x1, z1, x, z, dy, how in self.parts:
            high = " %g" % dy if dy else ""
            host = x if src == WOOD else src
            cx, cz = self.blocks[host]
            r = out.setdefault((cx, cz), ["p %d" % host])
            tx, tz = (x0, z0) if src == WOOD else (x, z)
            tx, tz = tx - cx * 32, tz - cz * 32
            w, h = x1 - x0, z1 - z0
            assert -FAR <= tx and tx + w <= 32 + FAR and -FAR <= tz and tz + h <= 32 + FAR, \
                "%s: block %d cannot draw as far as %d %d .. %d %d" % (self.name, host, x0, z0, x1, z1)
            if src != WOOD:
                sx, sz = x0 - cx * 32, z0 - cz * 32
                r.append("%s %d %d %d %d %d %d %d%s" % (how, src, sx, sz, sx + w, sz + h, tx, tz, high))
                continue
            # the forest's own period is 2: any even shift of it is the same
            ox, oz = z
            u = tx
            while u < tx + w:
                su = (u - ox) % 2
                nu = min(tx + w - u, 32 - su)
                v = tz
                while v < tz + h:
                    sv = (v - oz) % 2
                    nv = min(tz + h - v, 32 - sv)
                    r.append("g %d %d %d %d %d %d %d%s" % (WOOD, su, sv, su + nu, sv + nv, u, v, high))
                    v += nv
                u += nu
        return {c: ";".join(r) for c, r in out.items()}


def aspertia():
    """The town (blocks 280, 279) and the hills north of it (281, 282)."""
    p = Place("asp", 0, "Aspertia City and Route 19", {281: (1, 21), 282: (2, 21), 280: (1, 22), 279: (1, 23)})
    p.wood(280, 16, 16, 704, 32, 708)
    p.wood(280, 144, 16, 708, 24, 718, 1, 1)                # the lookout's hill
    p.carry(280, 24, 718, 26, 719, 16, 718, 24, 719)        # its cliff
    p.wood(280, 80, 16, 719, 24, 736, 0, 1)                 # the terrace
    p.wood(279, 80, 16, 736, 24, 767, 0, 1)
    p.carry(279, 24, 767, 26, 768, 16, 767, 24, 768)        # and its cliff
    p.wood(279, 16, 16, 768, 24, 776)
    p.wood(279, 16, 16, 776, 80, 782)                       # the forest south and east of the town
    p.wood(279, 16, 72, 736, 80, 776)
    p.wood(280, 16, 72, 704, 80, 736)
    # The view from the lookout: block 281 also holds the painted mountains and the sky over them.  They go on to both
    # sides, and the hills of Route 19 are drawn to the east, whose block is not loaded there.
    for x in (-992, 992):                                   # the sky, 1000 wide, and its clouds, which repeat every 516.8
        p.object(281, 443, x, -16, 0)
    for x in (-516.8125, 516.8125):
        p.object(281, 442, x, -16, 0)
    p.across(281, 282, 64, 674, 80, 680, ("grass01ax",))     # without the small step on the hill's corner, whose top is out of reach
    p.across(281, 282, 64, 675, 66, 680, ("yamagake01", "gake1_1"))
    p.across(281, 282, 66, 675, 80, 680, OPAQUE[1:])
    p.across(281, 282, 64, 680, 80, 698, OPAQUE)
    east, west = 1000, -1000
    for x0, x1, dx in ((8, 19, -12), (9, 20, -24)):                    # the land in front of them, further west than the block has it
        p.across(281, 281, x0, 666, x1, 704, LAND, dx)
        p.across(281, 281, 12, 679, 19, 691, ("C12_ki01", "C12_ki02"), dx)
    for tex, y0, y1, z, s, per, t0, t1 in (("C12_yama001", 60.7812, 239.7812, -320, -192.875, 0.20535, 64, 0),
                                           ("C12_yama003", 81.5625, 221.3125, -281, 245.625, 0.28163, 64, 0),
                                           ("C12_yama002", 96.375, 131.1562, -224.0625, 322.5625, 0.6323, 31.5625, 0.4375)):
        s1 = s + per * (east - 263)
        p.quad(281, tex, (263, y0, z, s, t0), (east, y0, z, s1, t0), (east, y1, z, s1, t1), (263, y1, z, s, t1))
    for tex, y0, y1, z, s, per, t0, t1 in (("C12_yama001", 60.7812, 239.7812, -320, -400.25, 0.22954, 64, 0),
                                           ("C12_yama004", 81.5625, 221.3125, -281, 0, 0.27778, 64, 0),
                                           ("C12_yama002", 96.375, 131.1562, -224.0625, -258.5625, 0.6323, 31.5625, 0.4375)):
        s1 = s + per * (west + 656)
        p.quad(281, tex, (west, y0, z, s1, t0), (-656, y0, z, s, t0), (-656, y1, z, s, t1), (west, y1, z, s1, t1))
    sky = ((124, 47.7812, 15.8125, 102, 43.5312), (160.8125, 14.4688, 5.6875, 112, 14.4688), (227.3125, -79.5625, -6, 144, -79.5625),
           (276, -171.2812, -11.6875, 182, -171.2812), (312.75, -266, -16.4375, 224, -266))
    for (y0, w0, t0, x0, z0), (y1, w1, t1, x1, z1) in zip(sky, sky[1:]):
        p.quad(281, "c12_air", (x0, y0, z0, 51.8125, t0), (east, y0, z0, 58, t0), (east, y1, z1, 58, t1), (x1, y1, z1, 51.8125, t1))
        p.quad(281, "c12_air", (west, y0, w0, 34, t0), (-656, y0, w0, 35.8125, t0), (-656, y1, w1, 35.8125, t1), (west, y1, w1, 34, t1))
    return p


PLACES = [aspertia]


def cells(pick=()):
    """[(name, grid, cell, replace, note, recipe)]"""
    out = []
    for fn in PLACES:
        p = fn()
        if pick and not any(p.name.startswith(n) for n in pick):
            continue
        for c, text in sorted(p.cells().items(), key=lambda k: (k[0][1], k[0][0])):
            out.append(("%s_%d_%d" % (p.name, c[0], c[1]), p.grid, c, 1, p.note, text))
    return out


def rows():
    out = ["/* made by tools/map_edge_recipes_bw2.py --c: change the recipes there */"]
    last = None
    for name, grid, (cx, cz), repl, note, text in cells():
        if note != last:
            out.append("    /* %s */" % note)
            last = note
        out.append("    { %d, %d, %d, %d," % (grid, cx, cz, repl))
        while text:
            n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1 or text.find(";") + 1 or len(text)
            out.append('      "%s"%s' % (text[:n], " }," if n == len(text) else ""))
            text = text[n:]
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--c"]:
        sys.stdout.write(rows())
    elif a[:1] == ["--env"]:
        print("|".join("%d@%d,%d%s:%s" % (g, c[0], c[1], "!" if repl else "", text.replace(" ", "+"))
                       for name, g, c, repl, note, text in cells(a[1:])))
    elif a[:1] == ["--list"]:
        for name, g, c, repl, note, text in cells(a[1:]):
            print("%s\t%s" % (name, text))
    else:
        sys.exit(__doc__)

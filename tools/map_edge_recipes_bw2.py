#!/usr/bin/env python3
"""map_edge_recipes_bw2.py: the map blocks eidos builds past Black 2's map edges for wide screens, place by place.

    map_edge_recipes_bw2.py --c                    the table rows for games/bw2/ui/own/map_edges_recipes.inc
    map_edge_recipes_bw2.py --env [NAME..]         recipes as a value of the test switch EIDOS_MAP_EDGES_BUILD
    map_edge_recipes_bw2.py --list [NAME..]        "NAME<TAB>recipe" lines
    map_edge_recipes_bw2.py --flight               the rows for games/bw2/world/flight_wide.inc

Black 2's blocks draw past their own 32 x 32 tiles, about 8 tiles to each side: enough for the DS, not for a wide
screen.  The recipes do the same a little further: each is a patch of one of the game's blocks (sdk/map_blocks.c, "p"),
which then draws some more ground outside its tiles.  So it is loaded with the block, needs no cell of the grid, and
goes on in every direction.  A place is written in the tiles of its whole grid, and what is added starts where the
game's own ground ends.  It goes on with what the map shows there: ground, a cliff, a road from the outermost tiles,
and the game's own filler forest where trees stand.

An empty cell of the grid beside a gate is built whole (Place.build), as Black's are (map_edge_recipes.py): the window
of blocks is three wide (games/bw2/heap_room.c), so it is loaded wherever it can be seen.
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
        self.seen_from = 0              # the zone the quads and objects are for; 0: every zone
        self.far = []                   # those, when it is one zone
        self.apart = False              # behind_gate: the tiles too are for that zone
        self.instead = {}               # and whole blocks in place of the game's, for that zone: {cell: recipe}
        self.built = {}                 # blocks for empty cells: {cell: recipe}
        self.more = []                  # stand_ins: [(zone, cell, block, parts)]

    def quad(self, host, tex, a, b, c, d):
        """An upright piece of a painted backdrop, drawn by block host: its corners (x y z s t, map units from the
        block's middle) round from the lower left one."""
        num = lambda v: ("%.4f" % (round(v * 16.0) / 16.0)).rstrip("0").rstrip(".")
        for tri in ((a, b, c), (a, c, d)):
            (self.far if self.seen_from else self.drawn).append((host, "t %s %s" % (tex, "  ".join(" ".join(num(v) for v in q) + " " + UP for q in tri))))

    def object(self, host, model, x, y, z):
        """One more placed object of the building model, in map units from the block's middle."""
        (self.far if self.seen_from else self.drawn).append((host, "o %d %.4f %g %g" % (model, x, y, z)))

    def across(self, host, src, x0, z0, x1, z1, only, dx=0):
        """The tiles of block src where they are, also drawn by block host: what the player sees from host's side while
        src is not loaded.  only: the textures to take, none that is see-through (both blocks draw it when both are
        loaded).  dx: that many tiles further east."""
        self.drawn += [(host, None, src, x0, z0, x1, z1, only, dx)]

    def put(self, src, x0, z0, x1, z1, x, z, dy=0, how="g"):
        """The tiles [x0, x1) x [z0, z1) of the grid, as block src draws them, copied to x, z.  What lies
        past the block's reach is cut off."""
        cx, cz = self.blocks[src]
        a, b = max(0, cx * 32 - FAR - x), max(0, cz * 32 - FAR - z)
        c, d = max(0, x + x1 - x0 - cx * 32 - 32 - FAR), max(0, z + z1 - z0 - cz * 32 - 32 - FAR)
        x0, z0, x1, z1, x, z = x0 + a, z0 + b, x1 - c, z1 - d, x + a, z + b
        if x0 >= x1 or z0 >= z1:
            return
        self.part((src, x0, z0, x1, z1, x, z, dy, how))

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
        self.part((WOOD, x0, z0, x1, z1, host, (ox, oz), dy, "g"))

    def part(self, part):
        if self.apart:
            self.far += [(part[5] if part[0] == WOOD else part[0], t) for t in self.words(part)]
        else:
            self.parts.append(part)

    def words(self, part):
        """The recipe's words for one of the parts."""
        src, x0, z0, x1, z1, x, z, dy, how = part
        out = []
        high = " %g" % dy if dy else ""
        host = x if src == WOOD else src
        cx, cz = self.blocks[host]
        tx, tz = (x0, z0) if src == WOOD else (x, z)
        tx, tz = tx - cx * 32, tz - cz * 32
        w, h = x1 - x0, z1 - z0
        assert -FAR <= tx and tx + w <= 32 + FAR and -FAR <= tz and tz + h <= 32 + FAR, \
            "%s: block %d cannot draw as far as %d %d .. %d %d" % (self.name, host, x0, z0, x1, z1)
        if src != WOOD:
            sx, sz = x0 - cx * 32, z0 - cz * 32
            return ["%s %d %d %d %d %d %d %d%s" % (how, src, sx, sz, sx + w, sz + h, tx, tz, high)]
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
                out.append("g %d %d %d %d %d %d %d%s" % (WOOD, su, sv, su + nu, sv + nv, u, v, high))
                v += nv
            u += nu
        return out

    def behind_gate(self, zone):
        """From here on everything is for the view from that zone alone.  Behind a gate lies a place whose blocks have
        textures of their own: seen from outside they are white, and what covers them must not be there inside."""
        self.seen_from, self.apart = zone, True

    def forest_instead(self, cell, x0, z0, x1, z1, wood=104):
        """The filler forest in place of the block in a cell behind the gate, with grass alone on [x0, x1) x [z0, z1):
        there stands the gate's house, which the block on this side draws.  wood: the forest of that part of the
        region (104 has pointed trees, WOOD round ones)."""
        assert self.apart
        cx, cz = cell
        a, b, c, d = x0 - cx * 32, z0 - cz * 32, x1 - cx * 32, z1 - cz * 32
        tiles = lambda x, z, u, v: ["g %d %d %d %d %d %d %d" % (wood, x, z, u, v, x, z)] if x < u and z < v else []
        self.instead[cell] = ";".join(tiles(0, 0, 32, b) + tiles(0, b, a, d) + tiles(c, b, 32, d) + tiles(0, d, 32, 32)
                                      + ((["f grass01ax"] + tiles(a, b, c, d) + ["f"]) if a < c and b < d else []))

    def build(self, cell, src, *rects):
        """A block for an empty cell, from tiles of block src beside it: each (sx0, sz0, sx1, sz1, dx0, dz0, dx1, dz1
        [, textures]) lays src's tiles [sx0, sx1) x [sz0, sz1) again and again over [dx0, dx1) x [dz0, dz1) of the cell,
        those of the named textures alone if there are any."""
        (cx, cz), (sx, sz) = cell, self.blocks[src]
        out = ["c %d %d" % (sx - cx, sz - cz)]
        for x0, z0, x1, z1, u0, v0, u1, v1, *only in rects:
            for tex in only or ("",):
                out += ["f " + tex] if tex else []
                for v in range(v0, v1, z1 - z0):
                    for u in range(u0, u1, x1 - x0):
                        out.append("g %d %d %d %d %d %d %d" % (src, x0, z0, min(x1, x0 + u1 - u), min(z1, z0 + v1 - v), u, v))
                out += ["f"] if tex else []
        self.built[cell] = ";".join(out)

    def stand_in(self, zone, cell, block, names, drop=()):
        """A block behind a gate, seen from that zone: where the zone's textures lack the block's own (they stay white),
        names has one of the zone's in its place, {texture: texture}.  drop: what is not drawn from there at all, since
        nothing of the zone's looks like it (lamps, railings, the town's own trees)."""
        self.more.append((zone, cell, block, ["n %s %s" % k for k in names.items()] + ["d " + t for t in drop]))

    def grass(self, host, dy, x0, z0, x1, z1):
        """The forest's ground without its trees, behind a gate."""
        assert self.apart
        n = len(self.far)
        self.wood(host, dy, x0, z0, x1, z1)
        self.far[n:] = [(h, "f grass01ax;%s;f" % t) for h, t in self.far[n:]]

    def cells(self, far=False):
        """{cell: recipe}: one patch for each block that gets parts.  far: with the parts for one zone"""
        out = {}
        for host, text, *of in self.drawn + (self.far if far else []):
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
        for part in self.parts:
            host = part[5] if part[0] == WOOD else part[0]
            out.setdefault(self.blocks[host], ["p %d" % host]).extend(self.words(part))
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
    # sides, and the hills of Route 19 are drawn to the east, whose block is not loaded there.  Route 19 itself looks down
    # through them (a white sheet over the grass), and a gate lies between: they are for the town only.
    p.seen_from = 427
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
    # and the town from Route 19's side of the gate
    p.stand_in(437, (1, 22), 280, dict([(t, "grass01ax") for t in ("C12_tile", "C12_tile02", "C12_tile02_b", "C12_tile03", "C12_tile04",
                                                                  "C12_tile06", "C12_tile06_b", "C12_tile07", "C12_tile07_b", "c12_step")]
                                       + [("C12_tile05", "yamagake01"), ("c12_gake01", "yamagake01"), ("C12_kabe01", "yamagake01")]),
               ("c12_tesuri", "c12_tesuri02", "C12_ight", "C12_l_hikari", "C12_kadan01", "C12_kadan02", "c12_flower", "out_65_saku"))
    return p


def court():
    p = Place("court", 275, "Aspertia City, the school yard", {1001: (0, 0)})
    p.carry(1001, -8, -12, -2, 0, -15, -12, -8, 0)
    p.carry(1001, -8, 0, -2, 30, -15, 0, -8, 30)
    p.carry(1001, 33, 0, 39, 30, 39, 0, 47, 30)
    p.carry(1001, 33, -12, 39, 0, 39, -12, 47, 0)
    return p


def floc():
    p = Place("floc", 0, "Floccesy Town", {376: (3, 19), 284: (3, 20)})
    p.carry(376, 96, 637, 98, 640, 80, 637, 96, 640)        # the cliff north of the hill
    p.wood(284, 112, 80, 640, 96, 664)                      # the hill between Route 19 and the town
    return p


def r20():
    p = Place("r20", 0, "Route 20 and Virbank City", {287: (5, 20), 340: (4, 22), 341: (5, 22), 295: (7, 20), 288: (4, 21), 289: (5, 21)})
    p.across(288, 289, 160, 678, 168, 698, OPAQUE)     # the east bank, seen from the pond before its block is loaded
    p.carry(340, 128, 704, 136, 705, 120, 704, 128, 705)
    p.carry(341, 190, 704, 192, 708, 192, 704, 199, 708)
    p.carry(295, 253, 637, 257, 640, 257, 637, 259, 640)
    p.behind_gate(446)                                      # to Virbank City: the forest, and grass up to the gate's house
    p.wood(287, 1, 195, 624, 208, 640)
    p.grass(287, 1, 192, 624, 195, 640)
    p.forest_instead((6, 20), 192, 648, 197, 656, WOOD)
    p.forest_instead((6, 21), 192, 672, 192, 672, WOOD)
    return p


def ranch():
    p = Place("ranch", 255, "Floccesy Ranch", {617: (0, 0), 618: (0, 1), 619: (1, 0), 620: (1, 1)})
    p.wood(617, 48, -16, 16, -4, 32)
    p.wood(618, 48, -16, 32, -4, 68)
    p.wood(619, 32, 70, 0, 80, 32)
    p.wood(620, 32, 70, 32, 80, 62)
    p.wood(620, 32, 32, 64, 46, 66)
    return p


def vcomp():
    p = Place("vcomp", 256, "Virbank Complex", {621: (0, 0), 622: (0, 1)})
    p.carry(621, -6, 0, -4, 32, -16, 0, -6, 32)
    p.carry(622, -6, 32, -4, 55, -16, 32, -6, 55)
    p.carry(621, 17, 0, 21, 1, 21, 0, 25, 1)
    return p


def pokestar():
    p = Place("pokestar", 380, "Pokestar Studios", {397: (0, 0), 399: (0, 1), 398: (1, 0), 400: (1, 1)})
    p.carry(397, -8, 1, -6, 9, -15, 1, -8, 9)
    p.carry(397, -8, 10, -6, 11, -14, 10, -8, 11)
    p.carry(397, -6, 11, -4, 23, -16, 11, -8, 23)
    p.carry(397, -8, 23, -6, 32, -16, 23, -8, 32)
    p.carry(399, -6, 32, -4, 52, -16, 32, -8, 52)
    p.carry(397, 0, 9, 2, 10, -14, 9, 0, 10)
    p.carry(398, 72, 12, 76, 28, 76, 12, 80, 28)
    p.carry(400, 72, 28, 76, 40, 76, 28, 80, 40)
    return p


def resort():
    p = Place("resort", 103, "Desert Resort", {477: (0, 0), 478: (0, 1), 479: (0, 2), 483: (2, 0), 484: (2, 1), 485: (2, 2)})
    p.carry(477, 0, 7, 4, 32, -5, 7, 0, 32)
    p.carry(478, 0, 37, 2, 64, -12, 37, 0, 64)
    p.carry(479, 0, 64, 2, 93, -12, 64, 0, 93)
    p.carry(483, 94, 10, 96, 32, 96, 10, 106, 32)
    p.carry(484, 94, 32, 96, 64, 96, 32, 106, 64)
    p.carry(485, 94, 64, 96, 89, 96, 64, 106, 89)
    return p


def lostlorn():
    p = Place("lostlorn", 238, "Lostlorn Forest", {554: (0, 0), 556: (0, 1)})
    p.carry(554, -10, 0, -8, 32, -18, 0, -10, 32)
    p.carry(556, 0, 32, 2, 58, -12, 32, 0, 58)
    p.carry(554, 40, 0, 42, 30, 42, 0, 50, 30)
    p.carry(556, 36, 30, 44, 49, 44, 30, 49, 49)   # seam 25
    p.carry(554, -10, 0, 42, 2, -10, -1, 42, 0)   # seam 15
    return p


def route5():
    p = Place("route5", 0, "Route 5", {43: (10, 13), 104: (11, 12)})
    p.carry(43, 312, 416, 316, 428, 310, 416, 312, 428)
    p.carry(43, 320, 432, 322, 444, 314, 432, 320, 444)
    p.carry(104, 380, 412, 384, 416, 384, 412, 396, 416)
    p.behind_gate(329)                                      # Nimbasa City: the forest, round the gate's house
    p.forest_instead((12, 13), 384, 434, 390, 444)
    p.forest_instead((12, 14), 384, 448, 384, 448)
    return p


def route16():
    p = Place("route16", 0, "Route 16", {})
    p.behind_gate(383)                                      # Nimbasa City again, from the east
    p.forest_instead((13, 13), 440, 434, 448, 448)
    p.forest_instead((13, 14), 416, 448, 416, 448)
    # east of Marvelous Bridge's gate the mountain goes on (beside the path only its last column is even)
    p.blocks[45] = (15, 13)
    p.build((16, 13), 45, (24, 0, 32, 10, 0, 0, 32, 10), (31, 10, 32, 21, 0, 10, 32, 21), (24, 21, 32, 32, 0, 21, 32, 32))
    return p


def route9():
    p = Place("route9", 0, "Route 9", {252: (10, 4), 70: (10, 5)})
    p.carry(252, 320, 159, 322, 160, 316, 159, 320, 160)
    p.carry(70, 320, 160, 322, 177, 316, 160, 320, 177)
    p.carry(70, 320, 177, 322, 192, 308, 177, 320, 192)     # under the bridge's gate, whose walls are in front
    p.stand_in(348, (12, 5), 75, {"c8_michi02b": "michi02b"})         # Opelucid City's road behind the gate
    return p


def route11():
    p = Place("route11", 0, "Route 11", {73: (15, 5)})
    p.carry(73, 510, 180, 512, 192, 512, 180, 526, 192)
    p.carry(73, 516, 160, 520, 180, 520, 160, 526, 180)
    p.carry(73, 508, 190, 512, 192, 508, 192, 512, 196)
    p.carry(73, 510, 190, 512, 192, 512, 192, 528, 208)     # the high ground south of it, down to where the view ends
    p.stand_in(365, (13, 5), 77, {"c8_michi02b": "michi02b"})         # Opelucid City's road, from the east
    return p


def route13():
    p = Place("route13", 0, "Route 13", {})
    p.stand_in(370, (23, 9), 94, {"out18_tile02": "out18_tile01", "out18_tile03": "out18_tile05", "out18_tile04": "out18_tile05",
                                  "out18_tile06": "out18_tile05", "out18_tile07": "out18_tile01", "out18_dan01": "out18_tile01"},
               ("ki04ax", "ki04bx", "ki04c", "ki04dx"))       # Undella Town's pavement
    return p


def route1():
    p = Place("route1", 0, "Route 1", {})
    p.stand_in(317, (22, 23), 23, {}, ("sea_nagare01", "nagare_iwa.1", "sea_asase02"))      # Route 17's currents
    return p


def humilau():
    """The sea east of the city: seen from its south the block north of block 392 is not loaded, and the water's far
    edge shows past the end of the sea floor.  The floor goes on north for nine tiles, as deep as it ends."""
    p = Place("humilau", 0, "Humilau City", {392: (25, 5)})
    floor = ((-256, -32), (-160, -128), (0, -128), (256, 0))
    for (x0, h0), (x1, h1) in zip(floor, floor[1:]):
        p.quad(392, "sea_mizu1", (x0, h0, -400, -x0 / 2, 232), (x0, h0, -256, -x0 / 2, 160), (x1, h1, -256, -x1 / 2, 160), (x1, h1, -400, -x1 / 2, 232))
    return p


def desert_west():
    p = Place("desert_west", 0, "Desert Resort, the way in", {37: (11, 15)})
    p.build((10, 15), 37, (0, 0, 8, 32, 0, 0, 32, 32))      # the cliff's top goes on
    return p


def village_bridge():
    p = Place("village_bridge", 182, "Village Bridge", {188: (0, 0), 191: (0, 1), 193: (2, 1), 190: (2, 0)})
    p.carry(188, -15, 1, -13, 32, -17, 1, -15, 32)   # seam 90
    p.carry(191, -6, 32, -2, 56, -16, 32, -6, 56)
    p.carry(193, 100, 32, 102, 60, 102, 32, 112, 60)
    p.carry(190, 105, 11, 109, 32, 109, 11, 113, 32)
    return p


def route12():
    p = Place("route12", 0, "Route 12", {81: (18, 5)})
    p.build((17, 5), 81, (-8, 0, -4, 32, 0, 0, 24, 32))     # west of the gate: trees, and open ground south of them
    return p


def route21():
    p = Place("route21", 0, "Route 21", {351: (25, 6), 266: (25, 7)})
    p.carry(351, 828, 216, 832, 220, 832, 216, 836, 220)
    p.carry(266, 828, 220, 832, 224, 832, 220, 836, 224)
    return p


def route23():
    p = Place("route23", 0, "Route 23", {380: (17, 1), 309: (17, 2), 383: (17, 3), 382: (19, 1), 305: (20, 3)})
    p.carry(380, 544, 53, 546, 64, 530, 53, 544, 64)
    p.carry(309, 544, 64, 546, 96, 530, 64, 544, 96)
    p.carry(383, 544, 96, 546, 100, 530, 96, 544, 100)
    p.carry(382, 638, 58, 640, 64, 640, 58, 655, 64)
    p.carry(305, 668, 96, 672, 118, 672, 96, 692, 118)   # seam 19
    return p


def icirrus():
    p = Place("icirrus", 0, "Icirrus City", {67: (5, 4), 66: (5, 5)})
    p.carry(67, 160, 149, 164, 160, 148, 149, 160, 160)
    p.carry(66, 160, 160, 164, 192, 148, 160, 160, 192)
    return p


def moor():
    p = Place("moor", 183, "Moor of Icirrus", {513: (0, 0), 514: (0, 1), 515: (1, 0), 516: (1, 1)})
    p.carry(513, -8, 21, -6, 32, -14, 21, -8, 32)
    p.carry(514, -8, 32, -6, 50, -14, 32, -8, 50)
    p.carry(515, 60, 19, 64, 32, 64, 19, 76, 32)
    p.carry(516, 60, 32, 64, 56, 64, 32, 76, 56)
    p.carry(513, 4, 0, 32, 2, 4, -1, 32, 0)   # seam 32
    p.carry(515, 32, 0, 50, 2, 32, -1, 50, 0)   # seam 32
    return p


def route8():
    p = Place("route8", 0, "Route 8", {249: (7, 4), 69: (7, 5)})
    p.carry(249, 254, 148, 256, 160, 256, 148, 276, 160)
    # the step between the deep bed and the higher one of the block beside it, which is not drawn anywhere
    p.quad(69, "kawa_soko", (256, -92, -256, 0, 0), (256, -92, 256, 512, 0), (256, -8, 256, 512, 84), (256, -8, -256, 0, 84))
    return p


def pinwheel():
    p = Place("pinwheel", 0, "Pinwheel Forest", {104: (19, 20), 19: (18, 18), 21: (18, 19)})
    p.carry(104, 576, 572, 580, 576, 564, 572, 576, 576)
    p.carry(19, 576, 576, 580, 608, 564, 576, 576, 608)
    p.carry(21, 576, 608, 580, 640, 564, 608, 576, 640)
    p.carry(104, 576, 640, 580, 644, 564, 640, 576, 644)
    p.carry(104, 636, 640, 640, 646, 640, 640, 655, 646)
    return p


def rumination():
    p = Place("rumination", 224, "Rumination Field", {551: (0, 0)})
    p.carry(551, 0, -3, 2, 2, -10, -3, 0, 2)
    p.carry(551, 0, 2, 8, 24, -10, 2, 0, 24)
    p.carry(551, 30, -3, 32, 24, 32, -3, 42, 24)
    return p


def route2():
    """The gate to Accumula Town: the town's block has the town's own textures, the route draws nothing of it."""
    p = Place("route2", 0, "Route 2", {6: (23, 20)})
    p.behind_gate(319)
    p.carry(6, 766, 640, 768, 672, 768, 640, 784, 672, dy=1)
    return p


def route3():
    p = Place("route3", 0, "Route 3", {104: (23, 16), 15: (21, 18)})
    p.carry(104, 672, 541, 676, 544, 660, 541, 672, 544)
    p.carry(104, 764, 540, 768, 544, 768, 540, 775, 544)
    p.behind_gate(321)
    p.carry(15, 672, 576, 674, 608, 656, 576, 672, 608, dy=1)   # Nacrene City's gate
    return p


def route4():
    p = Place("route4", 0, "Route 4", {29: (12, 16), 32: (12, 17), 30: (13, 16), 33: (13, 17), 34: (13, 18), 31: (13, 15)})
    p.carry(29, 382, 512, 384, 518, 379, 512, 382, 518)
    p.carry(29, 384, 518, 386, 544, 374, 518, 384, 544)
    p.carry(32, 384, 544, 386, 547, 374, 544, 384, 547)
    p.carry(32, 384, 547, 392, 560, 377, 547, 384, 560)
    p.carry(32, 384, 560, 386, 576, 374, 560, 384, 576)
    p.carry(30, 444, 512, 448, 533, 448, 512, 454, 533)
    # the town's pavement goes on, without its houses and lamps
    p.carry(30, 444, 533, 446, 544, 448, 533, 460, 544)
    p.carry(33, 444, 544, 446, 576, 448, 544, 460, 576)
    p.carry(34, 446, 576, 448, 581, 448, 576, 457, 581)
    p.carry(34, 444, 584, 446, 590, 448, 581, 457, 605)
    p.carry(31, 448, 480, 450, 512, 450, 480, 457, 512)   # seam 16
    return p


def nimbasa_park():
    p = Place("nimbasa_park", 107, "Nimbasa City, the park", {121: (0, 0), 374: (2, 0)})
    p.carry(121, -1, 1, 1, 23, -10, 1, -1, 23)
    p.carry(374, 64, 32, 72, 35, 61, 32, 64, 35)
    p.carry(374, 100, 7, 102, 29, 102, 7, 108, 29)
    return p


def twist():
    p = Place("twist", 0, "Twist Mountain", {63: (4, 6)})
    p.carry(63, 127, 213, 143, 221, 120, 213, 127, 221)   # seam 75
    p.carry(63, 128, 192, 134, 213, 118, 192, 128, 213)   # seam 20
    return p


def twist_199():
    p = Place("twist_199", 93, "Twist Mountain", {460: (0, 0), 462: (0, 1), 461: (1, 0), 463: (1, 1)})
    p.carry(460, 0, 2, 2, 32, -12, 2, 0, 32)
    p.carry(462, 0, 32, 2, 53, -12, 32, 0, 53)
    p.carry(461, 62, 4, 64, 32, 64, 4, 79, 32)
    p.carry(463, 62, 32, 64, 57, 64, 32, 79, 57)
    p.carry(460, 0, 2, 32, 4, 0, -2, 32, 2)
    p.carry(461, 32, 2, 64, 4, 32, -2, 64, 2)
    return p


def pinwheel_in():
    p = Place("pinwheel_in", 16, "Pinwheel Forest", {413: (0, 0), 414: (0, 1), 415: (0, 2), 422: (3, 0), 423: (3, 1), 424: (3, 2)})
    p.carry(413, 0, 29, 2, 32, -15, 29, 0, 32)   # seam 20
    p.carry(414, 0, 32, 2, 64, -15, 32, 0, 64)   # seam 20
    p.carry(415, 0, 64, 2, 68, -15, 64, 0, 68)   # seam 20
    p.carry(422, 124, 17, 128, 25, 128, 17, 140, 25)
    p.carry(423, 126, 49, 128, 64, 128, 49, 138, 64)
    p.carry(424, 126, 64, 128, 68, 128, 64, 138, 68)
    p.carry(423, 130, 25, 132, 49, 132, 25, 140, 49)
    p.carry(423, 128, 49, 132, 50, 132, 49, 138, 50)   # seam 41   # draws 2 of 4
    return p


def dreamyard():
    p = Place("dreamyard", 14, "Dreamyard", {409: (0, 0), 411: (0, 1), 412: (1, 1), 410: (1, 0)})
    p.carry(409, 0, -6, 4, 32, -11, -6, 0, 32)
    p.carry(411, 0, 32, 4, 52, -11, 32, 0, 52)
    # East of the garden block 410 and 412 only draw the cellar's floor, far below: the trees go on over it.
    p.carry(410, 62, -2, 64, 32, 64, -2, 76, 32)
    p.carry(412, 62, 32, 64, 56, 64, 32, 76, 56)
    p.carry(412, 60, 56, 62, 60, 64, 56, 76, 60)
    return p


def route15():
    p = Place("route15", 0, "Route 15", {100: (18, 13), 104: (19, 14), 99: (19, 13)})
    p.carry(100, 575, 416, 579, 448, 563, 416, 575, 448)   # seam 39
    p.carry(104, 576, 410, 580, 416, 564, 410, 576, 416)
    p.carry(104, 576, 448, 580, 450, 574, 448, 576, 450)
    # east of the gate the road, the cliff north of it and the grass go on, without the ends of the fences
    p.build((20, 13), 99, (32, 0, 36, 8, 4, 0, 32, 8), (32, 8, 36, 9, 4, 8, 32, 9, "grass01ax"), (32, 9, 36, 31, 4, 9, 32, 31),
            (32, 31, 36, 32, 4, 31, 32, 32, "grass01ax"))
    return p


def vroad_588():
    p = Place("vroad_588", 383, "Victory Road", {782: (0, 0)})
    p.carry(782, -6, 6, 6, 12, -14, 6, -6, 12)   # seam 87
    p.carry(782, -6, 22, 6, 28, -11, 22, -6, 28)   # seam 90
    p.carry(782, -5, -7, -3, 4, -14, -7, -5, 4)   # seam 53
    p.carry(782, -4, 4, 0, 6, -14, 4, -4, 6)
    p.carry(782, -4, 12, 0, 22, -14, 12, -4, 22)
    p.carry(782, -4, 28, -2, 34, -9, 28, -4, 34)
    p.carry(782, 24, 23, 26, 24, 17, 23, 24, 24)
    p.carry(782, 25, 24, 27, 29, 16, 24, 25, 29)
    p.carry(782, 34, -7, 36, 16, 36, -7, 46, 16)
    p.carry(782, 34, 22, 36, 36, 36, 22, 43, 36)
    p.carry(782, 22, 16, 38, 22, 38, 16, 45, 22)   # seam 87
    return p


def shrine():
    p = Place("shrine", 190, "Abundant Shrine", {522: (0, 0), 524: (0, 1), 523: (1, 0), 525: (1, 1)})
    p.carry(522, -6, 10, -4, 32, -11, 10, -6, 32)
    p.carry(524, -2, 32, 2, 35, -10, 32, -2, 35)
    p.carry(524, 0, 35, 2, 49, -9, 35, 0, 49)
    p.carry(523, 52, 6, 64, 19, 64, 6, 71, 19)
    p.carry(523, 62, 19, 64, 32, 64, 19, 74, 32)
    p.carry(525, 62, 32, 64, 60, 64, 32, 74, 60)
    p.carry(522, -2, 0, 33, 4, -2, -1, 33, 0)
    p.carry(523, 33, 0, 60, 4, 33, -1, 60, 0)
    return p


def pledge():
    p = Place("pledge", 414, "Pledge Grove", {821: (0, 0), 822: (0, 1)})
    p.carry(821, -2, -2, 2, 32, -14, -2, -2, 32)
    p.carry(822, 0, 32, 2, 57, -11, 32, 0, 57)   # seam 18
    p.carry(822, 28, 32, 32, 57, 32, 32, 40, 57)
    p.carry(821, 22, -2, 38, 14, 38, -2, 48, 14)   # seam 19
    p.carry(821, 28, 14, 38, 20, 38, 14, 43, 20)
    p.carry(821, 36, 31, 38, 32, 38, 31, 40, 32)   # seam 16
    p.carry(821, -2, 0, 38, 2, -2, -4, 38, -2)
    return p


def dragonspiral():
    p = Place("dragonspiral", 208, "Dragonspiral Tower", {549: (1, 0)})
    p.carry(549, 60, 13, 64, 30, 64, 13, 68, 30)
    return p


def route4_w():
    p = Place("route4_w", 0, "Route 4 in White 2", {325: (12, 16), 328: (12, 17), 327: (13, 15), 330: (13, 18), 326: (13, 16), 329: (13, 17)})
    p.carry(325, 382, 512, 384, 518, 379, 512, 382, 518)
    p.carry(325, 384, 518, 386, 544, 373, 518, 384, 544)
    p.carry(328, 384, 544, 386, 576, 373, 544, 384, 576)
    p.carry(327, 446, 480, 448, 505, 448, 480, 457, 505)
    p.carry(330, 446, 576, 448, 605, 448, 576, 457, 605)
    p.carry(326, 451, 526, 453, 544, 453, 526, 463, 544)
    p.carry(329, 451, 544, 453, 576, 453, 544, 463, 576)
    return p


def twist_199_w():
    p = Place("twist_199_w", 193, "Twist Mountain in winter", {526: (0, 0), 528: (0, 1), 527: (1, 0), 529: (1, 1)})
    p.carry(526, 0, 2, 2, 32, -13, 2, 0, 32)
    p.carry(528, 0, 32, 2, 53, -13, 32, 0, 53)
    p.carry(527, 62, 2, 64, 32, 64, 2, 75, 32)
    p.carry(529, 62, 32, 64, 57, 64, 32, 75, 57)
    p.carry(526, 0, 2, 32, 4, 0, -2, 32, 2)
    p.carry(527, 32, 2, 64, 4, 32, -2, 64, 2)
    return p


def moor_w():
    p = Place("moor_w", 253, "Moor of Icirrus in winter", {563: (0, 0), 564: (0, 1), 565: (1, 0), 566: (1, 1)})
    p.carry(563, -8, 21, -6, 32, -14, 21, -8, 32)
    p.carry(564, -8, 32, -6, 50, -14, 32, -8, 50)
    p.carry(565, 60, 19, 64, 32, 64, 19, 76, 32)
    p.carry(566, 60, 32, 64, 56, 64, 32, 76, 56)
    p.carry(563, 4, 0, 32, 2, 4, -11, 32, 0)   # seam 32
    p.carry(565, 32, 0, 58, 2, 32, -11, 58, 0)   # seam 32
    return p


def pledge_a():
    p = Place("pledge_a", 415, "Pledge Grove in autumn", {823: (0, 0), 824: (0, 1)})
    p.carry(823, -2, -2, 0, 32, -14, -2, -2, 32)
    p.carry(824, 0, 32, 2, 57, -11, 32, 0, 57)   # seam 19
    p.carry(824, 30, 32, 32, 57, 32, 32, 40, 57)
    p.carry(823, 22, -2, 38, 15, 38, -2, 48, 15)   # seam 19
    p.carry(823, 28, 15, 38, 20, 38, 15, 43, 20)
    p.carry(823, 36, 31, 38, 32, 38, 31, 40, 32)   # seam 17
    p.carry(823, -2, 0, 38, 2, -2, -6, 38, -2)
    return p


PLACES = [aspertia, court, floc, r20, route1, route13, humilau, desert_west, ranch, vcomp, pokestar, resort, lostlorn, route5, route16, route9, route11, village_bridge, route12, route21, route23, icirrus, moor, route8, pinwheel, rumination, route2, route3, route4, nimbasa_park, twist, twist_199, pinwheel_in, dreamyard, route15, vroad_588, shrine, pledge, dragonspiral, route4_w, twist_199_w, moor_w, pledge_a]


# The blocks the game puts into the same cells for the season or for what has happened (a/0/1/0), drawn alike at their
# edge: they get the same parts, from themselves.
ALIKE = {"icirrus": [{66: 196, 67: 197}], "route9": [{70: 401}], "route11": [{73: 404}],
         "r20": [{288: 292, 289: 293}], "route8": [{69: 199}],
         "route21": [{266: 408}, {266: 407}]}
# Grid 175 is the overworld once more, for the places of the Memory Link.  The game takes a patch only where the cell
# holds the block it was made from (sdk/map_edges.c patch_fits), so all the overworld's go in.
MEMORY = 175
MEMORY_SIZE = (29, 27)


def cells(pick=()):
    """[(name, grid, cell, replace, note, recipe, zone)]"""
    out, have = [], set()

    def add(name, grid, p, rec, zone=0, repl=1):
        for c, text in sorted(rec.items(), key=lambda k: (k[0][1], k[0][0])):
            key = (grid, c, text.split(";")[0], zone)
            if key in have:
                assert name != p.name, "two places draw over cell %d,%d: %s" % (c + (name,))
                continue
            have.add(key)
            out.append(("%s_%d_%d" % (name, c[0], c[1]), grid, c, repl, p.note, text, zone))

    for fn in PLACES:
        p = fn()
        if pick and p.name not in pick:
            continue
        rec = p.cells()
        if p.far:                       # (the row for one zone comes first)
            hosts = {p.blocks[f[0]] for f in p.far}
            add(p.name, p.grid, p, {c: t for c, t in p.cells(True).items() if c in hosts}, p.seen_from)
        add(p.name, p.grid, p, p.instead, p.seen_from)
        add(p.name, p.grid, p, p.built, repl=0)
        for zone, cell, block, parts in p.more:
            add(p.name, p.grid, p, {cell: ";".join([rec.get(cell, "p %d" % block)] + parts)}, zone)
        add(p.name, p.grid, p, rec)
        for k, swap in enumerate(ALIKE.get(p.name, ())):
            q = fn()
            new = lambda b: swap.get(b, b)
            q.blocks = {new(b): c for b, c in q.blocks.items()}
            q.parts = [(new(a[0]),) + tuple(a[1:]) for a in q.parts]
            q.drawn = [(new(d[0]), d[1]) + tuple([new(d[2])] + list(d[3:]) if d[2:] else ()) for d in q.drawn]
            add("%s_%s" % (p.name, "abc"[k]), p.grid, p, q.cells())
    for name, grid, c, repl, note, text, zone in list(out):
        if grid == 0 and (text.startswith("p ") or not repl) and c[0] < MEMORY_SIZE[0] and c[1] < MEMORY_SIZE[1]:
            out.append((name + "_m", MEMORY, c, repl, "The same in the Memory Link's grid", text, zone))
    return out


# The flight over Aspertia City that opens the game is a scene of the 3D demo player.  Its models are copies of the
# blocks: the town (280 and 279) and the land north of it (281), one pair a season, and the clouds in a third model.
# They count from the middle of block 280, so they get what the town's blocks get, and more of it: the camera flies
# high over the woods, where nobody who walks there sees.
FLIGHT_ARC = "a/1/5/8"
FLIGHT_TOWN, FLIGHT_NORTH, FLIGHT_CLOUDS, FLIGHT_SKY = (280, 281, 279, 282), (285, 286, 284, 287), (292,), (295,)    # (by season, from spring)


def flight():
    """{members: recipe}"""
    p = aspertia()
    ax, az = p.blocks[280]
    town, north, clouds = [], [], []
    p.blocks[282] = (2, 21)

    def ground(z):
        return north if z < az * 32 else town

    def tiles(to, src, x0, z0, x1, z1, x, z, dy=0, only=()):
        """The tiles of block src (of the grid) at x z, each texture of only by itself."""
        cx, cz = p.blocks[src]
        g = "g %d %d %d %d %d %d %d%s" % (src, x0 - cx * 32, z0 - cz * 32, x1 - cx * 32, z1 - cz * 32, x - ax * 32, z - az * 32,
                                          " %g" % dy if dy else "")
        to.append("c %d %d" % (cx - ax, cz - az))
        for t in only:
            to.extend(("f " + t, g))
        to.append("f" if only else g)

    def wood(dy, x0, z0, x1, z1, ox=0, oz=0):
        to = ground(z0)
        to.append("c 0 0")
        for u in range(x0, x1, 30):
            for v in range(z0, z1, 30):
                su, sv, nu, nv = (u - ox) % 2, (v - oz) % 2, min(30, x1 - u), min(30, z1 - v)
                to.append("g %d %d %d %d %d %d %d%s" % (WOOD, su, sv, su + nu, sv + nv, u - ax * 32, v - az * 32, " %g" % dy if dy else ""))

    for part in p.parts:
        src, x0, z0, x1, z1, x, z, dy, how = part
        if src == WOOD:
            wood(dy, x0, z0, x1, z1, *z)
        else:
            tiles(ground(z), src, x0, z0, x1, z1, x, z, dy)
    for host, text, *of in p.drawn + p.far:
        if of:
            src, x0, z0, x1, z1, only, dx = of
            if src == 281 or x1 <= 66 or only == ("grass01ax",):    # (the rest of Route 19's block comes whole)
                tiles(north, src, x0, z0, x1, z1, x0 + dx, z0, 0, only)
        elif text[0] == "t":            # block 281's painted pictures stand 32 tiles north of the models' middle
            w = text.split()
            for k in range(2, len(w), 6):
                w[k + 2] = "%g" % (float(w[k + 2]) - 512)
            north.append(" ".join(w))
    tiles(north, 282, 66, 672, 96, 704, 66, 672)
    tiles(north, 282, 64, 680, 66, 704, 64, 680)
    wood(16, 80, 704, 96, 740)
    # A strip of the hill's top between the two routes' blocks, at the forest's foot, which only the flight looks into.
    a, b, c, d = ("%d 96 %d %d %d %s" % (x, z, x, z + 576, UP) for x, z in ((256, -736), (304, -736), (304, -783), (256, -783)))
    north += ["t grass01ax %s  %s  %s" % (a, b, c), "t grass01ax %s  %s  %s" % (a, c, d)]
    # The haze over the land is one sheet, whose lower edge the ground hides.  It goes straight on to both sides: a
    # sheet that turns back in the east runs into the mountains, and its clouds are drawn out to a thin edge there.
    L, R, low, high, front = -65.6016, 26.3008, 9.2422, 29.2734, -81.0391
    s = lambda x: -49.75 + (x - L) * (177.75 + 49.75) / (R - L)
    a, b, c, d = ("%g %g %g %g %g" % (x, y, front, s(x), t) for x, y, t in ((L, low, 64), (R, low, 64), (R, high, 0), (L, high, 0)))
    clouds += ["x c12_cloud01 %s  %s  %s" % (a, b, c), "x c12_cloud01 %s  %s  %s" % (a, c, d)]
    a, b, c, d = (-125.0, low, front, 64), (125.0, low, front, 64), (125.0, high, front, 0), (-125.0, high, front, 0)
    for q in ((a, b, c), (a, c, d)):
        clouds.append("t c12_cloud01 " + "  ".join("%.4f %g %g %.4f %g %s" % (x, y, z, s(x), t, UP) for x, y, z, t in q))
    # The sky stands behind the mountains as one sheet a time of day, its colours in rows: more of it on both sides.
    sky = []
    for k, (s0, s1) in enumerate(((4.375, 7.1875), (12.625, 15.5), (8.5625, 11.375))):
        for x0, x1, s in ((-1000, -701.875, s0), (298, 1000, s1)):
            a, b, c, d = (x0, 112.4, 15.75), (x1, 112.4, 15.75), (x1, 367, 0.0625), (x0, 367, 0.0625)
            for q in ((a, b, c), (a, c, d)):
                sky.append("t c12_sky#%d " % k + "  ".join("%g %g -344 %g %g %s" % (x, y, s, t, UP) for x, y, t in q))
    return {FLIGHT_TOWN: ";".join(town), FLIGHT_NORTH: ";".join(north), FLIGHT_CLOUDS: ";".join(clouds), FLIGHT_SKY: ";".join(sky)}


def flight_rows():
    out = ["/* made by tools/map_edge_recipes_bw2.py --flight: change the recipes there */"]
    for members, text in flight().items():
        out.append("    { { %s }, %d," % (", ".join(map(str, members)), len(members)))
        while text:
            n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1 or text.find(";") + 1 or len(text)
            out.append('      "%s"%s' % (text[:n], " }," if n == len(text) else ""))
            text = text[n:]
    return "\n".join(out) + "\n"


def rows():
    out = ["/* made by tools/map_edge_recipes_bw2.py --c: change the recipes there */"]
    last = None
    for name, grid, (cx, cz), repl, note, text, zone in cells():
        if note != last:
            out.append("    /* %s */" % note)
            last = note
        out.append("    { %d, %d, %d, %d," % (grid, cx, cz, repl))
        while text:
            n = len(text) if len(text) <= 96 else text.rfind(";", 0, 96) + 1 or text.find(";") + 1 or len(text)
            out.append('      "%s"%s' % (text[:n], (", %d }," % zone if zone else " },") if n == len(text) else ""))
            text = text[n:]
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--c"]:
        sys.stdout.write(rows())
    elif a[:1] == ["--flight"]:
        sys.stdout.write(flight_rows())
    elif a[:1] == ["--env"]:
        print("|".join("%d@%d,%d%s:%s" % (g, c[0], c[1], "!" if repl else "", text.replace(" ", "+"))
                       for name, g, c, repl, note, text, zone in cells(a[1:]) if not zone))     # (the switch has no zones)
    elif a[:1] == ["--list"]:
        for name, g, c, repl, note, text, zone in cells(a[1:]):
            print("%s\t%s" % (name, text))
    else:
        sys.exit(__doc__)

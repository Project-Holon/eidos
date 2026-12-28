/*
 * games/bw2/themes/pictures.inc -- where each picture is in the player's
 * data (Black 2 and White 2 have the same member numbers).
 *
 * CELL(name, archive, characters, palette, palette row, cell bank, cell)
 * CUT(name, ... as CELL, x, y, w, h)       a part of that cell's picture
 * TILES(name, archive, characters, palette, palette row, first tile, tiles across, tiles down)
 *
 * The archive is the number of the file under a/: 70 is a/0/7/0.
 */

/* the X menu's entries: 0 at rest, then the steps of the lit one */
#define ENTRY(name, chr) \
    CELL("menu-" name "-0", 70, chr, 2, 0, (chr) + 16, 0) CELL("menu-" name "-1", 70, chr, 2, 0, (chr) + 16, 1) \
    CELL("menu-" name "-2", 70, chr, 2, 0, (chr) + 16, 2) CELL("menu-" name "-3", 70, chr, 2, 0, (chr) + 16, 3)
ENTRY("pokemon", 9)
ENTRY("dex", 13)
ENTRY("bag", 7)
ENTRY("card", 12)
ENTRY("save", 10)
ENTRY("options", 6)
#undef ENTRY

/* the battle plate's "HP" */
CUT("hp-mark", 11, 438, 430, 0, 439, 0, 39, 16, 16, 7)
/* and its "Lv." */
CUT("lv-mark", 11, 438, 430, 0, 439, 0, 80, 25, 8, 7)
/* and its "EXP" */
CUT("exp-mark", 11, 438, 430, 0, 439, 0, 17, 23, 24, 8)

TILES("sex-male", 11, 434, 430, 0, 28, 1, 2)
TILES("sex-female", 11, 434, 430, 0, 30, 1, 2)

/* a Pokemon's state, by the game's cells: 1 paralysed, 2 frozen, 3 asleep, 4 poisoned, 5 burned, 6 fainted */
CELL("status-1", 82, 12, 11, 0, 13, 1)
CELL("status-2", 82, 12, 11, 0, 13, 2)
CELL("status-3", 82, 12, 11, 0, 13, 3)
CELL("status-4", 82, 12, 11, 0, 13, 4)
CELL("status-5", 82, 12, 11, 0, 13, 5)
CELL("status-6", 82, 12, 11, 0, 13, 6)

/* the battle plates' other marks: "Lv.", "EXP", a caught kind's ball, the figures and what stands between two of them */
CUT("level-mark", 11, 438, 430, 0, 439, 0, 80, 9, 8, 7)
CUT("exp-mark", 11, 438, 430, 0, 439, 0, 17, 23, 24, 8)
TILES("caught-mark", 11, 434, 430, 0, 27, 1, 1)
CUT("figure-of", 11, 456, 430, 0, 457, 0, 24, 0, 8, 8)
TILES("figure-0", 11, 434, 430, 0, 41, 1, 1)
TILES("figure-1", 11, 434, 430, 0, 42, 1, 1)
TILES("figure-2", 11, 434, 430, 0, 43, 1, 1)
TILES("figure-3", 11, 434, 430, 0, 44, 1, 1)
TILES("figure-4", 11, 434, 430, 0, 45, 1, 1)
TILES("figure-5", 11, 434, 430, 0, 46, 1, 1)
TILES("figure-6", 11, 434, 430, 0, 47, 1, 1)
TILES("figure-7", 11, 434, 430, 0, 48, 1, 1)
TILES("figure-8", 11, 434, 430, 0, 49, 1, 1)
TILES("figure-9", 11, 434, 430, 0, 50, 1, 1)

/* a trainer's balls: 0 well, 1 a condition, 2 fainted, 3 none */
CELL("ball-0", 11, 420, 421, 0, 422, 0)
CELL("ball-1", 11, 420, 421, 0, 422, 1)
CELL("ball-2", 11, 420, 421, 0, 422, 2)
CELL("ball-3", 11, 420, 421, 0, 422, 3)

/* the types' labels in the game's order, then a move's kind */
TILES("type-0", 82, 34, 33, 0, 0, 4, 2)
TILES("type-1", 82, 35, 33, 0, 0, 4, 2)
TILES("type-2", 82, 36, 33, 1, 0, 4, 2)
TILES("type-3", 82, 37, 33, 1, 0, 4, 2)
TILES("type-4", 82, 38, 33, 0, 0, 4, 2)
TILES("type-5", 82, 39, 33, 0, 0, 4, 2)
TILES("type-6", 82, 40, 33, 2, 0, 4, 2)
TILES("type-7", 82, 41, 33, 1, 0, 4, 2)
TILES("type-8", 82, 42, 33, 0, 0, 4, 2)
TILES("type-9", 82, 43, 33, 0, 0, 4, 2)
TILES("type-10", 82, 44, 33, 1, 0, 4, 2)
TILES("type-11", 82, 45, 33, 2, 0, 4, 2)
TILES("type-12", 82, 46, 33, 0, 0, 4, 2)
TILES("type-13", 82, 47, 33, 1, 0, 4, 2)
TILES("type-14", 82, 48, 33, 1, 0, 4, 2)
TILES("type-15", 82, 49, 33, 2, 0, 4, 2)
TILES("type-16", 82, 50, 33, 0, 0, 4, 2)
TILES("kind-physical", 82, 57, 33, 0, 0, 4, 2)
TILES("kind-special", 82, 58, 33, 1, 0, 4, 2)
TILES("kind-status", 82, 56, 33, 0, 0, 4, 2)

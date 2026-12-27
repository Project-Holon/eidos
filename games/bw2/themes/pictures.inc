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

TILES("sex-male", 11, 434, 430, 0, 28, 1, 2)
TILES("sex-female", 11, 434, 430, 0, 30, 1, 2)

/* a Pokemon's state, by the game's cells: 1 paralysed, 2 frozen, 3 asleep, 4 poisoned, 5 burned, 6 fainted */
CELL("status-1", 82, 12, 11, 0, 13, 1)
CELL("status-2", 82, 12, 11, 0, 13, 2)
CELL("status-3", 82, 12, 11, 0, 13, 3)
CELL("status-4", 82, 12, 11, 0, 13, 4)
CELL("status-5", 82, 12, 11, 0, 13, 5)
CELL("status-6", 82, 12, 11, 0, 13, 6)

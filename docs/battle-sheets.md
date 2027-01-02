# Battle sheets of more than one page

A Pokémon's battle picture is a sheet of 256 x 128 pixels in 16 colours, cut
into parts that the animation moves about. A mod can give a sheet of up to 256
such pages, so that every step of the animation is a picture of its own.

## The files

The members of a Pokémon in `a/0/0/4` (20 a Pokémon; the back's are 9 higher):

| Member | What it is | In a long sheet |
|---|---|---|
| +2 | the sheet (NCGR) | 32 tiles wide, 16 x N high, 16 colours, linear; the pages lie one under the other |
| +4 | the cell bank (NCER) | one cell a picture; its OBJs are not read |
| +5 | the cell animation (NANR) | which cell shows when |
| +6 | the multi-cell (NMCR) | groups of one part |
| +7 | the multi-cell animation (NMAR) | one entry |
| +8 | the cell file (NCEC) | each cell's body rectangle: s and t in pixels over the whole sheet |

The page of a picture is t / 128, and it lies at t % 128 there. Several
pictures may share a page. A picture is at most 256 x 128, crosses no page and
has no eye rectangle. A form's or a female's sheet follows the same rules.

In a battle the game stops a Pokémon's animation for about a second after one
to three loops. The first byte after the last cell record of the NCEC, at
12 + 48 x cells, turns this off with 0xFF: the animation then runs without a
stop.

A sheet of one page is the game's own case, and nothing here touches it.

A sheet that breaks a rule is refused when the mods are put together
([mods.md](mods.md)): the program's log names the member and the reason, and
the Pokémon keeps the game's own sprites. In a whole `a/0/0/4` that a mod
brings as one file nothing is checked beforehand. There the game's loader
refuses the sheet (`battle sprite sheet, member N: not used`), and the Pokémon
is not drawn. The rules are in `engine/g2d/sheet_pages.c`.

## In the game

The game keeps 16 KB of texture memory a sprite and loads a sheet through its
own heap. `sdk/mcss_pages.c` keeps a long sheet in the host's memory, hands the
game a sheet of one page, and copies the page of the current picture to the
texture memory just before the game draws. It holds for every screen that uses
the game's sprite object: battle, summary, Pokédex forms, trade, evolution,
egg, Hall of Fame, intro.

- The mosaic of a move is made on each page as it is copied.
- Spinda's spots are painted at places of the game's own sheet. A long sheet
  has none.
- The Musical and its dress-up screen draw from another archive
  (`a/0/5/2`), which takes no long sheets.

The one-screen interface draws the front itself (`engine/g2d/rig.c`), from the
same rectangles.

`bw_mcss_pages_has` says whether a sprite has a long sheet.

`EIDOS_SHEET_LOG=1` logs each load and each page copied.

# Light and shade on the battle's sprites

In a battle on the real map outdoors, the Pokémon and the trainers are lit from
the side the sun or the moon stands on, the same side their shadows fall away
from. A flame or a lamp a Pokémon carries lights up the Pokémon itself, by the
setting Display > Glow.

The sprites stay the game's own. The shading only says which colours of a
sprite's own palette each pixel takes in the light and in the shade, so a shiny
one, a poisoned one or a player in their own look is shaded in its own colours.

```
engine/world/shade/      what a sheet's light and shade are, and how it is drawn
sdk/battle_shade.c       which sheets a battle has, when they are made, the light
sdk/plat_crew.c          threads for many small jobs beside the game
sdk/battle_view.c        says when a battle begins and hands over its light
engine/g3d/hw3d.c        asks for each 256 x 128 picture it decodes
```

## Making a sheet

There is a recipe for 445 sheets: the Pokémon of Unova (494 and up) from the
front and from behind, and the trainers of a/0/7/2 and a/0/7/3. A recipe is
text (`recipes.txt`, `people.txt`): which parts a figure has and how they are
rounded. It holds nothing of the picture. The picture comes from the player's
own game files.

`make.c` turns a recipe and the sprite's files into a record for 64 directions
of the light: four heights (30, 42, 55 and 70 degrees) and sixteen turns.
`record.c` packs it, about 12 KB a sheet, 5.5 MB for all of them.

The maths is done by our own functions (`num.c`), so that every build makes the
same bytes.

A recipe names places on the sheet. On another picture they mean nothing, so
`sums.txt` has the sum of the files each recipe was drawn for. When a mod or
another cartridge has other files, the sprite keeps the game's own drawing, and
the log says so once. A sprite with other colours only is still shaded.

## When the sheets are made

They are kept in the `remade` folder beside the settings, next to the prepared
3D models, one file each. A file is used only when the builder, the recipes and
the sprite's files are still the same. It is written under another name first,
so a game that is closed half way leaves nothing broken.

- While Prepare Battle Assets makes the models, up to six threads make sheets
  beside them. The screen stays at most three seconds longer for them. It never
  opens because of the sheets.
- While the player walks, one thread of low priority goes on: the player's own
  trainer and party first, then the wild Pokémon of the zone, then the rest. It
  stops when a battle starts and waits while a map is made. Phones and the
  Switch leave the rest out, to spare the battery.
- When an encounter starts, the battle's sheets that are missing are made while
  the encounter's effect runs. The sheets a sprite can change to in the battle
  are made with them: the other side's for Transform and Imposter, and both
  forms of Darmanitan and Meloetta.

No battle waits for a sheet. A sprite whose sheet is not ready when it is first
seen keeps the game's own drawing until it is loaded again, so it never changes
in view.

## Drawing

`reader.c` draws a sheet when the 3D hardware decodes its picture, and only when
something changed since: the picture, the light's strength, the flame.

- The direction is the one of the battle's shadows (`G3dSun.dir`), the nearest
  of the 64, from the battle's first frame to its end.
- The shade is as strong as the shadows are.
- The hour's colour is what the hour does to the map's own ground
  (`BmapScene.hour`): while the map is built, each vertex under its main light is lit
  by the hour's lights and by plain daylight, and the two are summed apart for
  the lit sides and for those turned away. Models that are remade meanwhile do
  not count: no light falls on them. Both sums are divided by the lit
  side's strongest channel, so the lit side keeps its brightness and the shade
  stays darker. No colour is chosen by hand. It multiplies the palette's values
  as they are stored, before Glow.
- Setting Display > Light colour: Full colour takes it as it is, Half colour its
  square root.
- The hour is the one the battle began with. The light table changes in steps
  and is read once, so nothing changes in a running battle.
- Glow (Off, Gentle, Stronger: 0, 1 and 1.8, Stronger is the default) fills in
  the light that is missing near a flame, by how much of the flame the picture
  shows and how dark it is. `glow.c` makes its map with the sheet, in two
  strengths: the light falls off with the distance and with the body's own slope
  towards the flame, the one the sun's light uses, and other parts of the body
  between the two hold it back.
  The shade never gets brighter than the lit side beside it.

A sprite in the game's mosaic (a new form, Transform) is shaded in the mosaic
too: `mosaic.c` follows the game's own walk over the picture.

## Where there is none

- Indoors, in caves, with Shadows on Original or with the original backdrop.
- On the Vita and the PS4, with the Native renderer and with the software one:
  they do not draw the shadows of the sun on the real map.
- On Pokémon before number 494, which have no recipe.
- On a mod's sheet of more than one page ([battle-sheets.md](battle-sheets.md)).

## Tests

`test_shade` checks the record, the mosaic and the reader without game data, and
five of the game's own sheets against the approved result with it. `test_shade_hw`
checks that the 3D hardware's store of decoded textures draws a sheet again when only
its light changed. After a
change of a recipe, `SUMS=1 test_shade DATA_ROOT` prints `sums.txt` anew.

`EIDOS_SHADE` (off, or SELECT in a battle), `EIDOS_SHADE_LOG` and
`EIDOS_SHADE_SLOW` are in
[test-switches.md](test-switches.md).

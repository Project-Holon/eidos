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

## The Pokémon: numbers for any place of the sun

`assets/battle-sun.dat` has a record for each side of the Pokémon from 494 to
649, their other forms and the drawings Black 2 and White 2 changed. A record
says for each dot of the parts sheet which way it faces and which places of the
sprite's own palette it takes in the light, between and in the shade. There are
no pictures and no colours in it. The numbers were made outside of eidos, from
posed 3D models. The models are not part of eidos.

`sun_shade.c` gives each dot its tone for a direction to the light, with no list
of allowed directions. `sun_sheet.c` takes one sprite's record out of the file
by the sum of its files, and `reader.c` draws it. On top come the hour's colour
(a dot between light and shade gets the middle of the two) and the glow.

- A sprite whose files have no record (a mod's drawing) keeps the game's own
  drawing. Other colours over the same drawing are fine.
- The recipe of a Pokémon in `recipes.txt` is only used for its flame or lamp.
  One without them has nothing to prepare or to store.
- One sprite (626 from behind) has other numbers in some poses, found by the key
  of the pose.
- The 64-bit program has the file built in, once for all games
  (`sdk/sun_data.c`). The 32-bit Windows program reads it from beside itself.

`tests/test_shade.c` goes through all of them with the game's data: each sprite
has its numbers, a white light gives the exact colours, and the sum over all
dots at 24 places of the sun is the same on every machine.

### A flame as a second light

A Pokémon with a flame or a lamp stands in two lights: the moon's (or the sun's)
from its direction, and the flame's from the flame's own place. `glow.c` works
out how much of the flame's light gets to each dot, and from which way: less with
the distance, and less where the body stands between them. `sun_lamp` in
`sun_shade.c` puts that together with the way the dot faces. `reader.c` adds both
lights on the dot's own colour, each in its own colour, so fur beside a fire turns
orange and stays blue on the far side. Where the sum is brighter than a colour can
be, the mixture keeps its hue. The darker the hour, the more of it is seen; by day
there is none. The setting is Display > Glow.

The next parts tell how the trainers are made, and the older rule for a Pokémon.
Of its recipes only the places of the flames are used.

## Making a sheet

There is a recipe for 538 sheets: the Pokémon of Unova (494 and up) from the
front and from behind, 81 of them once more for Black 2, those that Black 2 has
added, and the trainers of a/0/7/2 and a/0/7/3. A recipe is
text (`recipes.txt`, `people.txt`). A Pokémon's says which colours belong
together as light and shade, and which places are kept as they are drawn. A
trainer's says which parts the figure has and how they are rounded. Neither holds
anything of the picture. The picture comes from the player's
own game files.

`make.c` turns a recipe and the sprite's files into a record for 64 directions
of the light: four heights (30, 42, 55 and 70 degrees) and sixteen turns.
`record.c` packs it, about 12 KB a sheet, 5.5 MB for all of them.

The maths is done by our own functions (`num.c`), so that every build makes the
same bytes.

## The rule for a Pokémon

`soft.c` has one rule for all of them (engine 7 in the recipes). It works on the
resting picture:

- With the light in front, the picture is the game's own, dot for dot. Only parts
  with the note `front` are not: the game drew them dark although they look at us.
- The drawing says how the body is rounded. Its outline gives the roundness, and
  its own light and shade say where the artist's light stood. Parts that touch
  without a line between them are one body and share one edge.
- For another light the edge between light and shade goes over that body as one
  curve. Behind it lie up to three steps of the sprite's own colours. The rim of
  the body stays lit longest with the light behind.
- A picture that the animation puts in place of another one (a turned head) does not
  show at rest. It is as round as the one it stands for, and its own drawing counts
  like that of the resting picture.
- Eyes, lids, joints and other narrow lines keep their shade in every light. The
  shine drawn on a body goes out in the shade. A colour that has no shade of its
  own is darkened by a fifth.

At the end of a recipe's line there can be notes, for what a drawing cannot say.
The numbers are the parts, in the order the builder counts them:

| Note | Meaning |
| --- | --- |
| `body 1 2` | these parts are one body |
| `alone 3` | a body of its own |
| `balls 1 at X Y RX RY ...` | made of these balls |
| `round 1` | as round as a ball |
| `sheet 2` | thin: a wing, a leaf, a fin |
| `hold 4` | keeps the light and shade it is drawn with |
| `mark 2 at 0`, `nomark 2` | a mark on part 0, or no mark |
| `box 3`, `box 3 at AZ EL` | flat faces, the part turned to that side |
| `patch 2 at 7` | a small field on part 7, cut by that part's edge |
| `skin 7`, `skin 4 at X Y R` | read as an eye or a mouth, but a surface: the whole part, or only the colour at that place (teeth, claws) |
| `up 2 at .6` | flat on top: it looks up more than its outline says |
| `bend 1 at 0` | a tall part: the edge goes over it less bent (0: straight) |
| `low 2` | its darkest tone lies as the edge does, not in a dome |
| `same 4 at 7` | part 7 in another picture of the movement: the same shape and shade |
| `free 5` | faces the way of its own drawing, not of the part whose place it takes |
| `bare 7` | mostly hidden at rest: where the movement shows it, it has light of its own |
| `grain 8` | its drawing stays readable: in the shade all of it goes one step darker |
| `inside 2` | lies in a clear body: its shade is one step weaker |
| `front 1 2` | drawn dark although it looks at us: the light in front falls on it as its shape says |
| `pale 5 at 0` | drawn all in a dark tone: in the light it takes the light tone of part 0's colour |

## Another picture under the same number

What a recipe says of places means nothing on another picture. Black 2 and White
2 have drawn many sprites again, and mods do it too. So `sums.txt` has two sums
for each recipe: over the sprite's files and over its palette (`shade_fits`).

- The files are the recipe's own: all of the recipe counts.
- Other files: the sprite keeps the game's own drawing, and the log says so once.

The other forms of a Pokémon (block 650 of a/0/0/4 and up) have other numbers in
Black 2 than in Black. There the sums alone say which recipe is theirs.

A sprite can have a recipe for each game. The second one is a second line for the
same number in `recipes.txt` and in `sums.txt`. 92 sprites that Black 2 has drawn
again have one: 64 with the places and notes of Black's line, because the drawing
is nearly the same, the others with their own. Where the parts of the movement
have other numbers than in Black, the line has notes of its own or none. A shiny one or a player in their
own look changes none of the sums, their colours are put in later.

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

## While a sprite moves

The shade of a Pokémon is told at rest and stays with its body in every pose, so
nothing flickers and there is nothing to make (`shade_is_still`).

The rest of this section is for the trainers. The light stays where it is and the
body moves under it, so the shade changes with every pose of the animation, in the
animation's own steps.

This part is our reading of the drawing, not something the game's files say.
They only move, turn and stretch flat pieces. `poses.c` reads a turn out of
them by one rule for every sprite, with one strength for all (`STRENGTH`):

- The trunk is the large part that all others hang nearest to. Every other part
  hangs on its neighbours nearer to the trunk.
- When a part slides against what it hangs on, it has turned: down when it slides
  down, to the right when it slides to the right. The longer the part, the less a
  dot of sliding means. A part goes with the turn of what it hangs on. It never
  turns that one: wings that beat do not turn the body.
- Where the animation puts another picture in a piece's place (a wing up, level,
  down), the piece has slid by how far the middle of its picture has moved.
- A part turns 57 degrees at the most. One that jumps somewhere in the animation
  turns 29 at the most in all of it, or it would go from light to shade at once.
- A turn in the picture itself is taken from the file as it is. A picture that is
  stretched has not turned.
- The files set the pieces on whole dots. So that nothing trembles, a place is
  averaged over 12 ticks before and after its frame.

`pose.c` then moves the edge between light and shade. The approved picture of the
resting pose is the ground: how deep a dot lies in the light or in the shade
there, plus what the turn changes on a body as round as a ball, plus the change of
the shade the parts throw on each other. At rest nothing changes, dot for dot.
Beside a drawn line the edge goes ahead a little, so it steps from feather to
feather. A flat face and a part of a few dots stay as they are.

A figure that moves up and down as one piece turns nowhere, and its shade stays.
Most trainers are still pictures: of their 101 sheets nine move.

The poses are made in the battle for its one direction of the light, one sheet
after the other on a thread of their own: of the sprites on show, of those the
battle opens with, then of the others of both parties (not on a phone). The thread
has a low priority, and the normal one for a sprite that is loaded and has no
poses yet: on a full machine a low thread may get no turn in a whole battle. The
consoles know no priorities for these threads.
Nothing waits for them. Until they are there a sprite has the shade of its resting
pose, and it goes over to them in a pose where both look the same. So no step is
seen, but the wait can be a round of the animation. A sprite that comes into view
after its poses are made has them at once. They are kept for the next battle with
the same light, not in the store.

Some animations stand in thousands of ways before they repeat, so ways that hardly
differ share a pose: no part turned by 2 degrees, no piece off by more than a dot,
and wider apart for a figure with more than 96 poses. No sheet needs all 512 that
there is room for. The walk through an animation ends after 60000 ticks (17
minutes) or 20000 ways, because the parts of some figures go round at speeds that
hardly ever meet again. After that, an unknown way gets the pose of the known one
whose pieces lie nearest to it (`shade_moves_near`).

The game sets the pieces between two dots, so of a piece under another a sliver
can show that is thinner than a dot. It has the light of the dot beside it that
shows, or a thin line would run over the body (`test_shade_moves`).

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
- A picture is drawn again when the pose looks different from the last one.
- Glow (Off, Gentle, Stronger: 0, 1 and 1.8, Stronger is the default) fills in
  the light that is missing near a flame, by how much of the flame the picture
  shows and how dark it is. `glow.c` makes its map with the sheet: the light
  falls off with the distance, with the body's own slope towards the flame, the
  one the sun's light uses, and towards the outline of a thick body. Other parts
  of the body between the two hold it back.
- The map stores five rings round the flame, lines of equal light. In the inner
  ones the shade looks as the lit side does, in the next two the darkest shade
  is lifted to the middle tone, and farther out the sun's shade stays. So no two
  tones lie side by side with the middle one missing, and the sun's own edge
  ends where it meets a ring. A border never runs straight for more than four
  dots. How many rings are the inner ones follows the hour and the setting:
  three at night with Stronger, two in the evening, none by day (`reader.c`).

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
five of the game's own sheets against the approved result with it, and what a
changed picture or palette gets. `test_shade_moves` looks for thin lines in the
poses of five trainers, or of all with `ALL=1`. `test_shade_hw` checks that the 3D hardware's store of
decoded textures draws a sheet again when only its light changed. After a change
of a recipe, `SUMS=1 test_shade DATA_ROOT OTHER_ROOT` prints `sums.txt` anew. The
second folder is Black 2's data, for the second lines. After a new recipe it takes
two rounds, the work space is right from the second one on.

`EIDOS_SHADE` (off, or SELECT in a battle), `EIDOS_SHADE_LOG` and
`EIDOS_SHADE_SLOW` are in
[test-switches.md](test-switches.md).

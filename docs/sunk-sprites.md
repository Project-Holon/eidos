# Pokémon that stand in water, snow and sand

In a battle on the real map (Settings, Battle backgrounds: Real map) a Pokémon stands a little under the water,
snow, mud or sand it is on. The surface cuts its picture, foam or a small heap lies along that line, rings go
out on the water, and its shadow starts at the surface. With the setting on Original nothing changes. There is no
setting of its own. `EIDOS_SUNK=0` turns it off for a comparison ([test-switches.md](test-switches.md)).

The OpenGL renderer draws it, on a PC, a phone or the Switch, and the native one: each names `G3D_SNAP_SUNK`
(`engine/g3d/hw3d.h`). With SDL's renderer and on the Vita the sprites are drawn as before and nothing below runs.

## The parts (`engine/world/sunk/`)

| File | What it does |
| --- | --- |
| `terrain.c` | The terrain id of every tile near the battle, kept as the map is built. Also the Pokédex's class of a body and the pictures of the field's effects, read from the player's game. |
| `rule.h` | How a species stands on each ground and how deep. |
| `depth.c`, `battle_depth.tsv` | How far forward the parts of a picture lie, for the Unova species that are ever sunk and their forms, and for 13 older species. |
| `sunk.c` | One Pokémon from frame to frame: its ground, its depth, its line, its feet in shallow water, the camera that goes down with it. |
| `effects.c` | Foam, waterline, heap, rings, spray, puffs and crumbs. |

`sdk/battle_view.c` lowers the sprite for one draw and measures the picture it shows. `engine/platform/plat_gl3d.c`
and `plat_sdlgpu3d.c` end it at the line, in a shader program used only while a sprite is sunk; what both need to know of
it is worked out in `plat_g3d.c`. `plat_sun.c` cuts the shadow.

## How deep

The ground is the map's own terrain id (`sunk_ground`). Where nobody can walk, the id of the reachable tiles with
the same picture counts. On a slope nothing is sunk.

| | Depth |
| --- | --- |
| Walks | the ground's depth in metres over its height, between a least and a most share of its body |
| Swims (Water types, in deep water) | by the Pokédex's class of its body: a fish lies deeper than a duck |
| Flies or floats (the sprite's own flag, or Levitate) | not sunk: faint rings under it on water |
| Rooted (the personal data's bit) | sunk in deep water only |

The eyes stay over the surface in every pose. They are the part of the picture that blinks.

Lapras has a number of its own in deep water: it has a fish's class, but its back carries people.

A hack by number, `sunk_hung`: ten species stand less deep in deep water than the rule says, because something
hangs low before the body: the open mouth of Loudred, Exploud, Mawile, Sharpedo, Huntail and Hippowdon, the jaw
of Heatran, the tongue of Lickitung, the trunk of Donphan, the tusks of Mamoswine. The table alone brings the
line down by 9 texels at most before a foe, which is too little for them. With the number the water comes to
about the lower lip or the tip. The numbers were set by eye. They count only for a picture that has a row in
`battle_depth.tsv`, so the backs without one and the pictures of mods stay as deep as the rule says.

## The line

The camera looks down. A part of the body nearer to it is drawn lower on the screen without being lower in the
world, so the surface meets a snout or a held out arm farther down the picture than the chest. For a part `d` texels
forward the line lies `d` times the slope of the line of sight lower (`slope_at`, from the camera of the frame, so
the two sides and every camera move have their own).

`battle_depth.tsv` gives `d` for each cell of 8 x 8 texels of a sprite's sheet, in steps of two texels. The cells
move with the parts as the picture is animated. A row belongs to one picture by a sum over its cell header. A
picture without a row gets the flat line: a gentle arc that is lower before the body. In shallow water each foot has
a line of its own and the table is not used.

The rows of the Unova species come from the height maps of the sprites' shading. Their zero is shifted so that as much
of the picture is under the surface as with the flat line.

There are no height maps of the species before Unova. All of them were looked at with the flat line, front and
back, and those with a part that went under wrongly got a row by hand. A depth was judged for each part from how
the species looks from the side. Zero is the axis of the body and is not shifted as in the Unova rows. The front
of the body lies 8 to 14 texels before it in Lickitung, Donphan, Mawile, Mamoswine and Rhyperior.

| Species | Side | What lies forward |
| --- | --- | --- |
| Lickitung | front | The tongue hangs before the belly. The tail is behind the back. |
| Gyarados | front | The neck arches over and the head hangs a head's length before the coils. |
| Donphan | front | The trunk hangs before the face, and the tusks reach past it. |
| Loudred | front | The mouth opens toward us as a funnel, a third of its height before the chest. |
| Exploud | front | The mouth is longer than the head, and the lower jaw sticks out before the feet. |
| Mawile | front, back | The big jaw is swung round beside the body with its tip toward us. |
| Sharpedo | front | The nose and the lower jaw stick out half the body's length before the side fins. |
| Camerupt | front | The neck comes forward out of the hump, and the muzzle hangs before the forelegs. |
| Huntail | front | An eel that comes at us, so the head is the near end. |
| Hippowdon | front | The jaws reach the length of the head before the chest. |
| Rhyperior | back | The tail comes back toward us and ends in the club. |
| Mamoswine | front | The tusks curve out before the face by a third of the body's length. |
| Heatran | front | The head is carried low before the shoulders, and the forelegs are set forward. |

The other older species keep the flat line. Lickitung's back does too: its tail goes under a little, and with a
row of its own the tongue stood wrong. The picture of a mod keeps the flat line as well: its cell header has
another sum, so the row of the species it replaces is not used.

After a change of the table run `python tools/battle_depth.py`, which writes `battle_depth_tsv.inc`.

## What it costs

`sunk_measure` (`sdk/battle_view.c`) looks at the picture of each sunk sprite on every frame, before the renderer
takes it, so that foam and line fit the pose. It reads only the rows round the line and the columns that count. Two
sprites take 0.6 to 0.9 ms of a frame on a PC, and drawing them and their effects 0.5 to 0.8 ms. Battles where nothing is sunk do not run it.

## The effects

Every picture is one of the field's own effects (`a/0/7/5`), at the size of the Pokémon's pixels. Two things are
ours: a picture is taken apart to fit the body's width, and puffs and heaps take the colour of the ground. Before a
foe the foam is laid out of short bits of the three foam pictures, each in its own turn of them. They move with
the game's steps, not with the frame rate.

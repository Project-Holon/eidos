# The battle map: from the game's files to the picture

With the setting on Real map, a battle in the one-screen layout stands in the
place where it started. This page follows the data through the code.
[battle-backdrop.md](battle-backdrop.md) has the rules of the view (the
placement, the cameras, the shadows, the spot editor) and
[remade-models.md](remade-models.md) the list of models.

```
sdk/battle_view.c      where the battle started; starts the work on a thread
   |
engine/world/map/      1. the map round the player, as lit triangles
   |   repair/            2. what the field's camera never showed, mended
   |   ../remade/         3. flat pictures built as bodies
   |
engine/world/place/    4. where the battle stands, and the map moved under it
   |
engine/platform/       5. drawn behind the game's own battle picture
   plat_g3d.c, plat_gl3d.c, plat_sdlgpu3d.c
```

`bmap.h` is the built map, `bmap_place.h` the placed one. A header inside a
folder (`map.h`, `place.h`, `remade.h`) is for that folder only.

## 1. The map (`map/`)

`bmap_build` in `scene.c` runs it. Its header lists the game files it reads.

| File | Job |
|---|---|
| `files.c` | the archives, kept open |
| `area.c`, `texture.c` | an area's buildings and pictures |
| `model.c`, `anim.c` | a model file and its moving parts |
| `pattern.c` | the pictures that change: a placed model's and the ground's |
| `mesh.c` | a model added to the scene, triangle by triangle |
| `chunk.c`, `walk.c` | one cell of the map: ground, objects, the tiles one can walk on |
| `wfbc.c` | Black City and White Forest, whose blocks come from the save |
| `light.c` | the light of the hour and season, the fog, the weather |
| `live.c` | what stood in the field when the battle began: doors, people, opened switches |
| `clouds.c` | the clouds over an open place |
| `finish.c` | triangles sorted into draws |
| `ground.c` | the height of the ground under a point |
| `research.c` | dumps for the tools |

The light is worked out once for each corner and kept as its colour.

## 2. The repairs (`map/repair/`)

The field's camera looks down from the south. Faces it never sees were not
modelled. `k_repairs` in `scene.c` lists the repairs in their order, and each
file says which maps it is for:

| File | What it mends |
|---|---|
| `coast.c` | the sea in empty cells and out to the horizon, cliffs under the open edge of a far coast |
| `sea_bed.c` | the sea's bed where it ends under a shore: it stands up to the water, so no sky shows through |
| `sunk_ground.c` | ground drawn lower than people walk on it |
| `shore_lip.c` | foam strips of a beach that float |
| `cliff_foot.c` | a ragged see-through foot of a rock wall |
| `ledge.c` | a low ledge with no side |
| `rock_water.c` | rocks in the sea whose water hangs over it |
| `water_pictures.c` | the picture under a pond, carried to its banks |

`stadium.c` comes after the map is finished: it gives Nimbasa City's sports
floors walls and a roof.

`arena.c` does the same for the arena of the Pokemon World Tournament (Black 2
and White 2): the map ends south of the ring, so the stands go on round it, made
of the west stand and the north side's crowd, and every spectator faces the
ring.

The rooms of the Black Tower have a black cover behind the near wall, for the
field's camera. `chunk.c` leaves it out, by the numbers of those rooms' meshes
(`k_black_cover`).

A repair is for named places or a named picture. It is not a rule that looks
at colours or shapes and guesses. One rule of looks remains, and it is here so
that nobody takes it for the game's: **a room's sky**. A room has no sky
colour in the game's data. The part of the view past its walls takes the mean
colour of what stands within 25 tiles of the player, times 0.55
(`set_room_sky`).

## 3. The remade models (`remade/`)

A rock, a seat or a bottle is one leaning picture in the map. A builder turns
it into a body with the same pixels. `bmap_remade.c` is the table: a model's
name, its builder, and the builder's settings as text. `map/make.c` gives a
builder the model and applies what it returns; `map/store.c` keeps the result
in memory and in a folder, so it is made once.

- One file or folder for each kind of thing: `rock/`, `box/` (furniture that
  is a picture of a box), `building/` (back walls and roofs), `mesh/` (a
  room's own mesh), `tower/` (towers, rooms and cliffs), and single files
  (`bottles.c`, `bench.c`, `hedge.c` and so on). Each header says what its
  settings mean.
- The stored models carry a stamp of the sources (`cmake/remade_stamp.cmake`).
  Any change to the builders or the map code makes every player's game
  prepare the models again, once, at the next start.

## 4. The placement (`place/`)

`bmap_place_spec` in `place.c` runs it. `search.c` finds where the battle
stands; a row of `bmap_spots.c` can fix it. `camera.c` has the battle's
cameras, `trees.c` the trees and objects and which of them a camera stands
in, `grass.c` the tall grass, `cards.c` the leaning pictures stood up,
`decals.c` the flat pictures laid on the floor, `shallows.c` the shallow water
and the waves on a beach, `rock_foam.c` the water round the rocks in the sea, `rest.c` objects that hang set
down, `drift.c` and `forest.c` fog sheets and a forest's light.

Nothing is cut away for a camera. An object goes as a whole, and only when a
camera that stands still touches it. A bad view is fixed by a better place in
the spot editor.

## 5. The drawing

Both GPU renderers take the placed scene and the same rules from
`plat_g3d.c`: what is drawn, in which order, with which fog. They differ only
in the calls they make. `sdk/battle_view.c` gives them the battle's camera for
the frame.

A Pokémon on water, snow or sand stands a little under it (`sunk/`):
[sunk-sprites.md](sunk-sprites.md).

## An idea, not built: keeping a zone's map

Every battle builds the map again and throws it away (`job_main`, `sdk/battle_view.c`), also when the last battle
was in the same zone. The built map could be kept for the next one. It is small: over all zones the largest takes
37 MB, nine in ten at most 21 MB, half about 1 MB.

The catch is what is baked into it. A kept map is right only with the same zone, season, weather, field blocks,
doors and other live objects, and the same light, which changes with the hour and the minute. The player's height and
place also choose parts of it. Each of these would have to be compared before it is used again, and one forgotten
gives a wrong picture that no error reports. If it is ever built: one zone at most, given back on a change of zone or
when memory is short, and not on the Vita.

## Checking a change

A change that should not change the picture is checked over every battle place
(1,161) without drawing:

1. Build the map code before and after the change, place every row of
   `battle_spots.tsv`, and print for each a hash of the scene: its vertices,
   draws, textures and the placement. Equal hashes are equal pictures.
   Build both with `-msse2 -mfpmath=sse`: with the 32-bit build's x87 floats
   a function that only moved to another file can round differently.
2. `test_gpu3d` draws fixed scenes with both GPU renderers and the CPU.
3. Pictures of some places: `tools/battle_spots.py` and the spot editor.

A change that should change the picture is checked the same way: the
fingerprints say which places changed, and pictures of those are looked at,
every place that uses the model or the repair and not only the one reported.

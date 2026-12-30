# The battle backdrop

In the one-screen layout, with the backdrop setting on Real map, a battle
happens in the real 3D map where it started. The game's own battle scenery
(the two platforms, the field disc and the sky dome) is not drawn. The map
around the player is drawn behind the battle instead, with the battle's own
camera.

## The parts

| File | Job |
|---|---|
| `sdk/battle_view.c` | Wraps the game's scenery draws. At the first battle frame it reads where the battle started (zone, position, facing, season, time) and starts a worker thread. It hands the camera and the scene to the renderer each frame. |
| `engine/world/map/` | Builds the scene: the ground chunks, buildings and placed objects around the player, with lit vertex colours and textures from the ROM archives. It also keeps the game's walk grid (which tiles are floor, wall, water or outside the map, and which have wild encounters) and a ground index for heights. |
| `engine/world/bmap_gimmick.c` | Adds the gym puzzle models (doors, curtains and the like) that the field places through its gimmick code. A battle that starts from the field takes the field's own objects in their state instead (see The field's objects). |
| `engine/world/bmap_remade.c`, `engine/world/remade/` | The remade models: a flat picture of the map (a rock, a seat, a bottle) built as a body (see Remade models). |
| `engine/world/map/wfbc.c` (Black City, White Forest) | Their buildings and trees are not in their maps: the game stamps 8x8-tile blocks chosen from the save into them (ov021 `field_wfbc.c`, `land_data_patch.c`). `bmap_wfbc_grid` chooses the blocks the same way (the residents, the player's id) and the build stamps them, buildings and walk tiles. A battle takes the save's; the spot editor shows the place full. |
| `engine/world/place/` | Moves the scene into battle space: the spot under the own Pokemon, the angle, one fixed scale. It can search near a start point for a clear spot. |
| `engine/world/bmap_spots.c` | The spot table: one row for each place a battle can start, and how its battle is placed. |
| `engine/world/bmap_views.c` | The measured views: ready placements for the areas nobody placed by hand (see Measured views). |
| `engine/platform/plat_gl3d.c` | Draws the scene behind the game's polygons. |
| `tools/spot-editor/eidos_spots.c` | The spot editor, a program of its own (not built by default, not packaged). |
| `tools/battle_spots.py` | Builds the spot table from the game's data and merges the editor's file back into the source. |

## Placement

A map point M goes to battle space by a rotation about the vertical axis
and one scale (`BMAP_PLACE_K`, 0.18 battle units for each map unit). The
spot goes to the own Pokemon's place, and the angle points the player's
facing at the foe. Each Pokemon stands on its own ground: the map's height
under the own one is the battle's ground, and the foe is raised or lowered to
the height under it.

Rules that every placement keeps:

- The foe is where the player looks. For a trainer, the angle points from
  the player at the trainer, with no turn. A wild battle looks the player's
  way wherever that gives a good view. Where it does not, the battle may turn
  any way ("The second look", below).
- Nothing is removed from the view. The search tests lines from the
  battle's two longest-held cameras (the command menu's and the intro's) to
  the feet, middle and head of each Pokemon; a surface across a line, or
  anything just in front of a camera's lens, gives a spot a high cost. The
  fix for a bad spot is a better spot, not a hidden object.
- In a room or a corridor, the battle line runs down the middle.
- The ground is levelled between the two Pokemon (each a half step off on a
  slope or a step), unless a row puts each on its own ground. A spot where
  the two grounds differ by more than a little over a tile gets a high cost.
- No Pokemon stands on a wall tile or outside the map.
- A trainer's auto placement never looks south, toward where the field
  camera stands (the backs of buildings and the walls the field never
  shows): a battle that would is turned round, the own Pokemon on the foe's
  place, facing back along the same line.  A row placed by hand, or checked
  as it is, keeps its own direction.  A wild area's auto placement looks
  any way (the next section).

### Wild areas nobody placed

A wild area on Auto that nobody checked is placed by the player
(`BmapPlaceSpec.by_player`, the near search of `bmap_place_spec`). The
battle stays where the player stands and looks the way the player faces, as
the views placed by hand do.

The search tries every open tile within 6 tiles of the player with each of
the eight compass facings, south too. It takes the place with the lowest
cost (`near_sum`), then tries that facing turned by up to 20 degrees either
way in steps of 5. A place costs:

- what the place itself shows: a step or another level between the two
  Pokemon, a wall or an object on the field between them, a sight line
  hidden from the command camera (to the feet, middle and head of each
  Pokemon, to their two sides, and to the four places of a double battle
  where battles are double), something at the camera's lens, a Pokemon off
  the area's own tiles, little open ground ahead of the own Pokemon or
  behind it, and ground that is not the floor of its own tile;
- its distance from the player (`NEAR_DIST` a tile);
- the turn from the player's facing (`NEAR_TURN` for each 45 degrees, three
  tiles' worth: the rule between hand-placed views weighs the facing 60 and
  the distance 40 over 8 tiles).

So the battle moves or turns only where the player's own spot and facing
show a fault: a player who faces a wall gets the same view from further
back.

The weights of the place's own cost come from the views placed by hand: 322
views in 55 checked areas. For each view the search's measurements were
taken at the view and at every other place within 6 tiles, and the weights
were fitted so that the view costs less than the places round it (a
pairwise logistic fit, weights at 0 or more, fitted on six places and
tested on the seventh in turn). A hand-placed view then ranks in the best
10% of the places round it in 77% of the cases (44% with `place_score`'s
own sum). Three weights are set by hand and say so in the code: the floor
check (no hand-placed view stands on another floor), the off-the-area pair
(fitted among the places within 2 tiles of the view only, where being on
the area does not follow from being near) and the side of a Pokemon (the
fit gives it nothing).

The ground check is there because the ground a Pokemon stands on is the
surface nearest the player's height. Where a floor runs on under a ledge,
that ground lies inside the ledge. The search compares it with the game's
own height of the tile (`bmap_tile_height`) and charges the difference.
Water tiles are left out: the water's surface is no tile's floor.

A checked row keeps the search it was checked with. A row checked before
this search keeps the one before it (any spot of the area, wherever the
player stands). A row checked with this search alone has the mode `auto-near`
(`BmapSpot.auto_near`). A row marked checked from now on is saved as
`auto-sight` and keeps this search with the second look. Older programs read
both as `auto`.

### Measured views

`engine/world/battle_views.tsv` holds ready views for rows on Auto. Each was
found beforehand by a wider search than a battle has time for and measured
with the battle's own drawing: how much of each Pokemon is covered, whether
both stand level, whether the map ends in the picture. A saved view shows
the same picture wherever the player stands, so the tiles near it share it.

A view with nothing wrong is not replaced.
`engine/world/battle_views_use.tsv` lists the starts that take one: there
the place from the near search was measured the same way and has a fault (a
Pokemon is covered, something is at the lens, the ground is not level or not
the player's floor, the map's edge shows, or it is more than 4.5 tiles away).
A few starts whose view was picked by eye are listed too. At every other
start, measured or not, the search decides as before. The list's
columns are row, tile x of the first tile, tile z, and one hex digit for each
tile from west to east with a bit for each facing (1 north, 2 west, 4 south,
8 east).

`bmap_views_apply` runs after the row is chosen, for a single battle on a
row that is on Auto and not checked. It looks only at views of that row
within 4 tiles of the player on the player's floor (8.5 map units) and on their side of the waterline
(a surfing player gets no view on land, a walking one none on water), and
takes the lowest sum of the way to it, the turn from the player's facing and
the view's own cost. The tile a view was found for takes that view
(if it is on the list above). A view
marked as alone serves only that tile. With no fitting view the near search
above runs as before. Rows placed by hand, checked rows, double, triple and
rotation battles never use these views.

Columns: row, height of the ground, x, z, angle in degrees, distance between
the two Pokemon, cost, x and z of the start it was found for (-1: none),
alone. On water the height is the walk grid's, as the player's own is, not
the drawn water's (Route 18: -16, drawn at -27). After a change to either file:

    python tools/battle_spots.py views

`BMAP_PLACE_LOG=1` prints the number of the view a battle took, -1 for none.
In the measuring tool `BMAP_NO_MEASURED=1` turns the views off.

### Measured views

`engine/world/battle_views.tsv` holds ready views for rows on Auto. Each was
found beforehand by a wider search than a battle has time for and measured
with the battle's own drawing: how much of each Pokemon is covered, whether
both stand level, whether the map ends in the picture. A saved view shows
the same picture wherever the player stands, so the tiles near it share it.

A view with nothing wrong is not replaced.
`engine/world/battle_views_use.tsv` lists the starts that take one: there
the place from the near search was measured the same way and has a fault (a
Pokemon is covered, something is at the lens, the ground is not level or not
the player's floor, the map's edge shows, or it is more than 4.5 tiles away).
A few starts whose view was picked by eye are listed too. At every other
start, measured or not, the search decides as before. The list's
columns are row, tile x of the first tile, tile z, and one hex digit for each
tile from west to east with a bit for each facing (1 north, 2 west, 4 south,
8 east).

`bmap_views_apply` runs after the row is chosen, for a single battle on a
row that is on Auto and not checked. It looks only at views of that row
within 4 tiles of the player on the player's floor (8.5 map units) and on their side of the waterline
(a surfing player gets no view on land, a walking one none on water), and
takes the lowest sum of the way to it, the turn from the player's facing and
the view's own cost. The tile a view was found for takes that view
(if it is on the list above). A view
marked as alone serves only that tile. With no fitting view the near search
above runs as before. Rows placed by hand, checked rows, double, triple and
rotation battles never use these views.

Columns: row, height of the ground, x, z, angle in degrees, distance between
the two Pokemon, cost, x and z of the start it was found for (-1: none),
alone. On water the height is the walk grid's, as the player's own is, not
the drawn water's (Route 18: -16, drawn at -27). After a change to either file:

    python tools/battle_spots.py views

`BMAP_PLACE_LOG=1` prints the number of the view a battle took, -1 for none.
In the measuring tool `BMAP_NO_MEASURED=1` turns the views off.

### The second look

The search's own sight lines run down the middle of a Pokemon at the height
of the player's ground, to a camera the command menu does not use, and they
count faces the battle never draws. So it took places where a wall or a rock
hides half a Pokemon. For a row on Auto that nobody checked, and a place
without a row, `engine/world/place/sight.c` measures what the search has
chosen as a battle there would show it:

- the figure of a Pokemon: how often each cell of 12 pixels is filled in the
  standing pictures of all of them, so a tail only a wide one has counts
  little;
- each Pokemon on its own ground, at its own size, and in a double, triple or
  rotation battle at the place it has there;
- the cameras the battle waits at: the command menu's (each Pokemon's in a
  double or a triple), the target choice's and the default one between moves;
- only what is drawn: no face turned away, no clear part of a picture, no
  tree or object the battle leaves out there.

From that come the part of each Pokemon that is hidden, that lies past the
top or a side of the picture, that has no floor under it and, for a foe, that
is behind the command menu's panel. What is past the edge counts three times,
up to the whole Pokemon: a foe without its head is as good as hidden.
Under an eighth of one Pokemon in all (`SEE_ENOUGH`), the search's choice
stays as it is. That is the usual case. Above that, another place is taken
only in two cases:

- it mends a clear fault: one Pokemon loses a quarter or more (`SEE_FAULT`),
  and loses at least an eighth less at the new place (`SEE_GAIN`);
- it stands at least 2 tiles nearer to the player (`SEE_NEARER`) and shows no
  less.

One thing is no part of any sum. Every Pokemon has to stand on the ground the
player stands on (`engine/world/place/level.c`):

- up to half a tile higher or lower is the same ground, up to one tile only
  where a slope or stairs lead there with no step of more than half a tile
  between two tiles (of 789 views placed or checked by hand, 780 have the two
  Pokemon within 5 map units of each other);
- water and land are kept apart, by the level stood on: under a bridge the
  tile's class is the bridge's (`bmap_water_at`);
- the ground goes on under the whole foot, not only under its middle.

A place that breaks this is never taken. Where the search's own choice breaks
it, any other place wins that has no clear fault the first choice does not
have. When none is left at the usual distance or a nearer
one, the search looks 4 tiles further (`WIDER`), and a trainer's battle may
turn up to 90 degrees. When there is still none, the first choice stays: such
a place needs a spot set by hand.

Else every open tile within 6 tiles is tried again every 15 degrees, any way
round. From the two best places it goes on by steps of a quarter and half a
tile and of 5 and 10 degrees, as long as each step shows more (`SEE_STEP`).
Where no whole tile is better, it takes those steps from the first choice. A
place costs its own cost (`near_sum` without its sight lines) and:

| Weight | Cost |
|---|---|
| `SEE_NEAR` 600 | a whole Pokemon hidden, past the edge or with no floor |
| `SEE_NEAR_TURN` 70 | 45 degrees off the player's facing |
| `SEE_NEAR_DIST` 35 | a tile from the player |
| `SEE_LOW` 0.83 of it | a foe behind the panel |
| `SEE_BLACK` 0.25 of it | a Pokemon before black, in a room |
| `SEE_WALL` 0.67 of it | the whole picture behind something upright |

Then the same places are tried with the foe nearer. The usual distance is 11.5
battle units for a wild Pokemon and 13 for a trainer's. The second look goes on
to 11, 10 and 9 (`k_apart`, the views placed by hand go down to 9), and not
below. A nearer foe costs `SEE_NEAR_SHORT` 40 and `SEE_NEAR_APART` 14 a unit,
and it is taken only where what is hidden, the turn and the way together come
out cheaper by more than that. What your own Pokemon covers of the foe more
than at the usual distance counts as hidden. Sizes and cameras do not change.
A row placed by hand or checked keeps its own distance.

Nothing comes first in this sum. Half a Pokemon behind a wall is worth a turn
right round, and a covered tail is worth no more than a step or two. A place
is taken only when it shows more than the first one, both in all and of the
Pokemon that loses most. The foe behind the command menu's panel counts in the
first alone: the panel is gone once the menu is.

The first three weights are fitted to nine places with a known pick among
three filmed views each (two in Relic Castle, three in Celestial Tower, a single and a
double in Pinwheel Forest, the Desert Resort, Challenger's Cave). All the
picks come out but one. In the Desert Resort a view turned by 120 degrees was
liked a little better than one turned by 105 at the player's own tile, and
the sum has them the other way round. The ground rule came after the picks
and overrules two of them: the first pick in the Desert Resort (the foe a tile
higher) and the double's in Pinwheel Forest. The other weights, the eighth and the
smallest step are set by hand: the picks do not say what they should be. At
most 100 places are looked at before the finer steps (`LOOK_MOST`) and 30 at
each nearer distance (`LOOK_SHORT`), the likeliest first.

A row's start without an area (a trainer's, a story fight's) has the second
look too, inside its own rules: its reach, its turn and its rectangle stay
(but for the ground rule above). So a trainer's battle still looks from the player at the trainer, and a few
of them (in Twist Mountain and Celestial Tower) still hide the foe. Those need
a spot set by hand.

The spot editor shows a zone with the maps it starts with. The game may have
put others there later in the story (seen in Relic Castle, where the two
choose differently).

The battle's camera sways a little while it waits. What that uncovers or hides
is known and not measured.

`eidos_spots --check-auto FILE` places wild areas for a list of player
places (lines `ID X Z DEGREES`: map units, 0 north, 90 west) as rows nobody
checked, and prints for each the two Pokemon's places, the facing, whether
they stand on the area's tiles, the time, the heights (the player's tile,
then the ground and the tile's own height under each Pokemon) and what the
search measured there. `ID X Z DEGREES fixed` places the row fixed there
instead. `ID X Z DEGREES asis VIEW` places that view of the row as the
table has it, a trainer's row too: two builds must print the same places
for every row that is not an unchecked wild area on Auto.

## Moving the foe

The game reads every battle position from slot tables in ov094
(`BTLV_MCSS_CalcSlotPosition`: single, double, triple, rotation and trainer
slots). The sprites, the move animations' targets, the camera's moves to a
Pokemon and the position resets all read them. `slot_shift` in
`sdk/battle_view.c` moves the foe's side (the odd positions) in those tables
by the placement's height and distance, and moves the sprites already
standing by the same change. A row can also level the ground between the two
instead (the foe keeps the game's height) and push the foe further or closer.

## The intro camera

A row can change the far battle cameras apart from the command camera. The
intro's and the send-out's camera starts far behind the player's side and
shows a wide view that a narrow room cannot fill, or a side of the place
that looks wrong. Six settings do this (`BmapIntro`, applied in this
order):

- zoom (column `iz`, above 0): the camera comes closer to what it looks at;
  below 1 it goes further out;
- turn (column `iy`, degrees, -180 to 180): the camera and its target turn
  about the upright line through the battle's centre (positive: to the
  right);
- height (column `ih`, battle units): the camera and its target rise;
- slide (column `is`, battle units): the camera and its target move to the
  camera's right;
- aim (column `ia`, degrees): the camera looks further right from where it
  stands;
- tilt (column `it`, degrees, -85 to 85): the camera looks up.

The battle camera commits its eye and target in `G3D_CAMERA_Reset`, which
`sdk/battle_view.c` wraps (`bmap_camera_intro`); only the battle's own
camera, not the others the game commits there. The game's intro pulls the
camera back in a straight line from the command camera's eye to the
intro's. A camera gets the part of the change that matches how far it is
along that line (its eye projected on the line): none at the command
camera, all of it at the intro's eye. The zoom moves every camera by the
same vector (the intro eye's move toward its target), not toward each
camera's own target: the target travels out with the eye during the pull,
and a move toward it took the eye in front of the command camera and back
out again (a dip at the start of the intro). So the command camera and the
close-ups do not change, and the intro slides into the command camera
along one line.
The camera object keeps the game's own eye; only the view the game draws
with and the backdrop's camera change.

## The command camera

A row can also change the battle camera itself: the command menu's camera
and the close-ups, which move with it. The intro's and the send-out's
camera keep their own settings. Six settings, the same as the intro's (column
`cz` zoom, `cy` turn, `ch` height, `cs` slide, `ct` tilt, `ca` aim; a missing
column or zoom 1 and zeros is no change):

- zoom (above 0): the eye comes closer to what the camera itself looks at;
  below 1 it goes further out;
- turn, height, slide, aim and tilt: as the intro's (`bmap_camera_view`).

A camera gets the part of them that its eye is from the intro's end of the
line the intro pulls back along (all at the command camera, none at the
intro's eye), the opposite of the intro's own part. So the two sets of
settings do not meet, and the intro keeps sliding into the command camera
along one line.
The flat sprites follow the new camera (`sdk/battle_view.c` sizes them by
their distance to the game's own command camera against the camera drawn
with), so a closer camera shows bigger Pokemon.

`BmapScene` has no room for these settings (`engine/world/bmap.h`), so
`bmap_place_spec` keeps what it was given for the last eight scenes it
placed (`bmap_place_view`).

## The trainers' sprites

The game puts its trainers' sprites in the same slot tables as the Pokemon
(positions 8 to 13: even the player's side, odd the foe's). A row can move
the foe trainer and the player's own trainer (columns `tfx tfy tfz` for the
foe's, `tux tuy tuz` for yours): right, up and back, in battle units.
`slot_shift` in `sdk/battle_view.c` adds them to the trainers' slots with
the foe's height and distance, and to the trainer sprites already standing.
The scripts that walk a trainer in or out of the picture move it from the
changed slot.

## Views

A row can have several views, each with its own spot, angle, cameras and
trainer offsets. A view is a row of the table with the same id and a view
number (column `vw`: missing or 0 for the first, 1 and on for the others;
`tools/battle_spots.py` keys them `id#N`, and the editor writes a row's
views after it). At a battle's start `bmap_spots_pick_view` takes the view
whose spot is nearest to where the player stands (a fixed view's spot, a safe
area's middle, else the row's usual player place); two spots less than a
tile apart are a tie, and the view whose angle is nearest the player's
facing wins it. The first view's column `vm` set to 1 puts the angle first.
The `ok` mark of the first view counts for the row; the others' is not used.

## The spot table

`engine/world/battle_spots.tsv` has one row for each trainer and each patch
of wild encounter tiles (640 rows for Pokemon Black). `tools/battle_spots.py
gen` builds it:

- Trainers: every NPC with the trainer event type, with its sight range, and
  the gym leaders. The battle starts on a tile of the sight line or beside
  the trainer.
- Wild areas: the tiles with the encounter flag (bit 18 of the attribute
  word: grass, cave floor, sand, water), in zones with an encounter table,
  grouped into patches. Land and water are separate patches.
- Story fights: a battle command in a zone's scripts (a rival, a grunt, a
  legendary). The row stands at the character whose script holds the
  command.
- For each row, a walk from the zone's entrances (its warps and its edges)
  gives the tile the player most likely reaches first, and the way they
  face there. The editor shows the battle from that place first.

### Story fights

Many story fights are not where a character's script sits. A trigger tile,
the map load or another script starts the scene, and the script walks,
adds or places people before the battle command. For these,
`SCENE_PLACES` in `tools/battle_spots.py` gives each row the opponent's
tile and facing and the player's tile at the battle command. The values
come from running each fight's script as the game does: the start
(trigger, character or map load), the calls and jumps taken, the objects
added (`AddMmdl`), placed (`InitMmdlGridPosition`) and walked
(`StartMmdlAnime` movement lists) up to `StartTrainerBattle`. Where the
script only turns the character to the player, the player's tile is the
side of the character nearest the way in.

`STORY_PHANTOMS` lists rows that a byte scan of the scripts found but that
no script path reaches. Each of those trainers has its own sight-line row.

Each row has a mode:

| Mode | Placement |
|---|---|
| auto | The search, from where the player stands. |
| fixed | One spot and one angle, whatever tile the player stands on. |
| zone | The search, kept inside a safe rectangle. The angle is the player's facing or a fixed one. |

At a battle's start, `bmap_spots_find` picks the row: for a trainer battle,
the trainer whose sight line or neighbouring tiles hold the player; for a
wild battle, the area whose box holds the player. A battle with no row uses
auto.

The table is built into the program (`battle_spots_tsv.inc`). A file
`battle_spots.tsv` beside the settings file is read over it at start; the
spot editor writes that file.

## The spot editor

`tools/spot-editor/eidos_spots.c` is a program of its own: no game runs. It
is built only on purpose (`ninja eidos_spots.exe`) and is never packaged.
It reads the player's extracted data, opens any row of the table and shows
its battle placed the way the game would place it.

The left column:

- the place: its name and number, Prev and Next, Mark checked, a count of
  the rows checked;
- the place list: All, Trainers, Story, Legendary, Wild, To check, Changed and
  Loser hidden; type to search (Esc clears); a green dot is a row checked, a
  blue one a row changed;
- Loser hidden: the places where the map hides the trainer who comes back
  after losing (`k_loser_hidden`, found with `BMAP_SIGHT`).  The command
  camera's view shows the trainer there (Trainers on); Mark loser fixed takes
  the place off the list (`loser_fixed.txt` beside the spot file);
- the map from above: the walk grid (floor, walls, water, encounter tiles),
  the trainer and its sight line, the wild area, the safe area, the player
  and their facing, the two Pokemon, the two cameras and the camera space;
- the controls: Auto, Fixed spot or Safe area; the angle; the foe levelled
  or on its own ground and its distance; Back to auto, Default (the
  built-in row), Undo, Reverse (the same battle line seen from its other
  end); a warning when a Pokemon stands on a wall or outside the map or the
  ground step is too big.

The right column:

- the battle through the command camera and the intro camera side by side,
  with a Pokemon sprite on each side (Single or Double, any species); the
  the intro settings in the left column (Ctrl fine steps, Shift coarse
  ones, a click on a number types it in); a drag on the intro view turns and
  raises it, a right drag slides and tilts it, the wheel zooms; Play runs the battle camera in the left view (the intro,
  a trainer back mid-battle, idle, moves, your switch, a ball at a wild
  Pokemon), with the sprites as the game's effect scripts move them
  (`engine/world/bcam_sim.c`): their place, their size, their fade to a
  colour and their alpha, hidden while the game hides them, and the
  trainers' own animation (the throw at the send-out, from the set's
  multi-cell animation). The game shows the player's trainer only at the
  battle's send-out (effect 1 adds it, effect 3 throws): a switch is the
  recall (effect 59) then the send-out (effect 60) with no trainer, and a
  ball (effect 9) is thrown from below the picture. The ball and the other
  particles are not drawn;
- under the two views, the settings of the place: Views (a button for each
  view, Add view copies the one on show and makes it a fixed spot, Delete,
  By spot or By angle, and which view the game takes for the white player
  dot), the command camera (zoom, turn, height, slide, tilt, aim; a drag on
  the left view turns and raises it, a right drag slides and tilts it, the
  wheel zooms, as on the intro view) and the two trainers' places (right, up,
  back). Show trainers puts the trainers' pictures where the game stands them, each in
  place of its side's Pokemon; the trainer intro (Play) shows the foe
  trainer where the game's script puts it. On the map, a click on another
  view's ring picks that view, and Ctrl+drag moves the player dot in a fixed
  view;
- the overworld: the zone's map with its NPCs (`engine/world/bmap_npc.c`)
  and the player, from the zone's field camera; drag to move, right drag to
  turn, the wheel to zoom, Field camera to go back; the season and the time
  of day.

The top bar's Progress button opens a sheet of every place in the order
the story reaches it (then after the credits, then the extras): its
trainers and wild areas checked out of all, counted from the table as it
is, so it follows each Mark checked.  A click on a place goes to its first
row not checked yet.

On the map: drag moves the fixed spot or the player, right drag turns
toward the pointer (Shift: 45-degree steps), Shift+drag draws the safe
area, the wheel zooms, a middle drag pans. Keys: PgDn and PgUp (or Tab)
step through the list, Enter marks a row checked, the arrows move the spot
or the player (Shift: a tile), Ctrl+Z undoes.

Every change is written at once to `battle_spots.tsv` beside the game's
settings file, which the game reads over its built-in table.

A field the table leaves out (`-`) takes its default (`bmap_spot_defaults`,
from the rows placed by hand on Route 1 and in Nuvema Town): the foe 8
battle units closer for a trainer and 5.5 for a wild Pokemon, the player's
own trainer raised by 5, the intro camera 1.2 to the side and tilted by
4.8, and an intro zoom of 4.5.  The editor writes `-` for a value at its default, so the row
follows the default; a value set by hand is written out and kept.  A file
the editor wrote before the defaults (0 for "not set") takes them only on
rows still placed the auto way and not checked; `tools/battle_spots.py
merge` does the same.  A file from before the intro zoom default
wrote 1 there; such a row, auto and not checked, takes 4.5.

### Camera recordings

Play needs recordings of the game's battle camera, made from the player's
own game (they are derived from it, so they are not in the repository):
run eidos with `EIDOS_CAMERA_RECORD=<file>` and fight; every battle frame
adds a line with the game's eye, target and Pokemon places
(`sdk/battle_view.c`, `record_camera`). Cut the parts to play into
`<settings folder>/camera/<name>.cam` and list the names, one a line, in
`<settings folder>/camera/clips.txt`.

To take the edited rows into the source:

    python tools/battle_spots.py merge <path of the edited battle_spots.tsv>

Then rebuild.

## Remade models

The map draws many small things as one flat picture, or leaves out the sides the field's steep camera never
sees. A battle camera low over the ground shows that. A remade model is such a thing built as a body.

- `engine/world/remade/` holds one C file for each kind of thing (a builder), or a folder where
  the kind needs several: `rock/` (rocks and a vase, with the rocks' hand-drawn side faces), `box/`, `building/`,
  `mesh/`, `tower/`, and `cushion.c`, `bottles.c`, `disc.c`, `gate.c`, `floor.c` and others.
  `remade.h` says what a builder gets and what it makes.
- `engine/world/bmap_remade.c` is the table: one line a model, its builder and the builder's settings.
- A thing the maps draw into their own mesh with a picture of its own, the same in many chunks, is remade by the
  picture's name (the table's second list). The towns' wooden bench (`nagaisu`, `bench.c`) is one: every chunk
  whose mesh uses the picture gets the builder on that picture's triangles. It adds the faces a map left out (a
  bench that looks north has no front, one that looks south has no back) and makes each leg a post. The towns'
  flower hedge (`plant01`, `bush.c`) is the other: the map draws a hollow box under a tent, and the builder lays
  solid leaves over a closed core, with the flowers the season's picture has.
- The first time a battle map holds a model of the table, `map/make.c` builds the model
  standing alone, as the map makes it, gives its triangles and textures to the builder, and keeps what the
  builder made for every copy and every later battle. All of it is made in memory from the player's own game
  data; nothing built is in this repository. The built models are kept on the player's disk (`map/store.c`,
  [battle-map.md](battle-map.md)).
- A builder can mark a body to rest on the floor. The map holds some pictures at a height over the floor that
  differs by room; `place/rest.c` moves such a body onto the highest level surface under it.
- Chunks far from the player keep the map's own pictures.

The status of every building model of the game is in `docs/remade-models.md`. To add a model: write or reuse
a builder, add the model's line to the table, and judge the result from every side before any battle picture.
`EIDOS_NO_REMADE=1` leaves every model as the map has it.

## The field's objects

A battle map built from the map's files alone shows everything in its first state: a gym's curtains closed
again, a pushed boulder back in its place. So `sdk/battle_view.c` notes every 3D object the field draws, each
field frame (the game's two object draw calls are wrapped): its model, textures, animation frames, place and
size. The objects as they are when the encounter starts go to the map builder (`bmap_live_set`), which stands
them in the scene as the field drew them and leaves out the same objects from the map's files. It is one
mechanism for every kind of object. A model made for the field's camera alone (Chargestone Cave's floating
stones) is stood where that camera shows it. Texture and material animations of such objects are not played.

One kind is left out: the marks the field draws over a character's head ("!", "?", the note, "...": the four
models of `fldeff_gyoe.c`, `live_character_mark` in `engine/world/map/live.c`). The battle's map shows no
characters, so a mark drawn for one (the rival's "!" in the cutscene before a battle) would hang in the air.

The moment is the one the game's battle task is first seen among the running events (`enc_objects`): the last
time the player saw the field plainly. The objects go on moving for the two seconds of the encounter's effect
(Route 4's trucks drive on, Chargestone Cave's stones bob, the spray on Route 13's rocks plays); the battle
does not show that. It did until 2026-11-21, and in those places every battle built its map twice. The
encounter effect's own model (the shards the screen breaks into, a cave's closing dark; drawn at the map's
origin for the effect's camera) is first drawn after that moment and is not in the map. A battle the task did
not start (the Battle Subway, a link battle) takes the field's last frame's objects.

## When the map is built

The map's work runs on a thread beside the game, and none of it waits on a frame the player sees.

1. **The area's remade models, when the player comes into a zone** (`warm_field`). The zone's map is built once
   and thrown away; its remade models stay in the store on disk. It starts on the zone's first field frame
   (`bw_battle_view_game_frame`, the game's every frame), with no live objects.
2. **The battle's map, when the encounter starts** (`ahead_field`). The game's battle task
   (`EVENT_BATTLE_ProcBattleTask`) fades the music, plays the encounter's effect and closes the field before it
   calls the battle: about two seconds. The job starts when the task is first seen among the running events,
   from the inputs the battle's first frame reads: the task's setup, the player's work, the field's maps, and
   the field's objects of that moment.
3. **At the battle's first frame** the inputs are read again, all but the objects. The job started ahead is
   taken only when every one is still the same (`job_same`); else it is thrown away and the job starts as
   before, with the game standing still for it.
4. **Before the map first shows**, in the blank frames after the encounter's effect, the renderer sends the
   scene to the GPU (`G3dBackdrop.warm`). The job has made the draws' bounds; every level of every picture goes
   in one transfer.

In the 64-bit build the game's threads are fibers that take turns, so a fiber that built a map stopped the game
for as long as it worked. There the map's work runs on the host's job thread (`host/par.c`,
`bw_thread_start_beside`): a real thread at a low priority that runs the module's code on an instance of its
own, as the compositors' workers do. What runs there keeps to what holds between real threads: the heap, the C
library's file list and formatted output (`sdk/wasm_heap.c`), `bw_shared_lock`. Where the host has no such
thread, nothing is built ahead.

`BMAP_PLACE_LOG=1` tells which way each battle's map went. `EIDOS_BMAP_NO_AHEAD=1`, `EIDOS_BMAP_NO_WARM=1` and
`EIDOS_NO_BESIDE=1` turn the three parts off (`docs/test-switches.md`).

## The sea and the far distance

Where water lies on the edge of everything loaded, the scene continues it outward at the same height with the
same texture, far past what a battle camera sees, with its bed. The scene no longer fades into the sky colour
in the distance.

## The shallows

On a beach the map holds the shallow water as a moving picture on a level sheet up to 6 units over the sea, and
the waves as a moving picture that slopes from the sheet's edge up over the sand. The field looks down on them.
A battle's camera looked in under them, and a rock stood in the sea with its water hanging round it.

- **The sheet and the waves** (`engine/world/place/shallows.c`). The sheet comes down to the sea, the waves to
  the sand, and the cliffs' feet with the sheet. They are a floor: who stands there stands on them, with a shadow.
  The sea's own floor goes on under the sheet's outer edge.
- **The rocks** (`engine/world/map/repair/rock_water.c`, `engine/world/remade/rock/`). A rock in the sea
  stands with its water line on the sea and goes on under it, with hand-drawn rows. One where the shallows meet the
  beach stands on the waves or the sand.
- **The water round a rock** (`engine/world/place/rock_foam.c`). The game's own foam at the foot of a cliff
  (`sea_gake02`) goes round the rock instead of the ring its picture had. On a beach it ends where the waves do
  not always reach. A rock keeps its ring when the ground under its middle is not the sea's water (a river's
  is a painted floor), and on the maps that have no such foam.
- **The water of the caves**. Its bed is a solid picture and its surface a moving picture with holes two units over
  it (Wellspring Cave, Victory Road, Giant Chasm, Challenger's Cave). The surface stays where the map has it and is
  a floor too (`cave_film` in `shallows.c`). A picture that moves is never taken for tall grass.

## Pictures that change

The field changes some pictures by a list in the game's files: a placed model's (BTP0, a flag, a rock's water) and
the ground's (area archive a/0/7/0, a river's bank). The battle's map plays them too, 30 steps a second as the
field does (`engine/world/map/pattern.c`, `bd_next` in `engine/platform/plat_g3d.c`).

## Ledges without a side

The DS camera never sees the side of a low step that looks away from it, so the maps leave it out: in Lacunosa
Town the paving ends 2 units under the grass with no face between them. A low battle camera on the paving saw
through that slot to the cliff and the sea far behind. The scene gives each such edge a face straight down to
the lower ground (`engine/world/map/repair/ledge.c`): an edge of the map's own solid level ground
with solid level ground 0.5 to 4 units lower just outside it, no higher ground there, and no wall of the map
or of a model at the edge. The face shows the higher ground's own picture folded down over the edge, in the
edge's colours. A floor picture that lies over the ground (a drain grate, a tall-grass patch) gets no side: the
ground goes on under it. Steps taller than 4 units are left as the map has them. `BMAP_NO_LEDGE_SIDE=1` turns
the rule off (`docs/test-switches.md`).

## The clouds

Outdoor battles have a layer of blocky clouds. A zone counts as outdoors when its header allows Fly
(word 0x1E, bit 13) and its area is an outer one. Each zone has its own cloud picture, made from noise seeded by the zone. The layer
is fixed to the map and drifts by the real clock, so two battles at the same time see the same clouds, each
from its own place. The clouds are lit by the zone's light at the battle's hour.

The battle camera looks a little down, and the sky it sees is mostly the space past the map's edge, under the
level. So the clouds are not geometry over the map: a dome round the battle, which no draw holds
(`BmapScene.sky_*`), is drawn first in both renderers. Each dome pixel finds where its line of sight meets a
layer over the camera, with the layer's horizon bent about 10 degrees under the level, and reads the picture at
that point's place on the map (`bmap_sky_uv`). The clouds fade out toward that horizon, and the map draws over
them.

## The shadows

Outdoors, with `Settings > Display > Shadows` on Soft or Sharp and the
desktop OpenGL renderer, the light is the field's (`sdk/field_sun.c`): the
same sun or moon, strength and edge, held for the whole battle. On
Original, indoors and on the other renderers the game's own shadows stay.

The map's shadows are looked up in depth pictures seen from the light, drawn
again only when the light or the scene is another
(`engine/platform/plat_sun.c`). The Pokemon and trainers have a depth picture
of their own. There is one light, so every shadow is equally dark, in the
field and in a battle, and two that meet get no darker.
`Settings > Display > Shadow intensity` sets how dark: Light, as the maps'
painted shadows, or Dark, as the game's own shadow under a Pokemon (`DARK`,
`sdk/field_sun.c`). A Pokemon's is made as the game makes it: the Pokemon's own picture laid
flat on the ground (`Laid`, `plat_sun.c`). The light turns it by up to 28
degrees, lays it before or behind the feet, and makes it longer when the sun is
low. Sharp keeps the picture's pixels, Soft has an even edge (`sun_laid`,
`plat_gl3d.c`). Only ground close under the feet has it, so there is no second
one on the bottom of the water. The map's painted shadows and the game's shadow
under a Pokemon are not drawn (`engine/world/shadow_names.h`).

A Pokemon or trainer has the light of the ground at its slot, all of it alike:
where that ground is in the shade of a house or a tree, it is darker as a whole.
25 points are asked, half a tile each way (`sun_stood`, `plat_gl3d.c`), and it is
as much darker as the share of them in the shade, so at the edge of a shadow it
is in between.
Only what is lower than `SHADE_HIGH` (`plat_sun.c`) does not count, such as tall
grass and fences. The place is the slot as the camera at rest sees it, for the
whole battle. So no straight edge lies across the flat picture, and neither a
lunge nor a move of the camera switches the shade on and off.

A thrown ball is too small for the squares a soft edge is made of, so its
shadow comes straight from its own picture, with the grain of that picture.
It falls on the map only, not on a Pokemon.

The sun or the moon stands in the sky behind the clouds, on the side the
shadows come from (`sky_disc`, `sdk/battle_view.c`). The battle's cameras see
almost no sky, so its height is pressed into the strip that shows. It goes
with the shadows in rain and snow, and is not there on Original.

## Test switches

These are for tests only and come out before release:
`EIDOS_DEBUG_BMAP_AT`, `EIDOS_DEBUG_SPOT`, `EIDOS_DEBUG_BMAP_K`,
`BMAP_TOPVIEW`. The spot editor's `--shot` and `--script` options are for
its own tests.

Research switches of the map builder, all off unless set (`docs/test-switches.md`): `BMAP_DUMP`,
`BMAP_MODELS_DUMP`, `BMAP_MODEL_LOG`, `BMAP_PLACE_LOG`, `BMAP_FOOT_LOG`, `BMAP_REMADE_DUMP`, `BMAP_CAM_YAW`,
`BMAP_FORCE_FACING`, `BMAP_FREE_ANGLE`, `BMAP_NEAR_OFF`, `BMAP_NEAR`, `BMAP_NEAR_DUMP`, `BMAP_DEBUG_BACK`, `BMAP_FIX_BACKS`, `BMAP_JOIN`, `BMAP_JOIN_MODE`,
`EIDOS_LIVE_LOG`, `EIDOS_NO_CLOUDS` (no cloud layer).

## Sprite sizes

The battle draws its Pokemon and trainers as flat sprites most of the time
(MCSS ortho billboards): a sprite's size is its scale, and the camera never
changes it. The scripts fake a camera that goes back or comes in by
tweening the sprites' size (McssWork shadowScale) along with the camera,
over the same frames: the wild intro takes the foe to 0.5 and sends the
player's Pokemon out at 0.5; the camera views 14 and 19 take the two sides
to 0.65 and 0.725. Those are chosen sizes, not distances (the foe's would
be 0.62 for the intro, the player's 0.42), so against the map, which is
real 3D, the Pokemon grow and shrink as the camera moves. Some move
animations switch to true 3D sprites, where the size does follow the
distance.

`sdk/battle_view.c` wraps `MCSS_Draw` and draws each flat Pokemon at the
size its distance gives. A Pokemon has one size in the room
(`bmap_mon_size`): its depth before the game's command camera, where the
game's sizes are 1 and where the battle waits for the player. Every frame
it is drawn at that size over its depth before the camera drawn with
(the foe's position taken back to the game's own for the first), so the
intro, the send-out, the command camera and its idle moves all show it at
the size its distance gives: it never grows or shrinks against the map, and
the two sides change together when the camera moves. (Mixing a second size
in toward the intro, the scripts' 0.5, made the player's Pokemon shrink
while the foe grew as a place's zoomed intro camera pulled back to the
command camera.) The scripts' fake is taken out: the sprite's size over its
size at rest (`BmapRest`, `bmap_rest_sprite`). The size at rest follows the
size while the game's camera moves and for a few frames after (a tween's
last step comes late); with the camera still, a change is the script's own
(a withdraw, a faint, the send-out's pop) and shows. A sprite that comes
from nothing grows toward the size the scripts give at that camera: 1 at
the command camera, 0.5 all the way back (learnt from the scripts while
they run). The spot editor's preview runs the same steps on the
simulator's frames. The scales are put back after.

## Sprite order

The game draws its sprites flat and gives each the depth of its own place
through the camera drawn with that frame, along the camera's line of sight
(`MCSS_Draw`), so the nearer one is the one with the smaller depth, and the
order follows every move of the camera, the idle ones too. The spot editor
sorts its sprites the same way every frame (`bmap_view_depth`), not by the
distance from the eye, which put a sprite beside another in front of it
when the camera stood off to one side.

## In front of the Pokemon

The game draws its sprites without the map's depth, so a second pass draws
again the parts of the map that stand between the camera and a Pokemon,
over that Pokemon's sprite box (`plat_gl3d.c`, the front pass). A part
that lies behind a nearer Pokemon is not drawn again over it, and the
see-through parts (water) are drawn again with the rest, so the ground under
them does not show without them.

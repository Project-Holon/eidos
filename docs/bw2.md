# Black 2 and White 2

Black 2 and White 2 are played by the same program as Black and White, on the PC and on the phones and consoles whose
packages hold their part. The window shows one wide picture with the interface, or both DS screens if the setting Screen
layout, `--layout` or `--two-screens` says so. The flag on the title menu (VERSION) changes between the four games.

## One program, two modules

The two pairs of games have the same functions at other addresses and structures of other sizes, so each pair has its own
game module: `eidos_boot.wasm` is Black and White, `eidos_bw2.wasm` is Black 2 and White 2. `host/` holds both, and one
of them runs at a time (`host/main.c` and `host/module.c`, "The modules").

A change from one pair to the other goes like this. The running module closes the game, asks the
host for the next game (`bw_host_game_next`) and ends. The host lets go of its threads, sockets, files, sound streams,
textures and memory. The window stays with its last picture. The other module starts on memory of its own, asks
`bw_host_game_given` which game it is and goes to the title menu. `engine/boot/pairs.c` is the modules' side of this.
A start with a ROM, a data folder or a last played game of the other pair takes the same way before anything else runs.

`tools/build64.py` builds the program. `--epigonoi-root` is a checkout of [epigonoi](https://github.com/Project-Holon/epigonoi),
the source of these two games. `cmake/epigonoi_pin.cmake` names the commit a release takes, as `cmake/aletheia_pin.cmake`
does for Black and White. Epigonoi's source has no addresses in it: its `tools/porttree.py` writes the tree this build
reads (`BUILD/epigonoi`) from the source and the tables in the checkout, without a ROM and without the DS compiler.

    python tools/build64.py --build-dir build64 --aletheia-root <aletheia> --data-root <Black's extract>/data \
          --epigonoi-root <epigonoi> --bw2-data-root <Black 2's extract>/data

Without `--epigonoi-root` the program plays Black and White alone, and the flag offers those two.

A 32-bit Windows build of this pair alone is quicker to make and is good for tests. It has no other game to change to:

    python <epigonoi>/tools/porttree.py <tree>
    cmake -G Ninja -S . -B build-bw2 -DEIDOS_GAME=bw2 \
          -DCMAKE_TOOLCHAIN_FILE=cmake/ilp32-toolchain.cmake \
          -DALETHEIA_ROOT=<tree> \
          -DEIDOS_BLACK_ROOT=<Black's source tree> \
          -DBW_DATA_ROOT=<extract>/data
    eidos_bw2 --save-dir DIR --frames 1200 --shot-every 300 --shot-dir DIR
    eidos_bw2 --save-dir DIR --window on
    eidos_bw2 --save-dir DIR --window on --layout vertical

## White 2

One module plays both, as with Black and White. It is built with Black 2's layout. White 2's ARM9 and overlays are laid out
as Black 2's when they are read (`sdk/langmap.c`), the way the other languages are, by epigonoi's `layout/langmap/white2*.tsv`.
Where the two games' code differs, 19 places in all, epigonoi's source asks which game runs. C of this folder asks
`BW2_WHITE2` (`games/bw2/addrs.h`).

## The parts

| file | what it is |
|---|---|
| `games/bw2/build.cmake` | the whole build; `CMakeLists.txt` includes it and stops |
| `games/bw2/tables.py` | the values of the tools' hand-kept tables (`tools/games.py`) |
| `games/bw2/port_sources.txt` | the files of `sdk/` this game takes |
| `games/bw2/port_addrs.txt` | addresses no name joins, one reason per row |
| `games/bw2/port.c` | the port's answers that differ: reset, languages, mods, limits, wireless |
| `games/bw2/asm.c` | C for functions the tree has only as assembly |
| `games/bw2/boot.c` | the program: frames, input script, pictures |
| `games/bw2/start.c` | a player's start: data, profile, saves |
| `games/bw2/title_menu.c` | the title menu's VERSION flag and the change of the game |
| `games/bw2/cartridge_check.c` | the answer to the game's cartridge check, see below |
| `games/bw2/live.c`, `live_field.c` | `--live FILE`: a test played step by step, and walking on the map |
| `games/bw2/window.c` | `--window on`: the platform layer and Black's picture path |
| `games/bw2/window_off.c` | the answers of the parts the window code asks for and this build has not |
| `games/bw2/ui/*.tsv`, `ui/sets/` | how the interface's pages read this game, see below |
| `games/bw2/ui/unbound.c` | the answers of the interface's parts that are not bound yet |
| `games/bw2/themes/` | the themes of this game |
| `games/bw2/readlog.c` | `--read-log`: which unproven pointer words the game reads |

`tools/portcopy.py` makes the copies of `sdk/` that are compiled. The port's C
names places in Black's program, in names and in numbers. The tool joins each
one to the other game through the name both trees give it. An address nothing
joins stops the configure.

An overlay's object that its C uses by value is a copy of the port's
(`tools/ovlink.py`). The copy ends at the next named address. The game tree's
`layout/object_sizes.tsv` lists the objects that are longer than that.

The 32-bit program has to end below the DS's memory at 0x02000000, the build
says how much is left. Large working memory that only a tool or a test uses is
therefore taken when it is first used, not kept as a static array
(`live_field.c`, 1.8 MB).

The game's own C is used wherever a 32-bit host can run it. Black's stand-ins
for its heap, arena, scheduler and graphics state are left out.

## The cartridge check

Black 2 asks its protection library whether the cartridge is genuine. The port
has no cartridge: the game was read from the player's own ROM file before. So
the library's five entries answer as a genuine cartridge does, all in
`games/bw2/cartridge_check.c`, as `stubs/ov/ov230_sealed_calls.c` does for
Black. The game's code that asks is unchanged. The log says it once.

| who asks | what a changed copy gets |
|---|---|
| `arm9/gamesystem.c`, start of the game | extra random numbers each frame, once more per Badge |
| `ov012/event_battle.c`, after a battle | extra random numbers each frame |
| `ov035/event_mapchange.c`, each map change | 8 KB of memory lost, the game ends after some 10 to 25 maps |
| `ov165/pokelist.c`, the party screen closes | the game hangs |

Before each call the game also checks the first 37 machine words of the
library's function. The functions here begin with words that pass it. They are
written for 32-bit x86, another processor needs its own.
`EIDOS_BW2_CARTRIDGE_CHECK=changed` gives the other answer, for tests.

## The one-screen interface

`engine/ui` is written against Black: its functions, struct offsets, overlay
numbers, text banks and archives. `tools/uibind.py` writes a copy of each listed
file with this game's own in their place. The tables it reads are described at
its top. Offsets are asked of the game's source with the compiler, and a number
nothing translates stops the configure, so a copy never reads Black's place.

- `ui/*.tsv` holds the field, the speech, the menu and the settings. A group of
  pages has its own folder in `ui/sets/` (`party`, `bag`, `shop`, `map`, `card`, ...).
- `own.tsv` names a function this game has its own of. The shared file keeps
  Black's, the set's C file has the other, both with the same declaration.
- A page that needs a Black 2 rule in C has it in `games/bw2/ui/`, one file per
  group. The shared pages do not ask which game runs.
- A page that is not listed in a `pages.txt` stays usable: the DS's lower screen
  is shown for it.
- A theme draws a page from the page's model (`engine/ui/pages/*.h`). The model
  names nothing of either game. `docs/ui-themes.md` says how.

### The settings

With one screen OPTIONS opens eidos' own settings, as in Black
(`games/bw2/settings_proc.c`). The first five rows are the game's own and are
kept in its save. With two screens OPTIONS is the game's page.

Rows that would do nothing here are left out:

| row | what it needs to work here |
|---|---|
| Renderer | the second renderer (`engine/platform/plat_sdlgpu.c`) in this program's build |
| the Multiplayer screen's own saves (`games/game<k>.sav`) and a built-in preview save in the style chooser | multiplayer (`sdk/save_games.c`) and a Black 2 save packed as `sdk/preview_save.c` has Black's |
| the Network tab (title menu) | multiplayer (`games/bw2/nomods.c`) |
| rules on two events ("The mods' events", below), native mod libraries | the parts that run them; until then a mod that has one is not loaded, and the Mods tab says why (`sdk/mod_check.c`) |

The Accessibility tab is there: menus, messages and battles are read aloud, and
so is walking: the map list, the directions and the auto-walk, with the Gyms'
machines, the way to each Leader and the places where the story goes on
(`games/bw2/access.cmake`, `ui/sets/access/`).

With one screen the end of the story is Black's (`engine/ui/menus/ending.c`):
the Hall of Fame's first show, the save and The End. The page with the Challenge
Key and the staff roll are this game's own (`ui/sets/menus/ending_own.c`). The
roll is one column for both screens: its text runs up behind the DS's hinge too,
and the pictures stand where the game puts them.

The 3D scenes of the story (overlay 293, 26 of them) fill the picture. A scene
the DS shows over both its screens (6 to 9, 13, 16 to 22) is one picture with
the camera's whole view. Where a wide picture would look past the end of a
model, `world/film_wide.c` makes the model wider before the scene reads it: the
table `film_wide.inc` says which shape goes on and how, `film_parts.inc` has
the parts of our own, `film_hidden.inc` what a wide picture must not see. The
Royal Unova's cruise (1) has a map on the lower screen: here it is a small map
in the upper right corner (`ui/sets/menus/cruise.c`).

A finished Pokestar Studios film is watched in its cinema
(`ui/sets/battle/watch.c`): the film over the whole width, the seats with the
audience along the bottom edge and the film's lines between them. Its close-ups
(`pokewood_cutin.c`, 185 scripts) stand at the edges of the wide picture. While
a film is made (`ui/sets/battle/reel.c`), the strip of its turns, the band with
the scene's number and the names and colours of the commands are the film's, and
the clapperboard that ends a scene is as wide as the picture
(`world/film_clap.c`). The lines to choose from are a list beside the message, and
SCENARIO opens the film's plot and mission, its script and its costars
(`ui/sets/battle/studio.c`). The World
Tournament's cup and kind of battle are a banner along the bottom edge, and its
table of the rounds is a page of the wide picture (`ui/tournament.c`).

### What mods add

A mod's files, settings, species, forms, items and moves work as in Black. The
games number them apart (`games/bw2/game_numbers.h`, `docs/mods.md`), and one
thing is kept elsewhere: the Bag pocket of an item is a table in the program
with a row for each of the game's items. `games/bw2/items.c` reads it from the
item's record, where Black has it and where both versions of this game hold the
same value.

Three things differ from Black for the player or the mod's maker:

- The Bag has room for 8 added TMs, the free places of this game's TM pocket.
  Black's larger pocket (`sdk/tm_pocket.c`) is not taken: this Bag's lists are
  made for the pocket as it is. The game says that the Bag is full.
- An added item cannot be put into the Free Space. The save has one mark for
  each of the game's own items there, and none after them
  (`games/bw2/items.c`, `ov/patch_ov142_itemmenu_free_space.c`).
- The cry of a species past the game's last one plays at Bulbasaur's volume:
  the game reads the volume of a species from a table and takes the first row
  for a number it does not know.

### The mods' events

The events of `docs/mod-events.md` and the rules on them work as in Black. The
functions they hang on are Black's (`mod/declared_set.txt`), and the build
finds the same function of this game for each (`tools/declport.py`, which
stops the build when it finds none; `games/bw2/declared_without.tsv` names the
one that has no counterpart). The files that fire the events are Black's with
this game's names, addresses and structures (`tools/uibind.py`,
`games/bw2/ui/sets/events/` and `modcore/`).

Rules on two events are refused, because the part of the program that fires
them is not in these games yet: `battle.link` and `trade.link`. A mod with such a rule is not loaded (`docs/mods.md`), and
`--check-mod` names the rule.

What differs:

- In Easy and Challenge Mode the original games change the level of a trainer's
  Pokémon but not its stats. Here the stats and the experience follow the level
  (`games/bw2/difficulty.c`).
- `mon.exp` counts the level difference of the difficulty (Easy Mode,
  Challenge Mode), as this game does.
- An item or money that comes from a place Black does not have is reported as
  coming from somewhere else (`other`).
- The saved script variables (`work` in a rule) go from 0x4000 to 0x41AE.
  A number means another thing than in Black, so a rule that names one needs
  its own file under `games/bw2/`. The same goes for zones, trainers, flags
  and maps.

### The mods' code

A mod's `.wasm` runs as in Black (`docs/mod-code-wasm.md`). One file can serve
all four games: `game_code` says which one is running. A file under
`games/bw2/` is taken first.

Everything it can call runs here: hooks, the web, multiplayer sessions, worlds,
Archipelago, `on_command` and `publish`. One thing is refused, by `--check-mod`
and the loader: `rd8` to `wr32`, `read` and `write` (the game's memory by
address), unless the file stands in `games/bw2/` or the mod is for Black 2 and
White 2 alone. Black's addresses and structures mean something else here. The
addresses are Black 2's, in White 2 as well ("White 2", above). A
hook that reads what a pointer argument points at falls under this too: check
the structure in this game, then put the file (it can be the same one) in
`games/bw2/`.

Hooks on functions (`override`, `original`) run. A mod names the function by
Black's row of `hooks.json`, and `mod/hook_names.tsv` says where it is in Black
2's layout, which White 2 has here too: 288 of the 309. `tools/hooknames.py`
writes that table from Black's and Black 2's source trees,
`sdk/mod_hook_names.c` reads it in the program, and `tools/declport.py` stops
the build when the table and the tree disagree. The other 21 are refused, each
with its reason in the log and its name in the Mods tab: 13 do not exist here,
and 8 take other arguments. What a pointer argument points at can have another
layout than in Black, as with any memory.

A native library (`.dll`, `.so`) is refused too.

The script commands have other numbers and operands than Black's, and there are
755 of the field's (`script_widths.h`, read from the game's C). A mod's own
commands are 2000 (call) and 2001 (is it there) in a script of these games, not
1000 and 1001: here the game has a second table of commands of its own from
1000 on. Handlers for the commands of that table are not taken.

### The title menu

With one screen Unova Link is a page of the style (`ui/sets/menus/unova_link.c`).
Its Memory Link needs DS Download Play, which does not exist here: the search
ends after ten seconds and the game says that it is unable to connect. The same
page shows the C-Gear's Pass Powers, the Entree's list of Funfest Missions and a
mission while it runs and at its end (`ui/sets/menus/gear_apps.c`). The easy chat
is the page of both games (`engine/ui/recipe_words.c`).

With one screen the title's scene goes on behind the menu
(`ov/patch_ov162_startmenu.c`). The game frees it before the menu, so the menu
makes its own of the game's parts. The game's memory has no room for them beside
the menu, so their heap (1152 KB) is the port's own memory. The row NINTENDO
WFC SETTINGS is SETTINGS there. MIC TEST is left out, the port has no
microphone, and there is no MULTIPLAYER row yet.

START leads from the title into the menu, and B back, without a black picture
(`engine/ui/title/way.h`, the stages are in `games/bw2/ui/sets/title/title.c`).
The title keeps its close-up with the cry. Its last picture then stands until the
menu's scene has taken over the camera and the models, the camera goes back to
the whole view, and the theme brings its page in by `UiTitlePage.come`. A key
pressed meanwhile is kept for the menu. A theme without a page for the menu, and
the two DS screens, keep the game's own fade. A theme draws its own PRESS START
in the slot `title_start` of `UiThemePages`: `UiTitleStart` says when it lights
up and how far it has left after the key.

The ability's plate in battle slides in as in Black, but these themes do not
draw its flash.

Several saves work as in Black: CONTINUE shows one, LEFT and RIGHT (UP and DOWN
in Achroma) change it, NEW GAME takes a free slot. The new game's file and its
place in `slot.txt` are written with its first save. The SAVES window imports
and exports a save, and a theme draws it from `UiSavesPage`
(`engine/ui/pages/title.h`). Its messages about a refused file are in English
in every language. Where things lie in a save file is in
`games/bw2/save_layout.h`, named by `EIDOS_GAME_SAVE_H`.

### The first start

A start without `--save-dir` or a test's options is a player's
(`games/bw2/start.c`). The program has no data folder built in: `--data-root`,
then `BW_DATA_ROOT`, then the folder made from the player's ROM. With none there
the setup window (`engine/platform/wizard.c`) asks for the ROM of any of the four
games, and `--no-window --rom FILE` does the same without a window. The reading is
`install/`: `install/family.c` is the table of the two pairs of games (codes,
names, known dumps, the languages eidos plays). All fourteen known dumps of
Black 2 and White 2 are recognised. They play in English, French, German, Italian
and Spanish. The Japanese and Korean cartridges are refused by name.

The program is built with the English layout. `sdk/langmap.c` lays the ARM9 and
the overlays of another cartridge out as the English ones, by the address maps
of the game's source tree (`layout/langmap/`, written by epigonoi's
`tools/langmap.py`; `tools/langmap_c.py` makes the table). `EIDOS_BW2_MAPS`
names another tree with the maps.

The data lies in `bw2/` in the eidos folder, beside Black's and never mixed with
it. Saves are in `profiles/Black 2` and `profiles/White 2` in the user folder, or
where `--profile-dir` says. The settings are one set for all four games.

The new game's pages are drawn for the DS's frame. In a style with pages of its
own for them, the ground behind the professor, the player and the rival goes on
to the window's edges with its pattern (`beside` in `plat_gl.c`'s world shader
and in `shaders/world.hlsl`), under the widened 3D: the frames of the boy or girl
question and the two figures are 3D models and slide on past the DS's edge.

### The pages that still show both screens

Every program the game can start was compared with the pages of this build
(31 December 2026). The ones below have no page yet, so one-screen mode shows
both DS screens there. None may stay that way in 0.3.1. The number is the
overlay, the group is the part of the work that does it.

| Page | Overlay | How a player gets there | Group | State |
|---|---|---|---|---|
| Vs. Recorder | 272 | the Key Item | films | open |
| Records of the trains over the internet | 140 | Battle Subway | films | open |
| Downloads of the World Tournament | 326, 327 | Driftveil, World Tournament | films | open |
| Photo of the musical | 209 | Musical Theater | films | open |
| Easy chat words | 185 | Trainer Card and every place that asks for a sentence | heroes | open |
| Unova Link | 332 | title menu, and the keys after the end of the game | heroes | open |
| Pass Powers | 328 | C-Gear, Entralink | heroes | open |
| Choice of a Funfest Mission | 309 | C-Gear, Entralink | heroes | open |
| Details of a mission | 308 | Tag Log | heroes | open |
| Questions and results | 310 | Passerby survey | questions | open |
| Choice of the country | 311 | the globe | questions | open |
| The other player's data | 143 | Entralink | questions | open |
| Trade, drawing, Spin Trade, another player's Trainer Card | 194, 070, 216, 186 | Union Room | online | open |
| Battle and Feeling Check over infrared | 174, 175 | C-Gear, infrared | online | open |
| Xtransceiver with friends | 257, 259 | C-Gear | online | open |
| GTS, GeoNet, random matches | 204, 191, 290 | Pokémon Center, upper floor | online | open |
| Mystery Gift, downloads to another DS, save check | 197, 181, 190 | title menu, online places | online | open |

### The flight over Aspertia City

The flight after the new game's questions is a 3D demo (demo 5 of overlay 293)
with its own models in `a/1/5/8`, which end just past the DS's view. With one
screen `games/bw2/world/flight_wide.c` replaces the town, the land north of it
and the haze with wider ones before the demo reads them. They are made on the
player's machine from the game's own pieces, by the recipes that
`tools/map_edge_recipes_bw2.py --flight` writes into `flight_wide.inc` (a recipe
that begins with `P` patches a model with its own textures, `sdk/map_blocks.c`).
The other demos of that player are not widened.

### The edges of the maps

What a wide window shows past the DS's view is made in
`tools/map_edge_recipes_bw2.py` (`--c` writes `ui/own/map_edges_recipes.inc`). A
place behind a town's gate has the town's own textures, which the route does not
load: its ground would be white. Such a recipe is bound to the route's zone
(`behind_gate`) and is not drawn inside the town. There are three: Route 2 beside
Accumula Town, Route 3 beside Nacrene City and Route 20 beside Virbank City.

### The styles

`games/bw2/themes/styles.h` lists the styles this game offers: Achroma, Horos
and Helix, and none of Black's. The chosen one is kept as `ui_theme_bw2`, beside
Black's `ui_theme`, so the four games share one set of settings. A name this game
does not offer stands for the first style and stays in the file until the player
chooses another. A program older than this key drops its line when it writes the
settings.

The chooser (`engine/ui/title/style.c`) shows five pages of every style on its
card, one after another and the same one on every card: the title menu, the X
menu, a wild battle, the Bag and the Pokémon list
(`engine/ui/title/style_cards.c`). They are the styles' own pages, drawn from
made-up play (`k_sample` in `games/bw2/ui/sets/title/title.c`: the start of the
story, on Route 19) with the words, pictures and the map of the player's own
data. Behind the small title menu stands the live scene, taken from the window's
own picture (`EidosUiView.inset`); behind the X menu and the battle stand two
stills of the place, made once on the thread that builds maps ahead
(`engine/world/card.c`). A page is made in pieces, one a frame. Everything is
freed when the chooser closes and nothing is written to disk. A program without
such a thread leaves the X menu and the battle out.
`EIDOS_TITLE_DEBUG=1` logs the time of each piece and the memory held.

### The battle on the real map

`sdk/battle_view.c` and the map builder (`engine/world`) are bound to this game
as the interface's pages are, by the set `games/bw2/ui/sets/backdrop`: its
archives, structs, overlays and the few lines that differ. `docs/battle-map.md`
tells how the builder works.

- The battle spots are `games/bw2/world/battle_spots.tsv`, made by
  `games/bw2/world/battle_spots.py` from the game's files. Nobody has placed one
  by hand, so every battle is placed by the search. The script does not read a
  story scene's walk: such a fight starts where its character stands, or at the
  way in.
- `spots FILE` (a step of `--live`) builds and places every row and measures the
  picture (`games/bw2/world/sweep.c`).
- A Pokestar Studios film keeps the studio's stage.

The light on the battle's sprites (`docs/sprite-shading.md`) is Black's too. Its
recipes are by the picture: a Pokémon whose picture is Black's gets its recipe, a
redrawn one in the same colours the plain rule, and any other keeps the game's
drawing. So do all trainers, whose pictures are new in this game. The sheets are
kept in `remade_bw2/` beside the settings.

What Black has and this game does not yet (`sets/backdrop/backdrop.c`): remade
models, the gyms' devices as the files have them, N's
close-up, the clouds under the League, the blocks of Black City and White Forest.

Each version's own places (Opelucid City, Black City or White Forest) come from the
field's own map, so they are right in both. The area is read from the zone's
header, not from `ZONEDATA_GetAreaId`, so two swaps of the game are missing: the
areas 266 and 270 that Opelucid City takes in both games while a flag of the story
is set (`EVENT_MAPCHANGE`, map replacement 0), and in White 2 area 250 for zone 157.

## Stand-ins

Parts that give a fixed answer instead of doing the work:

| where | what |
|---|---|
| `games/bw2/cartridge_check.c` | the cartridge check, above |
| `games/bw2/ov/ov165_sealed_init.c`, `ov337_sealed_init.c` | opening the library's encrypted code: nothing to open |
| `games/bw2/window_off.c` | the native renderer: off |
| `games/bw2/nomods.c` | what the mods' events ask and this program does not have yet: co-op sessions, link trades and battles, and the repairs of old faults in Black's saves |
| `bw_starter_caption` in `games/bw2/ui/recipes.c` | the line of a first Pokemon is the game's own: it does not name a type that a mod changed |
| `games/bw2/ui/unbound.c` | the interface's parts that are not bound: the look of other players |
| `games/bw2/port.c`, wireless | the game is told that wireless is off, so the C-Gear stays off; `EIDOS_DEBUG_WIRELESS=1` says on, to see its pages |

Screens the wide window shows as the two DS screens, because the interface has no page for them yet: a name entry that
offers the game's three ready-made names, the details of a mission in the Tag Log, and every page a style has no
drawing for (`UiThemePages`, an empty slot).

### Black's patches that are not in this game

`games/bw2/ov/black.tsv` lists the overlay patches of Black that Black 2 takes. The build names each function it leaves out
of one. The rest of `stubs/ov` is not taken at all:

| patches | what is missing without them | what they need here |
|---|---|---|
| `ov021_event_fieldmap_control` | the setting Map transitions | the exits' effect numbers of this game's `event_fieldmap_control.c` |
| `ov021_field_ground_anime` | the shorter walk through a door with the setting Map transitions | the arrival (`FIELD_GROUND_ANIME_MainA`) is written another way in this game |
| `ov021_event_trainer_eye`, `field_encount`, `field_encount_ability` | a Double trainer who stands alone, a mod's ability of the first Pokemon and an added item on a wild one | done in another way (`ov/patch_ov036_event_trainer_eye.c`, `patch_ov036_field_encount.c`) |
| `ov021_scrcmd_proc_fld` | a mod's shops | done in another way (`ov/patch_ov036_scrcmd_proc_fld_shops.c`) |
| `ov010_scrcmd_proc_gift` | the ability of an added form that a script gives | nothing: this game gives a Pokemon the ability of its form (`POKE_TOOL_ChangeForm`) |
| `ov010_script_sys` | the scenes changed for wide screens (`sdk/scene_walks.c`) | the same work for this game's scenes |
| `ov070_itemmenu`, `ov094_btlv_input`, `ov131_*`, `ov170_box2_seq`, `ov173_*`, `ov198_*`, `ov206_*` to `ov212_*` | the pictures of types a mod adds | each function compared with this game's (`tools/patchport.py`) |
| `ov091_*egg` | the repair of eggs of an old fault in Black's saves | nothing: the eggs never came to be here |
| `ov111_viewer_main`, `ov133_dup_fitting`, `ov180_*`, `ov204_intro_cmd` | small corrections of single screens in the wide window | not looked at in this game yet |
| `ov119_*`, `ov019_*`, `ov121_*`, `ov009_net_devwifi` | trades and gifts over the internet | multiplayer |
| `ov088_*` | the title menu | done in another way (`ov/patch_ov162_startmenu.c`) |

### Patches of this game's own C

`games/bw2/ov/patch_ov255_box2_ui.c`: the dots round the slots picked in the PC
boxes. The game divides by the length of a frame that is still empty. The DS
goes on with the remainder 0, a PC stops there.

## Shared files that look at the game

| file | the check | why |
|---|---|---|
| `CMakeLists.txt` | one early `include` | the two modules share no target list |
| `tools/closure.py` | `VENEERS` | addresses of linker veneers |
| `tools/bootlink.py`, `tools/ovlink.py`, `tools/armdata.py` | `DECLARED_SET` | the functions a mod may hook |
| `tools/armdata.py` | `UNLISTED_DATA_POINTERS`, `OVERLAY_POINTER_TABLES` | pointer words the metadata leaves out |
| `tools/overlay_table.py` | `KNOWN_SINIT` | static initialisers of overlays with no C |
| `tools/dsaddr.py` | `WIDTH_PATCHES` | patches of Black's text for 8-byte pointers |

Each is one call of `games.table(name, black)`. `cmake/overlays.cmake`,
`cmake/armdata.cmake` and `cmake/dsaddr.cmake` are used as they are: the
paths that differ are given through variables they already read.

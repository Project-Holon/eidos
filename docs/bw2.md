# Black 2 and White 2

`EIDOS_GAME=bw2` builds a second program, `eidos_bw2`, from another game tree.
It is a test build: 32-bit Windows, USA Black 2 or White 2, no mods. The window shows both
DS screens, or with `--layout one` one wide picture with the interface. Without the option nothing in Black's build changes.

    cmake -G Ninja -S . -B build-bw2 -DEIDOS_GAME=bw2 \
          -DCMAKE_TOOLCHAIN_FILE=cmake/ilp32-toolchain.cmake \
          -DALETHEIA_ROOT=<the game's source tree> \
          -DEIDOS_BLACK_ROOT=<Black's source tree> \
          -DBW_DATA_ROOT=<extract>/data
    eidos_bw2 --save-dir DIR --frames 1200 --shot-every 300 --shot-dir DIR
    eidos_bw2 --save-dir DIR --window on
    eidos_bw2 --save-dir DIR --window on --layout one

## White 2

`-DEIDOS_BW2_VERSION=white2` builds White 2 from White 2's source tree and data
(`ALETHEIA_ROOT` and `BW_DATA_ROOT` are then White 2's). It has the same
functions as Black 2, most of them 44 or 64 bytes further on. What the port
keeps by address has a value for each:

| where | what |
|---|---|
| `games/bw2/addrs.h` | the game's words that this folder's C reads |
| `games/bw2/port_addrs_white2.txt` | `port_addrs.txt` for White 2 |
| `games/bw2/ov_white2/` | the answers for the protection library, at White 2's addresses |
| `games/bw2/tables.py` | the two pointer tables and overlay 165's initialisers |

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
| Shadows, Shadow intensity | the field's shadow pass (`sdk/field_sun.c`) and its two patches of the field's drawing, with this game's lights and map objects |
| Frame rate | the pictures between two steps of the game (`games/bw2/norate.c` answers for them): the main loop's refresh plan and the patches that log what moves |
| Battle backdrop, Battle platforms, Weather haze | the real map in battle (`sdk/battle_view.c`): this game's battle backgrounds and camera, and a spot for each zone, since the spots are Black's |
| Renderer | the second renderer (`engine/platform/plat_sdlgpu.c`) in this program's build |
| the Accessibility tab | the speech library (`engine/access`), bound to this game's pages |
| the Mods and Network tabs (title menu) | the mod layer (`games/bw2/nomods.c`) and multiplayer |

### The title menu

With one screen the title's scene goes on behind the menu
(`ov/patch_ov162_startmenu.c`). The game frees it before the menu, so the menu
makes its own of the game's parts. The game's memory has no room for them beside
the menu, so their heap (1152 KB) is the port's own memory. The row NINTENDO
WFC SETTINGS is SETTINGS there. MIC TEST is left out, the port has no
microphone, and there is no MULTIPLAYER row yet.

## Stand-ins

Parts that give a fixed answer instead of doing the work:

| where | what |
|---|---|
| `games/bw2/cartridge_check.c` | the cartridge check, above |
| `games/bw2/ov/ov165_sealed_init.c`, `ov337_sealed_init.c` | opening the library's encrypted code: nothing to open |
| `games/bw2/window_off.c` | mods, the battle's real map and the native renderer: off |
| `games/bw2/ui/unbound.c` | the interface's parts that are not bound: the look of other players, added types and moves |

Screens the wide window shows as the two DS screens, because the interface has no page for them yet: the Pokedex's
diplomas, a name entry that offers the game's three ready-made names, and under every style but Achroma the
Pokedex's Habitat List (`ui/sets/dex/habitat.c` fills its page, the slot `habitat` of `UiThemePages` draws it).

## Shared files that look at the game

| file | the check | why |
|---|---|---|
| `CMakeLists.txt` | one early `include` | the two builds share no target list |
| `tools/closure.py` | `VENEERS` | addresses of linker veneers |
| `tools/bootlink.py`, `tools/ovlink.py`, `tools/armdata.py` | `DECLARED_SET` | the functions a mod may hook |
| `tools/armdata.py` | `UNLISTED_DATA_POINTERS`, `OVERLAY_POINTER_TABLES` | pointer words the metadata leaves out |
| `tools/overlay_table.py` | `KNOWN_SINIT` | static initialisers of overlays with no C |
| `tools/dsaddr.py` | `WIDTH_PATCHES` | patches of Black's text for 8-byte pointers |

Each is one call of `games.table(name, black)`. `cmake/overlays.cmake`,
`cmake/armdata.cmake` and `cmake/dsaddr.cmake` are used as they are: the
paths that differ are given through variables they already read.

# Black 2 and White 2

`EIDOS_GAME=bw2` builds a second program, `eidos_bw2`, from another game tree.
It is a test build: 32-bit Windows, USA Black 2, both DS screens in a window, no
mods, no one-screen interface. Without the option nothing in Black's build changes.

    cmake -G Ninja -S . -B build-bw2 -DEIDOS_GAME=bw2 \
          -DCMAKE_TOOLCHAIN_FILE=cmake/ilp32-toolchain.cmake \
          -DALETHEIA_ROOT=<the game's source tree> \
          -DEIDOS_BLACK_ROOT=<Black's source tree> \
          -DBW_DATA_ROOT=<extract>/data
    eidos_bw2 --save-dir DIR --frames 1200 --shot-every 300 --shot-dir DIR
    eidos_bw2 --save-dir DIR --window on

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
| `games/bw2/window.c` | `--window on`: the platform layer and Black's picture path |
| `games/bw2/window_off.c` | the answers of the parts the window code asks for and this build has not |
| `games/bw2/readlog.c` | `--read-log`: which unproven pointer words the game reads |

`tools/portcopy.py` makes the copies of `sdk/` that are compiled. The port's C
names places in Black's program, in names and in numbers. The tool joins each
one to the other game through the name both trees give it. An address nothing
joins stops the configure.

The game's own C is used wherever a 32-bit host can run it. Black's stand-ins
for its heap, arena, scheduler and graphics state are left out.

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

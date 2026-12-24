# How eidos is built

This page is the map. Each part has a page of its own, linked where it is
named here; [README.md](README.md) lists them all.

## What eidos is

eidos runs Pokemon Black and White natively. It compiles the game's own C,
from the aletheia decompilation, for the player's machine, and stands in for
the hardware and the Nintendo libraries that C expects. There is no emulator
and no rewrite of the game: the script engine, the battles, the menus and the
saves are the game's code. What eidos adds is the port round it (window,
sound, input, files) and features over it (the one-screen interface, battles
on the real map, mods, multiplayer).

- **aletheia** is the decompilation. Its C compiles back to the cartridge's
  exact bytes. eidos never edits it: a fault found there is fixed there.
- **eidos** builds `src/game` from an aletheia checkout (`ALETHEIA_ROOT`) at
  the revision [aletheia-pin.md](aletheia-pin.md) names.
- **The player's ROM** gives every asset. The first run extracts it
  ([installer.md](installer.md)). Neither the repository nor a release holds
  game data.

## The layers

```
 the game          aletheia src/game: the ARM9 program and its overlays
                   + stubs/ (the functions eidos replaces)
 ----------------  ---------------------------------------------------------
 sdk/              what the game calls: files, threads, heap, interrupts,
                   the ARM7 and its devices, the DS address space
                   + what eidos adds in the game: mods, saves, multiplayer
 engine/g2d g3d    the DS's 2D and 3D engines and its sound, in plain C
 engine/audio      (the reference every GPU path is compared with)
 engine/world      the real map behind a battle
 engine/ui         the one-screen interface
 engine/access     speech and navigation for players who cannot see the screen
 engine/boot       the program: start, the frame, the pictures, the end
 engine/platform   SDL3: window, GPU, sound device, keys, pads, touch,
                   settings
 ----------------  ---------------------------------------------------------
 host/             64-bit systems only: the program round the wasm module
```

The game writes its graphics to the same addresses it does on a DS:
registers, video memory, object memory, all kept by `sdk/dsmem.c`. After the
game's frame, `engine/g2d` and `engine/g3d` (or their GPU versions) read that
memory and make the picture. So the game's drawing code needs no changes, and
a feature can read what the game put there.

## One frame

The game's main thread waits for the vertical blank, as on the console. When
every game thread waits, the idle thread calls `boot_frame`
(`engine/boot/frame.c`), which does the host's part of the frame in order:

1. a restart, a version switch or a loaded save that was asked for;
2. the test switches (`engine/boot/scripted.c`);
3. the input of this frame, written where the DS's hardware has it
   ([controls.md](controls.md));
4. the game's frame (`engine/frame/frame.c`): the vertical blank is raised,
   its handlers run, both screens are composed and the interface is drawn
   (`engine/boot/render.c`);
5. the mods' frame handlers and the network;
6. the picture goes to the window, unless the game is behind or fast forward
   skips it;
7. one frame of sound is made and queued;
8. the wait for the next frame: the display's vertical sync, or the DS's
   59.83 Hz by the clock.

Then the game's threads run again. [runtime.md](runtime.md) and
[boot.md](boot.md) have the details.

## How the game's code gets in

- **The ARM9 program**: CMake (`cmake/boot.cmake`) walks the calls from
  `NitroMain` and compiles what it reaches.
- **The overlays** load at shared addresses on the DS. Here each is compiled
  in, with its data images put at the DS's own addresses when the game loads
  it (`tools/ovlink.py`, [overlays.md](overlays.md)).
- **What eidos replaces**: a function of the game is changed by a file in
  `stubs/`, compiled in its place ([hooks.md](hooks.md)). A test keeps a
  fingerprint of each original, so a change in aletheia is noticed.

The game's data has four-byte pointers. That fixes the two ways to build:

| Build | What | Used for |
|---|---|---|
| 32-bit | an ordinary 32-bit program; the DS's memory lies at its own addresses | development on Windows, and the reference |
| 64-bit | the same C compiled to wasm32, turned into C by wasm2c, and run by `host/` | every release: Windows, macOS, Linux, phones, consoles |

[lp64.md](lp64.md) says why, [building.md](building.md) how.

## The features

| Part | Where | Page |
|---|---|---|
| The one-screen interface, its three styles | `engine/ui` | [one-screen-ui.md](one-screen-ui.md) |
| Keys, pads, mouse, touch, hints | `engine/platform`, `engine/ui/core/input.c`, `sdk/input.c` | [controls.md](controls.md) |
| Speech through a screen reader, navigation | `engine/access`, `host/speech.c` | [accessibility.md](accessibility.md) |
| Battles on the real map | `engine/world`, `sdk/battle_view.c` | [battle-map.md](battle-map.md) |
| Drawing on the GPU | `engine/platform/plat_gl*.c`, `plat_sdlgpu*.c` | [graphics-backends.md](graphics-backends.md) |
| The settings | `engine/platform/settings.c`, `settings_ui/` | [controls.md](controls.md#the-settings) |
| Mods | `sdk/mod_*.c`, `sdk/vfs*.c` | [modding.md](modding.md) |
| Saves | `sdk/save*.c` | [distribution.md](distribution.md) |
| Multiplayer | `sdk/mp*.c`, `sdk/mod_net.c`, `sdk/link.c` | [multiplayer.md](multiplayer.md) |
| Battle gimmicks (Mega Evolution and the like) | `sdk/battle_gimmick.c` | [battle-gimmicks.md](battle-gimmicks.md) |
| A game without the launcher | `install/profiles.c`, `sdk/mod_catalog.c`, `engine/ui/title` | [distribution.md](distribution.md#a-standalone-game) |
| The launcher | `launcher/` | [launcher.md](launcher.md) |
| The systems eidos runs on | `host/`, `android/`, `ios/`, `vita/` | [platforms.md](platforms.md) |

Three rules hold across them:

1. **The game decides.** A feature reads the game's state and gives it the
   input a player would. It does not keep a second copy of the rules.
2. **Off means the game's own.** With a feature off, its replaced functions do
   what the originals do. The two-screen layout is the DS's picture.
3. **No silent guess.** A value that cannot be read from the game or its data
   goes in a named table with the cases it is for, not in a rule that happens
   to fit.

## The folders

| Folder | What is in it |
|---|---|
| `engine/` | the engines, the interface, the battle map, the program, the window |
| `sdk/` | the libraries the game calls, and eidos's game-side features |
| `sdk/arm7/` | the second processor: touch, sound driver, clock, save chip, wireless |
| `sdk/asm/` | portable C for the SDK's assembly functions |
| `sdk/api/` | the published headers of each mod API version, never changed after release |
| `stubs/` | the game's functions eidos replaces: `reimpl_*` (ARM9), `ov/patch_*` (overlays) |
| `host/` | the program round the wasm module; `switch/` and `ps4/` for those consoles |
| `install/` | the ROM check, the extraction, the first run, the game profiles |
| `cmake/` | the build's parts: the boot, the overlays, the world sources, toolchains |
| `tools/` | build steps, checks, release tools; `spot-editor/`, `scene-editor/` and `review/` are programs of their own |
| `tests/` | the tests `ctest` runs |
| `launcher/` | the desktop launcher (Tauri, Svelte) |
| `android/`, `ios/`, `vita/` | the packages of those systems |
| `demo/` | `eidos_view`, a small viewer |
| `docs/` | these pages; `docs/archive/` holds finished plans and old surveys |

## Checks

`ctest` runs about 125 tests on a desktop build. They compare the engines
with rendered references, the CPU and GPU renderers with each other, and the
port with aletheia: replaced functions (`patch_originals`), addresses and
struct offsets (`check_game_layout`), names (`check_port_names`). Pictures of
whole screens come from scripted runs ([test-switches.md](test-switches.md)).
A change to the battle map is checked over every battle place
([battle-map.md](battle-map.md#checking-a-change)).

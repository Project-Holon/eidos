# The documentation

Start with [architecture.md](architecture.md): what eidos is, its layers, how
a frame goes, and the folders. Then take the page of the part you work on.

A page describes the code as it is. When a change makes a page wrong, the page
is changed with it. A finished plan moves to `archive/`.

## The program

| Page | What is in it |
|---|---|
| [boot.md](boot.md) | how the game's own start runs: the libraries under it, fixed addresses, the DS's memory, threads |
| [runtime.md](runtime.md) | the frame, the scheduler, the heap, the window layer |
| [overlays.md](overlays.md) | how the overlays are compiled and loaded |
| [armdata.md](armdata.md) | the ARM9 program's data |
| [hooks.md](hooks.md) | replacing a function of the game |
| [files.md](files.md) | the file layer, the archives, the overlays' files, the extractor |
| [input.md](input.md) | the registers, the touch panel and the rest the game reads |
| [firmware.md](firmware.md) | the DS's own settings |
| [game-tree.md](game-tree.md), [aletheia-pin.md](aletheia-pin.md) | the game source eidos builds, and at which revision |

## Pictures and sound

| Page | What is in it |
|---|---|
| [engine-2d.md](engine-2d.md), [engine-3d.md](engine-3d.md) | the DS's two engines in C |
| [gpu-2d.md](gpu-2d.md), [graphics-backends.md](graphics-backends.md) | the same on the GPU |
| [g3d-nodes.md](g3d-nodes.md) | a model's nodes |
| [audio.md](audio.md) | sound and the ARM7's driver |
| [battle-map.md](battle-map.md) | battles on the real map: from the game's files to the picture |
| [battle-backdrop.md](battle-backdrop.md) | the same, in detail: placement, cameras, shadows, the spot editor |
| [sprite-shading.md](sprite-shading.md) | light and shade on the battle's Pokémon and trainers, and Glow |
| [battle-sheets.md](battle-sheets.md) | a Pokémon's battle sheet of more than one page |
| [sunk-sprites.md](sunk-sprites.md) | the Pokémon that stand in water, snow and sand |
| [remade-models.md](remade-models.md) | the flat objects rebuilt as bodies |
| [frame-rate.md](frame-rate.md) | the field at any frame rate: what counts, what moves, and which side new code is on |
| [map-edges.md](map-edges.md), [zone-people.md](zone-people.md), [scene-walks.md](scene-walks.md) | what a wide view shows past the DS's screen: ground, people, scenes |

## Playing it

| Page | What is in it |
|---|---|
| [one-screen-ui.md](one-screen-ui.md) | the one-screen interface and how to add a screen |
| [ui-kit.md](ui-kit.md), [ui-themes.md](ui-themes.md) | its pieces and its three styles |
| [unified-view-recipes.md](unified-view-recipes.md) | for each of the game's screens, how to tell it is up and what its record holds |
| [controls.md](controls.md) | keys, pads, mouse, touch, the settings |
| [accessibility-sweep.md](accessibility-sweep.md) | the test that walks everywhere by speech alone: how to run it, the last results |
| [accessibility.md](accessibility.md), [accessibility-players.md](accessibility-players.md), [accessibility-screens.md](accessibility-screens.md) | speech and navigation for players who cannot see the screen: the code, the player's page, and every screen with what speaks there |
| [platforms.md](platforms.md) | each system: what it runs, what differs |
| [consoles.md](consoles.md) | the Switch, the Vita and the PS4 |
| [installer.md](installer.md) | the first run and the ROM |
| [distribution.md](distribution.md) | folders, profiles, saves, a game without the launcher |
| [launcher.md](launcher.md) | the launcher |

## Mods

| Page | What is in it |
|---|---|
| [modding.md](modding.md) | the overview: start here |
| [mods.md](mods.md), [mod-strings.md](mod-strings.md), [mod-ui-text.md](mod-ui-text.md) | changing files, game text and interface text |
| [game-tables.md](game-tables.md), [mod-tables.md](mod-tables.md), [trainer-mons.md](trainer-mons.md) | changing tables: species, moves, items, shops, trainers |
| [battle-handlers.md](battle-handlers.md), [battle-gimmicks.md](battle-gimmicks.md) | effects of moves, abilities and items; Mega Evolution and the like |
| [mod-rules.md](mod-rules.md), [mod-rules-language.md](mod-rules-language.md), [mod-modes.md](mod-modes.md) | rules, and the game modes made with them |
| [mod-events.md](mod-events.md), [mod-payloads.md](mod-payloads.md), [mod-overrides.md](mod-overrides.md), [mod-services.md](mod-services.md) | what a code mod can hear, change and call |
| [mod-abi.md](mod-abi.md), [mod-interface.md](mod-interface.md), [mod-code-wasm.md](mod-code-wasm.md), [mod-state.md](mod-state.md) | the interface itself, how code runs, what a mod may save |
| [mod-implementation.md](mod-implementation.md) | how eidos implements it |

## Several players

| Page | What is in it |
|---|---|
| [multiplayer.md](multiplayer.md) | playing together through the relay |
| [mod-coop.md](mod-coop.md) | the co-op mode |
| [link-play.md](link-play.md) | the game's own link features: trades, the Union Room |
| [discord-status.md](discord-status.md) | the player's status in Discord |

## Building and testing

| Page | What is in it |
|---|---|
| [building.md](building.md) | building on each system |
| [lp64.md](lp64.md), [pointer-width.md](pointer-width.md), [macos-wasm32.md](macos-wasm32.md) | why the 64-bit build goes through wasm |
| [release.md](release.md) | the release workflow and the packages |
| [test-switches.md](test-switches.md) | every switch for tests and logs |

## The archive

`archive/` has finished plans, old surveys and old states. They say why
something is as it is; their file names and states are old. Two are made by
tools, from aletheia: `dsaddr-residue.md` (`tools/dsaddr.py`) and
`title-closure.md` (`tools/title_closure.py`). `research/` has the research
before larger features.

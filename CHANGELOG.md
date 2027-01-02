# Changelog

Each release's notes on GitHub start with its section here
(tools/release_notes.py). Newest first.

## 0.3.3

Brings Black 2 and White 2 mod parity (expanded TM pocket, Free Space, cries, test saves, and move previews), adds custom trainer front and back sprites, opt-in move effectiveness badges in battle, expanded mod rules, and cuts passive C-Gear wireless bandwidth.

### Black 2 & White 2
- **Expanded Mod Limits**: Expanded the TM pocket to 136 slots, Free Space to 2,048 items, and added-species cry playback & volume to match Black and White.
- **Test Saves & Move Preview**: Added `--test-saves` and `--preview-move` support for Black 2 and White 2.

### Battles
- **Move Effectiveness Badges**: Added an opt-in `Settings > Gameplay > Move effectiveness` option showing super-effective, not-very-effective, and no-effect hints on move buttons in both Black & White and Black 2 & White 2 (off by default).

### Multiplayer
- **C-Gear Wireless Bandwidth**: Suppressed passive C-Gear `:radio` broadcasts when alone in a room, stopped sending empty leave frames, and throttled/deduplicated idle `:radio` beacons to ~0.5–1 Hz while keeping active Entralink, Union Room, and link sessions at full rate.

### Mods
- **Custom Trainer Sprites**: Lifted the trainer class sprite cap (`trType > 0x69`), added `eidos/tables/trainer_sprites.txt` for custom trainer front and back sprites, and added `player_front_sprite` / `player_back_sprite` rule state in both Black & White and Black 2 & White 2.
- **Writable Pokémon & World State**: Rules can now write party/box IVs, EVs, EXP, moves (with automatic PP reset), PP, form, Poké Ball, `repel_steps`, and `time_offset`, and read `species_ability1`, `species_ability2`, and `species_ability_hidden`.
- **Battle AI & Formulas**: Added writable AI move scores (`battle.ai` `score0..3`) and switch order (`battle.ai_replace` `order0..5`), customizable battle formulas (`battle_crit_ratio`, `battle_para_percent`, `battle_status_phys_ratio`, `battle_status_spec_ratio`, `battle_status_chip_divisor`), and `battle resort_order`.
- **Turn Order & Move Queries**: Fixed `picked_move` during speed/turn-order calculation, added `move_accuracy` and `move_priority`, added ally references in battle actions, and allowed base type names in `evolutions.txt`.

## 0.3.2

Brings outdoor shadows, sprite lighting, Glow, and Pokémon standing in water, snow, and sand to the Native renderer, fixes a freeze when getting on the Bicycle, and sorts the launcher's mods by category.

### Display
- **Native Renderer**: Added outdoor shadows, battle sprite lighting, `Glow`, the sun and moon in the battle sky, and Pokémon sinking into water, snow, and sand to the `Native` renderer (Direct3D 12, Vulkan, Metal), which PS4 uses. Previously these required the `OpenGL` renderer.
- **Mali GPUs**: Fixed striped walls and characters hidden behind counters on phones with reduced GPU precision (by KTrevis, #135).
- **OpenGL ES**: Fixed corrupted frames when anti-aliasing runs together with outlines or fog on phones (by KTrevis, #136).
- **Small Font**: Fixed `õ` and `Õ` rendering as a plain `o` (by Lucas Oliveira, #111).

- **3D Anti-Aliasing**: Added `Settings > Display > 3D anti-aliasing` on every system whose renderer supports it (`On` or `Off`; `Auto`, `Always`, or `Never` on Switch and PS4).
- **FPS Counter**: Added `Settings > Display > FPS counter` to every system (one-screen layout), previously PS4 only.

### Mod Battles
- **Custom Terrains**: Mods can add terrains with their own turns, type boosts, healing, damage, status blocks, and background (`eidos/tables/terrains.txt`).
- **Battle Messages**: Mods can add their own battle lines in every language, and rule messages can name Pokémon, moves, items, abilities, types, and trainers.
- **Named Weathers**: Weathers from mods can use a name instead of a number.
- **Battle Rules**: Added actions for the remaining Generation VI to IX effects, such as substitutes, hiding a Pokémon, swapping side effects, and locking an ability. Mods can now hold 1,024 rules.
- **Ability Items**: Mods can add items that switch a Pokémon's ability or give it its hidden one.
- **Footprint Order**: Mods can set which feet of a following Pokémon land together or one after another.

### Overworld
- **Footprints**: Fixed a possible crash when walking on sand or snow, caused by a value the original game never set.
- **Bicycle**: Fixed a freeze when getting on the Bicycle near the edge of a town with many people in view, such as Accumula Town.
- **Mod Avatars**: Fixed a crash when an avatar finished a step while a door closed the map (by KTrevis, #121).

### Saves
- **Backups**: Each save keeps the previous one as `<name> <date> <time>.bak` in a `backups` folder beside it, in solo and multiplayer games, mod data included. Import a `.bak` like any other save.
- **Saves That Need a Mod**: A save with Pokémon or moves from a mod that is off or removed shows the reason before `Continue` and in the launcher, with a choice to open it anyway.
- **Turning Off Mods**: Added a warning before turning off or removing a mod that adds Pokémon or moves.
- **Save Editor**: Added support for abilities past 255 and for species from mods that ship a whole archive.

### Battles
- **Refused Choices**: Fixed no message appearing in the Black and White themes when a move cannot be picked (Torment, Taunt, Disable) or the Pokémon cannot run or switch.

### Multiplayer
- **Reconnecting**: Games rejoin within seconds when the relay restarts, in the lobby too, and go on by themselves once every player is back, previously ending the session or waiting for the host to press start.

### Nintendo Switch
- **Frame Rate**: Raised the field from about 7 to 30 fps and outdoor Remaster battles from about 23 to 46 fps, measured in handheld mode: `Shadows` defaults to `Original`, `Soft` and `Sharp` cost about a third of what they did, 3D renders at up to 720p, and Remaster battles at 480p (by Lucas Oliveira, #108, with an idea by Quebrandosistema, #110).
- **Touch Screen**: Fixed touch on menus and buttons (by Lucas Oliveira, #108, and ConnorDuncan, #113).
- **Switch 2**: Added an experimental Switch 2 build target with the `Native` renderer and the display's frame rate, built from source (see `docs/consoles.md`) (by ConnorDuncan, #113).

### PS Vita
- **Speed**: Raised the overworld from about 3 to 30 fps and battles on the real map from about 28 to 47-60 fps, measured on a PS Vita Slim with GPU 3D, by drawing and playing sound on their own cores, redrawing only the changed parts of the interface, and keeping game files in memory (by trampitax, #85).
- **Battle Maps**: In battles on the real map, distant scenery is cut, trees in the way are removed, tall grass uses simple tufts, and remade models are off; the largest maps keep the original background (by trampitax, #85).
- **Code Mods**: Added support for mods with `.wasm` code.
- **Memory Access**: Fixed 71 table pointers in Black and White that went through the fault handler on every read.
- **Problem Reports**: Kept the logs of the last three sessions in `ux0:data/eidos/` (by trampitax, #85).
- **Naming Screen**: Fixed the name entry screen ignoring all buttons and touch (by trampitax, #85, #120).
- **Nicknames**: Fixed a crash when the nickname keyboard opens after a catch (by trampitax, #85).

### Accessibility
- **Black 2 & White 2 Menus**: Fixed the speech of the title menu, the starter selection, the battle Bag, and the Trainer Card's Badge Case and Customize menus (by Lethal-Lawnmower, #133).

### Mods
- **Rules Read Stats**: Mod rules can read a Pokémon's stats, stat stages, status, PP, IVs, EVs, and weight, count turns, repeated moves, hits taken, fainted Pokémon, and hazards, and name a battle event's attacker and defender. See `docs/mod-rules-language.md`.
- **Rules Write Abilities**: Mod rules can set the ability, nature, friendship, and held item of a party or box Pokémon, and the ability of a newly created one.
- **Nature of New Pokémon**: Fixed `mon.create` ignoring the nature a mod sets.
- **Pickup, Special Spots & Hidden Grottoes**: Mods can set the items Pickup finds, how often shaking grass, dust clouds, ripples, and bridge shadows appear and what they hold, and how often the Hidden Grottoes of Black 2 and White 2 refill and with what (`pickup.txt`, `special_spots.txt`, `grottoes.txt`). See `docs/game-tables.md`.
- **More Abilities**: Mods can use ability IDs up to 65534 and give them to species and forms (`species_abilities.txt`).
- **Evolutions**: Mods can add any number of evolutions to a species or form, with conditions such as weather, time, nature, party members, steps walked together, and moves used, and a form for the target (`evolutions.txt`).
- **Conditions on Moves, Abilities & Items**: Any line of a mod's move, ability, or item table can carry a condition (`if=[...]`) on the Pokémon, the move, the field, the party, the Bag, the Pokédex, or the time. See `docs/battle-handlers.md`.
- **Battle Actions**: Battle rules can switch a Pokémon out, change its form or ability, copy or reset stat stages, restore or take PP, use, swap, or imitate items, revive, change the turn order, and start or end hazards, screens, and rooms. See `docs/battle-code.md`.
- **Custom Weathers**: Mods can add battle weathers based on sun, rain, hail, sandstorm, or none, such as a harmless snow or a rain that only an equally strong weather replaces, with their own lines and rules (`weathers.txt`).
- **Battle Exceptions**: Battle rules can ignore abilities, held items, or screens and hazards, block moves from being picked, change a move's contact or Protect flag and its type matchup, and double the prize money.
- **Z-Moves & Max Moves**: Fixed Z-Moves and Max Moves of a type line ignoring whether the chosen move is physical or special.
- **Abilities by Setting**: A species' line in `species_abilities.txt` can carry a condition, such as a mod setting for hidden abilities.
- **Stopping Evolutions**: `585.1 = none` in `evolutions.txt` stops the game's own evolutions of a species or form.
- **Footprints**: The Pokémon behind the player leaves marks on sand, snow, mud, and puddles that fit its body: footprints, a winding trail, a wide trail, a groove, or dents. Mods can change or turn them off per species and form (`footprints.txt`).
- **Changed Species**: Fixed a trainer's or a fixed encounter's Pokémon keeping the old name, ability, and stats when a mod changes its species or level.
- **Zero Damage**: Fixed a rule that sets the damage of a hit to 0 being ignored. The hit now takes no HP.
- **Settings in Conditions**: Fixed a mod's own settings and state being refused inside `if=[...]`.
- **Level-Up Lists**: Raised the limit of a level-up list from 25 to 63 moves.
- **Move Preview**: Added `--preview-serve`, which plays move animations for kenon's animation editor without starting a game (see `docs/preview-serve.md`).
- **Move Kinds**: Added slicing, wind, dance, and healing moves to the kinds mods can name.
- **Long Species Names**: Fixed species names of more than 10 letters being cut and counted as nicknames.
- **Metronome**: Fixed Metronome picking move numbers that no mod defines.
- **Rules That Read Tables**: Fixed Black 2 and White 2 refusing mods with a rule that reads one of the mod's own tables, such as battle music per trainer.
- **Files From Another Game**: Mods can use files from another of your games, such as Black 2 sprites in Black, read from your own ROM of that game. See `docs/mods.md`.

### Launcher
- **Mods by Category**: Sorted the `Mods` page into categories such as `ROM hacks`, `Translations`, and `Quality of life`, showing only the mods made for the selected profile's game.
- **Four-Game Mods**: Fixed installed mods made for Black 2 and White 2 as well showing as Black and White only.
- **Game Panel on macOS**: Fixed the left panel showing the previously selected game until the window was resized.
- **What's New**: Replaced the release notes inside the game page with a `What's new` button that opens them in a window.

## 0.3.1

Adds native support for Pokémon Black 2 and White 2, dynamic outdoor shadows and sprite lighting, screen reader accessibility, display-refresh movement, dedicated Harmonia and Plasma pages, and a redesigned launcher with a save editor.

### Pokémon Black 2 & White 2
- **Native Support**: Added native support for Pokémon Black 2 and White 2 in English, French, German, Italian, and Spanish within the same app as Black and White.
- **Game Switcher**: Reworked the title menu's `VERSION` button to switch between all four games in a window listing the other titles and prompting for a ROM if a game is not set up yet.
- **Shared Features**: Extended the one-screen widescreen interface, Remaster battles, outdoor shadows, the frame rate setting, fast-forward, the screen reader, save slots with import and export, mods, and the save editor to Black 2 and White 2.
- **Interface Styles**: Added three interface styles exclusive to Black 2 and White 2: Achroma (default), Horos, and Helix.
- **Widescreen Cutscenes**: Extended all 26 3D story cutscenes to fill wide windows and merged dual-screen DS cutscenes into a single image.
- **Pokémon World Tournament**: Added a full-page tournament bracket with a banner showing the cup name and battle format.
- **Pokéstar Studios**: Added a cinema view with an audience for watching finished films.
- **Pass Powers, Missions & Easy Chat**: Added one-screen pages for C-Gear Pass Powers, Funfest Missions, and Easy Chat.

### Shadows & Lighting
- **Outdoor Shadows**: Added `Settings > Display > Shadows` with `Soft` (default), `Sharp`, and `Original` modes so buildings, trees, props, and characters cast shadows outdoors from the sun by day and the moon by night, following the time of day and season in both the field and Remaster battles. Requires the default OpenGL renderer on PC; caves and interiors keep the original shadows.
- **Shadow Intensity**: Added `Settings > Display > Shadow intensity` with `Light` (default) and `Dark` options.
- **Battle Sprite Lighting**: Added directional sun and moon lighting with time-of-day color tinting to outdoor battle sprites for Unova Pokémon (including shiny, form, and female sprites) and Trainers, configured via `Settings > Display > Light colour` (`Full colour` by default, or `Half colour`). Pokémon from earlier regions, indoor battles, PS Vita, and the Native and software renderers keep the original look. Method and inspiration: TbangIT's sprite relighting (#104) and MasterUnima.
- **Glow**: Added `Settings > Display > Glow` (`Off`, `Gentle`, and `Stronger` by default) so flames and lamps light the Pokémon carrying them, clearest at night.
- **First-Run Setup**: Added shadow style and `Glow` prompts with live previews to first-time startup after the interface style step.

### Accessibility
- **Screen Reader**: Added screen reader output on Windows and Linux for menus, messages, battles, the PC, and the Pokédex, turned on in the launcher settings or `Settings > Accessibility` and started automatically when a screen reader is running (by Lethal-Lawnmower, #102). Works on a gamepad; see `docs/accessibility-players.md` for the guide.
- **Map Navigation**: Added a list of nearby exits, characters, items, and signs with spoken directions and automatic walking on the map, all usable on a gamepad (by Lethal-Lawnmower, #102).

### Display
- **Frame Rate**: Added `Settings > Display > Frame rate` with `Display` (default) and `Original` options, to render movement at the monitor's refresh rate without changing game speed.
- **Window Modes**: Updated `Fullscreen` to take over the display while `Borderless` remains a window over the desktop.
- **4:3 & 5:4 Monitors**: Adjusted speech boxes, the PC, Bag, Pokédex, and Town Map to fit the full window width on 5:4 and 4:3 monitors.
- **Weather**: Extended sandstorm, snow, hail, and rain effects to fill the entire one-screen window (#80).
- **N's Close-Up**: Extended N's close-up to fill wide windows (#99).
- **Credits & Ending**: Fixed truncated names and the missing 3D background scene during the credits, the post-credits save, and `The End` in one-screen mode.

### Interface Styles
- **Harmonia & Plasma**: Replaced the shared Kosmos layouts in Harmonia and Plasma with dedicated pages for most menus, including the Bag, shop, summary, Trainer Card, Town Map, PC Boxes, Move Reminder, trades, settings, name entry, Mystery Gift, Tag Log, diplomas, and Mailbox.
- **Style Chooser**: Updated each style card in the style chooser to show five live preview pages.
- **PC Box Filter**: Added a filter to find Pokémon across all PC Boxes in every interface style.
- **C-Gear**: Updated the C-Gear menu to display your own board and allow changing its colors in one-screen mode.
- **Title Menu**: Added a `Quit` button on desktop (#118).
- **Female Pokémon**: Updated icons and sprites on every one-screen menu to match the gender of female Pokémon.
- **Ability Banners**: Restored the DS flash and slide-in animation on ability banners.
- **Day Care**: Added a one-screen page for choosing a Pokémon at the Day Care (#114).
- **Easy Chat**: Added a one-screen page for choosing easy chat words.

### Launcher
- **Game Pages**: Redesigned the launcher with a page per game displaying its logo, title scene, last save, badges, and party.
- **Save Editor**: Added an opt-in save editor (turned on in the launcher's `Settings`) to edit the Trainer, party, Boxes, Bag, and Pokédex of all four games using names and limits from your ROM and active mods. Writes a backup in `saves/backups` before saving.
- **Exports, Shortcuts & Release Notes**: Added save export, desktop shortcut creation for profiles, and a `What's new` page for release notes.
- **Linux AppImage**: Fixed the game failing to launch from the AppImage when bundled libraries interfered. A failed start now shows the reason.

### Remaster Battles
- **Water, Snow & Quicksand**: Placed Pokémon inside water, snow, and quicksand instead of on top, with animated foam or sand around them.
- **Battle Positions**: Replaced obstructed views where a wall, tree, or hill hid a Pokémon with clear views while leaving unobstructed views unchanged. Battles that started with a foot hanging over a slope now start on the level ground beside it.
- **Map Details**: Added animated water, flowers, lit windows, water around rocks, and new 3D bush models to battle maps.
- **Water & Fountain Speed**: Fixed animated water and fountains running at double speed so they match overworld speed.
- **Custom Move Backgrounds**: Fixed a freeze of half a second or more after moves with their own background, such as Blue Flare and Leaf Storm.
- **Dark Caves**: Kept the outer edges of dark caves dark until Flash is used (#115).
- **Cave Water**: Fixed cave water clipping through Pokémon.
- **Shallow Water**: Fixed the foam around the player's feet hovering in midair in battles started in shallow water.
- **White & European Cartridges**: Fixed wrong ground heights and weather in Pokémon White and in French, German, Italian, and Spanish cartridges.
- **Building Walls**: Fixed black walls beside doors and past the corners of houses.
- **Rotation Battles**: Fixed the ground covering opposing Pokémon's legs while they rotate.

### Locations
- **Route 2**: Extended the terrain behind the gate to Accumula Town in wide windows.
- **Route 3**: Extended the terrain behind the gate to Striaton City in wide windows, and updated story cutscenes so characters walk in from outside wide windows instead of popping in.
- **Dreamyard**: Fixed floating, see-through walls in battles (#123).
- **Pinwheel Forest**: Fixed a see-through seam around tree stumps (#73).
- **Castelia City**: Fixed holes in office chair seats and z-fighting on partition shadows (#80).
- **Desert Resort**: Extended the rock plateau and coast past the west and east map edges in wide windows (#91).
- **Relic Castle**: Fixed wall z-fighting and prevented Psychic Dua from standing behind a pillar after losing (#91).
- **Nimbasa City**: Fixed gaps between the grass and the walls of stadiums and courts, corners included (#98); fixed Bianca walking to the wrong tile in the Pokémon Musical cutscene (#93); and removed leftover prop sprites on the Musical dress-up background (#94).
- **Route 8**: Updated story cutscenes so characters walk in from outside wide windows instead of popping in.
- **Route 10**: Updated story cutscenes so characters walk in from outside wide windows instead of popping in.
- **Route 13**: Fixed a hole in the sea north of the beach.
- **Undella Town**: Fixed light showing under the stairs in battles.

### Controls & Fast-Forward
- **Input Delay**: Reduced button and touch input delay by one frame (about 17 ms).
- **Quick Presses**: Fixed quick button presses between two frames being dropped (#101).
- **Fast-Forward**: Fixed flickering at 2x and 4x speeds and slowed fast-forward to 1x during battle openings, at the Pokémon Center healing machine, and during cries so audio stays in time (by TbangIT, #104).

### Multiplayer
- **Co-op Saves**: Fixed a new co-op game overwriting your own save (#102) and separated co-op mod data from personal save data.
- **Lobby**: Added a `Leave` button and `B` support to exit the lobby in one-screen mode, and fixed the title menu routing back into the lobby.
- **Union Room**: Fixed two players disconnecting when heading to the Colosseum.

### Discord Status
- **Discord Status**: Added `Settings > Network > Discord status` on desktop (`On` by default, `On with your name`, or `Off`) to show your game, location, badges, and battles on your Discord profile without ever sharing room codes, addresses, or other players' names.

### Fixes
- **Random Seed**: Fixed startup picking from only a few random seeds, which gave gift Pokémon the same few IVs (#105).
- **Soft Reset**: Fixed an occasional hang on soft reset.
- **OpenGL 3.3 Fallback**: Fixed eidos closing on launch on PCs without OpenGL 3.3 by falling back to the Native or software renderer.
- **Graphics Driver Resets**: Updated the Native renderer to recover from graphics driver resets instead of crashing.
- **Geonet**: Restored region selection for France, Germany, Spain, and five other countries.
- **Chatter**: Fixed recording a sound for Chatter halting the game.
- **Windows Save Paths**: Fixed saves in folders containing characters from any language on Windows 10 1903 or later.
- **Localization**: Translated 138 strings that stayed in English across other languages and fixed accented move names not getting their type color in battle.
- **Battle Interface**: Fixed red corners on cartridges other than English Black (#106).
- **Battle Text**: Fixed Trainer classes and Pokémon that share a move's name being colored as moves (#92).
- **PC Box Summary**: Fixed reordered moves of a Pokémon in a PC Box not showing immediately (#97).
- **Seamless Transitions**: Fixed the player flashing at a closed door.
- **VSync**: Fixed a black screen when restarting the game with VSync enabled.
- **Party List Exit**: Fixed a crash that could occur when exiting the party list opened by a TM or an evolution stone.
- **Error Screens**: Fixed error screens freezing the window.
- **Pokédex Area Page**: Fixed the Pokédex area page halting on mod-added species.
- **Play Time Display**: Fixed `CONTINUE` showing the previous play time after saving and resetting.
- **Battle Party List**: Fixed the battle party list rendering the wrong form icon.
- **Gamepad Bindings**: Fixed binding a button on one gamepad changing `A`, `B`, `X`, and `Y` on other gamepads.
- **Union Room Drawing Board**: Fixed `B` not exiting the Union Room drawing board.
- **Deleted Saves**: Fixed deleting the active save leaving the title menu on an empty slot.

### Modding
- **Multi-Game Mods**: Added support for a single mod to target Black, White, Black 2, and White 2 by placing Black 2 and White 2 files in `games/bw2`, with incompatibility reasons shown in the `Mods` tab.
- **Handler Tables**: Extended handler tables with `while=<state>` to gate a base on terrain, weather, Trick Room, or Gravity, `stat_ratio` to multiply a stat, `start_terrain` to start a terrain (such as `300 = 34 while=electric_terrain`), and multiple occurrences of a stateless base on one line.
- **Terrain Events & Queries**: Added a `terrain` event triggered on terrain changes and exposed queries for active terrain, weather, and whether a Pokémon is grounded.
- **Battle Terrains & Gimmicks**: Added `background` and `scroll` for battle terrains, plus `anim`, `anim_end`, and `size` options for gimmicks.
- **Custom Audio**: Added `music` support to `encounter.trainer` and `encounter.static`, single-entry sound, wave, and song replacement via `sdat.txt`, and `<mod>:<seq>` song names.
- **Following Pokémon**: Added `tables/followers.txt` so the first party Pokémon walks behind the player in all four games using each mod's overworld sprites. No Pokémon follows unless a mod uses it.
- **Field Moves**: Added party menu buttons for field moves granted to a Pokémon by a mod via `move.known` (mod API 8).
- **Battle Sprite Frames**: Added support for per-frame battle sprites with up to 256 pages.
- **Damaged Battle Sprites**: Fixed crashes from damaged battle sprite files and sprites written by Kenon 0.2.6 to 0.2.8; damaged files fall back to the game's sprites and log the reason.
- **Missing Level-Up Moves**: Fixed a freeze when a form or species has no level-up move list.
- **Battle Events & Effect Handlers**: Fixed battle events identifying the wrong foe or partner and fixed code handlers for battle effect commands never running.
- **Modded Forms**: Added form-specific abilities on wild and given Pokémon for mod-added forms, and added form selection to scripted wild battles.
- **Gems**: Fixed the `ratio` key having no effect on Gems.
- **Imported Pokémon**: Raised the imported Pokémon species limit from 493 to 649, including mod-added species.
- **Removed Mod Maps**: Redirected saves made on a map from a removed mod to continue at the last Pokémon Center.

### Consoles
- **PlayStation Vita**: Added Black 2 and White 2 to the Vita package.

### License
- **GNU GPLv3**: Relicensed eidos under the GNU GPL version 3 from 0.3.1 onward; mod API files remain under the MIT license, and mods may use any license.

## 0.3.0

Reworks touch controls and one-screen menus on phones, fixes a rare 64-bit freeze, fills wide windows in castle cutscenes and Castelia City, adds an update notice, and lets mods run custom battle code and field script commands.

### Touch & One-Screen Mode
- **Touch Controls**: Reworked touch input with full multitouch, a movement stick on the left half of the screen, taps for `A`, a held finger on the right half for `B`, and direct drag scrolling with row snapping in the Bag, Shop, and Pokédex (by TbangIT, #87).
- **Fast-Forward Button**: Added an on-screen `>>` button to toggle fast-forward on touch devices (by TbangIT, #87).
- **Touch Bar Size**: Added `Settings > Controls > Touch bar size` with an option for larger top and bottom bars (by TbangIT, #87).
- **Settings on the Title Menu**: Moved `SETTINGS` below `MULTIPLAYER` on the title menu (by TbangIT, #87).
- **Speech Boxes**: Speech pointers now continue the box border and fill in every theme.
- **Move Backgrounds**: Extended the 28 move backgrounds that were one DS screen wide to fill wide windows without black bars.

### Cutscenes & Locations
- **Castle Cutscenes & Hall of Fame**: The 3D castle cutscenes and Hall of Fame now fill wide windows.
- **Castelia City**: Filled the empty sky past the map edge on the main street in wide windows.
- **Pokémon League**: Fixed clouds vanishing for single frames on Vulkan and Direct3D.

### Real-Map Battles
- **Trainer Shadows**: Shadows now start at each Trainer's feet and no longer slide or clip into floor objects.
- **Shadow Z-Fighting**: Fixed striped flickering on floor-level shadows, such as the cabinet shadow in the player's room.
- **Prepare Battle Assets**: Asset preparation now yields when a game starts, so two maps are never built at once.

### Fast-Forward
- **Sound & 3x Speed**: Music and sound effects now play at normal speed during fast-forward by default. `Settings > Controls > Fast-forward sound` restores sped-up sound. Added a 3x speed.

### Performance
- **3D Rendering**: Reduced per-pixel GPU work by a fifth in the field and by over a third in real-map battles.
- **Mobile GPUs**: Reduced redundant render passes and texture uploads on OpenGL.
- **Loading**: Extended map edges are now built during the opening logos instead of when entering the field.
- **Input Lag**: Reduced keyboard and controller latency by up to one frame.

### Updates & Crash Reports
- **Update Notice**: Games started without the launcher now show an `UPDATE` flag on the title menu when a new version is out. Turn it off in `Settings > Network > Check for updates`.
- **Crash Reports**: Crashes and hangs now write `crashes/crash-<date>.txt` in the profile folder, listing the eidos version, active mods, and recent log lines.

### Fixes
- **Freeze with Recolored Avatars**: Fixed a rare permanent freeze in 64-bit builds when a recolored player avatar is drawn on both screens.
- **Save Protection**: Fixed save loss from a full disk, a locked file, a co-op host change, or a reset.
- **Reset Without Saving**: Mod rule values, such as Nuzlocke state, now revert with the save after a reset without saving.
- **Egg-Only Parties**: Fixed battles with only an Egg in the party halting on the game's error screen. They now count as a loss (#84).
- **Metronome**: Fixed Metronome picking excluded moves.

### Modding
- **Custom Battle Code**: Moves, abilities, and items can run custom code on battle events.
- **Field Script Commands**: Mods can register custom field script commands (opcodes 1000 and 1001).
- **Overworld Sprites**: Mods can replace or add NPC sprites with a table and PNG files.
- **Hooks & Shiny Odds**: Wrap hooks can call the original function, and `mon.create` can set the shiny mode and odds. Added hooks for five party and Trainer functions.
- **Species Past 699**: Custom species now show their number, name, and types on catch and Mystery Gift cards, with height and weight in the game's units.
- **Mod Restarts**: Fixed mods not being stopped before a run restart reloads them.

## 0.2.13

Fixes Bad Eggs unrecognized in 0.2.11 and repairs more of them automatically by assuming Pokémon evolved at their evolution level.

### Fixes
- **Unrecognized Bad Eggs**: Fixed automatic repair and `RESTORE` skipping Bad Eggs whose Pokémon helped win a battle after being trapped. EVs added to the corrupted data caused the validation check to reject them (#84).
- **Evolved Bad Eggs**: Automatic Bad Egg repair now assumes a Pokémon evolved at its evolution level when the evolved species is registered as caught in the Pokédex (e.g., a level 19 Egg matching Oshawott and Dewott repairs as Dewott instead of prompting a choice). Stone, trade, and friendship evolutions, as well as Eggs holding an Everstone, still list every match under `RESTORE` (#84).

## 0.2.11

Fixes a 0.2.10 bug that skipped the player's turn in battle and adds a Restore option for Bad Eggs that automatic repair cannot recover.

### One-Screen Mode & UI
- **Egg Icons in the PC**: Replaced the `Egg` text in one-screen PC Boxes with the game's Egg icon.
- **Long Party Menus**: Fixed eight-entry party menus overflowing the bottom of the window in Kosmos, and the selected Pokémon's name bleeding through the menu entries in Plasma.

### Fixes
- **Skipped Turns in Battle**: Fixed a 0.2.10 regression in wild and Trainer battles that skipped the player's turn with no command menu while the opponent kept attacking. It started after several battles in one session and persisted until the game was restarted.
- **Restore for Bad Eggs**: Added a `RESTORE` menu option for Bad Eggs caused by the binding move bug (#84) that automatic repair skips when multiple species match. It lists every species matching the Egg's moves, Exp., and caught Pokédex entries (most evolved first) and converts the Egg into the selected species after confirmation. Available in one-screen and two-screen party menus as well as one-screen PC Boxes, and hidden for normal Eggs.
- **Bad Egg Species Matching**: Fixed automatic Bad Egg repair ignoring egg moves in 64-bit builds. Eggs with egg moves were left unrepaired or, rarely, rebuilt as the wrong species (#84).
- **Bad Eggs in the PC**: Fixed a bug where dropping a Box Pokémon onto a party Bad Egg from the binding move bug moved the Egg into the Box (where no screen displayed it) and removed the last party member, while the PC showed the Egg's slot as empty. Both the one-screen and two-screen PC now block the move, and the one-screen PC displays these Bad Eggs.

### Modding
- **Mod Calls in 64-bit Builds**: Fixed `species_learns` never reporting egg moves, `mon_from_box` always failing, and mod-blocked catches not displaying the game's blocked-ball message.

## 0.2.10

Battle gimmick framework for mods, rebuilt one-screen PC Boxes, Rotation Battle controls, nature and Bad Egg fixes, and a PlayStation 4 port built from source.

### One-Screen Mode & UI
- **Rotation Battles**: Rotate buttons now turn the player's three Pokémon around their circle using the native animation instead of swinging the camera, pressing `Back` rotates them back, and the chosen rotation no longer replays (#75). Redesigned the buttons per style: side-Pokémon icon buttons in Kosmos, side plates in Plasma, and arrow tabs beside the moves in Harmonia. Plates, moves, and buttons follow the displayed order, and side Pokémon on real maps maintain their scale while rotating. In one-screen mode, rotate buttons wrap around, plates cycle as a carousel, and moves slide in. Arrow keys wrap around on battle menus.
- **PC Boxes**: Rebuilt one-screen PC boxes as a dedicated screen instead of driving the DS box app (#78). Keyboard, controller, mouse, and touch share a single cursor and can be mixed freely, with side buttons always acting on the selected Pokémon. Clicking selects a Pokémon, a second click picks it up, and dragging picks it up immediately. Summary, marking, held items, box list, wallpapers, box names, and Game Sync's Tuck In all stay in one-screen mode. Closing the box returns to the field without dark or zoomed frames, and the box menu and ribbon list use dark text on white rows in Plasma and Harmonia.
- **In-Game Trade Picker**: Fixed the in-game trade party list switching to dual-screen mode when picking a Pokémon (#77).
- **Field Text Scaling**: Fixed the Dowsing Machine panel, fast-forward badge, and on-screen touch controller resizing and shifting while a message or speech balloon is visible, as well as scrolling choice lists changing width when a longer entry scrolls into view (#83).
- **Battle Gimmick Control**: Added a move-screen toggle for a Pokémon's available battle gimmick (Mega Evolution, Z-Move, Dynamax, or Terastallization when added by a mod). The gimmick icon (gray when off, colored when active) appears as a button beside the moves in Kosmos, an icon at the HP plate in Plasma, a button between the HP plate and the moves in Harmonia, and an icon below the moves in two-screen mode. It toggles via click, tap, `R`, or `A` when highlighted.
- **Skyarrow Bridge**: Extended the shore north of the south stairs on wide screens, replacing the open sea visible beneath the trees beyond the DS screen edge (#80). The grass, bank, shoreline foam, and tree rows continue to the new coastline, and the forested hill behind meets it. Two-screen mode is unchanged.
- **EV and IV Pages**: Added EV and IV pages to the one-screen party Summary, marking stats raised and lowered by nature (by TbangIT, #90). Toggled via `Settings > Extras > EV / IV summary`.

### Real-Map Battles
- **Wild Battle Placement**: Wild battles in areas without a hand-placed spot now start near the player's position and match their facing direction. Automatic placement keeps both Pokémon clear of walls, ledges, and raised ground, frames both Pokémon and the trainer within the battle camera's view, and limits camera rotation to 18 degrees.
- **Trainer Battle Spots**: Added missing battle spots for 36 trainers, including the three Pokémon Rangers in Pinwheel Forest whose Pokémon clipped into raised ground (#73) and trainers in Dreamyard, Chargestone Cave, Twist Mountain, Celestial Tower, and Routes 4 to 18.
- **Shorelines & Cliffs**: Fixed gaps along shorelines and the base of terraced cliffs, including the Route 4 Fishermen (#80). Added land-side back-face geometry to beach rims, grounded them onto the sand, and fixed their near-camera clipping so the sea no longer shows underneath or beside them. Backed the ragged bottom edges of cliff and cave rock walls with geometry matching the adjacent ground, preserving the original rock textures while closing the gaps that exposed the sky, sea, or black cave void behind each tier. Fixed the battle camera continuing to cut away walls along its previous path for two seconds after settling.
- **Benches**: Replaced flat, single-sided legs on wooden benches across towns and routes with solid posts and added missing front and back faces.
- **Ground Ledges**: Added missing vertical faces to low ground steps across all maps (such as the 2-unit step between the paving and grass in Lacunosa Town) using the upper ground texture, fixing gaps where low battle cameras saw through to distant cliffs and sea.

### Consoles
- **PlayStation 4 Port**: Added a PlayStation 4 port by trampitax (#82), built from source on Ubuntu 24.04 via `tools/build_ps4.py` (see `docs/consoles.md`), with no PS4 package in the release. Uses Vulkan through Mesa's RADV driver, with a CPU fallback when `nogpu.txt` is in `/data/eidos`, and loads the ROM from the root of a USB drive (requires GoldHEN) or `/data/eidos`. Tested by the author on a PS4 Slim (firmware 13.52 with GoldHEN). In the shadPS4 emulator, only the CPU fallback was tested.

### Modding
- **Battle Gimmicks**: Added a battle gimmick framework supporting Mega Evolution, Z-Moves, Dynamax (including Gigantamax and Max Moves), and Terastallization, configured through mod tables (`mega.txt`, `z_moves.txt`, `max_moves.txt`, `tera.txt`, `gimmick_items.txt`) with no code required. Mechanics follow later-generation rules for the game's moves: Z-Power effects for 190 status moves, Max Move power derived from the base move, Dynamax immunities (flinching, weight-based moves, forced switches, one-hit KO moves, Disable, Encore, and Torment), and unrestricted move selection for Choice-locked Pokémon once Dynamax is toggled on. Trainers use gimmicks via `trainer_mons.txt` (`tera=`, `dynamax=`, `gigantamax=`, `gimmicks=`), AI mods choose them in `battle.ai`, rules read and write `tera_type[m]`, `dynamax_level[m]`, and `gigantamax[m]`, and the new `battle.gimmick` and `battle.gimmick_end` events fire when a gimmick starts and ends. Unmodded games are unchanged. See `docs/battle-gimmicks.md`.
- **Starter Choices**: Mod `starter.choices` rules and code handlers can now place custom species (IDs `715` and above) on the starter screen, instead of ignoring IDs above `649` and leaving that Poké Ball with the base game's starter. The mod API schema (`sdk/api/v7/events.json` and `v6`) now includes the field's rule names (`species0` to `species2`) in `rule_names` so rule validators accept them.

### Fixes
- **Bag Freeze with a Dubious Disc or Razor Claw**: Fixed the Bag freezing whenever the cursor was on a Dubious Disc or a Razor Claw, in every language. At startup the game mistook these two items' icon numbers for code addresses and overwrote them. The same fault corrupted one entry of the battle recording mode table.
- **Special Move Icon**: Fixed the special move category icon in the one-screen interface using the physical icon's red and orange palette instead of its own blue palette.
- **Binding Moves**: Fixed a bug on 64-bit builds since 0.2.8 where a Pokémon fainting while trapped by a binding move (Sand Tomb, Wrap, Bind, Fire Spin, Whirlpool, Clamp, or Magma Storm) crashed the game or turned into a Bad Egg in the party after battle (#84). Also fixed the end-of-turn trap damage message showing "-----" instead of the move's name.
- **Sleep**: Fixed sleeping Pokémon still using moves on 64-bit builds (#81). This had the same root cause as the binding move bug.
- **Natures**: Fixed natures not affecting stats (#88). Since 0.1.0, the nature table was never loaded at startup, so every stat calculation (on capture, level-up, after battle, or PC withdrawal) treated natures as neutral, and the two-screen summary did not highlight the raised stat in red or the lowered stat in blue. Every save load now runs the game's post-battle stat recalculation on party Pokémon to correct existing saves, preserving current HP and fainted status while skipping Bad Eggs.
- **Summary Screen**: Fixed the two-screen summary screen's backdrop not scrolling and the Pokémon's shadow rendering solid black instead of light grey (#89). The port never incremented the ARM7 vblank counter that drives the backdrop scroll, and both the native and OpenGL 3D renderers drew translucent polygons as opaque when alpha blending was disabled.
- **Bad Egg Repair**: Added save-load repair for Bad Eggs left in the party and PC Boxes by the binding move bug, restoring each when its moves, Exp., and the Pokédex caught list uniquely identify a species (#84). Eggs with zero or multiple matches remain unchanged. Restored Pokémon retain their Exp. (and level), moves, PP, PP Ups, and held item, with a new nature, ability, and IVs, 0 EVs, and the player as trainer. Gender follows the Pokédex when only one gender has been seen.
- **Italian Poké Mart**: Fixed a crash when opening `Buy` at any Poké Mart in Italian Black and White, caused by the shop's window templates and item lists missing from the Italian cartridge address maps.
- **Easy Chat Word Input**: Fixed crashes in the Easy Chat word picker (interview answers, greetings, and Mail) on French, Spanish, and Italian Black. The word-group table was missing on French and Spanish, and every European cartridge now reads word lists longer than their English counterparts in full from the cartridge instead of truncating them.
- **Post-Catch Nickname Prompt**: Fixed `NO` staying highlighted instead of following the cursor after pressing `A` or `B` while the "Give a nickname?" prompt was still printing (#74).
- **Rotation Battles**: Added arrow-key navigation and selection highlighting to the previously mouse-only `Rotate Left` and `Rotate Right` buttons in the one-screen layout (#75).
- **Trainer Battle Intro Crash**: Fixed a crash at the start of trainer battles on 64-bit builds when "You are challenged by..." was skipped with A before the trainer's Poké Balls finished sliding in (#76). The intro freed the ball tray while its slide-in animation still ran.
- **Frame Stuttering on Older Windows Systems**: Fixed frame stuttering on Windows systems without a high-resolution timer (#71). The game now requests a 1 ms system timer and keeps it active when the window is hidden, minimized, or covered.
- **Level 100 Summary in Battle**: Fixed a crash when opening a level 100 Pokémon's summary from the battle party list.
- **Gyro Ball & Electro Ball**: Fixed a crash when Gyro Ball is used by, or Electro Ball is used on, a paralyzed Pokémon with Speed 3 or less.
- **Exp. After Destiny Bond**: Fixed a crash when a Pokémon faints after every Pokémon that faced it has already fainted (such as via Destiny Bond).
- **Battle Subway**: Fixed a crash when a Battle Subway trainer sends out a Ferroseed, Trubbish, Gothorita, or Electrode with no EV spread.
- **Other Crashes**: Fixed divide-by-zero crashes in the Musical (bonus split, score comparison, and dress-up pose), compatibility checker, survey research list, and field camera, as well as on spin tiles. Also fixed an action menu crash when a partner's position is empty.

## 0.2.9

Fixes a battle freeze after selecting a move (affecting Smart Trainers and other code mods), Windows frame stuttering, and the registered-items menu flash, while adding wide-screen sky clouds at the Pokémon League and the gender icon on the nickname screen.

### One-Screen Mode & UI
- **Pokémon League Sky**: Added a drifting cloud layer past the map edge at the Pokémon League on wide screens, filling the flat sky visible beyond the elevated grounds (#70). The clouds reuse the League battle cloud pattern and slow drift, tinted by time of day (white during the day, orange in the evening, and purple at night). Two-screen mode is unchanged.
- **Nickname Screen**: Added the male or female gender icon to the right end of the name field on the one-screen nickname screen across all three interface styles, and updated the preview to display the Pokémon in its actual form.

### Fixes
- **First-Move Battle Freeze**: Fixed a quarter- to half-second freeze and brief audio cutout right after selecting the first move of any battle (including wild battles) with the Smart Trainers mod installed (#71). Previously, `eidos_species_learns` re-read a species' level-up, TM/HM, and egg move data from the game files on every call, which Smart Trainers invokes across all 559 moves for each party Pokémon. Learnset lookups are now cached per species so the files are read once, speeding up any code mod calling `eidos_species_learns` with no mod update required.
- **Windows Frame Stuttering**: Fixed 30 to 75 ms frame hitches on 64-bit Windows while walking in the overworld and immediately after selecting a move in battle (#71). Frame pacing and internal loading waits (such as for move animations) previously relied on Windows' default 15.6 ms system timer tick, stretching waits as short as 2 ms into 15.6 or 31 ms delays. Waits now use Windows' high-resolution timer (Windows 10 version 1803 and later), while Linux, macOS, mobile, and console builds already used high-precision timing and are unchanged.
- **Registered Items Menu**: Fixed the original DS list flashing for 5 to 10 frames in the one-screen Y menu across all three interface styles (Kosmos, Plasma, and Harmonia) while sliding in, sliding out with B, or fading to a selected item such as the Town Map (#72). Previously hidden only while awaiting input, the native DS list now remains hidden for the full duration of the menu.

## 0.2.8

ROM hack and fan translation support, modding for custom Pokémon and battle effects, unlimited save slots, rebindable fast-forward, one-screen upgrades, faster loading, and major Switch and PS Vita speed-ups.

### Launcher
- **RecompLauncher Support**: Added `recomplauncher.json` to the root of the Windows and macOS standalone archives so RecompLauncher can automatically detect and launch eidos (thanks @elripalda, #49).
- **Official Mod Badges**: Synchronized `Official` mod badges in both the launcher and the in-game Mod Manager with the mod index (`katalogos` entries default to official unless marked otherwise, while third-party repository mods display the badge only when explicitly flagged as official).
- **Modified ROMs**: Modified dumps (ROM hacks, translations, other revisions) of a supported language now play. They unlock their game and language in `Profiles`, the launcher passes them to the game, and the game makes its data from them, preferring a verified dump of the same cartridge when one is present (#57). `Settings > ROMs` labels damaged or cut-short dumps `Damaged` and dumps of a language eidos does not play `Unsupported`, and the game still refuses both.
- **Disabled Profile Pickers**: Fixed disabled `Game` and `Language` pickers on the `Profiles` page not displaying their tooltips, which hid why they cannot be changed (add a ROM for the other game or another language in `Settings`), and fixed the `Game` picker truncating `(no ROM)` (#57).
- **Multiplayer Save Filtering**: Fixed the Home tab listing randomizer and multiworld saves created on the Multiplayer screen as single-player saves. They now appear only under **Your Games**, matching the title menu's Continue screen.
- **Post-Install Save Maintenance**: Legacy save import and save-slot cleanup now run immediately after a new engine version finishes installing rather than waiting for the next launcher restart, and the save list header now displays the total save count instead of `"of 8"`.
- **Window Scaling**: Scaled the launcher UI proportionally with the window so text, cards, sprites, and spacing keep their 1280×720 proportions at 1080p, 1440p, and 4K.
- **Layout & Scrolling**: Fixed short lists scrolling alongside long ones, kept the Settings `Save` button in view, slimmed scrollbars to fit cards, made the sidebar appear immediately during page loads, and eliminated the white startup flash.
- **Translated Mod Listings**: The `Mods` page shows each index mod's name and description in the selected profile's language (French, German, Italian, or Spanish) when the mod provides `name.<lang>` and `description.<lang>` lines, and falls back to its own name and description otherwise.

### Modding
- **Battle Revives**: Fixed battle revives (Revival Herb, Revive, and the like) ignoring the HP that a mod's `mon.revive` handler set, using the game's own amount instead.
- **Effectiveness Message Hooks**: Mod API v7 adds four raw hooks: `BTL_SERVER_FLOW_PushEffectivenessMessage`, `BTL_SERVER_FLOW_PushEffectivenessMessageList`, `BTLV_CORE_PrintSideMessage`, and `BTLV_CORE_PrintTaggedMessage`.
- **Custom Species, Forms & Cries**:
  - Mods can add new Pokémon species past `#649` (IDs `715`–`2047`) by raising `limit.species` in the manifest, complete with National and Unova Pokédex support (`eidos/tables/regional_dex.txt`), name/height/weight sorting and search, Pokédex entry pages, and search shape/letter grouping (`eidos/tables/pokedex.txt`; see `docs/game-tables.md`).
  - Custom species support alternate forms with dedicated stats, sprites, icons, and palettes, plus custom species and form cries via `eidos/tables/cries.txt` (`715 = 25`). Fixed a crash when sending a custom species into battle.
- **Custom Types & Type Chart**:
  - Mods can add new types past the base 17 (up to 30) by raising `limit.types`, defining type names in text bank 199, matchups in `eidos/tables/type_chart.txt`, and icons, Pokédex labels, move buttons, Hall of Fame effects, and UI colors in `eidos/tables/types.txt`.
  - Custom types render across battles, the Bag, the Summary screen, the PC Box, the Pokédex, and the Move Reminder. Battle handler tables and type-boosting held items (plates, incenses) accept `type=` by name (`type=fairy`) or ID, while `plate` and `drive` entries in `types.txt` configure Arceus/Judgment and Genesect/Techno Blast forms and types.
  - Fixed type chart overrides set by code mods via `type_chart_set` not applying at battle start.
- **Custom TMs & Machine Moves**:
  - Mods can add `TM96`–`TM122` via `eidos/tables/machine_items.txt`, assign TM/HM moves in `eidos/tables/machine_moves.txt` (`TM35 = 53`), and configure learnsets in each species record.
  - The Bag holds all 27 additional TMs, sorts them after base TMs with full numbering, and supports buying them in shops and teaching them from the party screen. Custom TM ownership is stored in a per-mod companion file alongside each save so base save files remain valid when the mod is disabled.
- **Parameterized & Combined Handlers**:
  - Mods can assign existing battle effect handlers to custom or built-in moves, abilities, and held items via `eidos/tables/ability_handlers.txt`, `move_handlers.txt`, and `item_handlers.txt`, while overriding handler parameters such as target stat and stage delta, inflicted status condition, trigger chance, damage/stat multiplier, tested type, HP fraction, and weather effect (e.g., `165 = 22 stat=spatk stages=-2`).
  - Up to four non-conflicting built-in handlers can be combined on a single move, ability, or item using `+`, each with its own parameters (e.g., Intimidate on Sp. Atk plus Drizzle: `22 = 22 stat=spatk stages=-2 + 2`). Supported parameter keys and state slots (`work`) are documented in `handler_params.json`.
- **New Battle Effects**: Added five Gen 6 battle effects assignable by name in `eidos/tables/move_handlers.txt`: `misty_terrain`, `flower_shield`, `crafty_shield`, `fairy_lock`, and `geomancy` (e.g., `571 = misty_terrain`), complete with localized battle messages in text banks 14 and 15.
- **Move Animations, Scripts & Sounds**: Mods can remap move animations via `eidos/tables/move_anims.txt` (`53 = 85`, with custom moves defaulting to their handler's animation), provide custom battle animation scripts at `a/0/6/6/<move id>` (including move IDs past `560`), play custom sound effects on the sequence's sound player, and loop-preview any move animation with `eidos --preview-move <id>` in the last-used layout.
- **Trainer, Shop, Healing & Icon Tables**:
  - **Trainer Overrides**: Configure IVs, EVs, nature, shininess, friendship, and ability for individual trainer Pokémon via `eidos/tables/trainer_mons.txt` (e.g., `164.0 = ivs=31,31,31,31,31,31 nature=jolly shiny=1`), and fixed mods receiving the wrong second opponent in tag and multi battles.
  - **Shops**: Override Poké Mart inventories and Battle Subway BP prize lists via `eidos/tables/shops.txt` (`mart.5 = 1 2 3 50`).
  - **Item Healing**: Configure item and held-berry healing past the 252 HP record limit via `eidos/tables/item_heal.txt`, supporting fixed values up to `65535`, max-HP fractions (`1/2` to `1/16`), `full` restoration/revives (`600 = hp=500`), and held-item heal amounts (`155 = held_hp=300`), capped at missing HP.
  - **Icon Palettes**: Assign party and box icon palettes via `eidos/tables/icon_palette.txt` (`<icon index> = <palette> [<female palette>]`), and updated the one-screen party and Bag screens to read modded icon tables and items past ID `627` (`limit.items`).
- **Localized Mod Text & Fallbacks**: Mods can ship per-language text banks at `a/0/0/2/<bank>.<lang>.msg` (`en`, `fr`, `de`, `it`, `es`) that override `<bank>.msg` line by line, and declare their default text language with `lang` in the manifest. When running on a cartridge of another language without a dedicated translation, grammar-inflected battle and item lines automatically fall back to a matching base-game template (via the move's handler, `TM95`, `Flame Plate`, `Douse Drive`, or `eidos/tables/text_from.txt`) with the modded name substituted.
- **Minimum Version Enforcement & Test Saves**: Mods can require a minimum engine version with `eidos = X.Y.Z` in `eidos_mod.txt` (with supported tables and keys cataloged in `features.json`), and `eidos --test-saves <folder>` runs against an isolated copy of the profile's save and settings without modifying player saves.
- **Custom Poké Balls**: Added `eidos/tables/balls.txt` (`<item> = <base ball item> [ball=26..255] [key=value ...]`) so mods can add new balls or tune existing ones with keys `ratio`, `per_turn`, `type`, `type.2`, `level`, `turns`, `heal`, `friendship`, `friendship_bonus`, `particles`, `sprite`, and `icon`. Added balls store their ID in the Pokémon's own ball byte so they travel with the Pokémon with no extra save file, and unknown balls show as a Poké Ball with the mod off. Added items in the Poké Ball pocket appear in the battle Bag.
- **More Battle Effects**: Added named effects from later games for `move_handlers.txt` and `ability_handlers.txt`, along with new handler keys `accuracy`, `power`, `damage`, `turns`, and `form`. New move effects cover contact-punishing protection (`spiky_shield`, `kings_shield`, `baneful_bunker`), type effects (`freeze_dry`, `flying_press`, `trick_or_treat`, `forests_curse`), terrains (`grassy_terrain`, `electric_terrain`, `psychic_terrain`, alongside `misty_terrain`), and `sticky_web`, `electrify`, `ion_deluge`, `powder`, `throat_chop`, `laser_focus`, `stomping_tantrum`, `spectral_thief`, `parting_shot`, `topsy_turvy`, `strength_sap`, `belch`, `burn_up`, `shore_up`, `pollen_puff`, `fell_stinger`, `rototiller`, and `magnetic_flux`. New ability effects add `parental_bond`, `stance_change`, `protean`, `grass_pelt`, `pixilate`, `aerilate`, `refrigerate`, `galvanize`, `gale_wings`, `tough_claws`, `strong_jaw`, `mega_launcher`, `bulletproof`, `fur_coat`, `magician`, `cheek_pouch`, `symbiosis`, `sweet_veil`, `flower_veil`, and `aroma_veil`. Each effect shows its own battle lines, building them from the game's lines of the same shape in the game's language. See `docs/battle-handlers.md`.
- **Move Kinds**: Added `eidos/tables/move_kinds.txt` to mark moves as bite, pulse, ball, punch, sound, powder, or one-hit moves so abilities such as Strong Jaw, Mega Launcher, and Bulletproof also act on a mod's moves.
- **Forms Past 31**: Added support for Pokémon forms 32 to 255. The per-mod file beside each save stores the real form while the save's own record holds form 0, so the Pokémon is in form 0 with the mod off. Battles, the party, the PC, the Summary screen, and the Pokédex show the real form, while traded Pokémon and battle videos keep form 0, and Hall of Fame entries and Musical photos do not hold these forms yet.
- **Wild Forms**: Added `eidos/tables/wild_forms.txt` to set the form of a wild encounter slot (`77.grass.3 = 40`, `77.surf.* = 33`, `12.fishing.0 = 2 season=winter`).
- **Particle Limits**: Added `eidos/tables/particles.txt` to raise a particle file's emitter and particle counts (`735 = emitters 48 particles 8000`), and raised the number of particle files move scripts can hold at once. Judgment and Techno Blast pick their animation variant by the move's type so an added type's plate or drive can have its own look, and `color` in `types.txt` tints it.
- **Mod Sound Memory**: The sound heap grows to fit a mod's sound effects, so each sound player gets the memory it needs.
- **Mod Words per Language**: Added per-language mod strings so mods can ship their own words in `strings.<lang>.txt` and a translated name in `name.<lang>`. Rules use them with `@key`, and code mods use `string_get`. See `docs/mod-strings.md`.
- **Mod Messages and Questions**: Updated mod messages to show in the field and in battle in the window's own font with accented letters and word wrap. Mods can ask the player a yes/no question (`ask <text> [<tag>]` in rules, `confirm_ask` for code mods) and get the answer in `confirm.done`.

### One-Screen Mode & UI
- **Effectiveness Colors**: Battle messages about type effectiveness are now colored by the hit's exact multiplier: blue for 4×, green for 2×, light red for ½×, dark red for ¼×, and beige for moves that have no effect (`Extras > Effect colours`, on by default). Since the game prints the same message for 2× and 4× hits, the color is the only way to tell them apart. Light message boxes use deeper versions of the same colors.
- **Widescreen Battle Transitions**: Battle transitions now fill displays wider than the DS by extending the effect instead of stretching the DS picture. The middle looks the same as on the DS, and the effect carries on to the window's edges: the cave band and tile flips repeat sideways, the water ripples spread across real water, the shatter and spin effects break the whole widened field, and the trainer and legendary cut-ins carry their lines, flashes, and backgrounds out to the edges. Both renderers draw it, OpenGL and Native (SDL GPU).
- **Title Menu Logo**: Fixed the logo on the Kosmos title menu overlapping the top-corner `MODS` tag on small screens (such as the PS Vita at 960x544) when the menu has six rows. The logo now scales down slightly to sit below the tag without shifting the rest of the menu.
- **Story Cutscenes**: Fixed characters popping in, disappearing, and teleporting on screen across 45 story cutscenes on displays wider than the DS. Characters now walk on and off screen, enter doorways, or are already in place before the scene begins (#66).
- **Adjacent Zone Visibility**: Fixed characters in neighboring zones (such as Pinwheel Forest viewed from Nacrene City) appearing only after crossing the zone boundary on displays wider than the DS, while characters in the previous zone vanished. Characters in both zones now remain visible across the border (#69).
- **Map Edges**: Fixed empty sky showing past the edge of the one-screen overworld on wide displays (21:9 and 32:9). Neighboring maps now load across the wider view, and gaps beyond the map grid are filled with non-walkable terrain built from native map tiles on Route 4 (sand, fence line, raised road, hills, and coast with foam), Route 8 (water), Route 10 (hilltop), Route 12 (trees and open ground west of the gate), Routes 15 and 16 (mountain), and Anville Town (forest, cliffs, and rocks on both sides). At Driftveil Drawbridge, the camera stops at the map edge instead. Two-screen mode is unchanged (#70).
- **Hall of Fame**: Rebuilt the one-screen Hall of Fame across all three interface styles (Kosmos, Plasma, and Harmonia) with full-window type effects, Pokémon at up to 4× DS scale, and a persistent party-wide heading. Replacing the sequential parade, the champion scene renders the rotating Poké Ball across the window and reveals the entire party around the trainer at once 1.5 seconds after the congratulations text (the DS shows its first Pokémon after 9 seconds), with each Pokémon playing its idle animation. When the party includes a starter or one of its evolutions (Snivy, Tepig, or Oshawott line), the trainer and that Pokémon stand in front of the other five in a darkened back row. The two-screen layout retains the original scene.
- **Tag Log**: Added the C-Gear Tag Log to the one-screen layout across all three interface styles (Kosmos, Plasma, and Harmonia). It displays the passer-by list (trainer icon on their color, greeting, and research rank) alongside the selected passer-by's profile: work, hobby, play time, home region, Easy Chat phrase, times thanked, passers-by count, pass-by time and activity, trainer portrait, and location on the Unova map. `A` thanks the selected passer-by, `Y` writes a message to passers-by, and `B` goes back. In Plasma, the profile opens as a slide-in sheet over the list (`A` opens it, `B` closes it). Pass Powers are not yet available from this screen.
- **C-Gear Help**: Added the 12-page C-Gear help manual to the one-screen layout as a card displaying the game's original icons and text. `L` and `R` turn pages, and `B` closes the card.
- **C-Gear Sheet**: Replaced the second `C-GEAR` tile (which opened a floating DS touch screen over the field) with a power tile (`C-GEAR`, `On`/`Off`) and `SURVEY RADAR`, `TAG LOG`, and `HELP` tiles. In Kosmos, the sheet now opens below the `C-GEAR` button to match Plasma and Harmonia, preventing the fast-forward badge from overlapping its last tile.
- **Prepare Battle Assets**: Added a first-launch step after the style chooser that builds the 3D models for every real-map battle (179 models, 41 MB), so the first battle in each place starts faster. Available on all platforms.
- **Maps**: Redrew the Town Map, the Pokédex `AREA` map, and the Entralink map from game data at window resolution instead of copying the DS screen. The Town Map has its own colors in Plasma.
- **PC Boxes**: Rebuilt PC box messages, lists, and `YES`/`NO` prompts from the game's own text. The Summary and the Bag opened from a box now use their one-screen versions.
- **Pokédex Search**: Rebuilt search marks and body shapes from game data, listed every choice, and fitted the page to small windows.
- **Online Screens**: Added one-screen versions of the Wi-Fi login and connection error, the C-Gear's `ONLINE` page, and the `GAME SYNC` scene in all three interface styles.
- **Name Entry & Dowsing Machine**: Rebuilt the name entry prompt and the Dowsing Machine from game data.

### Controls & Input
- **On-Screen Controller**: Added a multi-touch controller overlay for Android and iOS with a virtual stick and `A`, `B`, `X`, `Y`, `L`, `R`, `SELECT`, and `START` buttons, toggled from the `Show controller` button on the bottom hint bar. Off by default, it saves its state separately for battles and other screens, matches the active UI style (Kosmos, Plasma, or Harmonia), and shifts upward in battle so battle touch controls stay accessible.
- **In-Game Settings**: The field menu's `OPTIONS` now opens the full `Settings` screen so controls can be rebound without returning to the title menu. A new `Game` tab holds the base-game options (`Text speed`, `Battle scene`, `Battle style`, `Sound`, `Save before IR`), applying changes immediately without a `CONFIRM` step. `Mods` and `Network` remain on the title menu.
- **Bag and PC Box Key Repeat**: Fixed single presses jumping two or three rows by raising the initial repeat delay from 6 frames (100 ms) to 15 frames (250 ms), keeping the scroll speed unchanged (#55, #50).
- **Fast-Forward Toggle & Rebinding**: Added a rebindable `Fast-forward` control for keyboard and gamepad to `Settings > Controls` (defaults: `Tab` and right stick click), along with `Fast-forward mode` (`Hold` or `Toggle`) and `Fast-forward speed` (`2x`, `4x`, or `Max`) settings (#51, #58).

### Saves
- **Unlimited Save Slots**: Removed the 8-slot limit on single-player and Multiplayer-screen games as well as the 32-session limit on hosted co-op games. Starting a `New Game` always allocates a fresh slot without prompting to overwrite an existing save.
- **Dedicated Multiplayer Save Directory**: Randomizer, multiworld, and Archipelago runs started from the Multiplayer screen are now stored in a dedicated `games/` subdirectory rather than occupying single-player save slots.
- **Automatic Save Folder Compaction**: On startup, the engine organizes the `saves` directory by moving incomplete files from unsaved New Games into `unreadable/` (preserving them without deletion) and renumbering valid save slots sequentially without gaps or overwrites. Interrupted compactions resume cleanly on the next launch.
- **Per-Save Mod Data & Extended Pokédex Flags**: Mod data files and seen/caught Pokédex flags for custom species past `#672` (`saves/mods/<mod folder>.dex/`) are now stored per save slot and move alongside their save during compaction, keeping base `.sav` files compatible with vanilla tools and migrating legacy mod data automatically.
- **Co-op Save Restore**: Added `Restore From Your Save` to the Play Together screen to copy the save shown on the title screen's Continue card into a selected co-op game and host it. The original save is left as it is, the co-op game's previous save is backed up alongside it, and other players' saves in that game remain untouched.

### Interface Text
- **Concise UI Copy**: Tightened descriptions and prompts across Settings, Multiplayer, first-run setup, the in-game Mod Manager, and the desktop launcher, removing help lines that merely restated their label.
- **Settings Translations**: Translated the Settings screen and the Multiplayer screen's help into French, German, Italian, and Spanish.

### Real-Map Battles
- **Colosseum**: Completed the Union Room Colosseum for one-screen link battles, adding the missing south wall with slanted corners and a recessed entrance passage over the entry mat to close the open void.
- **Liberty Garden**: Completed battle geometry on the island, extending the dirt banks down to the water ledge to close missing inland faces where water showed behind the rim. The previously single-sided ferry gangway now has full thickness (plank edges, beam, posts, and underside on both sides), and matching glass panes sit directly behind each ferry window opening to close gaps at the corners where angled views exposed the empty hull around the recessed glass.
- **Camera Clearance**: Fixed placed objects (such as Celestial Tower gravestones, houses, benches, and the Liberty Garden ferry) popping in and out or exposing hollow interiors when clipped by the battle camera's spherical clearance cutout. Placed objects are no longer clipped and are instead hidden whole for the entire battle only when a battle camera starts inside or right beside them. Building doors are now hidden together with their buildings rather than left standing alone, while map walls still clip as before.
- **Generated Wall Shading**: Fixed diagonal shading seams on generated back faces mirrored from vertex-colored geometry (previously flattened to one averaged color per triangle instead of preserving the source's per-vertex gradient), affecting the Driftveil Gym lifts and arrow signs, Opelucid Gym statues, Village Bridge street lamps, Abundant Shrine house roof, and a round-ended building in Undella Town.
- **Memory Use**: Reduced peak memory for building battle maps. Route 3, the largest one measured, needs 119 MB instead of 190 MB, with identical output. The previous battle's map is freed before the next one loads.

### Engine & Performance
- **Frame Skipping Under Load**: Skips rendering frames dropped from display (up to three in a row) when the game falls two or more frames behind, improving performance on slow hardware. Game logic still runs every frame.
- **Software 2D Compositor**: Optimized the software 2D compositor with pixel-identical output: it decodes text layers one scanline at a time, skips layers and sprites with no pixels on a scanline, and copies unoccluded opaque 3D pixels directly. Overworld frame composition on the PS Vita build takes about a quarter of the previous time (22 ms to 6 ms in Vita3K).
- **Software 3D Rasteriser**: Optimized the software 3D rasteriser with pixel-identical output: it steps depth, colour, and texture coordinates exactly along each span instead of dividing per pixel, and 32-bit ARM performs division via a floating-point estimate with exact correction. Title screen 3D rendering on the PS Vita build takes about a fifth of the previous time (103 ms to 21 ms in Vita3K).
- **Main Menu**: Drawing the menu after the title takes about a third of the CPU time it did.
- **2D Backgrounds**: Backgrounds that the CPU draws, such as the second screen behind battle messages and Harmonia's Pokédex, are drawn again only when they change.
- **C-Gear Tiles**: Fixed `ONLINE` and `WIRELESS` in the one-screen C-Gear menu opening another app, or nothing, when the C-Gear's hexagons had been rearranged.
- **2D Drawing**: Screens that the CPU draws, such as the title screen, cost less processor time.
- **File Reads**: Small game data files are read from storage once. The battle screen opened one every frame, and the menu after the title opened every save file several times a frame.
- **One-Screen Interface**: See-through panels, the dimmed screen behind the menu, and battle messages take less CPU time to draw.
- **Battle Start Stutter**: Textures for real-map battles are prepared in the background. With the OpenGL renderer they are sent to the GPU over several frames, starting at the encounter.
- **Data Files**: Game data files stay open between uses. Loading a battle opened about a hundred files on consoles.
- **Dual-GPU Laptops**: Windows laptops with two graphics chips now run the game on the faster one.
- **Saved Battle Models**: Fixed 64-bit and console builds keeping outdated battle models after an update.
- **Game Data Read-Ahead**: Fixed up to 40 ms stalls (two dropped frames) when first opening the field menu, Bag, Pokédex, Trainer Card (and its flip), or first battle while loading graphics and text from disk. On PC and mobile, a low-priority background thread now reads the game data directory (~200 MB) into the OS file cache at startup and after switching `VERSION`. On a cold PC cache, every first visit drops under 11 ms with no startup penalty. Switch and PS Vita builds are unaffected because neither platform caches files in memory. Set `EIDOS_NO_READ_AHEAD=1` to disable it.
- **3D Pipeline Precompilation**: The `Native` renderer (Direct3D 12, Vulkan, and Metal) now precompiles all 32 of its 3D pipelines at startup instead of on first use.

### Consoles
- **PS Vita Overworld**: Fixed the PS Vita build stopping after the main menu: builds made without a ROM image treated 28 function pointers in the game's graphics loader table as data, causing the Vita to execute the original DS code behind them. The overworld now loads and runs.
- **PS Vita Menu Screens**: Fixed the Bag and party screens crashing the PS Vita build in the Vita3K emulator because the field menu screen table stored each screen's data address as a raw DS address (caught only by a console's fault handler). Also fixed per-frame invalid memory accesses in the Pokédex list and Hall of Fame from the same cause.
- **PS Vita Battle Background**: Fixed battles on the PS Vita build rendering on a black background when one-screen mode requested the real-map scene (unsupported by the Vita renderer) and hid the native battle background. Battles there kept the original background until real-map battles were added (below).
- **Real-Map Battle Fallback**: Fixed one-screen battles rendering on a black background instead of falling back to the `Original` battle backdrop when the real-map scene fails to build (for example, on a console without enough memory for a large zone's map).
- **PS Vita Memory, Clocks & Cores**: The PS Vita build requests the extended memory budget (about 365 MiB instead of 256 MiB), runs the CPU at 444 MHz with maximum bus and GPU clocks, and uses all three application cores for rendering (previously one). Fixed a post-title-screen crash caused by undersized thread stacks.
- **Console Network Calls**: Fixed native console builds linking the port's network code against the game's GameSpy `connect`, `recv`, `send`, `shutdown`, `socket`, and `inet_addr` symbols instead of system networking functions, which broke multiplayer, the in-game Mod Manager, and all other network features on PS Vita.
- **PS Vita Mods & Online Play**: Bundled Mbed TLS in the PS Vita build so the in-game Mod Manager can fetch the mod index and install mods over HTTPS, and multiplayer can connect to TLS relays. Because code mods are unsupported on PS Vita, the Mod Manager lists only mods without code. Tested in Vita3K only.
- **Nintendo Switch TLS**: Fixed TLS connections failing to initialize on Nintendo Switch, which blocked the in-game Mod Manager (mod list and downloads) and TLS relays. Replaced `/dev/urandom` (unavailable on Switch) with the console's native random number source. Tested in the Ryubing emulator only (mod list loading and installation verified).
- **Play Together Clipboard Buttons**: Removed the `Paste` button next to the join code field on the Play Together screen and the `Copy` button beneath the lobby join code on Nintendo Switch and PS Vita, as neither platform has a shared system clipboard. The join code field now spans the full width.
- **PS Vita GPU 3D**: Added GPU-accelerated 3D rendering for the PS Vita build, enabled by default (add `EIDOS_VITA_GPU3D=0` to `ux0:data/eidos/env.txt` for CPU 3D rendering). The one-screen layout renders the overworld, title screen, and main menu full-window instead of at the CPU rasteriser's DS resolution, reaching 100% speed and 60 FPS in the overworld on the Vita3K emulator (up from 60-70% speed and 16-20 FPS, not yet measured on a console). Edge marking is not rendered, and scenes with fog fall back to the CPU rasteriser.
- **PS Vita Real-Map Battles**: Enabled real-map battles on the PS Vita build by default. Tested in the Vita3K emulator only. Choose `Original` under `Settings > Extras > Battle backdrop` to turn them off.
- **PS Vita Camera & Maps**: Fixed the camera zooming to the wrong spot after `START` on the title screen and black screens on map changes, caused by about 390 numbers being treated as memory addresses.
- **Console Icons**: Added app icons for the Switch and the PS Vita, and PS Vita LiveArea art.
- **Nintendo Switch Speed**: Reading the 3D picture back from the GPU no longer waits once per row. In an emulator the field went from 50% to 100% game speed (#67).
- **Nintendo Switch Sound**: Fixed the sound stopping for good when the game ran slow, which left the title screen unresponsive.
- **Nintendo Switch Battle Maps**: Fixed real-map battles in large outdoor areas, such as Route 3 and Pinwheel Forest, falling back to the `Original` backdrop. The game could use only half of its memory, and now takes 1 GB when the console has it to spare.
- **Nintendo Switch Edges**: Fixed the left and right sides of the wide view showing too bright.
- **Nintendo Switch Saves**: Fixed saves on the Nintendo Switch silently failing to overwrite an existing save even though the game reported saving. Because the Switch refuses to rename a file over an existing path, eidos's write-and-rename updates failed for saves, `firmware.bin`, and settings. File replacement now uses a three-step swap (rename the old file aside, move the new file into place, then delete the old copy), so the game still finds an intact copy on the next launch if interrupted between steps. The PS Vita build uses the same swap.
- **Console First-Run Setup**: Fixed the first-run ROM setup screen on Nintendo Switch and PS Vita accepting only keyboard, mouse, and touch input, which prevented pressing buttons on a docked Switch. It now supports controller input (D-pad selects buttons, `A` confirms, `B` goes back) and launches directly into the game once game data is written, matching its automatic ROM detection (modified-ROM notices still wait for `A`).
- **Mobile & Console Version Switching**: Added the title menu's `VERSION` button on Android, iOS, Nintendo Switch, and PS Vita. Consoles detect the other version's `.nds` ROM in the eidos folder (`sdmc:/switch/eidos/` or `ux0:data/eidos/`). Saves, mods, and settings from the legacy single `profile` folder are copied once into the matching game's profile, leaving the original folder intact.

### Fixes
- **Leaving a Co-op Game**: Fixed saving after selecting `Leave` on the Multiplayer screen overwriting the player's single-player save with co-op progress instead of writing to the co-op save. `Leave` now saves the co-op game first and returns to the title screen to reload the player's single-player save.
- **Double Battle Targets**: Fixed the one-screen target picker falling back from on-sprite markers to a list menu after an opposing Pokémon faints, with the fainted Pokémon listed first (#60).
- **Move Order in Plasma and Harmonia**: Fixed the summary screen ignoring `A` and clicks on moves in the Plasma and Harmonia styles, preventing move reordering (#59).
- **Two-Screen Settings Rows**: Fixed overlapping or truncated labels and choices in two-screen `Settings` (`Screen layout`, `Interface style`, `Fast-forward mode`, `Fast-forward speed`, `Map transitions`) by switching rows that overflow their columns to steppers.
- **Plasma Fast-Forward Badge**: Fixed text overflowing the slanted edge and widened the badge.
- **Type Tag Colors**: Fixed Electric, Ice, Ground, and Steel type tags and the PAR and FRZ status badges rendering without their colors in Plasma (white) and Harmonia (light blue).
- **Illusion**: Fixed the one-screen battle HP box and command prompt to show the disguise instead of the real Pokémon.
- **Stance Change and Protean**: Fixed Stance Change and Protean so they change form or type before the "used" line, as in later games.
- **Small Font**: Fixed accented capitals (such as È) in the small font to draw the right letter.
- **Rule Mod State Across Saves**: Fixed rule mods (such as Nuzlocke) retaining the saved state from the save active at launch after selecting another save, a New Game, or a multiplayer game on the title screen, which allowed repeat Nuzlocke catches in already-used areas and overwrote one save file's state with another's.
- **Mod Sound Names**: Fixed sound effects from mods with spaces in their names so they play by name (`Fairy Type:zap`), and stopped two mods with the same name from sharing sound keys.
- **Effect Backgrounds**: Fixed battle effect backgrounds (such as Psychic's) showing as black in the one-screen layout.
- **Hall of Fame**: Fixed the champion scene in the one-screen layout showing a green box.
- **Two-Screen 3D Scenes**: Fixed the Hall of Fame's type effects and the 3D demos flickering to black on one screen every other frame.
- **Title Menu Logo**: Fixed the missing game logo on the one-screen title menu in Kosmos without a save, and in Harmonia with a save or on short screens (PS Vita, iPhone 15 Pro Max). The logo now stays at the top with the menu centered in the remaining space below (rather than directly under the logo), and moves beside the `CONTINUE` card when a save's rows leave no room above it.
- **Tag Log**: Fixed a crash when opening the C-Gear Tag Log (the port lacked the DS cache function `DC_FlushAll`, which it calls after loading its graphics).
- **Move-Forget Screens**: Fixed cursor navigation and selection highlights on the one-screen move-forget screens (#63). On the summary screen, pressing `UP` from the new move or a right-column move now moves directly to the move above without briefly highlighting another slot. In battle, the new move, `FORGET`, and `BACK` now highlight under the cursor, and choosing a move to forget no longer highlights other move slots in place of the yes/no prompt.
- **Pokédex Search**: Fixed layout and input issues on the one-screen Pokédex search page (#64). Restored cursor row highlighting, single-column scrolling lists matching the DS (`LEFT` and `RIGHT` turn pages), body-shape icons in the previously empty `FORM` list, `START` to run searches, and the search message and progress bar while a search runs.
- **Badge Card**: Fixed the badge sprite on the badge card overflowing its icon frame onto the message text (#65). Sprites larger than a standard item icon are now cropped to the badge and fitted inside the frame across all three interface styles.
- **Badge Cut-In**: Receiving a badge in the one-screen layout now plays the native cut-in animation (the League emblem, the badge case opening, and the badge slotting into place) at DS viewport size instead of a static showcase, followed by the badge card over the message (#65).
- **First-Launch Flicker**: Fixed the main menu flashing before the style chooser.
- **Season Change**: Fixed the season's name showing as a black screen in the one-screen layout.
- **Wi-Fi Features**: Fixed features that cannot connect stopping the game. They now show the game's connection error.
- **Pokédex Labels**: Fixed type tags covering a Pokémon's name, and added the season's name.
- **Plasma Menus**: Fixed the six party rows of the X menu overlapping the band in small windows, and the color strip on `WIRELESS` tiles not following the slanted corner.
- **OpenGL Edge Artifacts**: Fixed thin stray lines appearing above characters and on some surfaces in the OpenGL renderer where anti-aliasing sampled texels outside the polygon (#62).
- **Pinwheel Forest Rails**: Fixed a stray blue strip at the end of the rails and a trainer's feet clipping beneath the grass in real-map battles (#62).
- **Pond Reflections**: Fixed ponds splitting into two colors along a sharp straight seam in real-map battles (#62).

## 0.2.7

Hotfixes, in-game Mod Manager, standalone version switching, and RetroAchievements integration.

### One-Screen Mode & UI
- **Redesigned On-Screen Keyboard**: Text prompts across Settings and Multiplayer (names, room codes, mod options, and passwords) now open a themed on-screen keyboard supporting up to 64 characters, uppercase/lowercase, symbol and QWERTY layouts, a movable cursor, and masked password input with a `SHOW` toggle.
- **Consistent UI Scaling**: Normalized one-screen UI scaling across all window resolutions to match the proportions at 1280×720 (using 3× scale at 1920×1080 and 4× at 2560×1440 instead of overscaling by 25–33%).
- **In-Game Mod Manager**: Added a standalone Mod Manager accessible via the top-left `MODS` button on the title menu (enabled by default on mobile, consoles, and standalone desktop runs). Styled to match the active UI theme, it lets you toggle installed compatible mods and browse, install, update, or uninstall mods from the official index with full download verification.
- **In-Game Version Switcher**: Added a `VERSION` button to the title menu (between `MODS` and the style chooser) to switch between Pokémon Black and Pokémon White without restarting; if the other version's data is not yet installed, you are prompted to select its ROM and extract it in place.
- **Pokédex Registration Screen**: Catching a new species for the first time now opens the active UI style's native Pokédex view, animating the reveal of its category, type, height, weight, and Pokédex entry while incrementing the `OWN` counter in sync with the game. Previously caught species proceed directly to the nickname prompt.
- **Pokémon Musical Dress-Up**: Added full keyboard/controller and pointer navigation across all three UI styles for the Nimbasa City Musical dress-up screen (#44).
- **Dowsing Machine Auto-Hide**: The Dowsing Machine HUD card now slides out of view during dialogue and cutscenes and positions itself below the fast-forward badge (#50).
- **Screen Pillarboxing**: Viewport borders beside 4:3 2D screens and after soft resets now render pure black rather than retaining the grey tint of the last screen fade.
- **Pokémon White Title Backdrop**: The one-screen title menu now uses Pokémon White's light checkered background when playing White instead of defaulting to Black's dark backdrop.

### Standalone & Launch Options
- **Standalone Mode by Default**: Launching `eidos` directly without the desktop launcher now enables standalone mode automatically, exposing the in-game Mod Manager and version switcher (`--standalone`, replacing `--mods`, forces this mode for third-party frontends).
- **CLI Version Selection**: Added `--game black` and `--game white` flags to boot directly into a specific version, defaulting to whichever version was played last.
- **Side-by-Side Game Data**: Pokémon Black and Pokémon White now store their extracted game data separately, so adding a second ROM (via `--rom` or the in-game `VERSION` button) no longer overwrites the first version's data.
- **Unified Launcher & Standalone Profiles**: Standalone runs now share the launcher's `Black` and `White` profiles—settings are shared across both versions, while each version maintains its own save slots and mod loadouts, staying in sync whether you launch directly or through the launcher. Existing saves from older standalone installs are imported automatically into available save slots (#29).
- **Display Flags Without `--window`**: Fixed display and layout flags (such as `--fullscreen` or `--layout one`) failing to create a window unless `--window` was also passed.
- **Standardized Release Asset Names**: Renamed launcher installers to `eidos-setup-windows.exe`, `eidos-macos.dmg`, and `eidos-linux-x86_64.AppImage`; standalone archives to `eidos-standalone-<version>-<platform>`; and console packages to `eidos-nintendo-switch.zip` and `eidos-psvita.vpk`.

### Multiplayer
- **Lobby Start Button**: Fixed the host's `Start` button remaining disabled in the one-screen lobby even after all players readied up.
- **Clipboard Code Paste**: Added a `Paste` button to the Join box on the Play Together screen that immediately joins using a room code, server `host:port`, or invite link from your clipboard.

### Modding
- **Mod API v7**:
  - **Custom Settings Tabs**: Mods can register dedicated tabs in the Settings menu featuring non-persisted password fields, action buttons, and dynamically updated status rows (used by the RetroAchievements mod for account sign-in).
  - **Network, Clock, Hash & Toast Services**: Mods can perform HTTPS requests, query the system clock and active ROM's RetroAchievements hash, and display theme-styled toast notifications.
  - **National Pokédex & Wonder Cards**: Added APIs to unlock the National Pokédex and inject one-time Wonder Cards into the player's save.
- **DS Extended Heap Mapping**: Mapped the DS extended heap to its exact hardware memory addresses so memory-inspection mods and RetroAchievements runtime checks resolve pointers at expected offsets.
- **TLS Root Store**: Expanded HTTPS certificate verification for mod downloads and web requests to trust the full Mozilla CA bundle rather than only GitHub endpoints.
- **64-Bit Mod Return Values & Logging**: Fixed native engine calls from WAMR code mods always returning `0` on 64-bit builds (restoring randomizer and Archipelago mods), and fixed `--mod-log` producing empty log files on 64-bit targets.
- **Version-Specific Mods**: Mods declaring `game = black` or `game = white` in their manifest are now prevented from loading in the opposite version and appear as `Unavailable` (with the required version noted) in both the in-game Settings and the launcher.
- **Launcher Mod Updates**: Fixed the launcher caching initial metadata indefinitely for index mods published without an explicit version number, allowing new releases to be detected.

### Real-Map Battles & Spot Editor
- **Gym Statue Pedestals**: Grounded statue pedestals in Striaton and Nacrene Gyms so their top surfaces no longer float detached from their bases.
- **Nuvema Bedroom Battles**: Removed the rival's floating `!` emote icon above the player's bedroom and resolved z-fighting on the ruined bedroom rug during the opening battles.
- **Props on Rebuilt Furniture**: Props placed atop reconstructed indoor furniture now rest properly on the rebuilt surface; restored Striaton Gym's counter geometry with the cash register seated on top.

### Fixes
- **Post-Catch Nickname Transition**: Eliminated screen flickering and ghosted Pokémon afterimages following a catch, preserved button presses during fade-in, removed a two-second black-screen delay before the nickname prompt, and prevented the dialogue box from disappearing for a single frame after selecting `NO`.
- **Kosmos Pokédex Transitions**: Fixed multi-step fade transitions repeatedly capturing and releasing frame snapshots when flipping pages in the Kosmos Pokédex.
- **Relay Connection Errors**: Fixed failed hosting attempts from **Your Games** (when the relay is unreachable) dropping into a duplicate games list without explanation; the menu now stays on the Play Together screen and displays an error message.
- **Plasma C-Gear Notice**: Fixed the C-Gear warning text before the Continue screen being truncated and overlapping below its confirmation prompt in the Plasma style.
- **HM Move Deletion Warning**: Restored the `"HM moves can't be forgotten now."` prompt on the one-screen move-forget screen so attempting to overwrite an HM no longer appears unresponsive (#54).
- **C-Gear First Boot Cutscene**: In one-screen mode, receiving and activating the C-Gear at Fennel's lab now expands the top-bar C-Gear drawer to play its channel-activation sequence and resumes dialogue immediately once it closes, replacing the previous silent pause while the animation ran on the hidden bottom screen (#13).
- **Mod Settings Controls**: Styled boolean mod settings with standard `Off`/`On` toggle buttons, removed step arrows from text input rows, and preserved cursor focus on the edited option after closing a prompt instead of jumping back to the first row.
- **ROM Replacement Cleanup (64-Bit)**: Fixed ROM re-extraction leaving behind a partially deleted `extract.old` directory that caused subsequent extractions to fail.
- **ROM Verification Errors**: Fixed ROM validation error messages referencing Pokémon Black when rejecting an invalid Pokémon White ROM.
- **Bottom-Bar Key Hints**: Fixed clicks and taps on bottom-bar key hints passing through to the underlying screen (such as clicking `Back` in the style chooser inadvertently returning the title menu to the title screen).

## 0.2.6

Overhauled 3D battle scenes, expanded multiplayer and randomizer/Archipelago support, Mod API v6, and bug fixes.

### Real-Map Battles & Spot Editor
- **3D Props, Buildings & Interiors**:
  - Replaced flat billboard sprites with full 3D models and native ground shadows for rocks, living-room pouffes, Dreamyard bottles, warp pads, the Pokémon League plaza gate, and Relic Castle vases.
  - Added separate 3D door models to houses, labs, and Pokémon Centers so doorways no longer render as empty black openings.
  - Extruded back walls, roof ends, and corners from native textures for buildings that only had camera-facing geometry in the overworld (houses, Pokémon Centers, shops, office blocks, towers, the lighthouse, the Ferris wheel, and the station hall), both up close and as distant landmarks (such as the Icirrus City Pokémon Center viewed from Route 8).
  - Completed back faces, full 3D bodies, and floor grounding for indoor furniture and props (cupboards, bookshelves, fridges, televisions, vending machines, lockers, kitchen counters, tables, statues, chandeliers, and potted plants), and added missing south walls and doorways to shared house interiors (Driftveil, Mistralton, Undella, White Forest) and bridge gate halls.
- **3D Grass & Foliage**:
  - Replaced flat crossed-tuft sprites for tall grass, dark grass, long grass, and White Forest grass with seasonal 3D foliage models using native palette colors.
  - Pokémon now stand inside their tile's grass cluster with per-blade depth sorting so individual leaves occlude sprites cleanly instead of clipping along a flat plane.
  - Replaced the flat top plane of long grass (which previously submerged Pokémon up to their heads) with full-height blades that flatten around each combatant across single, double, triple, and rotation battles.
  - Limited detailed 3D grass generation to tiles near the battle while keeping lightweight tufts in the distance, and added back-face visibility to seasonal plant rows (spring/summer flowers, autumn stalks, and winter tufts across Routes 1, 2, 3, 17, 18, and neighboring towns).
- **Live Overworld State**: Real-map battles now reflect the active state of dynamic and story-swapped map objects at the moment an encounter begins, including opened gym curtains and switches, pushed strength boulders, Route 4's moving trucks, Chargestone Cave's floating stones, the Pokémon League's light pillars, and post-story map replacements.
- **Water, Sky, Weather & Fog**:
  - Extended ocean geometry past map boundaries and across empty map cells, removed distant sky-color terrain fading, and generated rock/grass cliff skirts beneath distant coastlines so far-off land no longer floats in midair (Route 1, Route 18, P2 Laboratory).
  - Animated water surfaces and shorelines in battle to match the overworld, and anchored animated surface decals (Pinwheel Forest's drifting pond leaves, shoreline foam) directly onto the water plane beneath Pokémon.
  - Added area-specific procedural voxel clouds to outdoor battles that drift in real time and respond to time-of-day lighting, while disabling clouds inside caves and indoor areas (Wellspring Cave, Chargestone Cave, Relic Castle).
  - Ported overworld weather effects into real-map battles using the game's native weather routines, tables, and sprites (rendered cleanly beneath battle UI panels), including particle systems for snow, rain, sandstorm, blizzard, downpour, thunderstorm, storm, and diamond dust, plus scrolling overlay sheets for blizzards, storms, and the Desert Resort sandstorm.
  - Applied native per-weather lighting and fog tables to real-map battles so rain, snow, sandstorms, and fog tint and haze the environment just like in the overworld, with an optional `Extras > Weather haze` setting (off by default) to apply weather haze to Pokémon and trainers as well.
  - Matched battle fog depth calculation to the overworld camera axis so distant cave and room walls retain their geometry instead of flattening into solid fog (Chargestone Cave, Driftveil Gym).
- **Location & Dungeon Geometry**:
  - **Nuvema Town**: Restored missing south walls and doorways and grounded furniture in the player's bedroom.
  - **Striaton Gym**: Completed walls, booths, chairs, dividers, and doorway curtains, and replaced flat props with 3D teacups, potted plants, and candles.
  - **Nacrene Gym**: Completed room geometry for the library and Gym Leader's chamber.
  - **Castelia City**: Restored missing south walls and doorways and grounded furniture across office building interiors.
  - **Castelia Gym**: Added back-face geometry to the honeycomb walls and puzzle gates.
  - **Liberty Garden**: Completed the island's missing terrain and extended the surrounding sea, removed a neighboring area's map that rendered beside the island, restored south walls and doorway geometry in the lighthouse room, and completed north faces on the basement storage blocks.
  - **Relic Castle**: Enclosed room walls, rebuilt the ruined bedroom, stood exit doorways upright, removed spurious generated walls around quicksand pits, and grounded floating vases onto their pedestals.
  - **Nimbasa City**: Added enclosing walls and roofs (textured from each building's exterior models) to the Big Stadium's football, baseball, and soccer fields and the Small Court's tennis and basketball courts so interior battles no longer sit in an empty void.
  - **Nimbasa Gym**: Extruded roller-coaster rails and tracks into full 3D geometry, modeled raised 3D switch pads, and synced track/pad colors to the active switch state.
  - **Route 5**: Closed terrain seams where connected road surfaces drop onto a lower layer by the gate path, and resolved z-fighting stripes on building floors and ground shadows that sit flush with the terrain in the gate tunnel.
  - **Driftveil Gym**: Positioned battles on each trainer's adjacent walkway and floor level; completed geometry for traffic cones, walkway undersides, lift posts (including railed lift back faces), and pit walls; grounded cones and pads onto walkways; closed front/back gaps between lift arrow signs and their posts; and synced lift up/down arrow lighting to the lift's state.
  - **Cold Storage**: Completed walkway crates and ice blocks, grounded stacked ice blocks onto the blocks beneath them, and restored missing south walls and doorways in the Team Plasma container room.
  - **Route 6**: Closed the open east face of the tree-topped riverside ledge with wrap-around terraced steps matching the route's ledges.
  - **Mistralton Gym**: Added 3D relief to cannon arrow plates, completed back-face geometry on entrance statues, and adjusted Pilot 2 and Worker 5 battle placements to clear nearby fences.
  - **Route 7**: Rebuilt the raised wooden walkways with four-sided support posts to the ground, plank thickness, and undersides; completed the back and west faces of the cabin door; and placed walkway trainer battles onto the planks rather than the ground below.
  - **Icirrus Gym**: Replaced flat snowy rock and icicle sprites with 3D meshes, completed back-face geometry on entrance pedestals and platform mechanisms (levers, gears, floor switches), and repositioned two obstructed trainer battles.
  - **Dragonspiral Tower**: Restored missing south walls on the pool and fallen-pillar floors while keeping doorway exits open, completed underside/south faces on upper-floor ledges, ramps, and stairs, extended upper-floor ramp and doorway landing walls down into the pit using matching block textures, and assigned dedicated battle spots for each trainer.
  - **Route 8**: Rebuilt the pond stakes as cylindrical 3D wooden posts with water-surface ripples instead of flat angled sprites, and replaced the flat tilted driftwood sheet in the pond with a 3D branched trunk.
  - **Moor of Icirrus**: Rebuilt the marsh pond stakes as cylindrical 3D wooden posts with water-surface ripples and replaced the flat driftwood sheet with a 3D branched trunk.
  - **Tubeline Bridge**: Recognized the bridge's translucent grating deck as a valid battle floor instead of dropping battles onto the girders underneath.
  - **Shopping Mall Nine**: Added back faces to railings, stair sides, benches, planters, and counters; restored the missing windowed south wall around the open entrance; and grounded cash registers and shelving onto the shop counters.
  - **Opelucid City**: Restored missing south walls and doorway lintels in both trainer houses, and fixed floating tabletop geometry on the upper-floor dining table.
  - **Opelucid Gym**: Completed north faces on the four entrance statues and entrance walkway, replaced flat dragon crest sprites above the front statues with 3D geometry, and moved the story Veteran's battle from the hall floor onto his elevated walkway.
  - **N's Castle**: Closed open sides on the throne platform and the steps below it.
  - **Village Bridge**: Added 3D plank depth to the three riverside benches and grounded the two floating hedge planters behind them onto the street.
  - **Undella Town**: Restored missing south walls, entrance alcove sides, and doorway geometry in the villa, replaced the table's flat vase flowers with a 3D model, and filled hollow gaps inside the fountain hedges.
  - **Abundant Shrine**: Removed a black seam down the shrine hut's side and sealed the gaps under its eaves where the side walls stopped short of the roof.
  - **Black City**: Grounded floating shop-counter props (lamps, glass cases, and boxes) onto the counters.
  - **White Forest**: Grounded floating tall grass (previously hovering 8 units above the floor) and great tree roots (previously hovering 4 units above) onto the forest floor with proper ground shadows.
- **Camera & Placement Handling**:
  - **Sprite Depth & Occlusion**: Pokémon and trainer sprites are now depth-tested at their standing tile coordinates so foreground map geometry accurately occludes only the parts it covers.
  - **Tree Occlusion & Seasons**: Trees intersecting or adjacent to the battle camera (including Pinwheel Forest's dark teal trees) are culled cleanly as whole models across both camera angles and in every season without popping mid-battle. Tree culling and Pokémon ground height now use native material names and collision tile heights rather than texture colors.
  - **Camera Clearance**: Walls and small props that the battle camera sits inside or immediately behind are now culled in their entirety, including their top faces.
  - **Story & Legendary Encounters**: Added dedicated battle spots for Professor Juniper's Route 1 catching tutorial and script-triggered encounters without an overworld NPC (post-game Reshiram/Zekrom atop Dragonspiral Tower, Dreamyard Musharna, and Lostlorn Forest Zoroark), and moved the Landorus encounter in front of the Abundant Shrine rather than past the map border.
  - **Rail NPCs & Trainer Spacing**: Properly resolve coordinates for NPCs placed on walkway rails (Opelucid Gym, Castelia City streets), and increased default combatant spacing for trainer battles without altering hand-tuned spots.
  - **Multi-Layer & Obstructed Ground**: Fixed-spot wild area views now sample floor height from the spot's own tile rather than the floor nearest the player (fixing sunken Pokémon in two Wellspring Cave views). Battles triggered on obstructed or seasonally blocked tiles now search outward for valid ground instead of placing Pokémon inside trees.
  - **Tall Grass & Flowers**: Anchored grass and flower placement to world map tiles so foliage stays consistent regardless of battle spot or camera angle.
  - **Surfing Mounts**: When starting a battle while Surfing, the water mount now floats beneath your active Pokémon rather than remaining at its overworld tile, and is hidden if that same Pokémon is fighting.
- **Seamless Battle Loading & Culling**: Eliminated the loading pause when entering real-map battles: rebuilt map geometry is cached to disk, area models pre-build in the background upon map entry, battle scene assembly runs on a worker thread during the encounter transition, and GPU uploads happen across the transition's blank frames. Off-screen map geometry is culled in both renderers.
- **Spot Editor**:
  - Side-by-side workspace showing the Intro and Command camera views alongside the Overworld view, tile map, and location list, with native HiDPI rendering and adjustable UI scaling (`Ctrl`/`Cmd` + `+`, `-`, `0`).
  - Displays both opponent trainer positions (initial battle placement and post-battle return tile), per-floor tile maps and Overworld isolation for stacked interiors (Driftveil Gym), proper multi-layer ground height (Pinwheel Forest), Professor Juniper's back sprite during the catching tutorial, and all eight Gym Badges in the built-in preview save.
  - Resolved missing opponent sprites in the Overworld view for dynamic or script-spawned encounters (stadium visitors, story battles, Drayden, Landorus, Musharna) by falling back to trainer class or Pokémon species sprites, or a default marker when none is specified.
  - Avoided full battle placement recalculation while dragging cameras or adjusting sliders, making camera manipulation several times faster on large outdoor maps.
  - Added automatic hot-reloading when the spot file changes on disk, update notifications, automatic migration when built-in battle tile coordinates change, and merged hand-tuned battle spots for Liberty Garden, Nimbasa City, Cold Storage, Route 6, Mistralton Cave, Route 7, Dragonspiral Tower, Route 8, Shopping Mall Nine, Route 9, Black City, and White Forest into the built-in table (407 verified spots total; #8).
  - Fixed Black City and White Forest residents rendering below ground level, translucent foreground geometry (bridge and tree shadows) rendering as solid black artifacts over Pokémon sprites, and vertical placement for Driftveil Gym lifts and the Champion's platform.

### Multiplayer, Randomizers & Archipelago
- **Redesigned Multiplayer Hub**: Rebuilt the one-screen Multiplayer menu across all three UI styles, combining your Trainer Card, game creation cards, a unified **Join** box, and **Your Games** on a single page. The lobby now displays connected player avatars in a row, readiness status, active session rules, and the room code above the Start button.
- **Unified Join Box**: Enter any room code (for a friend's co-op session, a shared multiworld, or an Archipelago server as `host:port` with slot name and password) in a single input box. Room rules and connected players are previewed before joining, and invalid codes are rejected without creating a save file.
- **Your Games List**: Co-op sessions you host and multiplayer/modded runs started from the Multiplayer screen are now grouped under **Your Games** (labeled `Host` or `Joined`) and launched from there instead of cluttering the title menu's Continue screen.
- **In-Game Check Tracker**: Added a `Tracker` button to the overworld top bar during tracked runs (randomizers, multiworlds, and Archipelago sessions). Displays an interactive Unova map with color-coded check completion squares (green = all reachable, orange = partially reachable, red = unreachable, grey = completed), a per-location checklist, key progression items, and a live player-location map.
- **Archipelago Integration**: Join Archipelago rooms directly from the Join box, or export the host YAML options template from the Multiworld setup card.
- **Trainer Customization**: Customize your trainer's hair, outfit, trousers, and skin tone on the Multiplayer screen. Custom palettes appear in lobbies, the overworld, and battles across all Multiplayer-launched modes (and are visible to other players), while standard single-player saves keep vanilla palettes.
- **Mod-Defined Game Modes & Lobby Rules**: Mods can register custom game modes (randomizers, multiworlds, Archipelago presets) with structured, documented option pages that always initialize in a fresh save slot. Co-op hosts can configure mod rules (such as Nuzlocke lives and level caps) directly in the lobby for all participants.

### One-Screen Mode & UI
- **Dowsing Machine Overlay**: Compacted the Dowsing Machine into a top-right HUD card so it no longer obscures the player in 4:3 and tall windows, and changed the top bar's `Menu` button to `Close` while active; item-found messages show over the card (thanks @aqali1, #36, #43).
- **4× Fast Forward**: Added `Tab + F` for 4× speed (between `Tab` at 2× and `Left Shift + Tab` uncapped), accompanied by a theme-styled speed badge in one-screen mode (thanks @aqali1, #42).
- **Caught Species Indicator**: Wild battle plates now display a caught Poké Ball icon next to the Pokémon's name, styled to match the active UI theme.
- **Touch List Scrolling**: Lists with scrollbars now support touch and mouse dragging, either by dragging the list content directly or dragging the scrollbar thumb, without triggering an accidental tap on release.
- **Pokémon Musical Dress-Up**: Added a one-screen layout for the Musical dressing room featuring full-scale stage rendering, themed dialogue boxes, and mouse/touch stylus controls (gamepad/keyboard support planned; #44).
- **Plasma Style Refinements**: Anchored Plasma dialogue bands consistently along the bottom edge above the hint bar, and updated battle party `BACK`, post-faint switch, and `RUN` buttons to use Plasma's angled button style.
- **Keyboard & Settings Navigation**: Added a `Back` button (and `B` on an empty field) to the multiplayer name and room-code keyboards to cancel without clearing existing text, and enabled silent page scrolling with the mouse wheel in Settings.

### Modding
- **Mod API v6**:
  - Patch archive members and text strings at runtime from code (including archives already held open by the game), read/write script work variables, grant Gym Badges, trigger field scripts, customize the type chart, prompt the player for text input, manage per-mod persistent files, and participate in online `metaxy` world sessions.
  - Added hooks to override HM move deletion, shiny odds, Gracidea usage, active season, wild encounter slots, type matchups, starter selection, and field move availability (`move.known` for using Cut, Strength, Surf, and Waterfall without teaching them).
  - Extended mod settings definitions with text inputs, custom game modes (`mode` with `joins`, `in=`, and `export`), host-synced lobby rules (`@lobby`), conditional option rows (`?key=value`), and `heading`/`help`/`yaml` metadata, queryable via `setting_text`, `mode_get`, `mode_code`, and `player_name` (`docs/mod-services.md`).

### Fixes
- **Diamond Dust Crash**: Fixed a divide-by-zero crash in the native weather code when entering Icirrus City during the December 31 diamond dust event (tolerated on DS hardware, fatal on native targets).
- **Pause Menu Speed Spike**: Fixed game logic and audio briefly running at 2× speed when opening or closing pause-menu screens in one-screen mode.
- **Move Name Highlighting**: Fixed type-colored battle text tinting prefixes inside Pokémon names that match move names (e.g., "Charm" in "Charmander" or "Dig" in "Diglett") instead of only coloring the move itself (thanks @aqali1, #35).
- **Party Status Icons**: Fixed status condition badges in the party screen displaying the wrong ailment (such as showing paralysis as sleep; thanks @aqali1, #39, #41).
- **In-Game Style Option**: Moved the unreachable `STYLE` setting in the in-game Options menu to the `EXTRAS` tab so it can be selected with keyboard/controller and mouse (#37).
- **Flash Diagnostic Logging**: Disabled automatic `eidos_flash_*.png` screenshot and log generation in the `saves` folder unless explicitly enabled (#38).
- **Yes/No Cursor Highlight**: Fixed missing cursor highlight on the post-catch nickname prompt and fixed battle confirmation prompts resetting the highlight to the first option after selecting the second (#45).
- **Nickname Keyboard Dismissal**: Fixed the on-screen keyboard remaining visible over the "transferred to the PC" message after nicknaming a caught Pokémon (#45).
- **Run Restart Prompt**: Fixed a softlock when restarting a run from the Settings > Mods page, and converted the confirmation prompt into tappable `Yes` / `No` buttons for touch screens.

## 0.2.5

Three interface styles, ~50% faster frame times, launcher gamepad support, and bug fixes.

### One-Screen Mode & UI
- **Interface Styles**: Added selectable UI themes for one-screen menus and battles under `Settings > Layout > Interface style` (`STYLE` in the in-game Options menu): **Kosmos** (the previous default), **Plasma** (a modern take on Black and White), and **Harmonia** (closest to the original DS interface), each with dedicated screen layouts.
- **Style Chooser & Live Preview**: Prompt to select a UI style on first launch (reopenable anytime from the title menu with `SELECT`). Includes an interactive preview mode that lets you test the X menu, party, Bag, and battles across styles using a built-in in-memory save without touching your actual save file.
- **Held Item Indicators**: Pokémon holding an item or Mail now display the native held-item or envelope icon in the party screen and battle Pokémon list.
- **Animated Pokémon Sprites**: Fixed multi-part animated Pokémon sprites in the Pokédex and other screens so the full rig animation plays properly instead of looping only the first segment or drifting apart.
- **Cut-in Overlays**: Trainer `VS` banners and the other field cut-ins fill the window as the DS frames them (up to 16:9) over the field's own sharp picture; fixed dark side strips on cut-ins that do not darken the screen, thanks @TbangIT (#34).
- **Top Bar Clock**: Fixed the clock's digits shifting each time the colon blinks (#34).

### Engine & Performance
- **Frame Time Reduction**: Reduced CPU frame times by roughly 50% across all renderers while keeping video and audio output bit-for-bit identical (38–66% faster in the overworld and battles on Windows across OpenGL, Direct3D 12, and Vulkan; ~50% faster in Switch emulation).
- **Memory Operations**: Replaced the game's byte-by-byte memory copy and comparison routines with optimized native implementations.
- **3D Rendering Pipeline**: Execute 3D geometry commands directly, avoid full general-purpose polygon sorting each frame, and skip redundant OpenGL state changes.
- **UI Alpha Blending**: Optimized translucent panel and fill rendering to blend whole scanlines without per-pixel division.
- **File Lookup Caching**: Cache virtual filesystem path resolution (base data vs. mod overrides) with a 1-second TTL so newly added mod files are still picked up at runtime without per-frame stat overhead.
- **Audio Mixer**: Skip silent audio channels during mixing.
- **Title Screen**: Reduced `Press Start` frame work by about a quarter in one-screen mode by skipping 2D composition that nothing shows and caching the scaled logo (#34).

### Fixes
- **Fast Forward**: Fixed `Tab` triggering fast forward during `Alt+Tab` and other window-switching shortcuts (#34).
- **Sound Sequences**: A sequence prepared ahead of its start now reports as playing, as on the DS, so the game cannot drop it before it starts (#34).
- **Text Colours**: A message with coloured words keeps the game's default ink for the rest of its text (#34).
- **Elevators**: Fixed elevator floor menus only listing "Cancel" (#33).
- **Bag Crash**: Fixed a crash when using a second Potion from the overworld Bag (#33).
- **Town Map**: Removed the Fly prompt when opening the Town Map as a key item (#33).
- **Dowsing Machine**: Fixed the Dowsing Machine falling back to dual-screen mode in tall aspect ratios (#33).
- **Whiteout Softlock**: Allowed mouse clicks and touch taps (in addition to the `A` button) to advance the post-whiteout message.
- **Nickname Prompt**: Delayed the `YES` / `NO` nickname buttons until the nickname prompt appears, rather than showing them during Pokédex registration.
- **Continue Screen**: Validate files in the `saves` directory before listing them so non-save files no longer appear as save slots.
- **Pokédex Numbering**: Display each Pokémon's actual Pokédex number (starting with Victini at `000`) instead of its 1-based list index.
- **Billboard Scenery**: Fixed camera-facing billboard objects (such as rocks in Pinwheel Forest) sliding toward the center of the screen and popping in/out during camera movement in one-screen mode (#26).
- **Controller Remapping**: Fixed custom face-button bindings being overwritten by automatic `A`/`B` swapping when mapping the classic DS layout (#28).
- **Single-Frame Flash Diagnostics**: When a single-frame visual glitch occurs (#5), automatically log scene composition details and save screenshots of the surrounding frames to `eidos_flash.log` in the `saves` folder.
- **Battle HP Bars**: Keep one-screen HP plates visible throughout battle and animate HP drain smoothly, instead of hiding the plate whenever the underlying DS gauge hides during move animations or switch-ins.
- **Whiteout Screen**: Render the post-battle whiteout sequence centered in one-screen mode instead of showing both DS screens side by side.
- **Launcher Theme**: Preserve the selected theme under `Settings > Appearance > Theme` when switching game profiles, while retaining `Follow the game` as the default (#29).
- **Steam Deck Double Input**: Suppress duplicate keyboard events while a controller is active so Steam Desktop Mode does not advance menus two steps at a time (#30, #32).
- **Name Entry Navigation**: Enabled D-Pad navigation to the bottom `DELETE`, `SPACE`, and `OK` buttons on the naming screen, and move the cursor to `OK` when pressing `START` (#30).
- **Multiplayer Name Prompt**: Allow confirming an empty name with `OK` to exit the Multiplayer name prompt (#30).
- **Bag Pocket Navigation**: Restored `Left` / `Right` D-Pad navigation for switching Bag pockets alongside `L` / `R` (#32).
- **Launcher Controller & Keyboard Support**: Added full gamepad and keyboard navigation to the launcher (`D-Pad`/Arrow keys to navigate, `A`/`Enter` to confirm, `B`/`Escape` to go back, `LB`/`RB` to switch tabs) (#31).

## 0.2.4

eidos now runs on the Switch and Vita, draws with each platform's native renderer, and brings improvements to the Remaster option along with many bug fixes.

### Engine & Performance
- **Native Renderer**: `Settings > Display > Renderer > Native` draws with Direct3D 12 on Windows, Metal on Mac and iPhone and Vulkan on Linux and Android, through SDL3's GPU API; OpenGL stays the default and takes over when the native renderer cannot start.
- **VSync**: `Settings > Display > VSync` (on by default): on a 60 Hz display, or 120 or 240 Hz, the game runs at the display's own rate and every frame waits for the screen, so each frame shows for the same time instead of one now and then showing twice. Fast forward and other rates (50, 75, 144 Hz) pace by the clock as before.
- **Benchmark**: `--bench FILE` writes each frame's timing and a summary (percentiles, late and dropped frames, the system and renderer); `tools/bench.py` runs the standard field and battle scenes.
- **Nintendo Switch and PlayStation Vita (early)**: First homebrew builds for consoles with custom firmware: the Switch as an `.nro` (OpenGL, the one-screen layout), the Vita as a `.vpk` (OpenGL through vitaGL when the console's shader compiler is extracted, else SDL's renderer). Both have run only in emulators so far: expect rough edges, and reports are welcome.
- **Native 2D**: With the native renderer, the DS's 2D layers are drawn on the GPU as well (Settings > Display > GPU drawing), as OpenGL already did: the same picture, pixel for pixel, with less work on the CPU.

### One-Screen Interface
- **Key Item Showcase**: Receiving a key item (the Xtransceiver, the C-Gear and the others) plays its moment in the one-screen layout again, in the interface's style: a flash, the item spinning up out of the light in the middle of the screen with a burst of stars during the jingle, then settling into its card as the message opens. Before, the screen froze through the jingle.
- **Badges**: Receiving a Gym Badge plays the key item's moment with the badge, as the Trainer Card's badge case draws it, then its card over the game's message; before, the badge spun over a zoomed copy of the DS screen (#24).
- **Field Moves**: Cut, Strength, Surf and the other field moves show their cut-in across the whole window: a flash, then a band with the Pokémon crossing it, over the field; before, the band was the DS screen's width with mismatched sides (#24).
- **Teaching a TM**: The list that teaches a TM (and the one for an evolution stone) is one-screen, with each Pokémon's ABLE, UNABLE or LEARNED in place of its HP; before, it switched to the DS screens (#24).
- **Status Conditions**: The battle HP plates show poison, paralysis, sleep, burn and freeze, at the moment the game's own gauge shows them (#24).
- **Double Battles**: Both opposing Pokémon have their HP plates; before, only one showed (#24).
- **VS Screens**: The VS banner before a story battle (the first one with your rival included) shows in the one-screen layout again, across the whole window, over the room around it; before, the screen froze and the banner never appeared. Other cut-ins the game draws over its screen show the same way.
- **Team Size**: Before a trainer battle and when a Pokémon is sent out, each side's six balls show its team (able, with a status, fainted or empty), as the game shows them; before, they never appeared (#24).
- **Rotation Battles**: The move screen with its Rotate left and Rotate right buttons is one-screen, and all three Pokémon of each side have their HP plates; before, choosing a move switched to the DS screens and only the front Pokémon had a plate (#24).
- **Double Battle Plates**: Your Pokémon's plates keep the field's order; before, they traded places every turn, so an attack on one could seem to take the other's HP (#24).
- **TMs**: The Bag names a TM's move ("TM35 Flamethrower") with its type, power, accuracy and PP, and the question "Teach Flamethrower to a Pokémon?" shows with YES and NO; before, it showed USE and CANCEL without the question (#24).
- **Move Order**: In a Pokémon's summary, dragging a move onto another swaps them, with the mouse or a finger, as on the DS's touch screen (#24).
- **3D Scenes**: The Nimbasa City Ferris wheel, the Royal Unova and the game's other 3D scenes show in the one-screen layout; before, they switched to the DS screens (#24).

### Bug Fixes
- **Crash After 15 Minutes**: Fixed the game stopping with "no fiber left" after about 15 minutes in battle or the field; with the radio on and the relay out of reach, each try to join it kept a thread (#23).
- **French Black**: Fixed the crash when using the Bag (a Potion, switching Pokémon) on the French Black cartridge (#25).
- **Item Card**: The item card no longer stays on screen for a moment after its message box closes.
- **Trainers' School Blackboard**: Closing the blackboard's list of topics with B (Cancel) no longer closes the game (#24).
- **Move Relearner**: Fixed the Move Reminder locking the game: picking a move past the first four kept the cursor pressing down, and B's "Give up?" question never showed, so the screen could not be left (#24).
- **Interface Translations**: A mod's `ui_text` file now also translates the labels built from values (`PWR %d  ACC %d`, `Lv. %d`, `Received %s` and about 40 more), the settings' key names and the multiplayer and timer lines; a translation whose `%` codes do not match the English is ignored. The template lists every label the interface draws, the Settings page and the multiplayer messages included, and the multiplayer pause screen draws its text in the game's font, so a translation's own letters show there too. "Lv." in the party lists and a long translation of it in battle now come through too (#21).
- **GPU Drawing Setting**: `Settings > Display > GPU drawing` shows On and Off like the other switches, not "on" and "off".
- **Move Names**: The modern English move names (Hi Jump Kick to High Jump Kick and the others) now replace only the English cartridge's names; before, they replaced the move names of every language and of mods (#21).

### Mods & Launcher
- **Mods Page**: Opening the Mods tab again no longer downloads the catalog again or empties the list for a moment; the catalog loads once a launcher run, and the refresh button loads it again.
- **GitHub Outages**: When GitHub's download service fails (it answered 504 for every mod for a while), the launcher fetches the file through GitHub's API instead, for versions and mods alike, and only while enough of the hour's API requests remain. Each mod's details are kept once read, so the Mods page shows them without asking GitHub again until a mod has a new release.

## 0.2.3

Interface translations, mod icons, expanded mod APIs, and Pokédex/runtime fixes.

### Mods & Launcher
- **Mod Icons**: The Mods page shows each mod's icon.
- **Whiteout for Mods**: A code mod can white the player out as after a lost battle (`whiteout`): the blackout screen, the last Pokémon Center and the nurse.
- **Mod Warps**: A mod that sends a door to a cell (`map.warp`) now lands the player on that cell; before, a door's own exit was looked up in the new zone.
- **Battle Moves for Mods**: `battle_get` reads a Pokémon's moves and PP as the battle has them, and `move_value` reads all three stat changes of a move.
- **Rules**: `player_x` and `player_z` give the cell the player stands on.
- **Interface Translations**: A mod can bring the one-screen interface's labels in its own language with a `ui_text` file; `EIDOS_UI_TEXT_DUMP` lists the labels a run draws, for translators (#21).
- **Downloads**: The Android APK and iOS IPA keep one name across releases, so the README's download links always give the latest; the release notes list the launchers and phone apps first.

### Bug Fixes
- **Pokédex Crash**: Opening the Pokédex for the first time no longer crashes the game (#22).
- **Pokédex Tabs**: In the one-screen layout, clicking CRY no longer opens AREA; each tab opens its own page (#22).
- **Field Reads for Mods**: A mod's reads in the field (the party, the zone, the player's position) now work before the first battle; the player's position never worked before.
- **Battle Reads**: A mod's reads and writes of a Pokémon in battle (`battle_ref`, `battle_get`, `battle_set`) now reach the Pokémon asked for; before, every one reached the Pokémon in front, so the bench and the trainer's own side could not be read. A write reaches the battle's own copy too, so a Pokémon a mod puts at 0 HP counts as fainted when the battle checks who can still fight.
- **Mod Start Reads**: A mod that reads a move or an item (`move_value`, `item_value`) when it starts no longer crashes the game; the read returns -1 until the game data is open.
- **Whiteout Event**: The `whiteout` event now fires when you lose a battle, wild or trainer. Before, it never fired in a real game, so a Nuzlocke or Soul Link run did not end after a lost battle.
- **Rules Mods Remember**: A rules mod's saved values (a Nuzlocke's lost Pokémon, its used areas, its end) are now kept with the save. Before, the first rules mod loaded kept them only until the game closed.
- **Launcher Icons**: Item icons are centred in their square.

## 0.2.2

Launcher mod catalog, Black and White profiles, Mod API v5, and crash fixes.

### Mods & Launcher
- **Get Mods**: The Mods page lists the mods of katalogos, our mod index, with Install and Update; a download is checked before it is unpacked. The official mods are Nuzlocke, Soul Link (multiplayer) and Exp. Share.
- **Mod Icons**: A mod can show an item's or a Pokémon's picture from your own ROM, or its own image.
- **Black & White**: The Default profile is now Black, a White profile is added, and the sidebar switch picks between them; the launcher's look follows (Reshiram by day for Black, Zekrom by night for White).
- **Saves**: The Play page shows the saves of the profile's game only.
- **ROMs**: A profile plays the language your ROM is in when you have only one (an Italian Black ROM alone no longer asks for an English one), and Play asks for the ROM a game is missing.
- **Mod Interface 5**: Experience for the whole party (`battle.exp` share), and hooks for battle AI mods: the trainer's item, switch and move choices, the Pokémon it sends in, abilities, stat changes, held items, statuses and turns, with reads for stat stages, the type chart and what a species can learn.

### Battle
- **YES / NO**: The one-screen choice shows the game's own answers (FORGET when a move is replaced) instead of "YES" or garbled text (#17, thanks aqali1).
- **Party List**: The one-screen list says why a Pokémon cannot be chosen ("no energy left to battle") (#18, thanks aqali1).

### Bug Fixes
- **European Cartridges**: Fixed the game crashing on Pokémon and Options in the field menu on Italian, French, German and Spanish cartridges.
- **Code Mods**: Fixed the game crashing at start-up with any mod that runs code.
- **Faint Events**: A mod's faint rule now fires once per fainted Pokémon, not for every Pokémon a move touched.

## 0.2.1

Launcher hotfixes, giving items from the one-screen Bag, and N's Accumula Town battle camera fix.

### One-Screen Mode & UI
- **Giving Items**: Giving an item from the Bag uses the one-screen party list ("Give to which Pokémon?", swapping held items) instead of the DS screen.

### Battle Remastering & Tools
- **Battle Spots**: Fixed the camera of N's battle in Accumula Town sitting far out.

### Bug Fixes
- **Launcher**: Fixed the box legendary, badges and trainer pictures showing as broken images.
- **Launcher**: Fixed "This release has no notes" when GitHub's request limit is reached; the notes now come from the changelog.

PS: Honestly I'm only pushing this because the launcher is broken LOL.

## 0.2.0

Android/iOS builds, online Union Room, Mystery Gift, GPU rendering, and localized one-screen UI.

### One-Screen Mode & UI
- **Text Boxes**: Speech, narration and system messages are redrawn as one-screen boxes in the game's font; lists, YES / NO and the field's menus (Union Room talk, Battle Subway) are our own lists.
- **New Screens**: Pokédex search, catching and nicknaming, town map and Fly, move relearner, Egg hatching, in-game trades, Xtransceiver calls (up to four people), Hall of Fame and credits, trainer card, Entree Forest and Pass Powers, Survey Radar, PC box list and marking.
- **Field Windows**: Money, items received and place names have their own cards; the season card stays the game's.
- **Battle**: Ability pop-ups and the trainer intro are drawn as plates.
- **Union Room & Battle Subway**: Trading (offers, boxes, feelings, summaries), battles (rule card, Pokémon entry, VS screen), drawing, Spin Trade (lobby, Egg list, spinner) and the Battle Subway's Pokémon entry list are one-screen; the Union Room card has the new window style.
- **Mystery Gift**: Its menus, gift list, Wonder Cards and Card Album are one-screen; a received gift shows its Pokémon or item with its card.
- **Title Screen**: The logo is the cartridge's own (Black or White, each language).
- **Place Names**: The place's name changes in the top bar instead of a sliding banner (#15).
- **C-Gear**: The top bar's C-Gear button shrinks to its mark on narrow windows; IR is greyed out.
- **UI fixes**: Top bar, balloon tails, nickname screen, text colours and backdrop culling, thanks @TbangIT (#14).

### Mystery Gift
- **Online gifts**: Receiving over Nintendo WFC gets the event gifts from the relay: each runs from its original day of the month for 7 days, for your region, language and game.
- **Wireless gifts**: Receiving over wireless lists the events that were given out locally; pick one and receive it as on the DS.
- **Infrared**: Greyed out.

### Link Play
- **Union Room over the internet**: Two eidos players meet in the Union Room through the relay, with no code to type, and can trade and battle as on two DS consoles.

### Phones
- **Android and iOS**: First builds of eidos for Android (APK) and iPhone (IPA, unsigned: install it with a sideloading tool), one-screen only.
- **iPad**: Both orientations; the one-screen interface fits narrower windows, and the settings tabs wrap instead of dropping off.

### Saves
- **First Save**: A New Game writes no file until you save; the save goes to its own slot.
- **Save Warning**: A red warning shows when saves keep failing, and fades after a few seconds.

### Languages
- **Every European cartridge plays through battles**: Fixed the move-forget screen crashing (and other screens' windows breaking) on French, German, Italian, Spanish and White cartridges.
- **Interface in the game's language**: The one-screen interface's labels, buttons and hints follow the cartridge's language (French, German, Italian, Spanish), with the games' own words.
- **German Black**: Fixed a crash when loading a save in some places (the Nimbasa City Pokémon Center).
- **Accented letters**: Ö, Î, Â and other accented capitals no longer show as Greek letters in the small font.

### Graphics & Performance
- **GPU drawing**: The DS screens are now composed on the graphics card, including the 3D at full resolution, about 1 to 1.5 ms less CPU per frame (#5). `Settings > Display > GPU drawing` turns it off.
- **Full-window fades**: Fades and flashes (the starter gift box) now cover the whole one-screen window instead of a 4:3 square.

### Touch
- **Item button**: The field's top bar has an Item (Y) button for the registered item, so the field needs no keys on a touch screen.

### Spot editor
- Drawn with the GPU: about 11 ms a frame at 1440p (was 28), dragging a spot about 20 ms a step (was 65).
- Shows which battles are double, and previews the trainer's own battle.
- **Progress sheet**: Every place in story order with its trainers and wild areas checked, and totals per section.
- **Spots**: The hand-placed spots ship in the built-in table; story fights are placed from their scenes; Black City and White Forest have their buildings, trees and residents (#8).

### Bug Fixes
- Fixed crashes when a wild battle opens, in in-game trades, in the Union Room and when the Spin Trade starts.
- **C-Gear**: Fixed the crash when the scientist in Striaton City gives you the C-Gear (#13).
- **Title Screen button**: Fixed the white screen after the second click; the game now restarts at the title (#11).
- **Soft reset**: L + R + START + SELECT, leaving Mystery Gift and the game's other resets now restart at the title instead of stopping.
- **Mystery Gift**: Fixed crashes when a received Pokémon gift's Wonder Card opens.
- **Geonet**: Fixed the globe on the PC.

## 0.1.9

Fixes for the title screen save list, naming keyboard softlock, and one-screen keyboard navigation.

### Bug Fixes
- **Saves**: Fixed title screen failing to display existing saves after quitting an unsaved New Game; the menu now properly selects the last-played save (#10).
- **One-Screen UI**: Fixed naming keyboard rendering behind the Multiplayer screen and softlocking input (#9).
- **Keyboard Navigation**: Fixed one-screen keyboard D-pad/arrow controls using original DS key coordinates instead of matching the visible layout (#7).

## 0.1.8

Touch controls, reworked PC storage, ROM library, controller glyphs, performance gains, and fixes.

### One-Screen Mode & UI
- **Touch & Mouse Movement**: Added an on-screen virtual stick: drag to walk, push past the outer ring to run, and tap NPCs to interact.
- **PC Storage Rework**: New 3-pane layout (Party, Box, Details), drag-and-drop support, and a dedicated Move Items screen.
- **Level-Up & Evolution**: Unified move learning, move forgetting, and evolution menus with the modern one-screen UI. Evolution sequences now fill the window.
- **Battle UI**:
  - Poké Balls now remain visible while shaking during capture attempts.
  - Move info can now be inspected directly from the party list.
  - Field targeting: In double and triple battles, select targets directly on the battlefield instead of from a text list.
- Restored one-screen boot and title screens, and encounter transitions now scale to fill the entire window.

### Controls & Input
- **Controller Glyphs**: Added Xbox and PlayStation button prompts (`Settings > Controls > Button icons`).
- Standardized controller menu confirmation to the bottom face button (A / Cross).
- Fixed keys immediately firing their bound action while being rebound, and the D-Pad can now be bound on the keyboard (#3).

### Visuals & Extras
- **Type-Colored Moves**: Move names in battle messages can now be tinted by type (`Extras > Move colours`).
- **Map Transitions**: Added options for Original, Fast, and Seamless transitions (`Extras`).
- **3D Outlines**: Now disabled by default; toggle between Off and Thin in `Settings > Display`.

### Engine & Performance
- **Performance**: ~25% reduction in CPU frame times in the overworld (#5).
- Added a warning when the graphics driver falls back to software (CPU) rendering.
- macOS: Fixed core crashes on Apple Silicon (thanks @DarthMDev, #2).
- Windows: Source builds now properly locate `SDL3.dll` (#4).

### Launcher
- **ROM Library**: Add any number of Pokémon Black and White ROMs (files, a folder, or drag and drop). Each is matched by its hash to the known good dumps, with its language, and shows as Verified, Modified or Missing. Files stay where they are, and a moved file can be located again.

### Battle Remastering & Tools
- **Battlefields & Camera**: Arenas now support multiple camera angles, trainers have dedicated field positions, and trainer sprite scaling persists on switch-ins.
- **Spot Editor**: Redesigned layout, added in-editor battle preview, and added opponent trainer scaling controls.

### Bug Fixes
- Fixed crash when switching Pokémon after an opposing Pokémon faints (#6).
- Fixed crashes during evolution sequences.
- Fixed crash when sorting items in the bag.

## 0.1.7

Smooth menu fades, animated Pokédex sprites, ~150 hand-placed battle cameras, and macOS fixes.

### One-Screen Mode & UI
- **Menus & Apps**: Smooth fades when menus and apps open and close, with no flashes or black frames, and a quick return to the menu. Menu icons use the game's own sprites, and the interface has more room in small windows such as 1280x720.
- **Pokédex**: Animated Pokémon sprites and a short opening animation.
- **Battle Menus**: Your HP plate stays at the bottom right, with actions and moves in a small grid above it, tinted by type. Moves use their modern names (Double Slap, Dragon Breath).
- **Starter Choice**: Widescreen gift box, the game's own text, and an animated sprite in the close-up with its cry.
- **Intro**: The trainer choice keeps the DS frame, and the flight over the house fills the window.

### Battle Remastering & Tools
- **Battle Cameras**: About 150 battle places now have a hand-placed camera. Story battles start where the player stands.

### Launcher & Settings
- **Launcher**: Shows when a new version is out, and Settings has a ROMs section for Black and White.
- **Settings**: Values no longer overlap their arrows, long text is shortened to fit small windows, and the CONTINUE card keeps its cut corner.
- **Downloads**: The macOS launcher is a disk image (.dmg) with a READ ME FIRST file, and each release has one file per download.

### Bug Fixes
- macOS: Fixed 3D scenes showing as a flat white or green screen (title, intro, starter choice). 3D edge smoothing is off on macOS for now.
- macOS: Fixed a crash when choosing your ROM.

## 0.1.6

64-bit builds, SDL3, one-screen Remaster layout, self-updating launcher, and multiplayer fixes.

### Platforms
- **64-bit Builds**: Windows, Linux (AppImage) and macOS (Apple silicon), with multiplayer and code mods. The game keeps the DS's own memory layout and plays the same. No more 32-bit packages.
- **SDL3**: Replaces SDL2.

### One-Screen Mode & UI
- **One-Screen Layout**: The game on one screen, wider than the DS, with a new interface for the menus, Bag, Pokédex, party, battles, Options, Save, trainer card, PC, name entry and title screen. Works with the mouse, and names can be typed on the keyboard. Start it with Remaster in the launcher, or `Options > DISPLAY > SCREENS > ONE`.

### Multiplayer
- Players who leave no longer stay on the map, the other player stays visible while a menu is open, and avatars keep up with running and cycling.
- Fast-forward is off in a session, joiners send much less data, and the name is asked when Multiplayer first opens.

### Launcher
- **Self-Updating**: The launcher updates itself on every platform and keeps running on its version if an update fails. Install this version once by hand; later ones arrive by themselves.
- New look, two play buttons (Remaster and Classic), and a game data folder per profile.

### Bug Fixes
- Fixed a crash when opening the trainer card.
- Removed NINTENDO WFC SETTINGS from the title menu (the service closed, and it crashed the game).
- The volume now starts at 50%.

## 0.1.5

DS-accurate high-resolution 3D outlines without floor gaps or edge flicker.

### Visuals & Extras
- **3D Outlines**: At high resolution they now match the DS: no gap or thin line under objects on the floor, and no comb or flicker along edges.

## 0.1.4

Instant Text option, launcher version fix, and button/hover styling.

### Visuals & Extras
- **Instant Text**: Each page of a message appears at once, whatever the text speed (`Settings > Extras`, or `Options > EXTRAS` in the game).

### Launcher
- Shows its real version, outlines the folder, copy and remove buttons, and highlights text boxes and lists on hover.

## 0.1.3

In-game Display and Sound settings, hidden console window, and GitHub rate-limit handling.

### Settings
- **In-Game Settings**: DISPLAY and SOUND pages in the game's Options screen, changed with the arrows in the bottom bar or with L and R.

### Engine & Performance
- No console window next to the game. Start `eidos --console` to get one for a bug report.

### Launcher
- The version list keeps working when GitHub limits requests.

## 0.1.2

Pixel scale and 3D resolution settings, sharp default 3D, and auto-sized startup window.

### Visuals & Extras
- **Display Settings**: Pixel scale (how big each DS pixel is) and 3D resolution (how detailed the 3D is), each Auto or a fixed size. The 3D is now sharp by default.
- The window opens at a size that fits the screen.

## 0.1.1

Hotfix preventing Escape from closing the game.

### Bug Fixes
- Escape no longer closes the game. Use the window's close button.

## 0.1.0

Initial release with relay multiplayer and launcher for profiles, versions, and mods.

- First release. The game asks for your own ROM on the first start.
- **Multiplayer**: Host a game through the public relay and share the code.
- **Launcher**: Profiles, versions and mods.

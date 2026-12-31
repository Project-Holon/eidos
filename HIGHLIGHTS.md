# Highlights

Each release's main changes in a few short lines, for the Discord post's
image (tools/changelog_images.py). CHANGELOG.md has every change. Newest
first. A release's section: a tagline of a few words, then six to eight
lines. The image refuses more than fits.

## 0.3.1

Pokémon Black 2 and White 2, outdoor shadows, and a screen reader.

- **Black 2 & White 2**: Native support in the same app; switch via `VERSION`.
- **Shadows & Light**: Outdoor sun and moon shadows, lit battle sprites, and glow.
- **Screen Reader**: Menu, battle, and map speech (by Lethal-Lawnmower, #102).
- **Frame Rate**: `Display` mode matches the monitor refresh rate at normal game speed.
- **Interface Styles**: Achroma, Horos, and Helix, plus Harmonia and Plasma pages.
- **Launcher**: Per-game pages and an optional save editor for all four games.
- **Remaster Battles**: Fixes blocked views; Pokémon stand in water, snow, and quicksand.
- **Fixes**: Co-op overwriting your own save (#102) and reused random seeds (#105).

## 0.3.0

Touch controls, wider cutscenes, and more mod support.

- **Touch Controls**: Walk with the left thumb, tap with the right, and drag lists directly.
- **Fast-Forward**: Adds an on-screen touch button. Music stays at normal speed.
- **Widescreen Cutscenes**: Castle cutscenes and the Hall of Fame fill wide windows.
- **Freeze Fix**: Fixes rare freezes with recolored avatars.
- **Saves**: Handles full disks, locked files, and co-op host changes safely.
- **Update Notice**: The title menu shows when a new version is out, without a launcher.
- **Performance**: Over a third less GPU pixel work in real-map battles.
- **Modding**: Custom battle code, field script commands, and overworld sprites.

## 0.2.13

More Bad Eggs recognized and repaired.

- **Unrecognized Bad Eggs**: Eggs from Pokémon that won a battle after being trapped can now be restored.
- **Evolved Pokémon**: Automatic repair assumes a Pokémon evolved at its evolution level.

## 0.2.11

Skipped battle turns fixed, Bad Egg Restore.

- **Skipped Turns**: Fixes a 0.2.10 bug where the command menu never appeared and the opponent kept attacking.
- **Bad Egg Restore**: Pick the species manually when automatic repair finds multiple matches.
- **Bad Eggs in the PC**: Visible in one-screen Boxes, and no longer lost when you drop a Pokémon on them.
- **Mod Fixes**: Egg move checks and Box Pokémon lookups work in 64-bit builds.

## 0.2.10

Bad Egg fix, rebuilt PC Boxes, smoother Rotation Battles.

- **Bad Egg Fix**: Sand Tomb and other binding moves no longer cause Bad Eggs or crashes on faint.
- **Bad Egg Repair**: Loading a save restores recoverable Bad Eggs with their level, moves, and held item.
- **PC Boxes**: One-screen PC Boxes are rebuilt for keyboard, controller, mouse, and touch.
- **Rotation Battles**: Rotate buttons turn your Pokémon with the game's animation, and Back undoes it.
- **Wild Battle Placement**: Real-map wild battles start where you stand, clear of walls and ledges.
- **Custom Starters**: Mods can put their own species on the starter screen.
- **Battle Gimmicks**: Mods can add Mega Evolution, Z-Moves, Dynamax, and Terastallization.
- **Crashes & Freezes**: Fixed in the Bag, Italian Poké Mart, Easy Chat, and trainer intros.

## 0.2.8

ROM hacks, bigger mods, unlimited saves, faster consoles.

- **Modified ROM Support**: Play ROM hacks and fan translations in supported languages.
- **Custom Pokémon & Types**: Mods can add species, forms, types, TMs, and Poké Balls.
- **Newer Battle Effects**: Mods can add terrains, moves, and abilities from later games.
- **Unlimited Save Slots**: Keep as many single-player and co-op saves as you want.
- **Upgraded One-Screen Mode**: Rebuilt Hall of Fame, redrawn maps, widescreen cutscene and map fixes.
- **Fast-Forward & Controls**: Rebind fast-forward with toggle and speed modes, plus in-game settings.
- **Switch & Vita**: Full-speed overworld, mods, and online play, tested in emulators.
- **Faster Loading**: Prebuilt 3D battle models and quicker file reads cut stutters.

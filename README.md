<h1><img src="docs/banner.png" alt="eidos"></h1>

A native port of Pokémon Black, White, Black 2, and White 2. Black and White are built on the [aletheia](https://github.com/Project-Holon/aletheia) decompilation, while Black 2 and White 2 use [epigonoi](https://github.com/Project-Holon/epigonoi), which builds on aletheia and [pokebw2](https://github.com/fuddlesworth/pokebw2). Rather than emulating the Nintendo DS, eidos compiles the decompiled C source directly to native code and loads assets from a user-supplied ROM. All four games are in one app; the title menu's `VERSION` button switches between them, each with its own profile for saves and mods.

Supports Windows, macOS, Linux, Android, and iOS, with experimental builds for Nintendo Switch and PlayStation Vita.

[![Discord](https://img.shields.io/badge/Discord-Join-5865F2?style=for-the-badge&logo=discord&logoColor=white)](https://discord.gg/5s46T9XbZm)

> **Disclaimer:** eidos is an unofficial fan project and is not affiliated with or endorsed by Nintendo, Game Freak, Creatures Inc., or The Pokémon Company. It contains no copyrighted game assets. You must provide your own legally obtained copy of Pokémon Black, White, Black 2, or White 2.

## Download

[![Windows](https://img.shields.io/badge/Windows-Download-0078D6?style=for-the-badge&logo=windows11&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest/download/eidos-setup-windows.exe)
[![macOS](https://img.shields.io/badge/macOS-Download-000000?style=for-the-badge&logo=apple&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest/download/eidos-macos.dmg)
[![Linux](https://img.shields.io/badge/Linux-Download-FCC624?style=for-the-badge&logo=linux&logoColor=black)](https://github.com/Project-Holon/eidos/releases/latest/download/eidos-linux-x86_64.AppImage)
[![Android](https://img.shields.io/badge/Android-Download-3DDC84?style=for-the-badge&logo=android&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest/download/eidos-android.apk)
[![iOS](https://img.shields.io/badge/iOS-Download-147EFB?style=for-the-badge&logo=apple&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest/download/eidos-ios.ipa)
[![Switch](https://img.shields.io/badge/Switch-Download-E60012?style=for-the-badge)](https://github.com/Project-Holon/eidos/releases/latest)
[![PS Vita](https://img.shields.io/badge/PS%20Vita-Download-003791?style=for-the-badge&logo=playstation&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest)
[![PS4](https://img.shields.io/badge/PS4-Download-003791?style=for-the-badge&logo=playstation&logoColor=white)](https://github.com/Project-Holon/eidos/releases/latest)

### Desktop (Windows, macOS, Linux)

The desktop launcher installs and updates eidos, manages your ROMs, and installs mods. Because builds are unsigned:

- **Windows:** Click **More info** → **Run anyway** if SmartScreen prompts you.
- **macOS (Apple Silicon):** Follow the single Terminal command in `READ ME FIRST.txt` inside the disk image to clear the quarantine attribute before opening.
- **Linux:** Mark the `.AppImage` as executable (`chmod +x`) and run it.
- **Steam Deck:** Add the launcher to Steam as a non-Steam game and start it in Game Mode, with the **Gamepad** controller layout. Desktop Mode also works: Steam then sends the controller as keyboard keys too, and eidos reads one of them at a time.

**Without the launcher:** Portable builds (`eidos-standalone-<version>-windows.zip`, `eidos-standalone-<version>-macos.zip`, and `eidos-standalone-<version>-linux-x86_64.AppImage`) are also on the [Releases page](https://github.com/Project-Holon/eidos/releases/latest). When run standalone, the title menu manages mods, saves, and switching between all four games.

### Mobile (Android, iOS)

- **Android (8.0+):** Install the APK directly and allow installation from unknown sources if prompted.
- **iOS / iPadOS (15.0+):** Sideload the unsigned IPA using AltStore, Sideloadly, or a similar tool with your Apple ID.
- **Your files:** Profiles (saves, settings, and mods) are stored in **On My iPhone > eidos** in the Files app on iOS. On Android, they go in `Documents/eidos` on shared storage if you allow all-files access when prompted (otherwise they stay in the app's private folder).

### Console Homebrew (Switch, PS Vita, PS4)

Experimental builds are available on the [Releases page](https://github.com/Project-Holon/eidos/releases) for consoles running custom firmware (Switch and Vita are currently tested in emulators, PS4 on a PS4 Slim; see `docs/consoles.md`):

- **Nintendo Switch:** Extract `eidos-nintendo-switch.zip` to the root of your SD card, place your `.nds` ROM in `sdmc:/switch/eidos/`, and launch eidos from the Homebrew Menu using title takeover (hold **R** while launching a game) for full memory access.
- **PlayStation Vita:** Install `eidos-psvita.vpk` with VitaShell and copy your `.nds` ROM to `ux0:data/eidos/`. eidos needs the kernel plugin [kubridge](https://github.com/bythos14/kubridge/releases) 0.3 or later: copy `kubridge.skprx` to `ur0:tai/`, add the line `ur0:tai/kubridge.skprx` under `*KERNEL` in `ur0:tai/config.txt` (or in `ux0:tai/config.txt` if that file exists, since it is read first), and restart the console. GPU rendering also requires `libshacccg.suprx` in `ur0:data/`.
- **On Switch and Vita:** Touch input works in menus. Import and export saves through the title menu's `SAVES` window using the `import` and `export` folders next to the ROM (`sdmc:/switch/eidos/` or `ux0:data/eidos/`). The in-game Mod Manager installs mods from the mod index (excluding code mods on Vita).
- **PlayStation 4:** Install `eidos-ps4.pkg` on a console that runs unsigned packages (tested on firmware 13.52 with GoldHEN). Put your `.nds` ROM, as the only one, at the root of a USB drive or in `/data/eidos`, where the game data, settings, and saves also go.

On first launch, eidos verifies the ROM in that directory and extracts the required game data.

## Supported ROMs

Pokémon Black, White, Black 2, and White 2 (English, French, German, Italian, and Spanish) are supported and verified against known-good dumps during setup. Japanese and Korean cartridges are not yet supported.

## Status & Features

eidos runs Pokémon Black, White, Black 2, and White 2 natively (no emulator) on Windows, macOS, Linux, Android, and iOS, with experimental Nintendo Switch, PS Vita, and PS4 builds. It supports English, French, German, Italian, and Spanish. The main story is playable, with a widescreen one-screen layout, Remaster battles on the overworld map, mod support through an in-game Mod Manager, and online co-op for up to 16 players. Crashes and visual glitches can still happen. Report bugs on the issue tracker or Discord so they can be fixed in eidos or upstream in aletheia or epigonoi.

- **Single-Screen & Dual-Screen Modes:** Play in a unified widescreen window with adapted UI layouts for the overworld, battles, menus, and C-Gear/Pokédex apps, or use the classic dual-screen DS layout. Interface styles are Kosmos, Harmonia, and Plasma for Black and White, and Achroma, Horos, and Helix for Black 2 and White 2.
- **Remaster Battles:** Battles take place directly on the surrounding overworld map, with hand-tuned camera placements across ~150 locations in Black and White.
- **Hardware-Accelerated 3D:** High-resolution internal rendering with fog, edge marking, anti-aliasing, and outdoor shadows (`Soft`, `Sharp`, or `Original`) that follow the sun, the moon, and the season, with lit Unova battle sprites and `Glow`. Uses OpenGL by default, with native backends for Direct3D 12, Metal, and Vulkan.
- **Display & Speed Controls:** `Frame rate` setting (`Display` or `Original`, `Display` matching the monitor's refresh rate with game speed unchanged), native refresh-rate VSync, instant text, and fast-forward (`Tab` for 2× speed, `Tab + F` for 4×, `Left Shift + Tab` for uncapped; hold or toggle, rebindable, with a `>>` button on phones). A 3× speed is in `Settings > Controls`, and music and sound effects keep their normal speed.
- **Screen Readers:** Reads menus, battles, and dialogue aloud through the player's screen reader and guides the player across the map in all four games on Windows and Linux, by Lethal-Lawnmower ([docs/accessibility-players.md](docs/accessibility-players.md)).
- **Input & Settings:** Remappable keyboard and gamepad controls, touch controls (walk with the left thumb, act with the right), and the full `Settings` screen from the in-game menu.
- **Mod Support:** Built-in mod loader supporting file overrides, rule tweaks, and code mods (`docs/modding.md`). Install mods from the mod index via the launcher's **Mods** page or the in-game Mod Manager (`MODS` on the title menu).
- **Saves & Versions:** Play Pokémon Black, White, Black 2, and White 2 from one install using the title menu's `VERSION` button, with separate profiles (saves and mods) for each game and unlimited save slots. The `SAVES` window imports and exports emulator-compatible `.sav` files into a new slot without overwriting existing ones. The launcher includes a save editor for all four games; it stays off until turned on in the launcher's settings and backs up a save before writing.
- **Multiplayer & WFC (Experimental):** Co-op overworld presence, online Union Room trades and battles, and Mystery Gift distribution via a custom relay server.
- **Discord Status:** On desktop, your Discord profile can show the game, location, badges, and battles, never room codes or other players' names. Turn it off in `Settings > Network > Discord status`.
- **Developer Tools:** Three standalone apps in this repository, built with `ninja` and not included in releases:
  - **Spot Editor** (`tools/spot-editor`, `eidos_spots`): Places and previews the battle camera for each Remaster battle location.
  - **Scene Editor** (`tools/scene-editor`, `eidos_scenes`): Sets character walk paths in story scenes so characters do not pop in or vanish at the original DS screen edges in widescreen.
  - **Review App** (`tools/review`, `eidos_review`): Displays a game screen in one UI style side by side across every device window size (phones, tablets, consoles, and PC) and saves review comments to a file.

## Milestones

- [x] **Milestone 1**: Portability
  - [x] 32-bit reference build, warning-free on GCC, Clang, and MSVC
  - [x] Native 64-bit build (paired with aletheia's 64-bit source)
- [x] **Milestone 2**: Platform layer (SDL3)
  - [x] Windowing, keyboard, gamepad, and mouse/touch input
  - [x] Audio output and frame pacing at the DS's native 59.83 Hz
  - [x] Native execution of the game's boot sequence and frame scheduler
- [x] **Milestone 3**: 2D engine
  - [x] Backgrounds, sprites, affine layers, windows, and color blending
  - [x] Dual-screen composition driven by simulated DS hardware registers
- [ ] **Milestone 4**: 3D engine
  - [x] Geometry engine, textures, models, and maps
  - [x] GPU renderer with fog, edge marking, and anti-aliasing
  - [ ] Pixel-accurate verification against DS hardware
- [ ] **Milestone 5**: Audio
  - [x] Sequencer, instruments, PCM, ADPCM, and PSG channels
  - [x] Music, sound effects, and Pokémon cries driven by native sound calls
  - [ ] Verification against DS hardware audio output
- [ ] **Milestone 6**: Data
  - [x] First-run ROM verification and asset extraction
  - [x] Virtual file layer with mod overrides
  - [ ] Human-readable formats for extracted data
- [ ] **Milestone 7**: Gameplay
  - [x] Overworld, battles, menus, and save files
  - [ ] Fully playable from new game to credits
- [ ] **Milestone 8**: Modding and enhancements
  - [x] Higher internal resolution
  - [x] In-game settings menu
  - [x] Unified widescreen layout and Remaster battles
  - [x] In-game Mod Manager with mod index installs
  - [x] Custom species, types, TMs, and battle effects via mods
  - [ ] Stable mod API and documented data formats
- [ ] **Milestone 9**: Packaging
  - [x] Windows, macOS, and Linux builds with launcher
  - [x] Android and iOS builds
  - [x] Nintendo Switch and PS Vita builds (tested in emulators)
  - [ ] Nintendo Switch and PlayStation Vita builds verified on hardware
- [ ] **Milestone 10**: Pokémon White, Black 2 and White 2, and localization
  - [x] Pokémon White support
  - [x] Pokémon Black 2 and White 2 support
  - [x] French, German, Italian, and Spanish support
  - [ ] Japanese and Korean support
- [ ] **Milestone 11**: Multiplayer
  - [x] Co-op adventure for up to 16 players via relay server
  - [x] Online Union Room trades and battles
  - [x] Mystery Gift over Wi-Fi Connection
  - [ ] Trades and battles in co-op games
  - [x] Multiplayer in Black 2 and White 2

## Building from Source

### Requirements

- A checkout of [aletheia](https://github.com/Project-Holon/aletheia) alongside this repository, checked out at the revision specified in `docs/aletheia-pin.md`
- A legally obtained ROM of Pokémon Black or White (see [Supported ROMs](#supported-roms))
- CMake 3.16+, Ninja, and Python 3.11+
- For the 32-bit build: MinGW-w64 GCC (`i686-w64-mingw32-gcc`) or MSVC x86 (see `docs/building.md` and `docs/consoles.md` for 64-bit, mobile, and console toolchains)
- SDL3 (on Windows, run `python tools/fetch_sdl.py` to fetch prebuilt binaries)

### Build Steps

1. Clone both repositories into one folder. `<revision>` is the one in `docs/aletheia-pin.md`.

```bash
git clone https://github.com/Project-Holon/aletheia
git clone https://github.com/Project-Holon/eidos
git -C aletheia checkout <revision>
```

2. Extract your ROM in the aletheia folder. The build needs the English Pokémon Black ROM. `delink.py` unpacks the program code and writes `extract/arm9_dec.bin`. Its message about a missing DSi key is fine: eidos does not need the key.

```bash
cd aletheia
python tools/ndsrom.py extract "<your-rom>.nds" -o extract
python tools/delink.py
```

3. Build and test in the eidos folder. The first configure takes several minutes.

```bash
cd ../eidos
python tools/fetch_sdl.py    # Windows
cmake -S . -B build -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=cmake/ilp32-toolchain.cmake \
    -DALETHEIA_ROOT=../aletheia -DEIDOS_BOOT=ON -DEIDOS_OVERLAYS=ALL
cmake --build build
ctest --test-dir build
```

See `docs/building.md` for 64-bit builds, alternative compilers, and CMake options.

## Running

Launch `eidos_boot`. On first run, you will be prompted to select your ROM for verification and extraction.

Saves are stored in `profiles/Black/saves`, `profiles/White/saves`, `profiles/Black 2/saves`, and `profiles/White 2/saves` inside your user folder:
- **Windows:** `%APPDATA%\eidos`
- **macOS:** `~/Library/Application Support/eidos`
- **Linux:** `~/.local/share/eidos`

When the game crashes, it writes a crash report to the `crashes` folder of the same profile. Attach that file to your bug report.

### Default Controls

| DS Input | Keyboard / Mouse | DS Input | Keyboard / Mouse |
| --- | --- | --- | --- |
| D-Pad | Arrow keys | START | Return |
| A | X | B | Z |
| X | S | Y | A |
| L | Q | R | E |
| SELECT | Right Shift | Touch | Left click |

**Shortcuts:** `Tab` (2× fast-forward), `Tab + F` (4× fast-forward), `Left Shift + Tab` (uncapped fast-forward), `Alt + Return` (fullscreen), `F12` (screenshot).

## Community

Join the [Project Holon Discord](https://discord.gg/5s46T9XbZm) for troubleshooting, bug reports, multiplayer matchmaking, and development updates.

## Documentation

[`docs/README.md`](docs/README.md) lists every page. The main ones:

| File | Description |
| --- | --- |
| [`docs/architecture.md`](docs/architecture.md) | Overview: layers, the frame, folders, and integration with aletheia |
| [`docs/building.md`](docs/building.md) | Build options, compilers, and platform toolchains |
| [`docs/one-screen-ui.md`](docs/one-screen-ui.md) | The one-screen interface and how to add a screen |
| [`docs/controls.md`](docs/controls.md) | Keyboard, gamepad, mouse, and touch input |
| [`docs/battle-map.md`](docs/battle-map.md) | Real-map battles, from the game's files to the picture |
| [`docs/platforms.md`](docs/platforms.md) | Supported platforms and their differences |
| [`docs/hooks.md`](docs/hooks.md) | Replacing functions of the game |
| [`docs/distribution.md`](docs/distribution.md) | Folders, profiles, saves, and the standalone game |
| [`docs/modding.md`](docs/modding.md) | Mod loader, rules, and code mods |
| [`docs/multiplayer.md`](docs/multiplayer.md) | Relay-based multiplayer architecture |
| [`docs/test-switches.md`](docs/test-switches.md) | Debug and test flags |

## Acknowledgments

Thanks to:

- The [pokebw2](https://github.com/fuddlesworth/pokebw2) contributors, whose decompilation is part of what Pokémon Black 2 and White 2 are built on
- Lethal-Lawnmower, for screen reader support
- TbangIT, whose sprite relighting (#104) and [MasterUnima](https://github.com/TbangIT/MasterUnima) gave us the method and the inspiration for our battle sprite lighting, and for touch controls and fast-forward work
- [Prism](https://github.com/ethindp/prism), for passing speech to screen readers

Development of this project is assisted by Anthropic's Claude (via Claude Code); tooling and documentation are produced with its help under human direction and review.

## Legal

eidos is licensed under the GNU General Public License, version 3 (`LICENSE`), with additional permissions for mods and for the game's code (`LEGAL.md`). The mod API files and versions before 0.3.1 are under the MIT License (`LICENSE-MIT`). This repository contains no game assets. The build compiles the game's source from aletheia and [epigonoi](https://github.com/Project-Holon/epigonoi), and the game loads its assets from your own ROM.

Pokémon and Nintendo DS are trademarks of Nintendo. Pokémon Black, White, Black 2, and White 2 are copyright Nintendo, Creatures Inc., and GAME FREAK inc.

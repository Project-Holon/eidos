<h1><img src="docs/banner.png" alt="eidos"></h1>

A Switch 2 homebrew (kaiHEN) port of [eidos](https://github.com/Project-Holon/eidos), the native port of Pokémon Black and White built on the [aletheia](https://github.com/Project-Holon/aletheia) decompilation. For every other platform, and for eidos's features, see the upstream project.

> **Disclaimer:** This is an unofficial fan project, not affiliated with or endorsed by Nintendo, Game Freak, Creatures Inc. or The Pokémon Company. It contains no game assets. You need your own legally obtained copy of Pokémon Black or White.

## Status

Experimental. Tested by one person on one Switch 2, with Pokémon White.

- The overworld runs at about 60 FPS with `Settings > Display > Frame rate = Display`.
- Battles reach about 35 FPS with original shadows. Soft shadows drop them to about 7 FPS.
- Only the `bounds` memory mode works. The default `guard` mode crashed at launch.
- The build steps below are for Windows.

## Building `eidos.nro`

All commands are for PowerShell. The examples use `C:\eidos-work`.

### 1. Install the tools

```powershell
winget install -e --id Git.Git
winget install -e --id Python.Python.3.12
winget install -e --id Kitware.CMake
winget install -e --id Ninja-build.Ninja
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
winget install -e --id Docker.DockerDesktop
```

Close and reopen PowerShell afterwards, then start Docker Desktop and wait until it says it is running. If the Ninja install fails, run it from a PowerShell window that is **not** running as administrator.

### 2. Get the source

`aletheia` must sit beside `eidos`, at the pinned revision (see `docs/aletheia-pin.md`). `core.autocrlf=false` keeps the build script's line endings correct.

```powershell
mkdir C:\eidos-work
cd C:\eidos-work
git clone -c core.autocrlf=false -b switch2-port https://github.com/ConnorDuncan/eidos-ns2 eidos
git clone -c core.autocrlf=false https://github.com/Project-Holon/aletheia
git -C aletheia checkout 59ea5f706d1ffd03c8f3b027a09a344ad43175ee
git clone -c core.autocrlf=false https://github.com/ouncebrew/ounce-devkit
```

### 3. Build the devkit image (once)

```powershell
cd C:\eidos-work\ounce-devkit
docker build -t ounce-devkit .
```

### 4. Generate the game's C code

No ROM is needed to build. The second command writes stand-in files for the data that would otherwise come from one.

```powershell
cd C:\eidos-work\eidos
python tools\fetch_sdl.py --flavor mingw
python -c "import sys; sys.path.insert(0, 'tools'); import package_release; package_release.placeholders(r'C:\eidos-work\aletheia')"
python tools\build64.py --build-dir build64 --aletheia-root C:\eidos-work\aletheia --fetch --generate
```

**Do not run aletheia's `tools/delink.py`.** With a White ROM it rewrites `aletheia/layout`, which must stay Black's (White is converted at run time). If you already ran it:

```powershell
git -C C:\eidos-work\aletheia checkout -- layout
```

Then delete `build64`, `out-switch2` and `aletheia\build\gen`, and repeat this step.

### 5. Copy two dependencies into the repository folder

Docker only sees the `eidos` folder.

```powershell
mkdir deps\sdl-include
Copy-Item -Recurse "$env:LOCALAPPDATA\eidos\wasm\wabt-1.0.37" deps\wabt
Copy-Item -Recurse "$env:LOCALAPPDATA\eidos\sdl\SDL3-*-mingw\x86_64-w64-mingw32\include\SDL3" deps\sdl-include\SDL3
```

### 6. Compile

```powershell
docker run --rm -v "${PWD}:/work" -w /work -e EIDOS_SWITCH_TARGET=switch2 -e EIDOS_SWITCH_MEMCHECK=bounds ounce-devkit sh host/switch/build.sh build64/host deps/wabt deps/sdl-include out-switch2
```

The result is `out-switch2\eidos.nro`. The first build takes a long time.

### Rebuilding after changes

| You changed | Run |
| --- | --- |
| Only `host/` | Step 6 |
| `engine/`, `sdk/` or `stubs/` | The `build64.py` command from step 4, then step 6 |

Step 6 does not regenerate the game's C code, so skipping step 4 leaves engine changes out of the `.nro`. If you add or remove `--fast`, delete `build64` and `out-switch2` first, or old files will clash at link time.

## Installing and running

1. Copy `eidos.nro` to `sdmc:/switch/eidos/` on the SD card.
2. Put your `.nds` ROM in the same folder.
3. Start kaiHEN, then open the Homebrew Menu by holding **R** while launching a game.
4. Launch eidos. The first run extracts the game data on the console. Do not copy an `extract` folder from your PC.

Saves are in `sdmc:/switch/eidos/profiles/<Black or White>/saves`. Back them up before trying a new build.

## Settings

Shadows default to **original** on Switch 2. Keep it there: soft shadows are far too slow in battles. A shadow setting you saved earlier is kept.

For a steady picture rather than 60 FPS, set `Settings > Display > Frame rate` to **Original**.

## Troubleshooting

| Problem | What to check |
| --- | --- |
| `no SDL3 for MinGW x64` | Run `python tools\fetch_sdl.py --flavor mingw` |
| `words_sha1... .inc` is missing, or `no region named 'twl'` | Run the second command of step 4 |
| `multiple definition` in `out-switch2\link.log` | Delete `build64` and `out-switch2`, then repeat steps 4 and 6 |
| Crash at launch | Build with `EIDOS_SWITCH_MEMCHECK=bounds` |
| `called with no overlay resident` | `aletheia/layout` was changed: see step 4 |

Logs are in `sdmc:/switch/eidos/stderr.txt` (the previous run's is `stderr.last.txt`), and crash reports in `profiles/<version>/crashes`.

To add timing information to the log, create `sdmc:/switch/eidos/env.txt` containing:

```
EIDOS_FPS=1
EIDOS_SLOW_LOG=1
```

## Credits and legal

eidos is by [Project Holon](https://github.com/Project-Holon/eidos). The Switch 2 support uses [ounce-devkit](https://github.com/ouncebrew/ounce-devkit), [libounce](https://github.com/ouncebrew/libounce) and [OunceVK](https://github.com/ouncebrew/OunceVK). It was developed with the help of Anthropic's Claude.

eidos is licensed under the GNU GPL version 3 (`LICENSE`), with additional permissions (`LEGAL.md`); the mod API files are MIT (`LICENSE-MIT`). It contains no game assets or decompiled game source. See `LEGAL.md`.

Pokémon and Nintendo DS are trademarks of Nintendo. Pokémon Black and White are copyright Nintendo, Creatures Inc. and GAME FREAK inc.

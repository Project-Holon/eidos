# Consoles: the Switch, the Vita and the PS4

Status (2026-11-07): the Switch program builds (`eidos.nro`) and runs in
Ryubing through the opening; the Vita program builds (`eidos.vpk`) and
stops at its first frame in Vita3K (below, "The Vita build"). This page holds
the plan, what is ready, and the measurements that decide the route. The
research behind it (sources, prior art, open questions) is in the project's
research notes; the facts that matter are repeated here.

## The route

Both consoles take the 64-bit route the desktops use for 64-bit
(docs/lp64.md): the game compiled to wasm32, translated to C by wasm2c, and
linked with a native host (host/). The game's records then keep the DS's
layout on any CPU, and the host is the only part that knows the platform.

What a console changes:

- **Memory checks.** A desktop reserves 8 GiB of address space and lets
  guard pages catch a stray access. Horizon (Switch) and the Vita's kernel
  give neither the reservation nor fault signals. The host option
  `EIDOS_HOST_BOUNDS_CHECKS` builds the same program with an explicit check
  on every access, and the module's memory is one heap block of a fixed
  budget (`EIDOS_HOST_MEMORY_MB`), grown once at start so it never moves
  (host/main.c; the SDL surfaces made from module pixels rely on that).
  It builds and runs on a desktop, so its cost is measured here first.
- **Graphics.** The Switch has OpenGL 4.3 through devkitPro's Mesa
  (nouveau): the OpenGL backend as it is. The Vita has a GLES2-class GPU
  (vitaGL): the presenter runs there (below). The GPU 2D path needs
  integer textures, so the CPU composes the 2D screens on the Vita. The
  GPU 3D path has a form of its own for that class of GPU ("GPU 3D on the
  Vita", below), off by default.
- **The host layer.** Files, threads (fibers: host/fiber.c's AArch64 stack
  switch), sockets, audio and input go through libnx or VitaSDK.  SDL2 is
  the packaged SDL on both (devkitPro `switch-sdl2`, VitaSDK); SDL3's own
  Switch port exists but only for licensed developers.  So the host keeps
  its SDL3 calls and a layer answers them with SDL2 (host/switch/, below).
- **Left out at first:** the launcher, mods (WAMR), multiplayer (mbedtls),
  the crash handler. The ROM is extracted on a PC (or on the console) and
  the data folder copied to the SD card.
- **Layout:** the one-screen layout only (docs/building.md's phone plan:
  touch is the bottom screen, buttons map straight).

## Toolchains

They install inside the Ubuntu WSL distribution, so Windows stays clean.

- Switch: devkitPro's Docker image `devkitpro/devkita64` (devkitA64 15.2,
  libnx 4.12, SDL2 2.28.5, Mesa 20.1 with EGL and GLES, glad).  devkitPro's
  package servers refuse command-line downloads, so the image is the way
  in; it runs under Docker inside the Ubuntu WSL distribution.
- Vita: VitaSDK (`vdpm`), the same way, once the Switch build runs.
- Testing: an emulator first (Ryujinx's maintained fork for the Switch;
  Vita3K for the Vita), then the owner's modded Switch.

## Steps

1. Measure the bounds-checked build on a desktop. Done for Windows x64;
   numbers below.
2. Toolchain. Done (the Docker image above).
3. Compile the wasm2c output and the runtime with devkitA64. Done: the 96
   files of the game compile with no error or warning (39 MB of code).
4. Host layer for libnx with SDL2, packaged as an `.nro`. Done, not run
   yet: `host/switch/build.sh` (below).
5. Run in the emulator, then on the console; measure; tune (workers: 3,
   internal resolution 1x).
6. The Vita after that, with the GLES2 presenter first. Done (vitaGL,
   below): it runs in Vita3K.

## Black 2 and White 2

They are in the same program as Black and White ([bw2.md](bw2.md), "One program, two modules"), with one entry in the
console's menu. What the package needs is the second module's generated C:

- Switch: `host/switch/build.sh` takes it when the 64-bit host build has it
  (`tools/build64.py --epigonoi-root`): `bw2_*.c` and `bw2.h` lie beside
  `game_*.c` then.
- PS4: `tools/build_ps4.py --epigonoi-root`, one package, one title.
- Vita: its programs are compiled for ARM without the modules, so the package
  has two, `eboot.bin` for Black and White and `bw2.bin` for Black 2 and
  White 2, with one bubble. Changing the game ends one and starts the other
  (`sceAppMgrLoadExec`, `engine/boot/pairs.c`), and `ux0:data/eidos/next.txt`
  tells it which game to play. `bw2.bin` is built first (`-DEIDOS_GAME=bw2
  -DEIDOS_ALL_GAMES=ON`, target `eidos_bw2.self`), and the package takes it with
  `-DEIDOS_ALL_GAMES=ON -DEIDOS_VITA_BW2=<file>`. The release workflow has both
  commands.

None of these was built or played yet.

### What a tester goes through

Only a device can tell whether the change of the game works there: the module's
memory is mapped a second time, and the graphics and the sound open again in
the same window. Use saves you can lose, and send the log
(`stderr.txt` in the eidos folder) with what you found.

1. Start eidos with Black (or White) and Black 2 (or White 2) installed. The
   title menu comes up, with sound.
2. Choose VERSION on the title menu and go to the other pair, ten times, back
   and forth. Each time the picture stands for a moment, goes black, and the
   other title menu fades in. Note how long it takes the first and the tenth
   time. Look for a white flash, a torn picture and a wrong size.
3. After the tenth change: does the controller still work, and on a phone the
   touch? Is there sound?
4. Continue a save in Black 2, walk a few steps, open the X menu and save.
   Leave to the title screen, change to Black and back, continue: you stand
   where you saved.
5. Fight a wild Pokémon in Black 2 after a change, and one in Black after the
   next change. Pictures, sound, and does it end?
6. Close eidos in Black 2 and start it again: it opens Black 2.
7. Leave eidos in the background for a minute after a change (a phone: another
   app; a console: its menu) and come back.

## The Switch build

`host/switch/build.sh <host build dir> <wabt source> <SDL3 include dir>
<out dir>`, in devkitPro's image, makes `eidos.nro` from a 64-bit host
build made with `EIDOS_HOST_BOUNDS_CHECKS=ON` (its `game_*.c`, `game.h`
and `gl_imports.c`).  The pieces:

- **The SDL3-on-SDL2 layer** (`host/switch/`).  `sdl3_on_sdl2.c` is built
  with SDL3's headers and gives the host every SDL3 function it calls, in
  SDL3's own types: an event is written in SDL3's layout, because
  host/sdl.c copies its bytes to the game.  `sdl2_side.c` does the work
  with SDL2.  Both libraries use the same names, so the build renames
  SDL2's in a copy of its library (`S2_SDL_*`, about 1,170 names) and the
  two files talk through `sw2.h` in plain C types.
  `sdl3_gpu_stubs.c` (written by `gen_gpu_stubs.py` from SDL_gpu.h) makes
  every GPU function fail, so the game finds no native renderer and draws
  with OpenGL ES, as on any system where it cannot start.
- **The host on the Switch.** It takes the phones' way (`HOST_MOBILE`):
  the folder `sdmc:/switch/eidos/` holds `extract/` (the game data),
  `extract-IRAO/` (White's, when added), `profiles/` (`Black/` and
  `White/`; an older version's `profile/` is copied in once and left
  there), `args.txt`, `env.txt` and `stderr.txt`; Mesa's desktop
  OpenGL (4.3 core) first, as the desktop draws, and OpenGL ES 3.0 when
  that context does not come up (`HOST_GL_ES_FALLBACK`, host/sdl.c); the
  one-screen layout.  The ROM for the first run is the first `.nds` file
  in that folder (`host/pick_switch.c`).  Fibers use the AArch64 stack
  switch with 4 MiB stacks, since Horizon commits heap memory when it is
  allocated.  `host/switch/include/` covers what newlib lacks
  (`sys/mman.h`, `sigsetjmp`); `timegm` is written out in host/main.c.
- **Memory.** The game's memory is taken at start: 1024 MiB when the process
  has 2 GiB or more, else 512 (`host/switch/vmem.c`; `EIDOS_SWITCH_MEMORY_MB`
  in `env.txt` sets it).  Of the 754 battle spots, 14 do not build their real
  map in 512 MiB (Route 3, Route 13, Nacrene City, Giant Chasm, Lacunosa
  Town: the tall grass asks for one block of up to 75 MiB) and all do in
  768 and in 1024, on a Windows build with that limit.  512 MiB is more
  than an applet (the Album) gets, so the program is started over a game
  (holding R while starting one) for the full memory.
- **First runs (Ryubing 1.3.3, 2026-11-07).** The opening plays; 2400
  frames, no crash.  `--profile` per game frame: the game's own step 0.7 ms,
  the CPU 2D compositor 57 ms, sound 29 ms (it renders as much sound as the
  frame lasted), 3D 6 ms.  The same scene on the desktop: 0.06, 3.2, 0.2
  and 0.7 ms.  The emulator costs 10 to 18 times; the real cost on the
  console is the 2D compositor, about 16 ms at a Switch core's speed, so
  the GPU 2D path is the Switch's work for 60 fps.  The picture is whole (2026-11-08):
  the "column one sixth of its width" seen before was the read-back, not
  the frame.  In Ryubing one `glReadPixels` of the whole 1920x1080 window
  returns only the first part of each row (RGB or RGBA alike), while
  one row is whole.  The Switch host's `glReadPixels` (tools/
  wasm_gl_imports.py) now reads a row at a time, into memory or a
  pixel-pack buffer: the dump shows the DS rectangle whole, and the GPU 2D
  check (`EIDOS_G2D_GPU_CHECK`) went from 1098 of 2393 screens different
  (only the first 64 columns of each read back) to none.  A
  minimal SDL2 + Mesa program (clear, full-window quad, half-window
  viewport) drew the whole window as well.

## The Switch 2 build (kaiHEN)

`host/switch/build.sh` with `EIDOS_SWITCH_TARGET=switch2`, in the ounce-devkit
image, builds `eidos.nro` for Switch 2 homebrew.

### Status

Experimental. Tested by one person on one Switch 2, with Pokémon White.

- The overworld runs at about 60 FPS with `Settings > Display > Frame rate = Display`.
- Battles reach about 35 FPS with original shadows. Soft shadows drop them to about 7 FPS.
- Only the `bounds` memory mode works. The default `guard` mode crashed at launch.
- The build steps below are for Windows.

### Building `eidos.nro`

All commands are for PowerShell. The examples use `C:\eidos-work`.

#### 1. Install the tools

```powershell
winget install -e --id Git.Git
winget install -e --id Python.Python.3.12
winget install -e --id Kitware.CMake
winget install -e --id Ninja-build.Ninja
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT
winget install -e --id Docker.DockerDesktop
```

Close and reopen PowerShell afterwards, then start Docker Desktop and wait until it says it is running. If the Ninja install fails, run it from a PowerShell window that is **not** running as administrator.

#### 2. Get the source

`aletheia` must sit beside `eidos`, at the pinned revision (see [aletheia-pin.md](aletheia-pin.md)). `core.autocrlf=false` keeps the build script's line endings correct.

```powershell
mkdir C:\eidos-work
cd C:\eidos-work
git clone -c core.autocrlf=false https://github.com/Project-Holon/eidos
git clone -c core.autocrlf=false https://github.com/Project-Holon/aletheia
git -C aletheia checkout 59ea5f706d1ffd03c8f3b027a09a344ad43175ee
git clone -c core.autocrlf=false https://github.com/ouncebrew/ounce-devkit
```

#### 3. Build the devkit image (once)

```powershell
cd C:\eidos-work\ounce-devkit
docker build -t ounce-devkit .
```

#### 4. Generate the game's C code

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

#### 5. Copy two dependencies into the repository folder

Docker only sees the `eidos` folder.

```powershell
mkdir deps\sdl-include
Copy-Item -Recurse "$env:LOCALAPPDATA\eidos\wasm\wabt-1.0.37" deps\wabt
Copy-Item -Recurse "$env:LOCALAPPDATA\eidos\sdl\SDL3-*-mingw\x86_64-w64-mingw32\include\SDL3" deps\sdl-include\SDL3
```

#### 6. Compile

```powershell
docker run --rm -v "${PWD}:/work" -w /work -e EIDOS_SWITCH_TARGET=switch2 -e EIDOS_SWITCH_MEMCHECK=bounds ounce-devkit sh host/switch/build.sh build64/host deps/wabt deps/sdl-include out-switch2
```

The result is `out-switch2\eidos.nro`. The first build takes a long time.

#### Rebuilding after changes

| You changed | Run |
| --- | --- |
| Only `host/` | Step 6 |
| `engine/`, `sdk/` or `stubs/` | The `build64.py` command from step 4, then step 6 |

Step 6 does not regenerate the game's C code, so skipping step 4 leaves engine changes out of the `.nro`. If you add or remove `--fast`, delete `build64` and `out-switch2` first, or old files will clash at link time.

### Installing and running

1. Copy `eidos.nro` to `sdmc:/switch/eidos/` on the SD card.
2. Put your `.nds` ROM in the same folder.
3. Start kaiHEN, then open the Homebrew Menu by holding **R** while launching a game.
4. Launch eidos. The first run extracts the game data on the console. Do not copy an `extract` folder from your PC.

Saves are in `sdmc:/switch/eidos/profiles/<Black or White>/saves`. Back them up before trying a new build.

### Settings

Shadows default to **original** on Switch 2. Keep it there: soft shadows are far too slow in battles. A shadow setting you saved earlier is kept.

For a steady picture rather than 60 FPS, set `Settings > Display > Frame rate` to **Original**.

### Troubleshooting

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

## The PS4 build

The PS4 takes the 64-bit route (docs/lp64.md) with guard pages, as a desktop:
its kernel gives the 8 GiB reservation. The game is played on a PS4 Slim
(firmware 13.52 with GoldHEN); other models and firmwares are untried. It needs
a console that runs unsigned packages.

On Ubuntu 24.04:

    sudo apt install clang-18 lld-18 cmake ninja-build pkg-config patch \
        python3-venv bison flex glslang-tools
    python3 tools/build_ps4.py --build-dir build-ps4 --aletheia-root <aletheia>

makes `build-ps4/Eidos-PS4-v<version>.pkg` (the version: `host/ps4/version.txt`).
There is no game data in it. The first start asks for the ROM: the only `.nds`
file at the root of a USB drive or in `/data/eidos`, where the game data,
settings, saves and log (`stderr.txt`) also go.

**What comes from other projects.** The repository has none of their code.
`tools/fetch_ps4.py` downloads it, with fixed versions and checked hashes:

| What | From | Licence | In the package |
|---|---|---|---|
| PS4 toolchain 0.5.4 | OpenOrbis | GPL-3.0 | its C library, start code and modules |
| Mesa 26.0.8 (RADV, the Vulkan driver) | Mesa | MIT, mostly | yes |
| The PS4 changes to Mesa | dsxmello/TriAevumPS4, from DolphinPS4 and dusklight-ps4 | those projects are GPL; the two added files say MIT | yes |
| libdrm 2.4.125 | freedesktop.org | MIT | headers only |
| OpenSSL 1.1.1f | Ubuntu 20.04 | OpenSSL | no (OpenOrbis's PkgTool loads it) |

eidos is under GPL-3.0 from 0.3.1, as OpenOrbis's C library is, so the release
has the package (`eidos-ps4.pkg`, the job `ps4` of the release workflow).

The pieces, in `host/ps4/`:

- **The entry** (`main.c`). The game runs on a thread with a large stack; this
  one shows messages on the television. A PS4 program must not exit, so the
  end is caught and OPTIONS leaves.
- **SDL3** (`sdl3.sh`, `sdl_ps4.c`). SDL3's own sources with drivers for the
  window, the DualShock 4 and the sound.
- **Vulkan** (`mesa.sh`). SDL3's GPU renderer over RADV, linked in.
- **Memory** (`vmem.c`, `malloc.c`). Direct memory behind the guard pages, and
  a lock around musl's malloc.
- **USB drives** (`usb.c`). Outside a program's sandbox; GoldHEN's system call
  opens the way.

What differs on the PS4 outside that folder is under `EIDOS_PS4` in the game
module and `__PS4__` in the host.

## The Vita build

The Vita takes the native 32-bit route, not wasm2c: its Cortex-A9 at 444 MHz
has no room for the bounds checks, and the native build is ILP32 already.
VitaSDK's Docker image (`vitasdk/vitasdk`) has SDL3, vitaGL and kubridge;
the build is this project's CMake with `vita.toolchain.cmake`, packaged by
`vita_create_vpk` (title id `EIDS00001`).  A VitaSDK toolchain unpacked by
hand (the Windows one of `vitasdk/autobuilds` builds it too) needs these
packages of `vitasdk/packages` in its `arm-vita-eabi` folder: zlib, taihen,
kubridge, libmathneon, SceShaccCgExt, vitaShaRK, vitaGL, sdl3 and
vita-rss-libdl (the libdl that calls SceSblSsMgr's hash; vita-libdl is
another library with the same file names).

- **The DS's layout.** ARM EABI aligns a 64-bit member to 8 and sizes an
  enum to its values; the DS does neither.  The game's sources get
  `sdk/wasm_layout.h`'s `#pragma pack(4)` (as wasm32) and
  `-fno-short-enums`; the files that talk to SDL3 and the C library keep
  the system's own layout and enum size.
- **The program's folder** is `ux0:data/eidos/` (extract/, extract-IRAO/
  for White, profiles/ with Black/ and White/, args.txt, env.txt,
  stderr.txt; an older version's profile/ is copied in once and left
  there), the ROM the first `.nds` file there; the
  C heap is 160 MiB.  The package asks for the extended memory budget
  (`ATTRIBUTE2=12` in param.sfo: about 365 MiB in place of an application's
  256), which the heap beside the GPU's memory and vitaGL's pools needs.
- **What the player installs.** The kernel plugin `kubridge.skprx`, 0.3
  or later: in `ur0:tai/`, with the line `ur0:tai/kubridge.skprx` under
  `*KERNEL` in `ur0:tai/config.txt`, then a restart of the console.
  taiHEN reads `ux0:tai/config.txt` first and the `ur0:` file only when
  that one is not there.  The game does not run without the plugin
  (below, "Calls to DS code addresses" and the two layers).  Versions 0.1
  and 0.2 have no exception handlers.  Without it, or with one of those,
  the first call jumps to address 0 and the system ends the program, and
  no system call tells a program about it beforehand.  So the program
  writes `ux0:data/eidos/kubridge_check`
  before that call and deletes it when both handlers have answered.  A
  start that finds the file does not call: the system's message box says
  what to install, stderr.txt says the same, the file is deleted and the
  program ends (`bw_plat_crash_code_resolver`, `sdk/plat_crash.c`, and
  `boot_vita_kubridge_ok`, `engine/boot/vita.c`).  The first start
  crashes, the second explains it.  Before the call, stderr.txt says
  whether the system has a module named kubridge, which of the two
  config.txt files is there, each line of them that names kubridge with
  its section, and the size of the file that line names (0.3.1_hotfix has
  11,630 bytes).  An error code from kubridge gives the
  message at once.  `libshacccg.suprx` is for the OpenGL presenter only
  (below).
- **The start-up log.** Every build writes a line to stderr.txt before each
  step of the start, from the DS memory to the game's first picture:
  `eidos: start 1.234: setup window: renderer` (the seconds since the
  program started).  Each line is on the card before the step begins, so
  after a crash the last line names the step that did not end
  (`VITA_STEP`, `sdk/vita_step.h`).
- **After a crash on a console.** A fault that is not a DS address writes
  one line to stderr.txt (`eidos: vita: crash: data abort, address ... pc
  ... lr ... status ... start ...`) and gives the handler back, so the
  system ends the program and writes its dump to `ux0:data/`
  (`psp2core-*.psp2dmp`).  Until 0.3.0 the handler only returned, and
  kubridge ran the same instruction again for ever: a frozen console and
  no dump.  An invalid instruction and a GPU fault are the system's alone:
  a dump and no line.  To find the code of an address, take the
  unstripped `eidos_boot` of the same build:
  `arm-vita-eabi-addr2line -f -e eidos_boot (pc - start + _start)`, where
  `_start` is its address in `arm-vita-eabi-nm eidos_boot`.  A dump is
  read with `vita-parse-core` and the same file.  A dump holds the
  program's memory: it is private to the player who sent it.  SDL writes
  its own errors to `ux0:data/SDL_Log.txt`.
- **Clocks and cores.** At start the program sets the CPU to 444 MHz (an
  application starts at 333), the bus and the GPU to 222 and the GPU's
  crossbar to 166, and says the clocks and the free memory once in
  stderr.txt (`eidos: vita: clocks ...; free memory ...`).  The C library
  counts one core, so `bw_cpu_count` says 3 (the cores an application has):
  the screens' compositor then has two workers.  The game's thread is kept on
  core 0 and the threads it starts take cores 1 and 2 in turn.  For a
  comparison on a console, in env.txt: `EIDOS_VITA_CLOCKS=0` (the system's
  clocks), `EIDOS_VITA_PIN=0` (threads on any core), `EIDOS_VITA_CORES=1` or
  `2` (fewer cores counted).  None of the three is measured on a console
  yet; Vita3K shows the memory and the core count's effect, not the clocks.
- **The presenter.** OpenGL through vitaGL when the player has extracted
  the console's shader compiler (`ur0:data/libshacccg.suprx`, or
  `ur0:data/external/`); it comes from the player's own firmware and is
  never shipped.  Without it, SDL's renderer on GXM.  vitaGL takes OpenGL
  ES 2.0's GLSL, so plat_gl.c rewrites each GLSL 3.30 shader before it
  compiles (`vita_glsl`): in/out become attribute/varying, the output is
  gl_FragColor, `texelFetch` reads the texel's centre, the quad's corner
  is a vertex attribute instead of gl_VertexID, and `clamp` gets integer
  forms.  The shaders compare vectors with `all(equal())` and
  `any(notEqual())` on every system, since Cg compares a component at a
  time.  The programs that show CPU-drawn screens are compiled this way:
  the screens, the panel, the blur and the interface canvas.  The
  scene-change blend needs `glBlendColor`, which vitaGL lacks, so the
  Vita cuts instead.  vitaGL's pools are fixed (32 MiB RAM, 64 MiB video
  memory, 16 MiB physically contiguous) and the window is 960x544; the
  value vglInit* returns says the resolution fell back, not that it
  failed.  It runs in Vita3K (2026-11-08): every program compiles with
  the console's own compiler and the one-screen layout shows.
- **What the Vita does to keep time** (2026-12-27).  The game's threads run
  on core 0.  The sound has a thread on core 2 and a picture that is late is
  drawn and shown from core 1 beside the game's next step
  (`engine/boot/beside.c`): vitaGL takes one caller at a time, so the next
  frame waits for that thread first.  The interface is painted only where it
  changed (`engine/ui/kit.c`), the presenter sends only rows that changed
  (`send_picture`, `engine/platform/plat_gl.c`), and copies into the DS's
  video memory do not go through the fault handler (`MIi_CpuCopy32`).  The
  mixer, the 2D compositor, the 3D geometry and the file and language caches
  are faster on every platform.  None of it changes a picture or a sample.
  A player can turn each part off with a line in `ux0:data/eidos/env.txt`:
  `EIDOS_SOUND_THREAD=0`, `EIDOS_GL_THREAD=0`, `EIDOS_UI_LIST=0`,
  `EIDOS_GL_SEND_ALL=1`, `EIDOS_SND_BLOCK=0`, `EIDOS_G2D_FAST=0`,
  `EIDOS_G3D_FAST=0`, `EIDOS_VITA_MEM=0`, `EIDOS_NO_FILE_PAGES=1`,
  `EIDOS_LANG_PLAIN=1`, `EIDOS_VITA_PIN=0`; `EIDOS_VITA_PLAIN=1` is all of
  them.  The start-up log (stderr.txt) has the lines `parts on` and `parts
  off`.
  The settings' Display > FPS counter (off by default) shows the pictures a
  second at the top left of the one-screen layout; without the player's
  shader compiler there is no such layout, and no counter.
- **GPU 3D on the Vita** (2026-12-01, on by default; the line
  `EIDOS_VITA_GPU3D=0` in `ux0:data/eidos/env.txt` turns it off, and the
  CPU rasteriser then draws the 3D as before).  The DS's 3D engine drawn by
  the GPU, with shaders written for OpenGL ES 2.0 as it is:
  `plat_gl3d_es2.h` (the polygons) and `plat_gl_es2.h` (the screen with
  its 3D, and the one-screen world).  With it the one-screen layout shows
  its full-window world on the Vita, where the CPU path shows the DS
  rectangle.  What it draws: Z-buffer and W-buffer frames (the title and
  the main menu are W-buffer frames), textures, translucency, the toon
  table, the two-pass rule for textures with partial alpha.  What it does
  not: edge marking is not drawn (the other systems draw none at their
  default setting either), and a frame with fog stays on the CPU
  rasteriser, as does the battle backdrop.  A W-buffer frame's depth comes
  from the vertex, since this fragment shader cannot write it:
  `plat_gl3d.c` clips each polygon to the game's z planes and gives every
  vertex the clip z that makes the GPU's own depth 1 - c / w
  (`wbuf_by_vertex`).  That depth is exact per pixel (1 / w is linear on
  the screen) and keeps w's order.  Its 24 bits lie differently from
  w / 2^24: two surfaces closer together than (far w)^2 / (c * 2^24) test
  as equal.  Checked on a desktop GPU against the shader's own depth
  (`EIDOS_GL_WBUF_VERTEX=1`, OpenGL on Windows, the title and the main
  menu in both layouts): the main menu's pictures are identical, the
  title's differ in 1 to 11 single pixels on the dragon's edges, of 0.9 to
  3.7 million.  Measured in Vita3K on
  the field walk in Nimbasa City: 100% game speed and 60 pictures a second,
  against 60 to 70% and 16 to 20 with the CPU rasteriser.  Vita3K draws
  with the PC's graphics card, so this number shows the CPU time saved and
  not a Vita GPU's fill speed.  What vitaGL and the console's compiler
  needed, each found by test in Vita3K:
  - no integer arithmetic in a shader, and no integer uniforms: a value is
    a float that holds a whole number, and a switch is set with
    `glUniform1f` (`GL_SWITCH`).  With integer uniforms a run of polygons
    drawn alone left no pixel.
  - no GLSL `mod`: with it the field's tree leaves and the plaza's tile
    lines (textures that repeat) were not drawn.  The wrap is
    `v - m * floor(v / m)`, with which they are.  The cause: vitaGL's
    GLSL header has `#define mod(x,y) fmod(x,y)`, and `fmod`'s result takes
    the sign of a negative x, where GLSL's `mod` is never negative.  The
    same header gives `dFdx` (as `ddx`) and `texture2DLod` (as `tex2Dlod`),
    and no `dFdy`.
  - the fragment shader writes no depth: a depth it wrote landed as the
    nearest one.  This is why a W-buffer frame's depth comes from the
    vertex there.
  - one `discard` in the shader, taken on a single condition: three
    separate ones together left no pixel.
  - a pixel's place comes from the quad's own coordinate, not from
    `gl_FragCoord`, whose y depends on the target the library last drew to.
  - one pass into a target at start-up, before the first frame: without
    it every target stays empty and the window's next pass is lost.
  - `glPixelStorei` knows `GL_UNPACK_ROW_LENGTH` alone and raises
    `GL_INVALID_ENUM` for the rest, so the 3D frame does not set the
    alignment there and clears older errors before it starts.
  - no pixel-pack buffer: a frame read back for the DS-size picture is
    read at once.
  Vita3K copies a target back to the program only with
  `disable-surface-sync: false`, which a picture test needs
  (`EIDOS_GL_DUMP`, `EIDOS_VITA_G3D_DUMP`) and a measurement must not use.
  Checked in Vita3K: the field and the field menu in the one-screen
  layout, the field in the two-screen layout, and the party screen, the
  Pokédex list and the Bag over the blurred field (the blur's own program
  runs as it is).  Open points:
  - In Vita3K a picture drawn into a target sits one row low.  A quad over
    a whole target of 256x192, 339x192 or 960x544 leaves the target's top
    row unwritten (the clear does not reach it either) and loses its own
    bottom row.  The 3D picture is therefore one of its rows low: one
    window row in the one-screen world, one empty row at the top of the DS
    screen in the two-screen layout.  The window's own pass has no such
    shift.  Whether a console does the same is not known, so nothing
    corrects it.
  - vitaGL halves a viewport's width as an integer, so a target with an
    odd width loses its last column.  The window's size and the DS sizes
    are even.  `EIDOS_3D_ROWS` can give an odd width.
  Until aletheia `ec440a717a` (docs/aletheia-pin.md) the Bag and the party
  screen stopped in Vita3K with either 3D path: PROCSYS_StepProc read the
  proc's data at its DS address in the overlay it had just loaded
  (0x021BB96C for the Bag in overlay 70, 0x021BED00 for the party in
  overlay 91), from the field menu's proc table in overlay 10
  (`d_021712CC`, 12 records of overlay id and proc data), whose proc data
  words the data registry typed as numbers.  The Pokédex list made an
  invalid read and write at 0x02FE3FF8 every frame (its VBlank task reached
  the IRQ check word through an enum-typed base that tools/dsaddr.py did not
  rewrite).  On a console the run-time layer below covers such an access,
  Vita3K does not: a screen that opens in Vita3K has no access of that kind
  left on its way.  The test: open the screen from the field menu with
  scripted keys, take pictures of it, and count the `invalid_access` lines
  in the emulator's log (run with `LOG_INVALID_ACCESS=1`), which must be 0.
  Battles (2026-12-01): the battle stands on the game's own background on
  the Vita.  The real-map scene behind a one-screen battle needs a program
  this renderer has not, and the battle asks for it only where the
  renderer names it (`G3D_SNAP_BACKDROP`, sdk/battle_view.c `real_map`).
  Before that rule a Vita battle was drawn on black, with either 3D path.
  In Vita3K a battle did not get past its first lines at aletheia
  `ec440a717a`: the battle overlay's data held function addresses that the
  data registry typed as numbers (its proc data, then a table of about a
  hundred handlers), and the first call through one stopped the game.  A
  scan of every overlay for such words (a word of the data range that is a
  function's address and has no row in the overlay's relocation table)
  counted 240 in 32 overlays.  Aletheia typed them (`94992ec984`), and at
  the pin `b80ccc4b0c` the scan counts none in an overlay's own functions
  and a whole wild battle runs in Vita3K, from the encounter to the field
  again, with no invalid access in the emulator's log.  Two more faults of
  that battle went on the way: the gauges' OBJ VRAM base and the lower
  screen's move buttons' (33,312 and 1,024 invalid writes a battle), each
  an enum constant the port's rewrite could not see, each a byte pointer
  on the host now (`da326ccb56`, `b80ccc4b0c`).
- **Real-map battles on the Vita** (2026-12-01).  The battle backdrop's renderer (the placed map
  behind a one-screen battle, `plat_gl3d.c` `backdrop_draw`) has one GLSL
  3.30 fragment shader for the map, the cloud dome and the pass drawn again
  over a Pokemon, with seven discards.  The Vita's compiler takes one
  discard on one condition, so `plat_gl3d_bd_es2.h` has a program for each
  thing the game's own frames draw: the map (its texture, its alpha window,
  its fog), the map in a frame with clearance entries (the trees and the
  surfaces the camera's clearance takes out), and the cloud dome.  The 3.30
  shader's pass over a Pokemon is the spot editor's alone, so it has no
  program there; the game's pass after its sprites and its depth passes for
  the grass leaves are the map's program again.
  - A frame takes the clearance program only when it has entries, and of
    four programs (loops of 4, 8, 16 and 32 entries) the shortest that
    holds them: the compiler unrolls a loop, so a pixel pays for the loop's
    length.  The entries rise through a battle's opening camera move to 20
    and more, so the longest is in use often.
  - In that loop an entry is taken whole through a select (the entry
    inside the count, zeros past it) and the body has no branch: each
    entry gives one truth value made of comparisons joined with `&&` and
    `||`.  That form was found by test.  Written as the 3.30 shader has it
    (an `if` for the count around an `if` for a tree entry around the `if`
    of the tag), the tag test never held on the Vita build: a tree the
    camera's clearance had taken out stayed drawn, in front of the camera
    (Route 3: the tree of tag 35, on 44,969 pixels).  The entry's four
    values and the tree's own tag were right in the shader, read back as
    colours.  The body as one expression with the entry read straight from
    the list still drew the tree, and drew it no more once a statement
    that only copied the entry stood in the loop.  With the select the
    tree is gone.  The cause is not known (the compiler, or Vita3K's
    reading of its output), so a console may behave another way.  The map
    program's fog block still has its nested `if`s, and no scene with fog
    was run on the Vita build.
  - A sprite's depth of its place comes from the vertex
    (`sprite_z_vertices`): the fragment shader cannot write a depth there.
    The depth is linear in the cell's own, so clip z = K w + 0.05 z gives
    every pixel the 3.30 shader's value.  Each corner is held between the
    near and the far plane, where that shader holds each pixel.
  - The pictures' smaller copies are made by the same rule as on a PC
    (alpha-weighted, with a cut-out picture's covered share kept) and
    written over the chain vitaGL's `glGenerateMipmap` lays out, level by
    level.  That chain ends at the level whose shorter side is 2, and a
    picture whose sides are not powers of two has none.
  - The same fragment sources run on a desktop GPU with
    `EIDOS_GL_BD_ES2=1`, under a GLSL 3.30 prelude, with the sprites' depth
    from the vertex.  Against the 3.30 shader, 16 wild battles (forest,
    tall grass, routes, a city, a cave: 64 pictures at 960x540, the clock
    fixed and the animations held) are the same pixel for pixel but for 59
    pixels of one walkway's edge in two pictures, 6 steps of 255 apart.
    Those are a different mip level: the 3.30 shader reads its texture
    after its discards, where a pixel's neighbours may be gone and the
    level is not defined.  With both shaders reading level 0, a test of
    that one battle (4 pictures, on the first form of the Vita text), the
    pictures were the same.
  It is on by default since 2026-12-03 (`EIDOS_VITA_REALMAP=0` leaves it
  out).  What is known of it there:
  - **Memory.**  The C heap is 240 MiB (`engine/boot/vita.c`), and vitaGL's
    video memory pool 100 MiB (`engine/platform/plat_gl.c`).  In use with
    the battle's map placed, in Vita3K: Nimbasa City 61 MiB, Pinwheel
    Forest 128, Route 3 with its tall grass (2.9 million vertices) 136, of
    which the game holds about 50 before a battle.  The map's builder holds
    one copy of the vertices (it was three at its peak: the list in the
    order it was made, the sorted one, and the battle's own copy), makes
    the tall grass straight into the scene, and the last battle's map is
    freed before the next one is made.  A battle whose map is not built
    keeps the game's own background (`sdk/battle_view.c`, `no_map`).  So
    does one whose map is built without its tall grass
    (`BmapScene.grass_lost`, set wherever the grass's memory is refused):
    bare ground with the grass tiles' marks is not the place.
  - **Speed.**  Not measured on a console.  Vita3K draws with the PC's
    graphics card.  A scene is some 130,000 triangles a frame and more,
    and the clearance program is long.
  - **Fog frames.**  A frame with fog, about 13 at the flash that opens a
    battle, is drawn by the CPU there, with no real map.
  - **Not seen on the Vita build yet:** the map laid again over a
    sprite it stands before (the pass after the sprites, by the stencil),
    and the camera's clearance cutting a wall, as against a tree.  Each of
    those ran in the Nimbasa City battle without a fault to see, but no
    picture there shows its effect.
  The scene is built on the Vita as on a PC where it fits (Nimbasa City:
  391,653 vertices, 360 draws, 240 textures of 2 MB together).  What
  vitaGL needed, each found by test in Vita3K:
  - an array draw of at most 0xC000 vertices.  vitaGL draws arrays through
    one shared list of 16-bit indices that long (`MAX_IDX_NUMBER`), and a
    longer draw reads past its end: the map came out as random triangles.
    `draw_tris` draws in parts of that length there.  The game's own
    polygons go through it too.
  - the vertex layout set again at every draw of the scene.  Set once at
    the upload, as the vertex array object keeps it elsewhere, the scene
    was right for its first frames and random triangles after.
  - no indexed draws for the see-through parts.  Their far-to-near order as
    a list of 32-bit indices, in a buffer or handed over directly, gave
    random triangles frame by frame.  The parts' vertices themselves go up
    in the order, as a second vertex buffer, each time the camera moves.
  - the whole scene not sent in one frame: with no upload ahead (the
    vertices in one call, the pictures in the next, over the blank frames
    before the battle shows) the first frame was garbage and the run died.
- **First runs (Vita3K, 2026-11-07).** With SDL's renderer the opening and
  the title play, as the two DS screens (that renderer has no one-screen
  picture) at about 8 fps.  With vitaGL, numbers below.  Vita3K reads
  unmapped memory as zeros and goes on instead of raising the prefetch
  abort, so a call through a DS code address (GX_LoadBGPltt's, after the
  title) runs on there at a crawl; a Vita's kubridge handler catches it.
- **Calls to DS code addresses** (a table in one overlay names a function
  of another, not yet loaded, overlay; 13 call sites seen on Win32) are
  caught by kubridge's prefetch-abort handler and sent to the function
  (sdk/plat_crash.c).  Vita3K stores that handler but does not call it yet.
- **The open question: the DS address space.** A Vita program cannot be
  given the DS's own addresses as Win32 and the 64-bit route are
  (identity mapping), as far as anyone documents: its memory starts at
  0x81000000.  So the DS memory is movable host blocks, and that mode is
  not complete for the whole game: a DS data address the metadata does not
  list stays a DS address in the data (the save table's pointer at
  `_MainSaveDesc`, read by SAVEDATA_BuildLayout, is the first one met), and
  Win32 with `BW_DS_IDENTITY=0` stops even earlier on a host address handed
  to `bw_ds_ptr`.  Done so far (2026-11-07), testable on Win32 with
  `BW_DS_IDENTITY=0`: the data pointers the metadata misses are listed
  (`UNLISTED_DATA_POINTERS`, tools/armdata.py; until 2026-12-03 every word
  in main RAM's range was taken for one, which broke about 390 numbers,
  82 pairs of the sine table among them), `bw_ds_ptr` hands back a value no DS memory backs as the
  host pointer it already is, and the archive opener (sdk/fs.c) takes a
  converted table entry as the string.  The boot, the save system and the
  title's overlays now run, to frame 348 of the opening.  The next stop is
  of another kind: SDK code that builds an I/O register's address at run
  time (G2x_SetBGyAffine_ writing 0x04000020 from ov179's opening) rather
  than as a literal `tools/dsaddr.py` rewrites.  Identity mapping makes
  those real; here each is a fault, so the rest of this mode is that class.
- **Identity mapping is impossible on the hardware.**  VitaSDK's kernel
  headers (`psp2kern/kernel/sysmem/data_transfers.h`): 0x40000000 and up
  is all of userland, everything below the kernel's, and every DS address
  lies below.  So the Vita runs movable blocks, in two layers:
  1. **Proven at build time** (fast, no system dependency): the data
     scan above; `tools/dsaddr.py`'s CALLEES now matched by their
     `src/game` names too (G2x_SetBGyAffine_ and the blend functions had
     been skipped); `bw_ds_game_ptr` for the interface's "is this a game
     pointer" checks (they compared against 0x02000000..0x02400000).
     With these, Win32 with `BW_DS_IDENTITY=0` plays the opening and the
     title in the one-screen layout; loading the field stops in ov021's
     weather setup (layer 2's case, below).  An earlier run of the same
     scene, before the interface's checks were fixed, reached a trainer
     battle (drawn as the DS screens); why it passed the weather setup is
     not known yet.
  2. **Caught at run time**: kubridge's data-abort handler performs a
     faulting load or store on `bw_ds_ptr`'s byte and goes on, logging
     each site once (to move a frequent one into layer 1).  This is what
     covers a pointer from one overlay into another that the listing does
     not annotate: ov021's weather kinds point into the weather overlays
     (0x021EE8C2), and scanning overlay data for such words is not safe,
     since their tables hold packed numbers in the same range (ov088's
     0x02010502).  Vita3K dispatches data aborts, so this is testable
     there; calls through code addresses (prefetch aborts, which Vita3K
     does not dispatch) get fixed at their call sites.

## Measurements

### Bounds checks against guard pages (2026-11-07)

The same game module, two hosts: the desktop's guard pages, and
`EIDOS_HOST_BOUNDS_CHECKS=ON` with a 512 MiB budget. Windows x64 (MinGW GCC
-O1, wasm-opt -O2), OpenGL, hidden window, 1280x720, tools/bench.py with
hyle's `saves/bench-field.sav`; 3000 frames each.

| Scene | Mode | Guard pages | Bounds checks |
|---|---|---|---|
| Field | max speed | 295 fps, work 1.95 ms (median) | 225 fps, work 2.75 ms |
| Field | paced | 60.2 fps | 59.5 fps |
| Battle | max speed | 454 fps, work 1.49 ms | 317 fps, work 2.02 ms |
| Battle | paced | 60.2 fps | 60.2 fps |

The checks cost about 25 to 30% of the speed (the work per frame goes up by
about 40%), less than the micro-benchmark's 2x in docs/lp64.md, and the game
fits the 512 MiB budget. A Switch core is roughly four to six times slower
than this desktop's: about 11 to 17 ms of work per frame in the field on one
core before the workers share the 2D and the 3D, against a 16.7 ms frame.
Tight, but in reach, and the workers and a 1x internal resolution are the
margin.

### In the emulators (2026-11-08)

`--bench` and `--profile` on this PC, so these are emulator numbers, not a
console's: they say what runs and where the time goes, not the speed on
the hardware.

| Console | Scene | Presenter | Frame (mean) | Notes |
|---|---|---|---|---|
| Switch (Ryubing 1.3.3) | field, walking (bench-field.sav), 600 frames | desktop OpenGL 4.3 (Mesa) | 124.7 ms (8 fps) | step 13.6, 3D geometry 29.5, 2D 28.5, present 11 ms |
| Vita (Vita3K) | opening, frames 800-1700 | vitaGL | 32.9 ms (30 fps) | present 0.4 ms; SDL's renderer on GXM ran the same opening at about 8 fps |

| Vita (Vita3K) | field, walking (Nimbasa City), 649 frames, 2026-12-01 | vitaGL, 3D by the CPU at DS resolution | 23 to 26 ms a step: the game at 60 to 67% of its speed, 16 to 19 pictures shown a second | the 3D rasteriser 27 to 31 ms on each frame with 3D (every second one), the 2D compose 5 to 6 ms on each frame drawn, the game's own code 2.4 ms |

The field needs every code pointer of the game's data relocated: Vita3K does
not raise the prefetch abort a call through a DS code address needs (above),
and neither hands a bad read to the port.  hyle's `bench-field.sav` stands on
a gimmick map, whose tables the pin does not list yet, so the Vita's row is a
save in Nimbasa City.  The frame time counts the game's steps: behind by two
frames or more, the port shows one frame in up to four (`boot_frame`,
`engine/boot/frame.c`), so the pictures shown a second are the run's frames
with a present.

### The Switch without the bounds checks (2026-11-09)

`host/switch/vmem.c` gives the game module guard-page memory on Horizon
(`EIDOS_SWITCH_MEMCHECK=guard`, the default): it reserves the module's
8 GiB of code-region address space and maps heap blocks into it with
`svcMapProcessCodeMemory`, read-write through
`svcSetProcessMemoryPermission`, so the game's code carries no check on its
accesses.  Without the program's own process handle, or when the kernel
refuses the probe mapping, it falls back to one block of the budget with a
no-access block after it (still no check per access); the log names the
one that runs.  Ryubing takes the fallback.  `EIDOS_SWITCH_MEMCHECK=bounds`
builds the old way.

The same source both ways, Ryubing 1.3.3, the field walk above (600 frames):

| Build | Frame (mean / median) | step | 3D geometry | main 2D | render | present |
|---|---|---|---|---|---|---|
| bounds checks | 132.0 / 92.9 ms | 14.4 | 32.0 | 23.1 | 45.8 | 17.7 ms |
| no checks | 76.0 / 65.1 ms | 5.7 | 16.4 | 5.0 | 13.4 | 34.3 ms |

The CPU's share of a frame goes from about 114 ms to about 42 ms; the
rest is the wait at the present, most of it the emulator's GPU.  The
program is 7 MB smaller (34.1 MB).  The guard-page path itself has not run
yet: it needs a console.

### The Switch, 2026-12-03

The same program in Ryubing 1.3.3 (docked, 1920x1080), a player's settings,
sound on.  Emulator numbers: a console was not measured.

| Scene | Before | After |
|---|---|---|
| city, walking (Nimbasa, one-screen) | 50% speed, 11 pictures a second | 100%, 60 |

What was wrong, each found by test:

- **Reading a picture back.**  The driver answers `glReadPixels` by waiting for
  the GPU, also with a pixel-pack buffer bound, and the emulator returned only
  a part of each row of a larger read, so the port read a row at a time: 192
  waits for a DS screen (21 ms).  A compute shader copies the picture into the
  buffer instead (`host/switch/gl_read.c`, OpenGL 4.3): 0.07 ms.  The same
  bytes.  A console has not run it.
- **The sound thread.**  SDL2's Switch audio plays at the lowest priority
  there is and, once the game's thread was busy all the time, or a stall let
  its buffers run dry, never took another sample: the queue stayed full, the
  game's sound stopped, and the title, which waits for it, took no button.
  `host/switch/nx_audio.c` plays through the audio renderer from a thread of
  its own (core 2, above the game's) and restarts a voice that stopped.
- **The heap.**  The module's memory was grown to its budget at start and stood at its maximum from then on, so each
  grow the module's malloc asked for failed: the heap was the 256 MiB the module is linked with, whatever the budget, and
  a large outdoor map was not built (the battle kept the game's backdrop).  The memory is still made whole at start, and
  counts as its first size again, so malloc grows into it (`host/main.c`).
- **Files.**  A console reads its SD card for each open: the battle's experience bar opened a table every frame (kept in
  memory now, `sdk/fs.c`), and the menu after the title listed the saves and opened each one three times a frame.
- **The one-screen world's shader.**  With an early `return` in the middle of
  `main`, the code after it went on in the Switch's OpenGL (seen in an
  emulator): the sides of the wide view got the backdrop colour added to the
  3D.  It has one exit now, and the desktop's pictures did not change.

### The Switch, the sun's shadows (2026-12-27)

A console in handheld mode (SDL2 opens a 1920x1080 window there too), the same save outdoors, the 3D capped at 720 rows,
`--profile 60`, pictures a second. "Before" is the desktop's way of drawing them; docked mode was not measured:

| Shadows | Field, standing still, before | Field now | Wild battle outdoors, the action menu, now |
|---|---|---|---|
| Soft (the default elsewhere) | 6.6 | 19 to 20 | 8 to 9 |
| Sharp | 6.8 | 20 | not measured |
| Original | 30 | 28 to 30 | 16 to 26 |

The time is the GPU's, for the sun's map and its look-ups at each pixel, and about 7 ms of the CPU's. `host/main.c` sets
`EIDOS_LIGHT_SHADOWS` (`sun_lite`, `engine/platform/plat_sun.c`), and with it:

- the sun's map is 1024 texels a side with 16 bits, not 2048 with 24;
- a pixel takes 4 or 8 reads of four texels each (`textureGather`), not 16 or 41 of one. The shadows are the same but for
  their edges, a little rougher;
- Original is the default, under a key of its own in the settings file (`outdoor_shadows`). Soft and Sharp stay in the
  settings, and the first start does not ask for the shadows (`light_page_begin`, `engine/ui/title/light_page.c`).

Every platform also draws the casters without holes with an empty shader, looks for the ground under people once a frame,
and looks no shadow up for a pixel it does not draw. The pictures are the same.

Tried on the console and left out, as they gave nothing: a small map of the highest casters to skip the lit pixels (even
with every look-up skipped the longer shader took about 5 ms more a frame), the CPU's part on four threads, and a 720-row
window. `glFinish` times for Soft: the sun's map 5 to 6 ms, the scene 33 (21 without the look-ups).

### The Switch, battles on the real map (2026-12-27)

The idea of a lower cap for these battles alone, and of no anti-aliasing there, is from PR #110. Handheld mode, stock
clocks, Original shadows, the same wild battle outdoors, one run each (three of the default), pictures a second after the opening second:

| Rows of the 3D | Anti-aliasing | Standing still | The action menu |
|---|---|---|---|
| 720 | 4 samples | 15 | 18 to 26 |
| 720 | none | 20 to 21 | 17 to 31 |
| 540 | none | 31 to 41 | 28 to 46 |
| 480 | 4 samples | 33 to 34 | 29 to 44 |
| 480 (the default) | none | 36 to 47 | 33 to 55 |
| 480 (the default, the build of the branch itself, two runs) | none | 36 to 46 | 32 to 52 |
| 360 | 4 samples | 40 to 55 | 41 to 59 |
| 360 | none | 49 to 57 | 40 to 60 |
| 192 | 4 samples | 55 to 59 | 42 to 59 |

The branch's own build made 45 and 46 fps on average in the action menu, and 31 to 38 in the field. `host/main.c` sets
`EIDOS_BACKDROP_ROWS=480` and `EIDOS_BACKDROP_AA=0` (`Display > 3D anti-aliasing` at `Auto`); the field and every other scene keep 720 rows and
their anti-aliasing, and the interface is drawn at the window's size. 192 rows blur the sprites and the map. The Vita's
shaders (`EIDOS_GL_BD_ES2=1`) gave nothing on this GPU.

The Vita port's speed and memory work is by trampitax (#85).

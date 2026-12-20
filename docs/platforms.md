# The systems eidos runs on

One source tree, two ways to build it ([architecture.md](architecture.md),
"How the game's code gets in"), and a thin layer for each system.

| System | Build | Draws with | Its own code | Package |
|---|---|---|---|---|
| Windows (x64) | 64-bit (wasm2c) | OpenGL; native: Direct3D 12 | `host/` | zip, launcher |
| macOS (Apple silicon) | 64-bit | OpenGL; native: Metal | `host/`, `install/picker_mac.m` | zip, launcher |
| Linux (x86-64) | 64-bit | OpenGL; native: Vulkan | `host/` | AppImage, launcher |
| Android 8 and up | 64-bit | OpenGL ES; native: Vulkan | `android/`, `host/pick_mobile.c` | APK |
| iOS 15 and up | 64-bit | Metal | `ios/`, `host/*_ios.m`, `host/ios_view.m` | IPA, unsigned |
| Nintendo Switch | 64-bit | OpenGL ES (devkitPro has SDL2 only) | `host/switch/` | zip for the SD card |
| PlayStation 4 | 64-bit | Vulkan (RADV) | `host/ps4/` | built by hand |
| PlayStation Vita | 32-bit, native | OpenGL ES 2 (vitaGL) | `vita/`, `engine/boot/vita.c` | VPK |
| Windows, 32-bit | native | as Windows | none | development only |

`Settings > Display > Renderer` picks OpenGL or Native where both exist. When
the GPU path does not come up, the CPU draws.

[consoles.md](consoles.md) has the builds, limits and measurements of the
three consoles, [building.md](building.md) the toolchains,
[release.md](release.md) the pipeline that makes the packages.

## What differs, and where it is decided

- **The program round the game.** A 64-bit system runs `host/main.c`: it makes
  the module's memory, its threads (fibers), its sockets and files, and
  answers its SDL calls.
- **Folders.** Each system has one user folder. A desktop gives it on the
  command line or by its convention; phones and consoles set `EIDOS_HOME` and
  `EIDOS_USER_DIR` before the game starts (`host/main.c`,
  `engine/boot/vita.c`). Nothing else asks which system it is for a path.
- **Choosing a file.** `install/picker.h` has one function for the ROM and one
  for a save. Where there is no file dialog (consoles) the game uses named
  folders.
- **No launcher.** Phones and consoles start the game with `--standalone`, so
  the title menu has the mod manager, the saves and the other version
  ([distribution.md](distribution.md#a-standalone-game)).
- **Phones and consoles show one screen.** The two-screen layouts are a
  desktop's.
- **Covered edges.** The window reports what a notch or a home bar covers;
  the interface keeps text and buttons inside it and draws its grounds to the
  edge (`EidosUiFrame.safe_*`).
- **Memory.** The Vita has the least: `host_memory_budget_mb` and the Vita's
  own limits decide how much of the battle map is kept.

A difference belongs in the files above. Shared code asks for a capability
(is there a file dialog, is there a touch screen), not for a system's name;
`EIDOS_PS4` and `__vita__` in shared code are the exceptions, each with its
reason beside it.

## What is tested where

- On the development PC: the 32-bit and 64-bit Windows builds, `ctest`, and
  the pictures of scripted runs.
- By the release workflow: that every package builds, and the tests that need
  no ROM.
- In emulators or on a person's own device: the Switch (Ryubing), the Vita
  (Vita3K), the PS4 (a PS4 Slim), phones.

A change to shared code is therefore untested on phones, macOS and consoles
until the workflow has run and someone has started the result. Say so when it
matters.

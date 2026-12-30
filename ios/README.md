# eidos on iOS

The game is the same wasm32 module as the desktop's (`tools/build64.py`).
`host/` and SDL3 (from its source release) are built for iOS into
`eidos.app`, with `Info.plist.in` as its property list.

## Building

```
python3 tools/build64.py --build-dir build64 --aletheia-root ../aletheia ...   # the module
python3 ios/build.py --module build64/module/eidos_boot.wasm            # the simulator
python3 ios/build.py --module build64/module/eidos_boot.wasm --device   # devices (sign in Xcode)
```

Black 2 and White 2 are apps of their own: build the module with
`tools/build64.py --game black2` and pass `--game black2` and
`build64/module/eidos_bw2.wasm` to `ios/build.py` (the same with `white2`).

## Running

On the first start eidos asks for the ROM through the Files picker
(`host/pick_ios.m`), checks it and writes the game data.

The profiles (each game's settings, saves and mods) are in the app's `Documents/profiles/`,
which the Files app shows as On My iPhone > eidos > profiles and a Mac's Finder shows
under the phone's Files. Everything else lives in the app's own folder
(`SDL_GetPrefPath`: `Library/Application Support/eidos/eidos/` in the app's data container):

| path | what |
| --- | --- |
| `extract/` | the extracted game data (`eidos --rom` makes it on a desktop) |
| `profiles/` | the profiles of before the move to `Documents`: copied there once (`host/main.c`, `migrate_profiles`), then left with a `MOVED.txt` |
| `profile/` | the one folder of older versions: copied into the game's profile once, then left alone |
| `args.txt` | extra arguments, one per line (`--press`, `--screenshot`, ...) |
| `env.txt` | `NAME=value` lines for the environment (the `EIDOS_*` switches) |
| `stderr.txt` | the program's messages |
| `stderr.last.txt` | the run before's messages (after a crash: why the game stopped) |

On a device, `python3 ios/build.py --module ... --xcode --team <team id>`
makes and opens an Xcode project: choose the eidos scheme and the iPhone,
and Run signs and installs it.  iOS gives an app less address space than
a desktop, so the iOS host reserves 5 GiB for the module's memory instead
of wasm2c's 8 GiB: guard pages still catch a stray access, and no access is
checked one by one (`host/CMakeLists.txt`).

`stderr.txt` also notes the thermal state and Low Power Mode at the start
and at each change (`host/ios_view.m`): a slow run's report needs those
lines.

On the simulator (which can also be filled by hand, skipping the first start):

```
xcrun simctl install booted build-ios/eidos.app
xcrun simctl launch booted org.projectholon.eidos          # makes the folder
cp -R <extract> "$(xcrun simctl get_app_container booted org.projectholon.eidos data)/Library/Application Support/eidos/eidos/extract"
SIMCTL_CHILD_EIDOS_MOBILE_CONSOLE=1 xcrun simctl launch --console-pty booted org.projectholon.eidos
```

`EIDOS_MOBILE_CONSOLE` keeps the messages on the console instead of
`stderr.txt`.

## Notes

- The game's fibers switch stacks with a few lines of arm64 assembly
  (`host/fiber.c`): `swapcontext` is not available on iOS.
- OpenGL ES 3.0: the host translates the module's desktop OpenGL calls and
  shaders (`tools/wasm_gl_imports.py`). SDL's view draws into a framebuffer
  of its own, which the host binds where the module binds framebuffer 0.
- The simulator's OpenGL ES draws on the CPU, so the game runs at a few
  frames a second there; devices draw on the GPU.

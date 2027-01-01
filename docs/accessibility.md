# Accessibility

eidos can be played without seeing the screen. It reads menus, dialogue and battles aloud through your screen reader, lists what is on the map, and gives directions to anything on that list. An optional auto-walk walks there for you. It only holds the direction buttons and never presses A.

**Platforms:** Windows and Linux. The releases include [Prism](https://github.com/ethindp/prism), the library that talks to the screen reader. There is no speech on macOS, Android, iOS or consoles.

**Black 2 and White 2:** the map list, the directions and the auto-walk work as in Black and White, and so do the names of the story's people, the story events that wait, the Gyms' machines and the way to a Leader and out again. The files of their own are in `games/bw2/ui/sets/access/`: `gyms.c` (the machines), `lead.c` (the way to the Leader), `cast.c` (the people) and `own/world_story_rows.inc` (the story events).

**Turning it on:** speech starts by itself when a screen reader is running. To set it yourself, use `Settings > Accessibility > Speech` in the game, the switch in the launcher's Settings, or start eidos with `--speech on` or `--speech off`.

For all keyboard and gamepad controls, see [accessibility-players.md](accessibility-players.md). For per-screen speech coverage, see [accessibility-screens.md](accessibility-screens.md). The rest of this page is for developers working on `engine/access`.

## When speech is on

| Condition | Speech |
|---|---|
| No Prism library with the program (Windows and Linux releases bundle it) | Off. No Settings row, no command keys |
| `--speech on` or `--speech off` (passed by the launcher on every start once its switch has been used, [launcher.md](launcher.md)) | Uses the flag for this run, not saved to `settings.ini`. `--speech off` hides the Settings row |
| Player set `Settings > Accessibility > Speech` | Uses the saved value in `settings.ini` |
| Unset, and `EIDOS_PRISM` points to a library file | On |
| Unset, and a screen reader is running | On |
| Unset, and no screen reader is found | Off |

Screen reader detection (`host/speech.c`, `reader_runs`) runs once when Prism is present and no preference is set, without loading Prism. Windows checks `SPI_GETSCREENREADER` (implemented, not run). Linux queries `org.a11y.Status` and active listeners on the accessibility bus without starting services (200 ms timeout per reply). On macOS it always reports no screen reader.

## The wall

With speech off, eidos behaves identically to a build without `engine/access` across video, audio, input, and written files.

- **Single entry point.** Other folders include only `engine/access/hooks.h` and call `ACC_HOOK` (which checks `acc_on` before evaluating arguments) or `ACC_ALWAYS` (used only for the per-frame hook that releases held inputs). Linker wraps in `heard.c` use the same macros.
- **Scoped UI readers.** State readers in `engine/ui/spoken.h` and one-line helpers in `engine/ui` are called only from `engine/access`.
- **Tagged strings.** Speech-only entries in `engine/ui/ui_lang.tsv` are marked `[spoken]` and hidden from `ui_tr` when speech is off.
- **Automated checks.** `tools/access_wall.py source` enforces these three rules (`check_access_wall`, covered by `tests/test_access_wall.py`). `tools/access_wall.py compare` replays scripts against a build without speech and compares every frame, the audio, the save, `settings.ini`, and the log. It requires game data and a save, so run it manually before merging.

When Prism is bundled beside the program with no preference set and no screen reader running, the only visible difference is the `Accessibility` tab in Settings (which slightly widens the Settings window). With `--speech off` or no Prism library, Settings also matches byte for byte.

### Differences with speech on

No hook alters rendering, timing, RNG, or game rules. If no screen reader or system voice responds, behavior stays identical to speech off. Otherwise:

- F7 to F10, T, Comma, Period, and the letter keys in [accessibility-players.md](accessibility-players.md) act as speech commands. Keys bound to game buttons trigger both unless F7 turns commands off.
- The left trigger acts as the speech command modifier instead of a second L, keeping the L shoulder button immediate for the game. An unbound right stick issues speech commands.
- `Settings > Accessibility` (`TAB_ACCESS`) adds controls for speech, footsteps, wall and door sounds, progress bars, and `Speech commands`. Walking plays footsteps and short tones.
- Triple battles add `SELECT: Shift` to the move menu hint bar. Musical shows bind L and R to the two props.
- Startup waits up to 3 seconds for a screen reader to respond.

## Architecture

```
game state & archives -> engine/access/*.c (acc_say) -> out.c -> host/speech.c (worker thread) -> Prism -> screen reader
```

`acc_frame` runs once per frame in `engine/boot/frame.c` after the game step and UI draw. Each `AccGroup` defines a tick, keys, and screens (`AccScreen`). The first screen whose `match` returns true is active, and its `poll` compares state and speaks only on change.

### Modules in `engine/access`

| Files | Responsibility |
|---|---|
| `access.c`, `access.h` | Active screen dispatch, command keys |
| `pad.c`, `binds.c`, `pad_learn.c` | Gamepad command layer, button mapping, unmapped joystick setup |
| `lines.c` | Line-by-line screen reading and section stepping |
| `speech.c`, `words.c`, `keys.c`, `out.c`, `host/speech.c` | Speech output, phrase formatting, button names, host worker thread |
| `message.c` | Game text printers (paged dialogue) and sign windows |
| `front*.c` | Title sequence, intro, name entry, generic lists, saving |
| `port*.c` | eidos UI: settings, save manager, mod manager, multiplayer, notices, setup wizard |
| `menus*.c` | X menu, registered items, Bag, party, summary, move learning, shops |
| `battle*.c` | Battle state, turn announcements, HP gauges, visual cues, weather |
| `apps*.c` | PC, Pokédex, Trainer Card, Town Map, Musical, Vs. Recorder, Union Room, fallback readers |
| `field.c`, `nav*.c`, `nav.h` | Map object list, A* pathfinding, turn-by-turn directions, auto-walk, audio cues |
| `world*.c` | Map geometry, exits, NPCs, signs, Gym puzzles, boulders, field moves, Dowsing Machine, story triggers |
| `test/world_trace.c`, `test/world_audit.c`, `test/nav_tour.c`, `test/nav_sweep.c` | Trace logging, reachability audits, automated map tours and sweeps |

### Integration outside `engine/access`

| Location | Role |
|---|---|
| `engine/access/hooks.h`, `engine/ui/kit.h` | Weak hooks reporting drawn text, rows, and dialogs (UI tests link without `engine/access`) |
| `engine/access/heard.c`, `engine/platform/text_instant.c` | Linker wraps (`-Wl,--wrap`) on game print calls, lists, and sign windows. Release builds use wasm (`wasm-ld` supports `--wrap`), while native macOS builds have neither wraps nor speech |
| `engine/ui/spoken.h` and `engine/ui` | One-line readers exposing file-static UI state |
| `sdk/input.c` (`bw_input_set_filter`) | Filters buttons pressed while the speech modifier is held so the game and UI do not see them |
| `engine/platform/platform.c` | Reports raw gamepad controls (`BwInputState.pad_ctl`), disconnects, and the `Speech commands` binding |
| `engine/boot/audio.c` | Mixes navigation tones into queued audio |
| `sdk/wasm_host.h` | Five host imports: `speech_there`, `speech_asked`, `speech_open`, `speech_say`, `speech_hush` |

## Contributor rules

1. **Read state, not pixels.** Pull names from game text banks and focus from game structs. Omit unreadable values instead of guessing.
2. **One item, one call.** Combine name, value, help text, and position in one call (such as `"Options, Change game settings, 4 of 10"`) so calls do not interrupt each other.
3. **Focus interrupts, messages queue.** Use `ACC_NOW` for focus changes and `ACC_QUEUE` for results and messages. On entering a screen, announce the title or prompt and initial focus together.
4. **Never announce screen coordinates.** The three interface styles place elements in different positions.
5. **Stay quiet when nothing changes.**
6. **Match sighted visibility.** Leave out hidden items until the Dowsing Machine points to them, objects outside the light in dark caves, exact enemy HP, and internal-only data. Announce visual-only cues such as shiny coloring, forms, Illusion, Transform, trainer facing, and overhead marks.
7. **Keep outside edits small.** Expose static state with a short reader in its module and keep all speech logic in `engine/access`.
8. **Format key hints with braces.** Use `acc_keys(ui_tr("{A}: the entry."))` (`keys.c`) so button names match the last-used keyboard or gamepad.
9. **Use game text and `ui_lang.tsv`.** Pull game strings from game banks in the active language. Add new UI strings to the last section of `engine/ui/ui_lang.tsv` (machine-translated) and fetch them through `ui_tr` or `ui_trf`.
10. **Release held inputs on shutdown.** Any group that suppresses or injects buttons must release them in its `off` callback when speech turns off.

## Adding a screen

1. Add an `AccScreen` struct to the appropriate group file and register it in the group's screen list.
2. Implement `AccScreen.lines` if the screen shows more than the focused item (`lines.c`). Use `acc_lines_each` so the focus line and line-by-line reader share one builder.
3. Add any new named offsets to `tools/game_offsets.tsv`.
4. Run with `EIDOS_ACCESS_TRACE=1`. Unhandled UI screens log `access: silent scene NAME`.

Rare screens that render text only into bitmaps fall back to `apps_words.c`, which tracks captured strings from `heard.c` and highlighted UI kit rows. Unhandled game apps fall back to `app_screen_plain`, which reads printed strings and `TaskMenuWin` buttons.

## Gamepad input

Gamepad commands live in `pad.c` and `binds.c`. `binds.c` maps each command to a keyboard key, help text, and active context (`ACC_AT_*`, set by `AccGroup.at`). `pad.c` forwards pad combos as those keys so command logic is not duplicated. Context-specific bindings take priority over global ones.

- **Modifier button.** With speech on, the left trigger acts as the speech modifier (`eidos_platform_speech_trigger`) instead of a second L, leaving the L shoulder button immediate for the game. `Settings > Accessibility > Speech commands` (`EIDOS_PAD_SPEECH`) reassigns the modifier and restores the left trigger to L.
- **Pads without a left trigger.** If a pad has no left trigger (or the player rebound it), L holds commands. A lone tap of L under 60 frames with no other button pressed is sent to the game for two frames on release. L, R, START, and SELECT together (soft reset) always pass through. Keyboard L always acts immediately.
- **Button mapping.** Combos under the trigger follow the player's game button bindings, except "walk there" and "where you are", which stay pinned to physical face-button positions (`by_place`). Trigger plus R opens a second field command set (`AccBind.more`). Buttons pressed with the modifier stay suppressed until released, and a trigger already held on connect is ignored until released once (`BW_PAD_NEW`).
- **Sticks and conflicts.** An unbound right stick steps through screen lines (`lines.c`), and left-stick click reads money in menus and shops (`ACC_AT_MENU`). Game keys arriving within 400 ms of a pad press (`PAD_OWNS_MS`, such as Steam desktop bindings) are ignored as commands. F7 disables both keyboard and gamepad commands. Spoken button names follow the active controller or `Settings > Controls > Button icons` (`keys.c`).
- **Unmapped controllers.** Any SDL gamepad (XInput, Steam Input, Steam Deck, DualShock, DualSense, Switch) works directly. A joystick without an SDL mapping triggers `pad_learn.c` when speech is on: hold any button for 2 seconds to map each control (8-second timeout to skip missing controls). Up to four mappings are saved as `controller =` under `[speech_commands]` (not supported on Switch or PS4). With speech off, `SDL_GAMECONTROLLERCONFIG` works as usual.

## Navigation

`field.c`, `nav*.c`, and `world*.c` communicate through `nav.h`. The `world*.c` layer never speaks or injects input.

- **Map list and pathfinding.** Nearby targets are sorted by step count, with unreachable entries last. `nav_path.c` runs A* across loaded blocks and unloaded blocks read from `a/0/0/8` (solved with `FIELD_G3D_MAPPER_GetTilePlane`), following the game's movement rules for walls, elevation, ledges, water, ice, spinners, currents, curved paths, and scripted warps. Each search caps at 3,000 tiles and 3 ms per frame.
- **Directions, auto-walk, and tones.** Directions speak one straight segment at a time and recalculate if the player leaves the route. Auto-walk injects movement and B to run, stops facing the target, never presses A, stops on input, dialogue, menus, or map changes, and resumes after battles. `nav_tone.c` plays tones for adjacent walls, doors, and ledges.
- **Multi-floor routing and obstacles.** `world_ways.c` searches connected floors and zones (up to 48 floors per frame) and separates indoor doors from outdoor connections (`wp_exit_kind`). Dedicated modules handle field-move obstacles (`world_moves.c`), boulder pushing (`world_boulder.c`), dark caves (Flash required), Dive spots, Dowsing Machine search (`world_dowse.c`, which narrows candidate tiles from rod directions without reading the hidden target), and areas exited only by scripts (`out_by_the_game`).
- **Gym puzzles and leaders.** `world_gimmick.c` reads Gym and League machine states from game gimmick data, and `world_lead.c` computes the next step toward the Gym Leader or the exit from the live state without spoiling individual puzzle switches.
- **Characters and multiplayer.** `world_cast.c` holds the per-person table of story-character figure numbers and their name sources (trainer data, zone text banks, or `ui_lang.tsv`). `world_others.c` tracks multiplayer players via `bw_mp_player_place` (`sdk/mp.h`).

### Story

`world_story.c` lists active story events on the current map in a dedicated category one step before Everything, plus the Gym Leader until defeated. Entries never spoil what will happen or point to other maps.

Because the game does not flag story scripts, `world_story.c` holds a vetted table of 83 script triggers (out of 373 candidates, identical in Black and White) keyed by zone, script, event work, and value. A trigger counts if it is a step in a chain of events or a one-time scene with story characters. Guards, Gym machines, gifts, daily events, side quests, and the postgame are left out. Positions are read live from game data. Each entry applies only while the zone's script still sets that work, preventing bad entries in story mods, and completed events never reappear. When a target is blocked, the announcement names the obstacle (`nav_closed`).

## Launcher

`launcher/` is a web view read directly by screen readers. Icons, color states, and hover hints expose accessible text, and page changes and downloads announce through a single hidden live region (`src/lib/announce.ts`). Automatic focus recovery runs only when the speech switch is on or a screen reader is active, leaving sighted keyboard navigation unchanged. `npm run check` fails on accessibility warnings. See [launcher.md](launcher.md) for the speech switch.

## Testing

| Switch or tool | Purpose |
|---|---|
| `EIDOS_ACCESS_TRACE=1` | Logs `access: [now]` and `access: [queue]` lines to stderr. Counts as requesting speech |
| `EIDOS_ACCESS_SILENT=1` | Prevents opening Prism. Always set in automated tests so speech calls do not interrupt the host screen reader |
| `EIDOS_PRISM=FILE` | Loads Prism from a specific file instead of the bundled copy |
| `EIDOS_ACCESS_NAV=1`, `EIDOS_ACCESS_WORLD=1` | Logs pathfinding searches, map data, and step verification ([test-switches.md](test-switches.md)) |
| `EIDOS_ACCESS_WORLD=audit`, `EIDOS_ACCESS_WORLD=auditout` | Offline audits checking map reachability and exits from game files |
| `EIDOS_ACCESS_TOUR` | Runs automated navigation tours across maps |
| `EIDOS_UI_SCRIPT_FOLLOW=1` | Keeps two scripted games in step for multiplayer tests. Do not use the `live` step there: it pauses one game and the other loses the link |
| `SDL_JOYSTICK_HIDAPI=0`, `SDL_GAMECONTROLLER_IGNORE_DEVICES=0xVVVV/0xPPPP` | Blocks physical gamepads during virtual SDL pad tests (the launcher's `gilrs` has no equivalent) |
| `tools/access_wall.py source`, `tools/access_wall.py compare` | Static wall check (`check_access_wall`) and full differential run against a no-speech build |

Unit tests (no game data required): `test_access_words`, `test_nav_path`, `test_nav`, `test_world_lead`, `test_access_pad`, `test_platform_input`, and `tests/test_access_wall.py`. Full zone reachability results are recorded in [accessibility-sweep.md](accessibility-sweep.md). Traces verify speech output, not real-world playability.

### Not tested

- Wall comparison on other UI styles and layouts, physical gamepads, multiplayer, Windows, and macOS.
- Pathfinding step checks on the bike and spinners.
- Visual-cue traces for multiplayer opponent nicknames, triple battles, and overhead marks on other players.
- Analog stick drift on worn controllers and control labels on unmapped physical joysticks.
- Speech runtime for mod manager downloads, macOS, and Windows (Windows compiles and links but has not been run with speech).
- Open issues from random-play testing: getting stuck in Musical dress-up in a two-screen layout, and an uninvestigated hang after a debug warp onto the ship.

## Prism in the releases

Windows and Linux releases bundle unmodified official Prism binaries. `tools/fetch_prism.py` pins the version and SHA-256 hashes and extracts the library and licenses, and `tools/package_release.py --prism` adds them to release packages.

- On Windows, the library sits beside `eidos.exe`.
- On Linux AppImages, the library sits in `usr/share/eidos` (not `usr/lib`) so it uses the system D-Bus and GLib.
- A copy placed in the eidos folder takes priority when launching through the launcher.
- macOS releases do not include Prism because speech has not been tested there.

Prism is licensed under the Mozilla Public License 2.0, which may be combined with eidos's GPL-3.0:

- The package's `licenses` folder includes Prism's license, notice, third-party licenses, and `SOURCE.txt` (version and upstream source).
- Per its notice, the NVDA backend (formerly LGPL 2.1) is licensed under MPL 2.0 with the owner's permission.
- Any changes to Prism's own files must be published under MPL 2.0. eidos makes none.

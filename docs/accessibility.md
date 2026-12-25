# Accessibility: speech and navigation

For players who cannot see the screen. The game speaks through the player's
screen reader, and a list of what is on the map leads them to it. It never
plays for them: the auto-walk holds a direction, as a player would.

The player's page, with every key, is
[accessibility-players.md](accessibility-players.md). This one is for whoever
works on the code.

## The wall

**With speech off, eidos is the program it would be without this folder**: the
same to the byte to look at, to hear, to control and in the files it writes.
Speech off is what a player has who never asked for it.

### When speech is on

| | Speech |
|---|---|
| no library ([Prism](https://github.com/ethindp/prism)) beside the program; eidos does not ship it | off. No row in the settings, no key |
| `--speech on` or `off` (the launcher gives one of the two at every start once its switch was used, [launcher.md](launcher.md)) | that, for this run. It is not written to `settings.ini`. Told off, the settings show no row |
| the player turned it on or off (Settings > Accessibility > Speech) | that, kept in `settings.ini` |
| nobody chose, and `EIDOS_PRISM` names the library's file | on |
| nobody chose, and a screen reader runs | on |
| nobody chose, and none is found | off |

So a release could put the library beside every copy and speak only to those who
asked. A player whose screen reader is not found uses the launcher's switch, or
`--speech on`. There is no key for it: speech is a setting.

- The search for a screen reader (`host/speech.c`, `reader_runs`) is made once
  and only when the library is there and nobody chose. It asks the system and
  does not load Prism. Windows: `SPI_GETSCREENREADER` (written, not run).
  Linux: `org.a11y.Status`, then who listens on the accessibility bus as a
  screen reader does; nothing is started by asking, 3 to 11 ms, and 200 ms at
  most for each answer from a bus that hangs. macOS: not known.
- Android, iOS and the consoles have empty functions and never speak.

### How it is kept

- **One door.** Other folders include `engine/access/hooks.h` and nothing else
  of this one, and call through its macros. `ACC_HOOK` asks `acc_on` before it
  does anything, its arguments included. `ACC_ALWAYS` is for the one function
  that runs with speech off too: the frame, which gives back what was held. The wraps round the game's functions (`heard.c`)
  go through the same macros.
- **Readers** in `engine/ui` (`spoken.h`, and one-line ones) are called only
  from here.
- **Words.** A label only the speech says is marked in `ui_lang.tsv`
  (`[spoken]`); with speech off `ui_tr` does not know it. Some labels are drawn
  in English in every language because nobody translated them, and would have
  changed.
- `tools/access_wall.py source` holds these three in the source. It is a test
  (`check_access_wall`), and `tests/test_access_wall.py` holds that it sees each
  way round it.
- `tools/access_wall.py compare` plays the same scripts in this program and in
  one built from the commit without the speech, and compares every picture, the
  sound, the save, `settings.ini` and the log. It needs game data and a save of
  one's own, so no workflow runs it: run it before a merge.

Ours runs in four ways there: told off with a library there; without a library;
with a library beside the program, nobody asking and no screen reader; and with
speech on. In the third a single thing may differ: the tab Accessibility
in Settings, with the switch. It is the one trace of all this a player without a
launcher can see. The settings' window is a little wider for it, so its pages are not
compared in that way and with speech on; told off or without a library they are, to
the byte.

### With speech on, for somebody who sees

The game plays as before: no hook changes a picture of the game, its timing, its
random numbers or its rules. When no screen reader answers and the system has no
voice, everything stays as with speech off. Otherwise these differ:

- F7 to F10, T, Comma, Period and the letters of [accessibility-players.md](accessibility-players.md)
  are commands. A player who put a button of the game on one of these keys gets
  both. F7 turns the commands off.
- The left trigger of a gamepad is no second L: it holds the commands. L is the
  shoulder button, at once as ever. The way out: F7, or another button for
  "Speech commands". The right stick, unless bound, gives commands.
- Settings has the tab Accessibility (`TAB_ACCESS`, the last): speech, footsteps, wall and door sounds,
  progress bars, and "Speech commands", the button that holds them. The walk has footsteps and short tones.
- A triple battle's move menu has "SELECT: Shift" in its hint bar. In the
  Musical's show, L and R tap the two props.
- The first start of a run can wait for the screen reader, 3 seconds at most.

## How it is made

```
the game's records     engine/access/*.c      out.c    host/speech.c     Prism
and texts          ->  readers, navigation ->  the  -> a thread of   -> the screen
(memory, archives)     acc_say                module's   its own          reader
                                              edge
```

| Part | Where |
|---|---|
| Which screen is up, the command keys | `access.c`, `access.h` |
| The commands on a gamepad | `pad.c` |
| What a screen shows, read a line at a time | `lines.c` |
| Speaking, lines built from pieces, shared words | `speech.c`, `words.c`, `out.c`, `host/speech.c` |
| The game's typed messages, a page at a time | `message.c` |
| From the start to the first walk, lists, saving | `front*.c` |
| What eidos adds: settings, saves, mods, multiplayer, setup | `port*.c` |
| The X menu, the Bag, the party, shops, moves | `menus*.c` |
| Battles | `battle*.c` |
| The PC, the Pokedex, the card, the map, rare screens | `apps*.c` |
| The walk, the list of things, directions, auto-walk, tones | `field.c`, `nav*.c`; `nav.h` is the interface to the world |
| The world: ground, exits, people, signs, names | `world*.c` |

`acc_frame` runs once a game frame, after the game's step and after the
interface drew (`engine/boot/frame.c`). Each group (`AccGroup`) has a tick, keys
and screens. The first screen whose `match` answers is the one that is read:
its `poll` compares a few numbers with the last ones and builds a line only on
a change.

### What the rest of the program does for it

| Where | What |
|---|---|
| `engine/access/hooks.h`, through `engine/ui/kit.h` | the kit tells which texts, rows and dialogs it draws. The hooks are weak: the interface's tests link without `engine/access` |
| `engine/access/heard.c`, `engine/platform/text_instant.c` | wraps (`-Wl,--wrap`) around the game's print calls, lists and sign windows: called as before, the answer passed on. Every release is a wasm module and `wasm-ld` knows `--wrap`, macOS too. A native macOS build has neither the wraps nor speech |
| `engine/ui/spoken.h` and one-line readers in `engine/ui` | a state that a file keeps static |
| `sdk/input.c`, `bw_input_set_filter` | what the game and the interface see of the player's buttons, once a frame: the buttons pressed with the left trigger held are kept from them |
| `engine/platform/platform.c` | tells which buttons a gamepad holds, its own controls whatever they are bound to (`BwInputState.pad_ctl`), and that one was unplugged; "Speech commands", a control of its own in Settings > Controls |
| `engine/boot/audio.c` | mixes the tones of the walk into the sound about to be queued |
| `sdk/wasm_host.h` | five imports: `speech_there`, `speech_asked`, `speech_open`, `speech_say`, `speech_hush` |

## Rules

1. **Read records, not pictures.** A name comes from the game's text banks, a
   selection from the record the game itself uses. What a read cannot tell is
   not said, and never guessed.
2. **One item, one call.** "Options, Change game settings, 4 of 10": name,
   value, help, position. Two calls can cut each other off.
3. **New focus cuts in** (`ACC_NOW`). Results and messages wait (`ACC_QUEUE`).
   On entering a screen: its title or question, then the focus, in one line.
4. **Say what is chosen, never where it is drawn.** The three styles put things
   in different places.
5. **Quiet when nothing changes.**
6. **What a sighted player gets, no more and no less.** No hidden item without the
   Dowsing Machine, nothing out of the light in a dark cave, no exact HP of a foe, nothing
   that only a file knows; and what a picture shows without words is said.
7. **Small edits elsewhere.** A state another file keeps static gets a short
   reader there. The logic stays in `engine/access`.
8. **Keys in a hint** are the game's buttons in braces,
   `acc_keys(ui_tr("{A}: the entry."))` (`keys.c`): said as the key, or as the
   name printed on the gamepad, on the device used last.
9. **Words.** The game's own texts come from its banks, in the player's
   language. Words of ours go through `ui_tr` or `ui_trf`, with a row in the
   last section of `engine/ui/ui_lang.tsv`. That section was translated by
   machine.
10. **Let go.** A group that hides a button or holds one gives it back in `off`,
   which runs when speech is turned off.

To add a screen: write an `AccScreen` in the file of its group, give it `lines` if it
shows more than its focus says, list it there, and add named offsets to `tools/game_offsets.tsv`. A run with
`EIDOS_ACCESS_TRACE=1` writes `access: silent scene NAME` for a screen of the
interface that nobody reads.

## A gamepad (`pad.c`, `binds.c`)

Hold the left trigger and press a button; or use the right stick, which the game
leaves alone.

- **A command of the pad is a command key.** `binds.c` has the one list: words for
  the help, key, the place it works in (`ACC_AT_*`; the groups say where the player
  is, `AccGroup.at`) and what it is on. `pad.c` hands a press on as that key, so
  nothing is written twice. A command of one place goes before one of every screen.
- **The left trigger** is a second L as shipped. With speech on it is the commands'
  and no L (`eidos_platform_speech_trigger`), so L, the shoulder button, is the
  game's alone and at once. With speech off nothing of this runs.
- **With the trigger a command follows the game's button**, so moving the game's A
  moves the command. Only "walk there" and "where you are" go by the place: the
  left and the upper button of the four (`by_place`), which are X and Y on one
  make of pad and Y and X on the other.
- **R** with the trigger stands for the C-Gear on the map, and what is pressed after
  it for more (`AccBind.more`).
- What is pressed under the trigger stays hidden until it is let go, also when the
  trigger goes first. A trigger that is held when a pad is plugged in (one that rests
  half way) holds nothing until it has been up once (`BW_PAD_NEW`).
- **"Speech commands"** in Settings > Accessibility (`EIDOS_PAD_SPEECH`, shown only
  with speech on) puts another button in the trigger's place; the trigger is L again.
  Delete and that page's "Restore defaults" bring the trigger back and give the
  button to whatever it was in the game. "Restore defaults" in Controls leaves it.
- **A pad without a left trigger**, or one the player put on something else: L holds
  the commands. Then a press of L alone reaches the game as L comes up, for two
  frames, unless a button was pressed with it or it was held longer than 60 frames.
  L, R, START and SELECT together, the game's own reset, pass. The keyboard's L acts
  at once, always.
- **Single commands cannot be moved.** Until 2026-12-24 each had a row in Settings; 24
  rows were more than anybody wanted to hear.
- **A, B, X and Y** follow the pad in use (the lower button confirms, but on a
  Switch's) until the player binds one of the four, or something to one of their
  buttons (`[pad] custom`). Until 2026-12-23 any binding fixed them: fast forward
  put on a trigger with a Switch's pad left `custom = 1, a = b, b = a`, and the
  lower button of every other pad was "back". A file with that on purpose looks the
  same, so an old one is not repaired: "Restore defaults" in Controls does it.
- **The right stick**: the lines (below), on every screen; the left stick's click is
  the money, in the menus and shops alone (`ACC_AT_MENU`). One flick, one press. Not
  when the player gave it to a button of the game. Its click stays fast forward.
- A key the game uses that comes within 400 ms of a pad's press is no command
  either (`PAD_OWNS_MS`: Steam's desktop layout sends a press twice). The
  command keys work at once.
- F7 turns the pad's commands off along with the keys.
- The names said are those of the pad in use (`keys.c`, the one place that names
  a button), or of the family chosen in Settings > Controls > Button icons.

### Controllers

What reaches SDL as a gamepad works the same: XInput, Steam Input, a Deck, DualShock
and DualSense, Switch. On Linux every pad whose driver gives it gamepad buttons is one
without a table.

One that SDL knows only as a joystick gives the game nothing. `pad_learn.c` says so
when speech is on; the player holds one of its buttons for two seconds and is asked for
each control. What a controller does not have is waited out, 8 seconds each. The
answers are a mapping of SDL's kind (`controller =` in `[speech_commands]`, four at
most), given to SDL at the next start, if speech is on. SDL's own variable
`SDL_GAMECONTROLLERCONFIG` does the same with speech off. Not on the Switch and the PS4.

## A line at a time (`lines.c`)

A screen that shows more than the item in focus gives its lines (`AccScreen.lines`)
when the player asks for one, so they are what stands there at that moment. The
right stick down, or Period, says the next; up, or Comma, the one before; left and
right, or the same keys with Shift, go by sections, where a screen has some (the
summary: INFO, SKILLS, the Ability, each move; a battle: the move, each side).

- What the line says comes first, its place last: "Attack 143, 3 of 28". A new line
  cuts the old one off. At the ends the end line is said again.
- The place starts over with whatever is said to cut in (`ACC_NOW`): a new focus,
  page or Pokemon.
- The first line is what the player is on.
- `acc_lines_each` gives an `AccLine` whose every piece becomes a line: a function
  that builds a focus line builds the lines too, and neither can forget what the
  other says. A long text is a line for each sentence.
- A screen without lines of its own is read by what it said last: a talk, a
  question and its answer.

## Messages

`message.c` hears each typed text as its printer starts, says the first page,
and says the next one when the game goes on after a button. A printer is a game
task's work and can be freed at any time, so each frame it must still look like
the one that was started. A group can take a message to change it (`AccMessageTaker`):
an Xtransceiver call puts the caller's name before the words, and the question
after a catch waits for the Pokedex page. A sign's text is shown whole and is
heard where the game opens its window.

## From the start to the first walk (`front*.c`)

| Screen | Read from |
|---|---|
| Title, opening movie | the title's process, overlay 179 |
| Style chooser, "Prepare Battle Assets" | `title_style_text`, `title_prep_now` |
| Title menu, its questions | `StartMenuWork`, bank 0xB3 of a/0/0/2 |
| Boy or girl | `title_intro_gender` |
| Name entry, eidos's own keyboard | `NameinGraphicWork`, `EidosPkb`. A hidden password is said as stars |
| Lists and yes/no | the list the game ran this frame (`acc_choice_seen`), on the field, in the professor's intro and in an app no reader has claimed. A button menu whose strings the game already deleted is read from what it printed |
| Saving | the save event (`eidos_ui_save_now`) |

A screen that shows for a frame between two others is not told
(`acc_front_settled`).

## What eidos adds (`port*.c`)

| File | Screens |
|---|---|
| `port_settings.c` | the settings, from the title and in the game |
| `port_title.c` | the title menu's windows: saves, mod manager, other version, a newer eidos |
| `port_online.c` | multiplayer: the hub, the lobby, players who come and go, the held game |
| `port_notices.c` | game speed, a save that cannot be written, pop-ups, the Tracker, the pages that restore a Bad Egg |
| `port_wizard.c` | the first-run setup window |

The settings and multiplayer rows come from the settings' model
(`engine/platform/settings_ui/`), not from a drawing. The version and update
windows are heard from the kit's `ui_dialog`. The system's file dialog is the
screen reader's own work.

## The menus (`menus*.c`)

| Screen | Read from |
|---|---|
| X menu | `FieldMenu` (cursor column and row), in its waiting state only. An app that opens the next one passes the menu by for up to 20 frames, which stays silent |
| Registered items | `ShortcutMenu` |
| Bag | `ItemMenuWork`; `taskFn` names the state. A message the game types is said by `message.c`, one it puts up whole by `menus_bag.c` |
| Party | `PokelistWork.phase`, `selectedSlot`. ABLE and UNABLE are the game's own check, asked on its thread, so the line can wait a frame or two |
| Summary, forgetting a move | `PStatusWork.seq` 4. Where a style shows INFO and SKILLS on one page, both are read as one |
| Move relearner, evolution, hatching | their programs' works (`menus_learn.c`) |
| Shops | the shop's work and the list's position |

## A battle (`battle*.c`)

`engine/ui/battle/` finds the battle in the game's memory (`bt_read`). Messages
queue, once each. The first message after a menu cuts the menu's line off,
because it answers the choice. A turn starts when the game sets
`BtlClient.prevSlotIndex` to -1; the first menu of a turn tells both sides
first. HP is said when the gauge starts to move, not when the battle's own
count changes. A foe's HP is a percentage. Shown without words, and said: the
teams' balls, the Ability plate, a level's gains.

**What the picture shows** (`look_part`) stands behind the name when a Pokemon is first
seen, and on H: the species when the name is a nickname, the form when the species has
several (message bank 244, `acc_kind`; Unown its letter), "shiny". It is read from the picture's own
record (`BtlvMcssSprite`), so an Illusion is told as what it looks like and a Transform as
what it became. Shiny is told by the colours the picture has, not by the record's mark for it, which stays on after
the Illusion of a shiny Pokemon. The party list and the PC say the same three; the battle's own
party list has no colours and says the first two.

**The weather** is on H and in the lines while the battle's map shows it: the weather of the
field (`bw_battle_view_weather`). What a move or an Ability brings is a short film and a message; after it
nothing on the screen shows it, so it is not told either.

A triple battle's Shift button has no tile in the one-screen layout. SELECT
presses it and the hint bar shows it (`bt_can_shift`), with speech on.

## The larger and rarer screens (`apps*.c`)

| Screen | File, and what it reads |
|---|---|
| The first Pokemon | `apps_starter.c`: `PselWork` |
| PC boxes | `apps_pc.c`: `pc_ui_now` |
| Pokedex, its search and area page | `apps_dex.c`: `dex_ui_now`, `Ov208AreaWork`, `ZknSearchWork` |
| Trainer Card | `apps_card.c`: `TrainerCardProfile` |
| Town Map, Fly | `apps_map.c`: `TownMapWork` |
| C-Gear help, Dowsing Machine, Hall of Fame, staff roll, dress-up, story calls | `apps_rare.c`. The roll's names come from its script's table, in groups; what a voice cannot keep up with is left out |
| Easy chat, mail, the PC's mailbox | `apps_typed.c`: `PmsInput`, `MailEditProc`, `MailBoxProc`. A sentence is put together by the game, on its thread, so its line waits a frame |
| The Musical's show, a gate's news board, the Union Room's card, long scenes | `apps_show.c`, beside whatever screen is up. L and R tap the show's two props, which the game takes by touch alone |
| The Vs. Recorder | `apps_touch.c`: the game's sprites with bitmaps (`BmpOam`), its text windows and its list (`BrListMenu`), heard as they are made; the keys tap their middle |
| The Union Room's trade | `apps_union.c`: `trade_ui_now` |
| The game's error screens | `apps_show.c`, `error_tick`: `sdk/busy_wait.h` tells that the game stands in one |
| Mystery Gift, wireless and online screens, Entree, Survey Radar, a trade's film | by their words, below |

**Read by their words.** Some rare screens keep their texts nowhere but in a
bitmap. `apps_words.c` keeps each string the game prints into one (`heard.c`),
and what the kit drew this frame with the rows that are lit. On entering, the
texts and the lit row are said once the screen has stood still; then the lit
row as it changes, and a text that was not there before. A text whose digits
alone change is not said again. It says no position and nothing for a picture.

**Any other program** (`app_screen_plain`): each text it prints, and the button
the keys are on, from the game's single buttons (`TaskMenuWin`, `heard.c`). This
is also what most programs have in the two-screen layouts.

**A scene without words.** A film (overlay 203) says "Scene" as it starts; an
event on the map does after ten seconds with no text and nothing to answer.

**Every screen of the game**, and what speaks there:
[accessibility-screens.md](accessibility-screens.md).

**The season, the clock, the weather** (`season.c`): the season is said when the
game puts up its sign, the weather when it starts and ends. P also says "morning", "day",
"evening" or "night" (the game's own time zones), where the light of the place changes with the
hour (`light_follows`): not indoors, not in caves.

## Getting around (`field.c`, `nav*.c`)

- **The list** is ordered by the steps to walk; what cannot be reached comes
  last. The order stays while the player stands still.
- **The pathfinder** (`nav_path.c`) is A* over tiles with floors, one search for
  the whole map. A turn costs an eighth of a tile, tall grass four tiles. A
  ledge, ice and a spinner are steps of their own. At most 3000 tiles and 3 ms a
  frame. The way is checked again whenever the world changes.
- **Directions** are said a stretch at a time, the next one at the corner, a new
  one when the player leaves the way. Who stops in the middle of a stretch hears
  what is left of it, once. Somebody who walks up and down is followed a few
  times, then "woman walks about here, wait" and "Arrived" as they come by; the
  auto-walk waits too, without the words.
- **Water, a waterfall, a small tree** in the way: the line names the move by the
  game's own name ("water is in the way, Surf"). If somebody in the party knows it
  (`world_moves.c`; the game asks for no badge), the way leads up to the spot and
  goes on by itself once A has opened it. While nobody knows the move, a small tree
  and a boulder say so in the list ("small tree, needs Cut").
- **An item in the only way** is walked to first ("item is in the way"), and the way
  goes on once it is picked up.
- **Boulders** (`world_boulder.c`). There are 26, each two tiles wide and deep and a few
  pushes from a hole of its own. When a hole closes the way and a boulder can fill it,
  the way leads to the side the boulder is pushed from: "a boulder has to be pushed,
  Strength, boulder, 7 steps", A for the game's own question, then "push up, 2 steps".
  After each push the pushes are searched anew on the real ground, so a wrong push does
  no harm as long as there is a way at all. When the boulder is in, the way goes on
  over it. The auto-walk makes the pushes itself, only on the way to a target that was
  asked for and only once Strength is on, which it leaves to the player.
  All but three can only go where they belong, and each is pushed in from one side. From
  the other the line says so: "a hole is in the way, a boulder can be pushed in from the
  other side". Choosing the boulder itself tells its pushes too, up to "The hole is
  filled"; the auto-walk goes to its side and leaves the pushing to the player. Three (one
  on Route 13, two on Route 15) can be pushed where nothing helps: "the boulder cannot be
  pushed in any more. Leave this place and come back: then it is back where it was". The
  game keeps a boulder's place only once it lies in its hole.
- **Dark caves** (Wellspring Cave's lower floor, Mistralton Cave, Challenger's Cave). The
  game shows the eight tiles around the player and nothing else until Flash is used, so
  the list has only what lies there, the way out too. Directions and the auto-walk say
  "Too dark. Use Flash.", and so does an empty list. A walk from outside ends where the
  cave begins, with "It is dark"; where one is says "dark" too. Flash holds over all floors of
  a cave, so a walk goes on through them.
  Walking by hand, the tones, what is ahead and where one is go on as everywhere. The
  Dowsing Machine has a screen of its own: its side is told, the walk after it is not.
- **Diving.** The four dark patches in Undella Bay are under Connections ("dark water,
  needs Dive"), with directions and a walk; A on one asks for Dive. Below, A on the place
  one came down goes up again; that place is not in the list.
- **"No way there"** is said with its reason. One without words is a place walled
  off, or closed by the story. "Not in this season" is said only when the maps of
  both seasons prove it (`acc_world_other_season`).
- **Auto-walk** holds the direction, and B to run, through the port's button
  injection. It ends facing the thing and never presses A. A key, a talk, a menu
  and a new map stop it; it goes on after a battle.
- **On the pad** the walk has no button left over, so L and R together open a
  second set while L stays held: the C-Gear's parts, a gate's news board, the
  Tracker, the status.
- **Tones** (`nav_tone.c`) tell a wall, a door and a ledge beside the player.

- **On curved ground** (Castelia's main street and plaza, the Skyarrow and
  Village Bridges, Victory Road) the camera turns with the way and so do the
  keys. How far a thing is, is counted in the presses of its way ("7 up, 29
  left"), not as the map lies.
- **Other floors and parts** (`world_ways.c`). Where no way leads to a thing on
  this map, the doors are followed through the game's files, the fewest first,
  up to 48 floors in one frame. Directions and auto-walk
  lead to the first door and go on behind it. Looked for inside the place first,
  then through gates and other places, then over what a move opens: a frame for
  each. The longest measured on a fast desktop computer (Ryzen 9 7950X3D, 23 December
  2026): 0.14 s in one frame, 0.25 s from the key to the answer (Route 4, Route 13,
  Victory Road). On a Steam Deck it was not measured. What the other parts of a city or
  cave lead to stands at the end of its section: "Castelia Gate, to Route 4, through Castelia Street".
- **Doors and Connections.** An exit is a door when one side of it is the inside of
  a building (a house, a Gym, a station, a tower, a castle, a ship), else a
  connection: borders, streets, bridges, gate houses, caves with all their floors,
  forests. `wp_exit_kind` asks the game: the area table says what has a roof, the
  zone header which of those are caves. Code asks `acc_is_exit` for both.
- **Story** (`world_story.c`): the events of the story that wait on this map now, the
  section one step before Everything. A place is "story event", with the name of
  the person it is about when they stand there in sight; a person or thing the
  story waits for is "story event" and its name, and "story event" in Everything.
  In a Gym that is the Leader, until beaten. Nothing tells what will happen, and
  nothing tells where the story goes on when it does not go on here.
  The game marks nothing as story, so each of the 373 places that start a script
  was judged by reading what the script does: 83 count. They are steps of a chain (the
  script sets an event work for good, a later one asks for it), or a scene of the
  story's own people that comes once. Left out are guards who only turn the player
  back, the Gyms' machines, presents, daily and event-only things, side quests, what
  comes after the end, and what was not certain. The table holds zone, script, work
  and value, no text and no position; positions are read from the game. A row counts
  only while its script is in the zone's file and still sets the work, so a mod with
  another story has no entry rather than a wrong one. Black and White have the same
  records in all zones.
  An event comes once: no script sets one of these works back, so an entry that is
  gone stays gone, on a later visit and after loading (checked over all scripts).
  Where nothing leads there now, the line says so with what is in the way ("no way
  there now, small tree is in the way, Cut"; without the "no way" when the party has
  the move, as a route leads there then). `nav_closed` finds that out in some frames;
  it is still one line.
  Run in the game on 23 December 2026: 103 of the table's 105 rows, one by one, most
  with works and flags set by the test (not: the Leaders of Driftveil from the upper
  hall and of Opelucid, whose way is the puzzle's). Then whole chapters by this section alone: Pinwheel Forest and Castelia City from
  real saves, the Dreamyard, Chargestone Cave, Dragonspiral Tower and Opelucid City with
  the first work set.
- **Hidden items** (`world_dowse.c`) are nowhere in the list, until the Dowsing Machine
  runs, and then only as much as it shows: the side its rods point to ("hidden
  item, up and right", no steps), and a place once it has marked one. K repeats the
  side. The auto-walk goes after the rods: each reading rules out the places the
  machine's grid (a/1/9/5, member 13) puts on another side, and it walks to the
  middle of what is left. The machine's own target is never read. Where the rods
  point on to water or a cliff, it says "No way there" and the side. The machine looks
  through its table a few rows a frame, so its silence counts only once it has held
  (`SETTLED`). In the Moor of Icirrus one item can only be slid past while the
  ground is ice.
- **A crowd** of passers-by (Castelia's streets) is listed under People only.
- **Slides.** On Victory Road's cliff a push down at some edges (terrain A0, A1)
  slides the player to the path below; `wr_slide_down` finds where, as
  `src/game/ov063/rail_slipdown.c` does. Without them nothing leads up to the League.
- **Quicksand** is an exit down. Who runs or rides over it falls, so the
  auto-walk walks there; its middle takes everybody.
- **Chargestone Cave's stones** fly to the next panel when walked into and stay
  there: a step like any other to the pathfinder, a dear one.

- **Machines** (`world_gimmick.c`): the Gyms' switches, curtains, gates, carts,
  lifts, cannons, ramps and dragons, the lamps of the Pokemon League. Each is told
  by what it looks like and the state it is in now, and a change is told
  when it comes ("curtain with a flame, open, 2 up, 3 left"). In these rooms the
  list also says "higher up", "lower down" and "no way there now". Names never
  tell the solution.
- **What stays out of the list.** A machine that cannot be reached now, and what
  belongs to another row of the room (`AccThing.later`): in Striaton's Gym the list
  has the curtain ahead and its three switches, in Nacrene's the row of bookshelves
  the player is in or comes to next ("row 1, bookshelf 3 of 4"; a book is two tiles
  wide). `nav_not_now` in `nav.c` decides, so a change is told all the same:
  `field.c` goes through the world's things, not the list.
- **A shelf that was read** says "read", once its question was answered with yes.
  It is kept until the next note is found, as a book has a note only from a point
  in the search on and then says something new, and until the player leaves the
  Gym. It is not saved.
- Where no way is open, the kind of thing to look for is said
  ("look for a lift lever").
- **The auto-walk and machines.** It stops before a cart, a cannon and a dragon's
  paw ("push on to get in"), and lifts wait for their lever. It goes over ice and
  the ice Gym's ramps and through the honey walls by itself: they are ground.
- **To the Leader, through the puzzle** (`world_lead.c`). The Leader is in the list
  in all eight Gyms from the door on, with class and name from the trainer data
  ("Leader Burgh"): the one of three in Striaton that the first Pokemon decides,
  Drayden or Iris by the version. In Nacrene and Driftveil they are "on another
  floor". Somebody the story has taken away is "not here now".
  When nothing leads there, `acc_world_lead` names the next thing to do and the
  route goes to that: "Leader Clay, next: lift lever, down, 11 steps, 2 up". When it
  is done, it is asked again. So it is worked out from the machines' state at that
  moment, never from a list of steps, and a trainer or a try in between does no
  harm. Two Gyms are counted by a script (Striaton's work 0x4082, Nacrene's 0x408A);
  the other six are searched: a small table says which machines are in reach after
  each use and what each changes, and the shortest row of uses to the Leader is
  taken. What is in reach now is the pathfinder's word, not the table's.
  Only the choice of the Leader does this. No other entry tells which one is right.
- **Out of the Gym again**, in the same way. An exit that leads out of a Gym, also one
  some doors on, is reached by its machines when nothing else leads there: "Nimbasa
  City, next: switch of track 4, 7 steps". The search has a second end for that, the
  room of the door. The game's own short ways home are in it: Nimbasa's last roller
  coaster goes from the Leader's room to a platform beside the door once its switch is
  set, Mistralton's last cannon shoots there, Opelucid has a passage behind the
  Leader, and in Driftveil the way at the top is open once the Leader is beaten.
  Driftveil's mine has no door of its own: "Driftveil City, through elevator lever,
  up". "No way there now" is not said for an exit this can reach.
- **Places only the game lets one out of** have an entry under Doors that says when:
  "way out, when the battles are over" in the Battle Subway, and in the same way the
  Royal Unova, the Musical's stage and the Pokemon League (`out_by_the_game` in
  `world_ways.c`). `EIDOS_ACCESS_WORLD=auditout` asks of every place in the files
  whether one gets out again.
- **What the walk does itself there.** It steps onto switches and pushes on into
  carts, cannons and paws, and holds Down in a cart at the right platform. It never
  presses A: "Arrived, press A to pull it", "press A and read the book", "press A to
  talk, the answer is up to you". It goes on once that has changed something. After
  24 steps in a row without a change it gives up and says "No way there".
- **Not foreseen**: a step may pass a trainer or one of Castelia's switches that
  call one. The way is the shortest, and the battle is part of the Gym.
- **"Not now"** answers a walk asked for in the middle of a talk or a scene.

Not covered: exits of another place as a target.

## The world (`world*.c`, interface `nav.h`)

It never speaks and never presses a key.

| File | What |
|---|---|
| `world.c`, `world_things.c` | the player and a step; the list of things |
| `world_map.c` | the ground of every block of the map, loaded or not |
| `world_zone.c`, `world_places.c`, `world_names.c` | a zone's exits, people and signs; what places and things are called |
| `world_cast.c` | the names of the people of the story |
| `world_marks.c` | the marks over people's heads |
| `world_wild.c`, `world_rail.c` | patches of wild Pokemon, phenomena; steps in curved places |
| `world_gimmick.c` | the machines of the Gyms and the League: places from the game's gimmicks (overlays 38 to 49), states from the save's gimmick work, event works and flags |
| `world_lead.c` | who a Gym's Leader is, and the next step of its puzzle on the way there |
| `world_boulder.c` | which way a boulder is pushed into its hole |
| `world_moves.c` | the moves that open a way, who knows them, and whether the cave is dark |
| `world_dowse.c` | the Dowsing Machine's rods, and what they rule out |
| `world_story.c` | the story events that wait on this map |
| `world_ways.c` | ways over other floors, exits of the place's other parts |
| `test/world_trace.c`, `test/world_audit.c`, `test/nav_tour.c`, `test/nav_sweep.c` | the test trace; can everything be reached; a test walk to everything |

**Beyond the loaded blocks.** The DS keeps the blocks around the player in
memory and nothing else. A block that is not loaded is read from its archive
(a/0/0/8) and each tile solved with the game's own function
(`FIELD_G3D_MAPPER_GetTilePlane`). The blocks' numbers come from the running
game, so the season's and the story's replacements are in them. A loaded block
is read from memory and wins, as scripts change it there. So a path is one
search on one grid, over zone borders.

**A step** follows the game's walking code: walls and one-sided walls
(`FLDMMDL_MOVE_HitCheckAttr`), a floor 20 units up or down is a wall
(`FLDMMDL_MOVE_HitCheckMove`), the nearest of two floors
(`FIELD_G3D_MAPPER_QueryNearestHit`), ledges, water, ice, spinners, currents,
the bike's limits, people where they stand and where they come from, doors and
mats.

**Names** are the game's words. A house is called what the board beside its door
says, or what the Town Map lists in that town; an unnamed one is "house". A
gate says where its other side leads. Trainers have their class; other people a
plain word for their picture. The four from home have their name from the start.
A hidden item is listed only while the Dowsing Machine points at it. Every ball on the ground is "item" (figures 110, 210 and
216), as a Foongus or an Amoonguss on Routes 6 and 10 looks the same. Water where wild
Pokemon are is "water", not whether one surfs or fishes there.

**Trainers and Pokemon on the map.** Behind a trainer's place stands which way they face now,
"faces left"; they turn, so it is true for that moment. Nobody else's is told. A Pokemon is
told by its species ("Minccino, Pokemon"): a table in `world_names.c`, made by looking at each picture, and
from 0x1000 on the game's own list (`a/2/1/1`). The five of stone in the Desert Resort are "Pokemon statue".

**Marks over heads** (`world_marks.c`): "Bianca, question mark", "Pokemon Ranger, exclamation mark" when a
trainer has seen the player, "you, exclamation mark". Four pictures: exclamation mark, question mark, music
note, three dots (members 50 to 53 of `a/0/7/5`, types 0 to 3 of `FLDEFF_GYOE_SetMMdl`). They queue
behind the talk before them. The one over the player who fishes is "A bite!".

**The people of the story** (`world_cast.c`) have their name from the start, whether
or not the game has told it yet: a picture shows who it is, and "man" does not. Figure
number, in every zone it stands in unless zones are given:

| Figure | Who | The name comes from |
|---|---|---|
| 85, 178, 179 | Cilan, Cress, Chili | Trainers 12, 13, 11 |
| 86, 87, 88, 89, 90 | Lenora, Burgh, Elesa, Clay, Skyla | Trainers 21 to 25 |
| 91, 180, 92 | Brycen, Drayden, Iris | Trainers 131, 133, 132 |
| 93, 94, 95, 96 | Elite Four Shauntal, Grimsley, Marshal, Caitlin | Trainers 228, 230, 229, 231, with their class |
| 97, 215 | Alder, Cynthia | Trainers 407, 567 |
| 207, 107 | Subway Boss Ingo, Emmet | Trainers 406, 614, with their class |
| 103, 100 | N, Ghetsis | Trainers 64, 232 |
| 190, 188, 192 | Gorm, Bronius, Zinzolin | zone 155 line 22, zone 56 line 2, zone 193 line 0 |
| 101, 189, 191 | Giallo, Ryoku, Rood | zone 212 line 3, zone 161 line 0, zone 387 line 0 |
| 182, 102, 193 | Shadow Triad, Anthea, Concordia | `ui_lang.tsv` |
| 104, 106 | Cedric Juniper, Looker | zone 107 line 7, zone 390 line 28 |
| 74 in zones 6, 9, 10, 152 | Fennel | zone 9 line 0 |
| 16 in zone 10 | Amanita | zone 10 line 26 |
| 73 in zones 17, 19 | Hawes | zone 17 line 19 |
| 24 in zones 392, 62 | Bianca's Dad | zone 62 line 19 |
| 26 in zone 392 | Bianca's Mom | zone 392 line 7 |
| 25, 27 in zone 394 | Cheren's Dad, Cheren's Mom | zone 394 lines 2, 3 |
| 28 in zone 62 | the Day-Care Man | zone 62 line 2 |
| object 28 of zone 96 | Charles | Trainer 506 |

"Trainer" is a line of message bank 190 of `a/0/0/2`; "zone, line" is a line of that zone's
messages, of which the "NAME:" before the colon is taken. So both are right in every
language and with a mod. The Shadow Triad, Anthea and Concordia are named inside sentences
only: their names are English in every language until somebody looks them up. In
their own Gym a Leader is "Leader NAME" ("To the Leader", above), and the guide in
the Gyms is "Gym guide". Who has a name but no part in the story keeps the look (the
players on Village Bridge, the three with a quiz in Icirrus City).

**Phenomena.** The game keeps at most one (`EffectEncountSpot` in GameData), once
the first badge is won, until somebody stands on it, any battle, a talk, a scene
or another zone. The way to one keeps out of the grass and off the five tiles in
front of every trainer, beaten or not, by the way they face now (nobody sees how
far each of them really looks), as far as it can, and says so when it cannot.

**Doors that are scripts.** The Badge Check Gates, the way out of Gear Station,
the top of Victory Road and Relic Castle's quicksand have no exit record, only a
place whose script warps the player. Those scripts are read (`leads_to` in
`world_zone.c`) and the places listed as exits. Other scripts that start when a
tile is stepped on are not foretold.

**Another zone's ground** (`wm_offline`, `wr_offline`) is built from the files
with the replacements the season and the story call for (a/0/1/0), and its curved
lines with the game's own functions.

## Testing

| Switch | What |
|---|---|
| `EIDOS_ACCESS_TRACE=1` | each line on stderr: `access: [now] ...` or `access: [queue] ...`. It counts as a library that was asked for |
| `EIDOS_ACCESS_SILENT=1` | never opens the library. Set both in every test: even "stop speaking" reaches the screen reader of whoever uses the computer |
| `EIDOS_PRISM=FILE` | the library's file, in place of the one beside the program |
| `EIDOS_ACCESS_NAV=1`, `EIDOS_ACCESS_WORLD=1` | the searches; the map, and each real step held against the foretold one ([test-switches.md](test-switches.md)) |

Unit tests, no game data: `test_access_words` (lines, pages, names),
`test_nav_path` (the pathfinder), `test_nav` (the list, directions, auto-walk),
`test_world_lead` (from every state of a Gym's machines there is a way to the Leader),
`test_access_pad` (the gamepad's commands).

**Gamepads.** 2026-12-24, SDL's made-up ones (`pad add` of the script: `xbox`, `ps5`,
`switch`): the list, directions, "walk there", "where you are" and the help with the left
trigger held, and L at once for the game. With L as the holder, which came first, also
`xbox360`, `ps4`, `deck`, and `raw`, which SDL has no mapping for.
A real DualSense and a real Steam Deck have been played with for hours, with L as
the holder. How far a worn stick comes back, and what an unknown controller calls its
controls, nobody has tried.

**The wall.** 2026-12-22, against 0.3.0 (7dca0ef), one-screen layout, Kosmos,
keyboard and script, Linux: the title and every settings page, the walk with the
X menu and its screens and a save, a wild battle, a triple battle; 40 pictures.
With speech off, without a library and with an unasked one, all of it is equal,
but for the row Speech in the last. With speech on the pictures are equal but for
the rows of the settings. Each battle is drawn before the DS's own backdrop and
without clouds: before the real map 0.3.0 does not give the same picture twice.
CPU time and memory: no difference beyond that between two runs.

Not compared: the other styles and layouts, a real gamepad, multiplayer, Windows
and macOS.

**Who asks for speech.** With a made-up library and a made-up accessibility bus:
a screen reader there, speech from the first screen; two programs that listen to
half each, or `--speech off`, silence and the library not opened.

**Steps.** 2026-12-22, no difference between real and foretold steps on: Route 1
to Accumula Town in one search (233 steps), Route 2's ledges, houses, a gate, a
Pokemon Center, the ice of Route 10's last hall, Route 7's beams, the currents
of Route 17; and with `EIDOS_ACCESS_TOUR` every street, pier and door of
Castelia, the plaza, Skyarrow, Village, Tubeline and Marvelous Bridge, the
Drawbridge, Nimbasa, Opelucid, Icirrus and Route 7, 8 and the Moor in winter and
not, White Forest and Black City, Pinwheel and Lostlorn Forest, the Desert
Resort, Relic Castle, Wellspring, Mistralton and Chargestone Cave, Twist
Mountain, Dragonspiral Tower's first floors, Giant Chasm, the Badge Check Gates,
Victory Road, the League's first map. Not tried: the bike,
spinners.

**Can everything be reached?** By auto-walk, by hand on the spoken lines and by
ear, in every zone: [accessibility-sweep.md](accessibility-sweep.md), with the
results. From the files alone: `EIDOS_ACCESS_WORLD=audit`.

**A gamepad.** The script's `pad` steps ([test-switches.md](test-switches.md))
drive one SDL makes up, through SDL's own events. 2026-12-22, traced: the
walk, the C-Gear, the X menu, the Bag, the party, the summary, a shop, the PC, the
settings, a battle, a triple battle's Shift, a gate's news board, the Musical's
dress-up and show and the Pokedex's first page (the Town Map has the same row and
was not run), L alone in the Bag, the summary, the PC and the settings, letting
go of L first, unplugging with L held, a second pad, the keyboard right after,
analog triggers, the right stick, "Speech commands" on a trigger. Pads by the
names Xbox, Xbox 360, PlayStation 4 and 5, Switch and Steam's. `test_access_pad` and `test_platform_input` hold the
same without the game. A real gamepad on the computer reaches a test too, even
with its window hidden: `SDL_JOYSTICK_HIDAPI=0` and
`SDL_GAMECONTROLLER_IGNORE_DEVICES=0xVVVV/0xPPPP` keep it out. The launcher's
own reader (gilrs) has no such switch.

A trace shows what would be said. It does not show that a player can use it.

**The other players on the map** (`world_others.c`): names from the roster and places from the
`pos` message every game sends every other (`bw_mp_player_place`, sdk/mp.h). Nothing is
asked or sent for it. The game draws only those in the player's own zone; the place of
the others is in the same message, which no screen shows. In the Union Room the game's own figure
stays in the list and gets the name of the player who stands there. `with_player` in
`nav_route.c` is the walk that stays with somebody. While the game is held
(`acc_port_held`) T and F9 answer.

**Two games.** Hosting, joining, starting, the Union Room (cards, the drawing board, a
trade), 2026-12-22: two copies on one computer with a relay on it. A step `live` stops a
game between two calls, and the other one then loses the link: for a pair use
`EIDOS_UI_SCRIPT_FOLLOW=1` without it.

**What a sighted player sees.** 2026-12-23, traced, with pictures beside it: shiny, forms, a nickname
given in the game, Transform, the Illusion of a shiny and of a plain Zoroark, a single, a double and a rotation
battle, field rain and Rain Dance; the ways trainers face, all figures of Pokemon side by side by a
test mod, three scenes with marks and a trainer who spots the player; the way round a trainer who turns. Not run: a
player opponent's nicknames, a triple battle, marks over other players.

**The names of the story's people.** 2026-12-23, Black and White: every person of the table
in every zone their figure stands in, with a save from Route 1 (White: five badges). Only the flag that
hides a figure was cleared. In N's Castle, the house in Undella Town and the house in Striaton a
scene begins at once; there its event work was set as well, so that the list could be read. The figures were also put
side by side by a test mod and compared with the picture: that is the only way Ingo, Emmet and Looker,
whom scripts put there, were seen. No cartridge of another language was there; a mod with other names
and a French "NAME :" line stood in for one.

**Random play.** 2026-12-22: a player who presses sensible keys at random, in fast forward,
on early and late saves of both versions and with a large species mod, up to 18.5
hours of game time a run. Memory did not grow. The crash and the freeze it found
were fixed. Still open: in a two-screen layout one run stayed stuck in the
Musical's dress-up. A hang after a debug warp onto the ship was set aside and
not looked into.

Not run with speech: downloads in the mod manager; macOS; Windows (it is
compiled and linked, not run).

## The launcher

`launcher/` is a web page in a desktop window, so a screen reader reads its
elements directly. Names, states and reasons that stood only in an icon, a
colour or a hover text are text now; page changes and downloads are announced
through one hidden live region (`src/lib/announce.ts`). The focus moves on when
its control goes away, but only with the switch below on or while a screen reader
runs: a sighted player's focus ring and arrows are as they were. The arrow keys
move between controls, also on a closed list; Space or Alt and Down opens it.
`npm run check` stops on accessibility warnings.

The switch for speech in the game is the first thing in its Settings
([launcher.md](launcher.md), "Speech in the game").

## If Prism were to come with eidos

It does not: nothing here downloads or contains it. Whoever wants to package it
would have to:

- build it for Windows (x86-64), Linux (x86-64) and macOS from a named release,
  0.17 or newer, and check the file's SHA-256 at every release build, as the
  other fetched parts are;
- put it in the launcher's package, beside the program, where the launcher looks
  (`speech.rs`), or beside the game; an AppImage must have it inside, beside the
  program (`host/speech.c` looks there first);
- meet its licence, the Mozilla Public License 2.0. It may be shipped with a
  program under another licence, eidos's MIT included, and stays under its own.
  The licence asks that who gets the binary is told where to get the source of
  that very version, at no more than the cost of sending it (section 3.2), that
  its licence text and notices stay with it (3.1, 3.4), and that changes to
  Prism's own files are published under the same licence. So: its licence in the
  package, a line in the notices with the version and the link to its source, and
  a copy of that source kept in case the link goes;
- go through what that build of Prism itself contains: parts by others have
  licences of their own, and notices of their own. This was not looked into.

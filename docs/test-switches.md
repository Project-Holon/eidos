# Test switches

Environment variables for scripted test runs. They act only on copies of
saves (run with `--profile-dir` on a scratch folder) and never in a normal
game. The code is in `engine/ui/core/` unless noted.

## Setting up the game

| Variable | What it does |
|---|---|
| `EIDOS_DEBUG_PARTY="species:level,..."` | Replaces the party's members with fresh Pokemon. `0` keeps a slot. Members past the party's count are added. `species.form:level` gives a form, and an `s` after the species or form makes it shiny (`493.17s:50`). |
| `EIDOS_DEBUG_LEVEL=N` | The level for members that name none (default 50). |
| `EIDOS_RULE_LOG=1` | Logs each value a mod's rule writes: the rule, the target with its subscript, and the value (`sdk/mod_rule/action.c`). |
| `EIDOS_DEBUG_MOVES="move,move,move,move"` | The first party member's moves, slot by slot, each with its full PP. `0` keeps a slot's move. Set with `EIDOS_DEBUG_PARTY`'s party. The form `"member:move:slot,..."` (any `:`) teaches moves to any member instead. |
| `EIDOS_DEBUG_FOE_MOVES="move,move,move,move"` | With `EIDOS_DEBUG_BATTLE="wild ..."`: the wild Pokemon's moves, slot by slot, each with its full PP (`0` keeps a slot's move). `"328,328,328,328"` makes it use Sand Tomb every turn. |
| `EIDOS_DEBUG_GIMMICK=KIND` | The player's side uses battle gimmick KIND (`1` Mega Evolution, `2` Z-Move, `3` Dynamax, `4` Terastallization) with every move whenever a mod's table allows it, as if chosen on the move screen (docs/battle-gimmicks.md). |
| `EIDOS_DEBUG_SPARE="word,word,..."` | The spare word of the party's members' records (value 0x72), in the party's order (`0` leaves a member as it is; `0x` for hex), set once the field runs: the battle gimmicks' Tera type + 1 in bits 8-12, Dynamax level in bits 13-16, Gigantamax in bit 17 (docs/battle-gimmicks.md). |
| `EIDOS_GIMMICK_LOG=1` | Logs each copy of a battle Pokemon that keeps a Mega form, takes a Z-Move, starts or ends a Dynamax, or takes a Tera type (`sdk/battle_gimmick.c`). |
| `EIDOS_DEBUG_PARTY_FORM="slot.form,..."` | Once the field runs, the party member in that slot (the same Pokemon, not a fresh one) changes to that form (`0.65`). |
| `EIDOS_DEBUG_UNLOCK=1` | Gives the save all eight badges and every Fly destination, so high-level Pokemon obey (`engine/ui/core/debug_battle.c`). |
| `EIDOS_DEBUG_PARTY_COUNT=N` | The party keeps its first N members. Use a one-Pokemon party for whiteout tests: A alone cannot pick the next Pokemon after a faint. |
| `EIDOS_DEBUG_ITEMS="item:count,..."` | Puts items in the bag. |
| `EIDOS_DEBUG_MON="slot:param:value,..."` | Any value of a party member's record, by the game's own number (aletheia's `PokeToolParam`): `0:0xA0:1` one HP, `0:0x9D:4` a condition, `0:0x3A:0` no PP for the first move, `1:0x4C:1` an Egg, `0:0x19:1` a ribbon. |
| `EIDOS_DEBUG_BADEGG=slot` | That party member becomes the Bad Egg of the binding move fault (a Pansage by its moves), for the party menu's RESTORE pages. |
| `EIDOS_DEBUG_BOXES=N` | Pokemon go into the PC's boxes until only N places are free. |
| `EIDOS_DEBUG_MONEY=N`, `EIDOS_DEBUG_BP=N` | The money the player has; Battle Points added. |
| `EIDOS_DEBUG_PROPS=N` | The first N Musical props (of 100) are owned. |
| `EIDOS_DEBUG_DRESSUP_LOG=1` | The one-screen Musical dress-up logs the saved outfit when it opens (8 records of 6 bytes: place, unused, prop id, turn) and what is worn and where (`prop@place`) whenever it changes. It also logs where the screen's parts stand, in canvas pixels, each time that changes (`layout:` lines: the stage, the tiles, the body part's label, the line's box, DONE, the ring's places, and the body's places while one is chosen), so a scripted pointer can click them in any style (`engine/ui/recipe_musical.c`). |
| `EIDOS_DEBUG_DRESSUP_STYLUS=N` | The first N times the dress-up opens it is left to the game (the two screens, the stylus), to compare what the stylus and the one-screen list save. |
| `EIDOS_DEBUG_DRESSUP_DEMO=1` | The dress-up starts the game's first-visit demo once, on a save that has seen it (`sdk/ui_dressup.c`). |
| `EIDOS_DEBUG_PARTY_OWN=1` | With `EIDOS_DEBUG_PARTY`: the Pokemon carry the player's name as their first trainer's, so strong ones obey without badges. |
| `EIDOS_DEBUG_HELD="item,item,..."` | What the party's members hold, in the party's order (0 leaves a member as it is). Set once the field runs, after `EIDOS_DEBUG_PARTY`'s party. Item 137 to 148 are the Mail items. Arceus takes the form of its plate and Genesect of its drive, as giving the item from the party menu does. |
| `EIDOS_DEBUG_BATTLE="trainer ID"` | Starts that trainer's battle once the field is quiet, with the trainer's own rule (single, double, triple or rotation: trainer 18 is a double, 615 a rotation). A loss whites the player out, as after a wild battle. |
| `EIDOS_DEBUG_SHOP=N` | The clerk the player talks to sells what another shop sells: 0 to 19 a clerk's own goods (TMs among them), 253 the Battle Subway's machines, 254 its prizes, both for BP. |
| `EIDOS_DEBUG_BATTLE="trainer ID [SECOND [ALLY]]"` | Starts that trainer's battle once the field is quiet, with the trainer's own rule (single, double, triple or rotation: trainer 18 is a double, 615 a rotation). SECOND is a second trainer on its side, ALLY a trainer who fights beside the player (a multi battle). A loss whites the player out, as after a wild battle. |
| `EIDOS_DEBUG_OPEN="KIND ..."` | Opens a screen once the field is quiet: `relearn P` (the move relearner for party member P), `namein` (the game's free-text name entry, the beacon message's), `demo K` (3D demo K, 1 to 18: 1 the Royal Unova, 3 the Nimbasa Ferris wheel), `trade N M`, `clear N`, `hof N` (the Hall of Fame viewer: 0 the first entry, 1 the later ones), `box N`, `pokesel` (the party list a script opens to take a Pokemon, list mode 3: an in-game trade's), `tvt N`, `union` (the Union Room; it asks for wireless first, as the receptionist does, so it needs a relay or a multiplayer game), `card` (the Trainer Card, as the field menu opens it; Black), `psel` (the starter screen, as the story's script opens it; the choice is not given; Black), `pms N` (the easy chat input in mode N: 0 one word, 1 two words, 2 a sentence, as the field's interview scripts start it; Black), `mailbox` (the PC's mailbox; `mailbox N`: with N letters put in it), `award N` (the diploma for the Unova, 0, or the National Pokedex, 1), `subway` (the Battle Subway's map), `manual` (the game's manual on the PC), `musical P` (the Musical with party slot P, from the dress-up to the show), these five in Black, `survey` (the Survey Radar), `geonet` (the Geonet globe; Black), `ltrade`, `makeegg P`, `egg P`, `face N` (a character's close-up over the field, picture 0 to 2, taken down after 5 seconds), `dowsing` (the Dowsing Machine on the lower screen, as using the item does), `bike` (on the Bicycle, or off it, as the registered item does; Black). |
| `EIDOS_DEBUG_BATTLE="wild SPECIES LEVEL"` | Starts a scripted wild battle. `SPECIES.FORM` gives the wild Pokemon a form (`wild 493.40 50`), and an `s` after the species or form makes it shiny (`wild 493.40s 50`). A loss has no script to end it and the game goes back to the title: use a trainer battle to test a whiteout. |
| `EIDOS_DEBUG_FOES="species,..."` | With `EIDOS_DEBUG_BATTLE="trainer ID"`: the trainer's Pokemon become fresh Pokemon of those species, at `EIDOS_DEBUG_LEVEL`. `species.form` gives a form, and an `s` after it makes the Pokemon shiny (`493.17s`). |
| `EIDOS_DEBUG_BATTLE_AGAIN=N` | With `EIDOS_DEBUG_BATTLE`: the battle starts N more times, each once the field is quiet again after the one before (a second battle in one session, in the same place). |
| `EIDOS_ZONE_PEOPLE_TRACE=1` | The next zone's people on a wide screen ([zone-people.md](zone-people.md)): a log of each copy made, kept, handed back and removed. |
| `EIDOS_SCENE_TRACE=1`, `EIDOS_SCENE_WALKS=FILE`, `EIDOS_SCENE_NO_BATTLE=1` | The scenes changed for wide screens ([scene-walks.md](scene-walks.md)): a log of each command, the table read from a file, a scene's trainer battles skipped and won. |
| `EIDOS_FRAME_RATE=N` | The field shows N pictures a second ([frame-rate.md](frame-rate.md)). 0 or unset: the original's. |
| `EIDOS_DRAW_AGAIN=N` | Without a frame rate: the field is drawn N more times after each of its updates, with nothing changed between, to prove that drawing changes nothing (`sdk/field_time.c`). |
| `EIDOS_RATE_LOG=FILE`, `EIDOS_RATE_KEYS=FILE` and the other `EIDOS_RATE_*` | The record of a field run and the keys it plays by time, to compare a run at one frame rate with another. The head of `sdk/rate_log.c` lists them. |
| `EIDOS_MAP_EDGES_TRACE=1` | The map past its edge on a wide screen ([map-edges.md](map-edges.md)): a log of the window of map blocks, each cell filled or built, each cell in view that has no block (when the player has gone to another tile), and the camera stop. |
| `EIDOS_MAP_EDGES_BUILD="[MATRIX@]CX,CZ[!]:RECIPE\|..."` | Builds a map block from a recipe (`sdk/map_blocks.c`, `+` for the recipe's spaces) and puts it into that cell of the map grid (the overworld's when no `MATRIX@` is given). `!` puts it in place of the block the game has there. A cell west or east of a small map's grid (a negative `CX`, or one past its width) is one of its outside cells. `tools/map_edge_recipes.py --env` prints the value for the built-in recipes. A recipe that starts with `p` is a patch: one of the game's blocks with triangles of its model taken out and put in. `tools/map_edge_recipes_skyarrow.py switch` prints the value for Skyarrow Bridge's two patches. |
| `EIDOS_MAP_EDGES_COPY="CX,CZ=BLOCK;..."`, `EIDOS_MAP_EDGES_FILL="MATRIX:CX,CZ=BLOCK;..."` | A byte copy of a block as a new one in that cell, and one of the game's blocks in an empty cell: to try a fill before it goes into the table. |
| `EIDOS_MAP_EDGES_HEAP=0` | Leaves the field's memory as the game sizes it: no wider window of map blocks, so no neighbouring map and no outside cells. For a picture of the game as it was. |
| `EIDOS_FIELD_CLOUDS=0` | No clouds in the sky past a map's edge (the Pokémon League on wide screens, `sdk/field_clouds.c`). |
| `EIDOS_FIELD_CLOUDS_TRACE=1` | Logs the field camera and the cloud layer once a second. |
| `EIDOS_FIELD_CLOUDS_AT="ZONE:Y"` | Puts a cloud layer at height Y (map units) in that zone, to try one where the table has none. |
| `EIDOS_MAP_EDGES_NO_AHEAD=1` | The overworld's built blocks are not built ahead at the start of the run, beside the game: the field builds them when it first opens there. |
| `EIDOS_MAP_BLOCKS_LOG=1`, `EIDOS_MAP_BLOCKS_DUMP=DIR` | The block builder: each source shape with its texture, and the line a recipe stops at. Each built block also written as `DIR/<member>.bin`. |
| `EIDOS_DEBUG_WARP="zone x y z dir"` | Warps the player when the field runs. `x`, `y` and `z` are map units, 16 per tile (outdoor Nuvema Town: `389 12568 0 12072 0`). Tile numbers put the player off the map: no map is drawn, only the sky colour behind it. `EIDOS_DEBUG_WHERE=1` prints a correct value for the spot where a run starts. |
| `EIDOS_DEBUG_WARP_SEASON=1` | With `EIDOS_DEBUG_WARP`: the warp first sets the save's season from the clock, as the game's own map changes do. With `EIDOS_RTC` a test then sees the place in that date's season and calendar weather (the calendar applies only while the two seasons agree). |
| `EIDOS_DEBUG_PHENOMENON=N` | When the player can walk and there is none, the game makes one of its phenomena near by (shaking grass, a dust cloud, rippling water, a flying shadow), with its own code and no badge needed, up to N times. The log names it and its tile. Code: `engine/access/test/world_trace.c`. |
| `EIDOS_DEBUG_NAME=TEXT` | The player is called TEXT (up to 7 letters) once the field runs, to test texts with another name than the save's. Code: `engine/access/test/world_trace.c`. |
| `EIDOS_ACCESS_QUIET=1`, `=2`, `=3` | A test's player meets no wild Pokemon; `2`: and every trainer counts as beaten (the story's own battles still come), and dark caves are lit as after Flash; `3`: the same, but they stay dark. `2` changes the save: only on a copy. |
| `EIDOS_ACCESS_WORLD=1`, `=2`, `=zones` | What the accessibility layer knows of the map, and a check of its steps; `zones`: every zone's exits, signs and patches from the files ([accessibility.md](accessibility.md), "The world"). `EIDOS_ACCESS_WORLD_GO` walks a test route. |
| (the next ones) | need the speech's test tools: `tools/build64.py --access-tests`, or `-DEIDOS_ACCESS_TESTS=ON`. |
| `EIDOS_ACCESS_WORLD=auditout` | From the files: from every place one gets to, each door one comes in by, each person, item and sign inside, is there a way to the open air? Lines `out: no way out: ...`; scripts, scenes and a Gym's machines are not in the files |
| `EIDOS_ACCESS_WORLD=audit`, `=auditmap`, `=map161,162` | Every zone from the files: which exits, people, items and signs are reached on foot, over water or not at all, then the whole game from the player's room (`engine/access/test/world_audit.c`); `auditmap` draws the ground round what is not reached, `map` draws whole zones. |
| `EIDOS_ACCESS_TOUR="Z34,say,all,doors"` | The auto-walk goes everywhere: `Z34` waits for zone 34, `say` prints the list with each way, `all`, `far` and `doors` walk to every thing (`far` over other floors too), through every door and back, `to:Name`, `zone:35`, `at:X:Z` to one. Each is logged as `tour: ok` or `tour: FAIL`; no wild Pokemon, no trainers. The game ends with the list unless `EIDOS_ACCESS_TOUR_STAY` is set. Code: `engine/access/test/nav_tour.c`. |
| `EIDOS_ACCESS_SWEEP="34"` | Goes to every thing the list offers in a zone, from each entrance, in each way named in `EIDOS_ACCESS_SWEEP_WAYS` (`auto,hand,run,ear`; `use` presses A at the end): by the auto-walk, by hand on nothing but the spoken lines, and by ear. One result a line, `sweep: hand\|34\|0\|ok\|...`. `tools/access_sweep.py` runs it over all zones and makes the table ([accessibility-sweep.md](accessibility-sweep.md)). Code: `engine/access/test/nav_sweep.c`. |
| `EIDOS_DEBUG_BEACONS=<n>` | Puts `n` sample passers-by (up to 30) in the C-Gear's Tag Log once the field runs: the player's own beacon with other names, looks, game versions and news, handed to the game's own receiver. A test run hears no one, so its Tag Log is empty without this. |
| `EIDOS_DEBUG_WEATHER=<id>` | A real-map battle shows this field weather (the game's id: 1 snow, 2 rain, 3 sandstorm, 4 blizzard, 5 downpour, 6 thunderstorm, 7 storm, 8 diamond dust, 9 fog, 12 the desert's sandstorm) in place of the game's stored one. |
| `BMAP_WEATHER_FOG=0` | A real-map battle's map keeps its clear-weather light and fog under a weather (the weather's own light and fog are on otherwise: the fog is the thicker of the field camera's and the battle camera's measure). `BMAP_WEATHER_SPRITE_FOG=1` lays the fog over the Pokemon's and trainers' sprites as the setting Extras > Weather haze does. |
| `EIDOS_DEBUG_AVATAR="<look> <dx> <dz>[;...]"` | Other players' figures beside the player once the field has run 90 quiet frames, each in a look (10 hex digits, as a session sends them: body, hair, accent, trousers, skin; `0006090408` is Hilbert, blonde, blue, white, dark brown) and `dx`, `dz` cells away. Code: `sdk/mp.c`. |
| `EIDOS_MOD_MODE=<id>` | The first new game of the run is in a mod's mode (a `mode` line of its settings file, docs/mod-services.md), as if the Multiplayer screen's Start had chosen it: `mode_get` answers the id in game.new. The mod's options are the player's saved choices. Code: `sdk/mod_menu.c`. |
| `EIDOS_MOD_CODE=<text>` | With `EIDOS_MOD_MODE`: what the Join box hands a mode marked `joins`, answered by `mode_code` in game.new: a world's code, or `ap <host:port> <slot> <password>` (`-` for none) for an Archipelago room. Code: `sdk/mod_menu.c`. |
| `EIDOS_DEBUG_POPUP="title\|text\|icon;..."` | Queues those mod pop-ups at the first frame, as if a mod had called `popup` (icon 0 none, 1 trophy, 2 info, 3 warning): their look without a mod. Code: `engine/ui/popup.c`. |
| `EIDOS_DEBUG_TRACKER=<file>` | The field's Tracker shows that file's text, as if a mod had set it with `tracker_set` (docs/mod-services.md, "The Tracker"): its look without a mod. Code: `engine/ui/tracker.c`. |
| `EIDOS_DEBUG_MOVE_KNOWN=<slot>` | That party slot knows every field move the game asks about (`move.known`, docs/mod-events.md): Cut, Strength, Surf and Waterfall work with no member that learned them, without a mod. An egg in that slot still does not. Code: `sdk/mod_event_v6.c`. |
| `EIDOS_UI_FIELD_TRACKER=<frame>` | The top bar's Tracker button is clicked at that frame, when a mod (or `EIDOS_DEBUG_TRACKER`) gives the field a tracker. Code: `engine/ui/field/field.c`. |
| `EIDOS_DEBUG_CUTIN="item N"`, `"seq N"` or `"mon P"` | Starts a field cut-in as the scripts do, after 90 quiet field frames (a third number sets the frames): a key item's (its item id), a sequence by its id (2 and 4 to 10 are the badges), or party member P's field-move cut-in. |
| `EIDOS_DEBUG_ENCEFF=K` | Every battle opens with encounter effect K (0 to 36, the table ENCEFF_Start reads) in place of the one the tile, the species or the trainer picks: 0 and 1 grass, 2 water, 3 plain ground, 4 sand, 5 to 9 the trainer and result wipes, 31 to 36 the special ones. The Elite Four, Alder, N and Ghetsis cut-ins (23 to 29) show only in a trainer battle (`EIDOS_DEBUG_BATTLE=trainer228`, the trainer number with no space). |

## Driving the game

| Variable | What it does |
|---|---|
| `EIDOS_DEBUG_MOVE="F:walk:down:N,F:face:up,F:tile:X:Z,F:a"` | Steps for the player. A direction is a word (up, down, left, right) or its letter (U, D, L, R). F is the input frame the step waits for; 0 starts it at once. The log gives each step's tile and facing, and "blocked" when the player did not get there. |
| `EIDOS_DEBUG_TRADE=N` | Plays one Union Room trade with the game's own keys: offers the party's first Pokemon, says it is done, answers every question yes, takes the partner's offer N (1 to 3) and presses A on each message. It stops once the trade is over. Code: `engine/ui/menus/link_trade.c`. |
| `EIDOS_MP_TEST_NO_UPLOAD=1` | A joiner's saves never go to the host (they stay in its `session.sav` with the `session.unsent` note): a game closed after a trade's save and before its upload. Code: `sdk/mp.c`. |
| `EIDOS_MP_TEST_LEAVE_AT=<frame>` | The Multiplayer screen's Leave at that frame, as if the player pressed it: in a game in play the game saves first, then goes back to the title. Code: `engine/boot/scripted_net.c`. |
| `EIDOS_MP_TEST_AGAIN_AT=<frame>` | With `EIDOS_MP_TEST`: hosts or joins once more from that frame on, when no session runs (after `EIDOS_MP_TEST_LEAVE_AT`). Code: `engine/boot/scripted_net.c`. |
| `EIDOS_MP_TEST_START_HELD=1` | A host whose game is held presses START two seconds after everyone is back. Code: `engine/boot/scripted_net.c`. |
| `EIDOS_MP_TEST_LOBBY=1` | With `EIDOS_MP_TEST=host:`: the host does not press Start, so the lobby can be looked at. Code: `engine/boot/scripted_net.c`. |
| `EIDOS_MP_TEST_HOST_DROPS=1` | The host takes no joiner's save and never says `savekept`: a host cut off before a joiner's save arrives. A joiner's link trade then waits its full limit after the save. Code: `sdk/mp.c`. |
| `EIDOS_DEBUG_BATTLE_SCENE=N` | Sets the game's own Battle Scene option before a debug battle (0: the move animations play; 1: off), whatever the save has. The value before is logged. |
| `EIDOS_DEBUG_DEX_STATE=0\|1\|2` | The Pokedex screens draw every species as not seen (0), seen (1: its facts as question marks) or caught (2), whatever the save has. Display only (`engine/ui/recipe_dex.c`). |
| `EIDOS_DEBUG_DEX_NATIONAL=1` | Once the field runs, the save has the National Pokedex and shows it (its view mode set to National), and the list has its Search. Changes the save. |
| `EIDOS_DEBUG_DEX_AT=N` | Once the field runs, the Pokedex opens on species N (the save's last species shown). Changes the save. |
| `EIDOS_DEBUG_DEX_SEEN="species.form,..."` | Once the field runs, the Pokedex marks those forms seen, as seeing a Pokemon in that form does. `species.first-last` marks a range of forms, and an `s` at the end marks them seen shiny (`493.0-65s`). Changes the save. |
| `EIDOS_DEBUG_DEX_OWN=N` | The Pokedex device of the Plasma and Harmonia styles shows N owned (the number, the gauge's ring and the ball's kind), whatever the save has. Display only. |
| `EIDOS_DEBUG_AUTO_PLAYER=1` | The trainer AI chooses for the player's side too (moves, switches, replacements), so a battle plays itself; the screen shows it as always, and in the one-screen layout a move it chose is picked in the menus (`2`: sent without the menus, for the two-screen layout). With an AI mod loaded the mod's choices apply to the side it handles. |
| `EIDOS_SAFE_AREA="L T R B"` | The window pixels the system covers on each side (a phone's notch, rounded corners and home indicator), as SDL reports them on a phone: the interface keeps its bars, hints and panels inside. For phone views on a desktop (the theme review app). Code: `engine/platform/platform.c`. |
| `EIDOS_PAD_FAMILY=N` | Plays as if a pad of that family were in use (`engine/ui/padglyph.h` UI_PAD_*: 0 Xbox 360, 1 Xbox One, 2 PS3, 3 PS4, 4 PS5, 5 Switch, 6 GameCube, 7 Steam Deck): its button icons and its confirm side, whatever is plugged in. For console views on a desktop (the theme review app). Code: `engine/platform/platform.c`. |
| `EIDOS_SHOT_EVERY=N` | A screenshot every N frames from frame `EIDOS_SHOT_FROM` (default 0) on, into `--screenshot-dir`: the frames of a recording. |
| `EIDOS_UI_SCREEN_LOG=1` | One-screen: logs each new set of scene, DS screens its recipe reads (`eidos_ui_screen`) and view. The interface covers most scenes whole and reads neither screen. |
| `EIDOS_UI_SCRIPT=FILE` | A test's steps, one a line, run once a game frame; they wait for screens, not for frame numbers, so a run does not depend on the machine's load. `wait SCENE [N]` (the one-screen interface's scene, a recipe's name such as `field`, `field-menu`, `pokedex`, is up for N frames in a row; `*` is any; `battle_map`: the battle's real map built, placed and shown, so a capture never shows the battle before its map; a name's spaces are written as underscores; default 20), `frames N`, `key NAMES [HOLD]` (`A`, `UP`, `L+R`, ...), `mash SCENE NAMES [EVERY]` (the keys every EVERY frames, default 40, until the scene is SCENE), `type TEXT` (one word, typed as if from the PC's keyboard) or `type $NAME` (the text of the environment variable NAME, so a test password is never in the script file), `pckey NAME` (a key of the PC's keyboard itself by its SDL scancode name, such as `K` or `Return`, for what reads the keyboard and not the game's buttons: the "press a key" of a rebind. `Shift+K` sends it with Shift held with Ctrl. It never holds a game button), `pad add TYPE` (a gamepad SDL makes up, so its presses come through SDL's own events: `xbox`, `xbox360`, `ps4`, `ps5`, `switch`, `deck`, and `raw`, which SDL has no mapping for), `pad down BUTTON` and `pad up BUTTON` (SDL's names: `a` is the lower button on every pad, `b`, `x`, `y`, `back`, `start`, `leftshoulder`, `dpup`, ...), `pad axis AXIS VALUE` (`lefttrigger -32768` is at rest, `32767` pressed; `rightx`, ...), `pad gone` (unplugged; the desktop builds only), `tap X Y [HOLD]`, `drag X0 Y0 X1 Y1` (the stylus down on the lower screen, moved there and lifted), `mouse X Y` and `click X Y` (the pointer, in window pixels), `cmouse DX Y` and `cclick DX Y` (the same in the interface's own pixels, DX from the canvas's middle, so a place holds at every window size), `cdown DX Y`, `cmove DX Y` and `cup DX Y` (a held press, a move while held and its release: a drag), `finger ID down DX Y`, `finger ID move DX Y` and `finger ID up DX Y` (a finger of the window system, ID 0 or 1, so two can be down at once), `shot NAME` (the window to NAME.bmp in `--screenshot-dir`), `rec NAME N` (a picture of each of the next N frames, NAME_0000.bmp on, while the steps after it run; each is logged with its input frame), `theme ID` (the interface style), `option KEY N` (a setting by its name in settings.ini, to its N-th value: `option glow 2`), `log TEXT`, `play` (the script's end hands the game to the player instead of ending the run: the theme review app), `quit`. A wait of 6000 frames ends the run with status 3 and names the line. |
| `EIDOS_UI_SCRIPT_FOLLOW=1` | With `EIDOS_UI_SCRIPT`: the game goes on at the script's end and runs whole lines added to the file meanwhile, until a `quit`. After a step `live` the game stands still at the script's end instead, until lines are added: a program that plays has all the time it needs. Two steps help there: `warp ZONE X Z HEIGHT` (tiles; the height in map units) and `work ID VALUE` or `flag ID 0/1` for the save's event works and flags, `gimmick ID WORD VALUE` for a word of the saved state of the Gym's machines on this map. `debug NAME VALUE` sets the switch `EIDOS_DEBUG_NAME` (`debug BATTLE wild 504 5`, `PARTY`, `ITEMS`, `HELD`, `MON`, `OPEN`, `WARP` ...), `debug go` makes the switches act again, `debug clear` empties the ones set: many screens in one run. So a tester, or a program, can choose the next key by what was just said. |
| `EIDOS_DEBUG_A_UNTIL=CONDITION` | Presses A every 20 frames until the condition opens (from frame `EIDOS_DEBUG_A_FROM`, default 0). It drives battles and texts without a fixed number of presses. |
| `EIDOS_DEBUG_MOVE_TRACE=1` | Logs the move steps' state every 500 frames. |

## Conditions

`EIDOS_DEBUG_WHEN` holds the party and battle switches, `EIDOS_DEBUG_MOVE_WHEN`
holds the move steps (their frames then count from when it opens), and
`EIDOS_DEBUG_A_UNTIL` stops the A presses. A condition is one of:

| Condition | Opens when |
|---|---|
| `field:N` | N frames after the field first runs. `field:200` is past the fade-in, when the player can move. |
| `zone:Z:N` | N frames after the player first stands in zone Z with no event running (`zone:150:30`: the link battle's Colosseum). |
| `party:N` | The party has N members or more. `party:1`: the starter came. |
| `whiteout` or `whiteout:N` | A whiteout has happened, or N frames after it. |
| `whiteout-done` | The whiteout's own script (the blackout, the heal) has ended and the field runs with no event. Pressing A after this would talk to the nurse again. |

## Logs and saves

| Variable | What it does |
|---|---|
| `EIDOS_MOD_MESSAGE_LOG=1` | Each mod message goes to the log too (`sdk/mod_message.c`), and each mod question with its ticket and its answer. |
| `EIDOS_UI_TEXT_UNTRANSLATED=<file>` | Each string the interface draws that is a label of `engine/ui/ui_lang.tsv` with other words in the game's language goes to the file, once each (`engine/ui/ui_lang.c`): a label whose call site does not ask `ui_tr` for it, or a name that happens to be a label. Run it in a French game and look at each line. |
| `EIDOS_TEXT_FIT_LOG=1` | Each line of the game's text that passes its window's right edge while a mod's `.msg` lines are loaded goes to the log, once: by how many pixels, and whether it was drawn tighter or left as it is because 1 px a character is not enough (`sdk/text_fit.c`). |
| `EIDOS_MOD_EVENT_LOG=1` | Every mod event the port fires goes to the log by its id (`sdk/mod_api.h`, `BW_EVENT_*`), with or without a handler bound (`sdk/mod_event.c`): one action should fire its event once. |
| `EIDOS_ABILITY_LOG=1` | The first time a check of an ability by its id (Mold Breaker's list, trapping, Klutz, the field lead abilities and the other places in docs/battle-handlers.md) takes a mod's ability as the built-in one, the log says so: `ability 165 is taken as 104 where the game tests that id` (`sdk/battle_handlers.c`). |
| `EIDOS_DEBUG_LAUNCHER=ITEM` | A test of the Wonder Launcher's items, which only a link battle has: any battle uses items with the launcher's rules and has its commands (LAUNCHER for BAG), and every item picked in the battle Bag becomes item ITEM (pick a Potion for the Pokemon in battle: `611` uses an Ability Urge on it). The Bag still shows its own pockets and items. |
| `EIDOS_OW_EXPORT=DIR` | At each run's start, writes every field object code's sprite as `DIR/<code>.png` (4 hex digits): its frames left to right, its 16 colours, colour 0 see-through. The mods' sprites (`overworld.txt`) are included. The layout `overworld.txt` reads (docs/game-tables.md). Code: `sdk/ow_sprites.c`. |
| `EIDOS_FOLLOW_LOG=1` | Logs what the Pokemon behind the player does (`sdk/follow.c`): the player's steps, its own, when it comes out and when it leaves. |
| `EIDOS_VFS_MEM_DUMP=DIR` | Each archive member a mod sets in memory (`vfs_member_set`) is also written to `DIR/<archive>/<index>`, a mod folder's member layout, so the same bytes can be run as plain member files without the mod's code (`sdk/mod_vfs.c`). |
| `EIDOS_SAVE_TEST_AT=FRAME` | The game saves at its first quiet moment after that frame (`engine/boot/scripted.c`). |
| `EIDOS_SAVE_IMPORT_FILE=<file>` | The SAVES window's IMPORT takes this file with no dialog (`-`: the player closed the dialog) (`sdk/save_move.c`). |
| `EIDOS_SAVE_EXPORT_FILE=<file>` | The SAVES window's EXPORT writes this file with no dialog (`-`: closed). It is written only when nothing is there. |
| `EIDOS_SAVE_FOLDERS=<folder>` | The run is a system with no file dialog (a console's way): IMPORT takes every file of `<folder>/import` and moves each one added to `<folder>/import/imported`, EXPORT writes into `<folder>/export`. A hidden run (`EIDOS_WINDOW_HIDDEN`) without one of these three never opens a dialog: the window says there is none. |
| `EIDOS_TIDY_STOP_AFTER=N` | The saves folder's tidy step (`sdk/save_tidy.h`) stops after N moves as a crash would, leaving its plan (`tidy.txt`) for the next start. For the test that the next start goes on and loses nothing (`tests/test_save_tidy.c`). |
| `EIDOS_GL_DUMP=FILE.bmp:N` (or `:N-M`, or `:N,M,...`) | Writes the OpenGL presenter's window at the Nth present (or every present from N to M, or each listed present in rising order, as FILE.N.bmp), in the two-screen and the one-screen layout (`engine/platform/plat_gl.c`). |
| `EIDOS_GL_STATE=N` | At the Nth present, logs the presenter's GL state (viewport, scissor, framebuffer, the screens' rectangles), how far a full-window clear reaches and which columns the frame lights (`engine/platform/plat_gl.c`). |
| `EIDOS_GL_NO3D=1` | The OpenGL presenter (`renderer = opengl`) starts without its 3D renderer, as when its setup fails: the one-screen layout takes its fallback (`engine/platform/plat_gl.c`). |
| `EIDOS_GL_TOO_OLD=1` | The 64-bit program refuses every OpenGL context, as on a PC whose OpenGL is older than 3.3: the native renderer takes over, then SDL's (`host/sdl.c`). |
| `EIDOS_EVENT_LOG=1` | Logs the running game event's chain whenever it changes, as offsets from `GAMESYSTEM_GetEvent`: add the offset to that function's address in `nm` of the program to name each event. Finds which code runs a scene. |
| `EIDOS_OVERLAY_LOG=1` | Logs each overlay load and unload with its frame (`sdk/overlay.c`). |
| `EIDOS_ACCESS_TRACE=1`, `EIDOS_ACCESS_SILENT=1` | Every line the speech says goes to stderr as `access: ...`; the speech library is never opened. A test sets both, so that it does not talk over the screen reader of whoever uses the computer ([accessibility.md](accessibility.md), "Testing"). |
| `EIDOS_PRISM=FILE` | The speech library, in place of the one beside the program (`host/speech.c`). |
| `EIDOS_ACCESS_NAV=1` | The accessibility navigation logs each way it looks for, the search and its time (`engine/access/nav_trace.c`). |
| `EIDOS_LIVE_LOG=1` | Logs the field's moving objects (id, object code, place) once in each zone, and each 3D object the field draws that the battle map takes over (`engine/ui/core/debug_game.c`, `sdk/battle_view.c`). |
| `EIDOS_NO_REMADE=1` | The battle map keeps every model as the map has it: no remade models (`docs/battle-backdrop.md`). For comparing. |
| `EIDOS_SUN=N` | In place of the Shadows setting: 0 the game's own, 1 soft, 2 sharp, in the field and in real-map battles outdoors (`sdk/field_sun.c`, `sdk/battle_view.c`, `engine/platform/plat_sun.c`). OpenGL drawing only. |
| `EIDOS_SUN_DARK=N` | In place of the Shadow intensity setting: 0 light, 1 dark. |
| `EIDOS_SUN_LENGTH=N` | The longest shadow, over the height of what casts it (default 2; `0` for the real lengths). |
| `EIDOS_MOONLIGHT=1` | The ground the moon reaches is a little brighter. |
| `EIDOS_SUN_TRACE=1` | Logs the light, how many polygons of each kind there are, the time the shadow programs took to make, and for each person how far under their feet the drawn ground is. In a battle: the battle's light, once a second. |
| `EIDOS_SUNK=0` | Real-map battles draw the Pokemon on water, snow and sand as the game does, not a little under them ([sunk-sprites.md](sunk-sprites.md)). For comparing. |
| `EIDOS_SHADE_LOG=1` | Logs the light and shade on the battle's sprites ([sprite-shading.md](sprite-shading.md)): each sheet that is made or read and how long it took, the battle's light, each sprite as it comes into view (shaded, too late, its own drawing), and a count at the battle's end (`sdk/battle_shade.c`). |
| `EIDOS_SHADE=0`, `=still`, `=select` | Draws the battle's sprites without light and shade, for a comparison: all the time; with the shade of their resting pose while they move; or with SELECT the next of Light colour full, half and the game's own, and with START the next of Glow off, gentle and stronger. |
| `EIDOS_SHADE_SLOW=N` | The threads that make those sheets and the battle's map take N times as long, as on a slower machine. |
| `EIDOS_NO_CLOUDS=1` | Outdoor battles have no cloud layer (`docs/battle-backdrop.md`). For comparing. |
| `BMAP_MODEL_LOG=1` (or `all`) | Logs each building model the battle map places near the player (`all`: the far ones too), with its place and whether it is remade. |
| `BMAP_PLACE_LOG=1` | Logs the battle map's placement: timings of its stages, the live objects, the bodies stood on the floor. |
| `EIDOS_NO_CAMCLEAR=1`, `EIDOS_CUT_OBJECTS=1` | Real-map battles: nothing is left out round the camera, and the rule before 0.2.8 (placed objects cut by the camera's clearance as the map's own walls are, not kept whole). |
| `EIDOS_CAMCLEAR_NO_REST=1` | Real-map battles: the places the battle camera passed stay cut for their two seconds even when the camera has come to rest (the rule before 0.2.10; `camera_clearance`, `sdk/battle_view.c`). For comparing. |
| `BMAP_REMADE_DUMP=DIR` | Writes what each builder of a remade model made as `DIR/<model>.bmc`, for comparing two builds triangle by triangle. |
| `BMAP_DUMP=FILE`, `BMAP_MODELS_DUMP=DIR` | Research: write the whole battle scene, or every building model standing alone, for tools outside the game. `BMAP_MODELS_DONE=1`: the remade ones as a battle shows them. |
| `BMAP_GRASS_FILE=FILE` | Real-map battles build their grass from a hand-made layers file, `engine/world/grass/tall_grass.txt`, built into the program (`tools/grass_inc.py` writes `tall_grass_txt.inc` from it): every leaf is drawn pixel by pixel in the grass picture's colours and placed by hand (format at the top of `engine/world/bmap_grass.c`). It holds four kinds: the normal tall grass (a bush a tile), the dark grass (the same bush with one more layer), White Forest's grass (the normal bush) and the long grass in green and teal (tussocks of tall blades in place of the field's lid, which buries the Pokemon; its `part` statement presses the blades down where a Pokemon stands). `BMAP_GRASS_FILE=FILE` reads another file in its place, to try a change without a build. `BMAP_GRASS_FILE=0`: no hand-made grass (the old tufts and the long grass's lid). `BMAP_GRASS_LOG=1` logs what it builds. |
| `BMAP_GRASS_LEAFRULE=0` | Turns off the leaf rule (`engine/world/bmap_leaf.c`), which is on: the hand-made grass covers a Pokemon leaf by leaf and ring by ring, not by the flat cut at the sprite's depth. A leaf is always whole. While the Pokemon stands outside a ring's reach, the whole ring goes by its bush's heart (nearer the eye than the Pokemon: over it). Inside the reach, a leaf is over the Pokemon when its tip is nearer the eye than the Pokemon's feet. Both renderers keep it in depth: a leaf over a sprite is laid just before the sprite's depth, a leaf under it just behind, and back at its own depth after the sprites so their shadows stay under the leaves. While a sprite fades in or out the game draws it after the shadows, and the flat cut holds for those frames. The spot editor's views have their own pass for it. |
| `BMAP_GRASS_FEET=0` | Turns off the bush at the feet, which is on: the hand-made bush of the tile a Pokemon stands on grows at the Pokemon's place, not at the tile's middle (by the battle's rule: a single's two places, a double's four, a triple's or a rotation's six; with two Pokemon on one tile its bush stays at the tile's middle). Not for a grass that is pressed down (`part`). |
| `BMAP_FRONT_TINT=1` | Spot editor (OpenGL): every pixel of the map laid again over a sprite is painted red, to see what covers a Pokemon. |
| `BMAP_FRONT_SPRITE_ONLY=0` | Spot editor: the map laid over a sprite shows over the sprite's whole box again. By default it shows only on the sprite's own pixels, as the game lays it. |
| `EIDOS_CLOSEUP=0` | One-screen: N's close-up without its wide background (`sdk/closeup.c`): the game's own picture with black sides, as when the background's file is missing. |
| `EIDOS_CLOSEUP_LOG=1` | One-screen: logs each close-up of N that opens, and whether its wide background was there. |
| `EIDOS_HIDE_SPRITES=1` | Native renderer: the battle's sprites are not drawn (the map and the shadows alone). For comparing what covers a sprite. |
| `EIDOS_ANIM_HOLD=1` | Native and OpenGL renderers: the battle map's texture animations, its bobbing objects and the clouds' drift stand still, so two captures of one scene are equal pixel for pixel. |
| `EIDOS_ANIM_FRAMES=1` | Native and OpenGL renderers: the battle map's animations run by the game's frames and not by the clock, so two runs show them at the same step at the same frame (the clouds still drift by the clock), and a recording that runs slowly shows them at their own speed. |
| `BMAP_DEBUG_BACK=1` | Research: paints the never-drawn side of every one-sided draw magenta. |
| `BMAP_NO_SHELL=1` | Real-map battles leave Nimbasa City's sports floors without their walls and roof (`stadium_shell`, `engine/world/map/repair/stadium.c`). `BMAP_SHELL_LOG=1` lists the building's pictures by name and size. |
| `EIDOS_BMAP_NO_AHEAD=1` | A real-map battle's map is not started when the encounter starts (`ahead_field`, `sdk/battle_view.c`): it is built at the battle's first frame, and the game stands still for it. With `BMAP_PLACE_LOG=1` each battle says which way its map went, and which input changed when a map started ahead was not taken. |
| `EIDOS_BMAP_NO_WARM=1` | An area's remade models are not built ahead when the player comes into it (`warm_field`, `sdk/battle_view.c`). |
| `EIDOS_NO_BESIDE=1` | 64-bit build: no job thread on the host (`host/par.c`). The battle map's work runs on the game's own thread, and nothing is built ahead. |
| `EIDOS_SLOW_LOG=1` | Native renderer: logs each step of a frame's render that took over 2 ms (`slow: ...`): the battle map's upload and its parts, the 3D pass, the submit, the 2D screens. |
| `EIDOS_BD_LOG=1` | Native renderer: every 120th frame, what the battle map's first pass sent (`backdrop log: ...`): the draws sent and left out, the camera, the fog; or why the map is not drawn. A map that cannot be sent to the GPU (no memory) always says so (`eidos: backdrop: ...`). |
| `BMAP_PLANTS_ONE_SIDE=1` | Real-map battles draw Route 1's seasonal plant (`r01_sp_01`, `r01_su_01`, `r01_au_01`, `r01_wi_01`) from its south side only, as the field does (`plants_both_sides`, `engine/world/place/cards.c`). |
| `BMAP_NO_COAST=1` | Real-map battles leave the far coast as the map has it: no sea in the grid cells that hold nothing, no cliffs under far ground whose edge hangs open (`close_coast`, `engine/world/map/repair/coast.c`). |
| `BMAP_NO_SEA_BED=1` | Real-map battles leave the sea's bed open where it ends under a shore. |
| `BMAP_NO_SUNK=1` | Real-map battles leave ground that lies a little under the height people walk at, under a see-through sheet, as the map has it (`raise_sunk_ground`, `engine/world/map/repair/sunk_ground.c`). For comparing. |
| `BMAP_NO_SHORE_LIP=1` | Real-map battles leave a beach's shore strips (the `sea_gake` lip and foam) as the map has them: drawn from the sea's side alone, cut by the camera's clearance like a wall, and with their inland edge a little over the sand (`lower_shore_lips`, `engine/world/map/repair/shore_lip.c`). For comparing. |
| `BMAP_NO_CLIFF_FOOT=1` | Real-map battles add no faces behind the ragged see-through foot of rock walls, so the sky, the sea or a cave's black shows through the foot of each row of rock. Without the switch a face behind each foot shows the ground the wall stands on or, where there is none, the rock going on. A cave wall (`d0gake_001`) ends over a floor that goes on under it, so its faces show the nearest ground under the foot at any depth. The rock pictures stay as the map has them either way. Only the named rock wall pictures get the faces (`gake01a`, `ga_s01a`, `d0gake_001`: `ragged_foot` and `back_cliff_feet`, `engine/world/map/repair/cliff_foot.c`). For comparing. |
| `BMAP_NO_LEDGE_SIDE=1` | Real-map battles leave a low ledge of the map's own ground (0.5 to 4 units over lower ground) without a side where the map has none, so a low camera sees under the higher ground to whatever lies far behind it (Lacunosa Town's grass over its paving). Without the switch each such edge gets a face straight down to the lower ground, in the higher ground's own picture and colours. No side is added where a wall of the map or of a model stands at the edge, or under a floor picture that lies over the ground (`side_open_ledges`, `engine/world/map/repair/ledge.c`). With `BMAP_PLACE_LOG=1` the build prints the faces added and the length closed. For comparing. |
| `BMAP_NO_WATERSKY=1` | Real-map battles leave the picture under a pond as large as the map has it (`spread_water_pictures`, `engine/world/map/repair/water_pictures.c`). For comparing. |
| `BMAP_CAM_YAW=DEG`, `BMAP_FORCE_FACING`, `BMAP_FREE_ANGLE` | Research: turn the battle cameras or fix the placement's facing. |
| `BMAP_NEAR_OFF=1`, `BMAP_NEAR=TILES,TILE,TURN,DIAGONAL,NUDGE`, `BMAP_NEAR_DUMP=FILE` | Research on the placement of wild areas nobody placed (`docs/battle-backdrop.md`, "Wild areas nobody placed"): the search before it (any spot of the area), its reach and four of its costs, and every candidate's measurements written to `FILE` (the player's own spot and facing first). |
| `BMAP_SIGHT_OFF=1` | The placement of a battle nobody placed without its second look (`docs/battle-backdrop.md`, "The second look"). |
| `BMAP_SIGHT_DUMP=TILES[f]`, `BMAP_SIGHT_AT="X Z DEG;..."` | Research on the second look: one `seen` line for every place within that many tiles (`f`: every half tile and 5 degrees) or for the places given, with what each hides and costs. |
| `BMAP_VIEWS_DIR=DIR`, `BMAP_VIEWS_ONE=FILE`, `BMAP_VIEWS_AUTO=1` | With `eidos_spots --check-views FILE`: the pictures it measures, one figure in place of that of all Pokemon, and forced places on the automatic floor. |
| `BMAP_FIX_BACKS=1`, `BMAP_JOIN=...`, `BMAP_JOIN_MODE=...` | Research, not for use: tries that were shelved (`docs/research/battle-real-map-2026-11.md`). |
| `EIDOS_DEBUG_WHERE=1` | Logs the player's zone and position once the field runs, as an `EIDOS_DEBUG_WARP` value: a test can then start from that spot with any save. |
| `EIDOS_FLASH_WATCH=1` | Turns on the flash watch (off by default since #38; made for #5): when one frame of the upper screen's picture differs strongly from the frames on both sides while those agree, the three frames' 2D state goes to `eidos_flash.log` in the saves folder and the first six events' pictures to `eidos_flash_<n>_<a,b,c>.png` beside it. Only three frames in a row count, so fast forward logs nothing. |
| `EIDOS_SCAN_LOG=1` | Logs each word of the ARM9's data the start-up scan rewrites as a code pointer (`sdk/armdata.c`, docs/armdata.md), and each word that equals an overlay function's address outside the overlay pointer tables, which the scan leaves as it is. |
| `EIDOS_G2D_LOG=N` | Every N frames, one line to stderr with the 2D state: the two screens' unsupported-feature flags, the two MASTER_BRIGHT registers, DISPCNT, POWCNT1 and the BG controls (the flash watch's summary). An odd N samples both frames of a screen that alternates every frame (the double 3D display). |
| `EIDOS_FLASH_TEST=N` | Draws garbage tiles over the upper half of the first picture from frame N, to check the flash watch. |
| `EIDOS_OS_TRACE=FILE`, `EIDOS_OS_TRACE_FROM=N` | The game threads' hand-off, one line an event (a switch, the frame's delegate, a thread's end), appended to FILE and closed after each line, so the lines are on the disk whatever happens to the program next. `_FROM` skips the first N events (`sdk/os_thread.c`). |
| `EIDOS_NO_RASTER_KEEP=1` | A 2D background the CPU draws a pixel at a time (extended, bitmap, 256 colours through an extended palette) is drawn again every frame, not kept while everything it reads is the same (`build_raster`, `engine/g2d/hwcompose.c`). For comparing. |
| `EIDOS_RASTER_KEEP_CHECK=1` | Draws a kept background again each time and counts the ones that differ (`eidos: kept rasters ...`). |
| `EIDOS_SOUND_LOG=1` | Switch: a line each time the sound ran out of samples, with the gap's length (`host/switch/nx_audio.c`). |
| `EIDOS_PREPARE_ASK=1` | The title menu's question about the battle models (`Prepare Battle Assets`) is asked although `EIDOS_UI_THEME` names the style. |
| `EIDOS_IO_TIME=1` | The 64-bit program's file operations (opens, reads, seeks): a line for each that took 2 ms or more, with the count and the time of all of them up to then (`host/wasi.c`). |
| `EIDOS_NO_FILE_CACHE=1` | The game's small data files (64 KiB or less) are opened each time, not kept in memory after their first read (`kept_find`, `sdk/fs.c`). For comparing. |
| `EIDOS_NO_FILE_PAGES=1` | The data folder's archives are read straight from the file each time, not through kept pages of 16 KB (`sdk/fs.c`). For comparing. |
| `EIDOS_LANG_PLAIN=1` | The language map is searched row by row, where the port finds a row by its address (`sdk/langmap.c`). For comparing. |
| `EIDOS_SND_BLOCK=0` | The sound mixer works sample by sample, where the port mixes a channel's whole run at once (`sdk/arm7/snd_hw.c`). The samples are the same. |
| `EIDOS_G2D_FAST=0` | The 2D compositor without its shortcuts for rows with one layer, no window or no blend (`engine/g2d/`). The picture is the same. |
| `EIDOS_G2D_WORKERS=N` | Native builds: the number of the compositor's worker threads (default: the cores less one, at most 7; 0: none, the frame loop does it all; `engine/g2d/par.c`). |
| `EIDOS_G3D_FAST=0` | The 3D geometry and textures without their shortcuts (`engine/g3d/`): lists word by word, every texture hashed every frame, the snapshot copied. The picture is the same. |
| `EIDOS_TEX_CHECK=1` | Every texture whose hash was left out because no video memory was written is hashed after all, and a difference is printed (`engine/g3d/hw3d.c`). |
| `EIDOS_GL_SEND_ALL=1` | OpenGL: the 2D pictures and the interface are sent whole each time, where the port sends the rows that changed (`send_picture`, `engine/platform/plat_gl.c`). |
| `EIDOS_UI_LIST=1`, `0` or `check` | The one-screen interface is kept as a list of what it draws, and only the squares of 16 x 16 dots that changed are painted (`engine/ui/kit.c`). On for the Vita, off elsewhere. `check` draws both ways, compares every picture and prints the first dots that differ. |
| `EIDOS_VITA_PLAIN=1` | PS Vita: everything of 2026-12-27 that makes it faster and has a switch is off (`vita_parts`, `engine/boot/vita.c`); a switch's own line in env.txt still counts. The start-up log says which parts are on. |
| `EIDOS_VITA_MEM=0` | PS Vita: memory copies and fills by plain loops, where the port uses the system's, and the DS's video memory written a word at a time (`sdk/mem_fast.c`). For comparing. |
| `EIDOS_SOUND_THREAD=1` or `0` | The game's sound is made by a thread of its own (`engine/boot/beside.c`). On for the Vita (core 2), off elsewhere. |
| `EIDOS_GL_THREAD=1`, `2` or `0` | OpenGL: a picture that is late is drawn and shown by a thread of its own beside the game's next step (`engine/boot/beside.c`). `2`: every picture that can be, late or not. On for the Vita (core 1), off elsewhere, and never in the 64-bit build (nor is the sound's thread). |
| `EIDOS_BESIDE_TEST=none` or `MS` | A test of those two threads: the system gives none (the frame loop does the work), or each piece of their work takes MS milliseconds longer. |
| `EIDOS_NO_READ_AHEAD=1` | The game's data folder is not read ahead in the background when it is set, so a screen's first visit reads its files from the disk (`bw_set_data_root`, `sdk/vfs.c`; the reader is in `host/par.c`). For comparing. |
| `EIDOS_SWITCH_READ=rows`, `=one` | Nintendo Switch: how a picture is read back from the GPU. `gpu` (the default) copies it with a compute shader (host/switch/gl_read.c), `rows` reads one row at a time (the way before 2026-12-03), `one` is a single `glReadPixels`. For comparing on a console. |
| `EIDOS_SWITCH_READ_LOG=1` | Nintendo Switch: the mean time of 300 reads, in the log. |
| `EIDOS_SWITCH_AUDIO=sdl` | Nintendo Switch: the sound through SDL2's queue, not the audio renderer (host/switch/nx_audio.c). For comparing. |
| `EIDOS_VITA_CLOCKS=0` | PS Vita: leaves the system's clocks as the package starts with (333 MHz), where the port asks for 444 MHz and the fastest bus and GPU clocks (`vita_system_setup`, `engine/boot/vita.c`). For a comparison. |
| `EIDOS_VITA_CORES=1` or `2` | PS Vita: the worker pool's size, where the port uses the three cores an application has (`bw_cpu_count`, `sdk/plat_thread.c`). |
| `EIDOS_VITA_PIN=0` | PS Vita: threads are not tied to a core (the system places them). |
| `EIDOS_VITA_COND_POLL=US` | PS Vita: a condition wait polls every US microseconds in place of the system's condition (a test of lost wake-ups). |
| `EIDOS_VITA_HEARTBEAT=1` (or a period in ms) | PS Vita: a thread that does nothing twice a second, or once a period (`vita_heartbeat`), a place for a debugger's break point: Vita3K's GDB stub cannot interrupt a running game, so a break point there is how a sampling profile and a look at a hang are made. |
| `EIDOS_VITA_GPU3D=0` | PS Vita: the CPU rasteriser draws the DS's 3D, and the one-screen layout shows the two DS screens. Without it the GPU draws the 3D (the OpenGL ES 2.0 form of the 3D renderer, `engine/platform/plat_gl3d_es2.h`) and the one-screen layout shows its full-window world (`docs/consoles.md`, "GPU 3D on the Vita"). |
| `EIDOS_VITA_REALMAP=0` | PS Vita: a battle keeps the game's own background (the real map, drawn by the GPU with the programs of `engine/platform/plat_gl3d_bd_es2.h`, is left out). |
| `EIDOS_BMAP_FAIL=1` | A battle's real map is not built, as when a console has no memory for a large zone's map: the battle then keeps the game's own background (`sdk/battle_view.c`, `no_map`). `EIDOS_BMAP_FAIL=grass`: the map is built and its tall grass is not, which gives the map up the same way. |
| `EIDOS_GL_BD_ES2=1` | The OpenGL renderer draws the battle's real map with the Vita's programs (`engine/platform/plat_gl3d_bd_es2.h`, their fragment sources under a GLSL 3.30 prelude) and gives a battle sprite its depth from the vertex, as the Vita does. For a pixel comparison with the renderer's own shader on a desktop GPU. The spot editor's views are not drawn with it. |
| `EIDOS_LIGHT_SHADOWS=0` | The sun's shadows as on the other platforms where the Switch sets the variable (`host/main.c`): the 2048 map, and Soft as the default of `shadows`. |
| `EIDOS_BACKDROP_ROWS=N` | The most rows of the 3D in a battle on the real map (at least 192: a smaller or negative number is 192; 0: the cap of the other scenes, `EIDOS_3D_ROWS`, and a width as odd as that one can give). The Switch sets 480 (`host/main.c`). |
| `EIDOS_BACKDROP_AA=0` | A console with no time for edge anti-aliasing in a battle on the real map: `Display > 3D anti-aliasing` has `Auto` (not there), `Always` and `Never`. The Switch sets it; elsewhere the setting is `On` or `Off`. |
| `EIDOS_GL_WBUF_VERTEX=1` | The OpenGL renderer draws a W-buffer frame (the title, the main menu) with its depth from the vertex, as the Vita always does: polygons clipped to the game's z planes on the CPU, clip z = w - 2c (`wbuf_by_vertex`, `engine/platform/plat_gl3d.c`). For a pixel comparison with the shader's own depth on a desktop GPU. |
| `EIDOS_VITA_G3D_DUMP=FILE:N,M,...` | PS Vita with its GPU 3D on: writes the 3D target itself, read back straight after the GPU's 3D frames N, M, ... (counted from its first), as FILE.N.bmp: what the 3D pass drew, whatever the window shows of it (`vita_dump_target`, `engine/platform/plat_gl3d.c`). In Vita3K the read needs `disable-surface-sync: false`. |
| `EIDOS_UI_FADE_LOG=1` | One-screen interface: while the game's screen is dark, or a picture is held or leaving, logs each frame's scene, the game's darkness (0 to 16), and whether the interface holds its picture or cross-fades (`eidos: ui fade: ...`, `engine/ui/core/frame.c`). A hold that comes and goes every few frames is a stepped fade read as many fades. |
| `EIDOS_UI_WEATHER_LOG=1` | One-screen interface: logs once a second how many weather grains the interface draws over the view, and how solid they are (`engine/ui/field/weather.c`). |
| `EIDOS_UI_KEY_LOG=1` | Logs the input frame at which each press of a UI script's `key` and `mash` steps goes down (`eidos: ui key: ...`), for a recording's overlay. |
| `EIDOS_PC_DEBUG=1` | The one-screen PC boxes log each request to the box program and its answer (`pc: request ...`), each line they show (`pc: say ...`), and where their controls are in canvas pixels (`pc: layout ...`: the party rows, the grid, the box header, the buttons, the box strip) so a script's `cclick` can aim at them in any style. Code: `engine/ui/recipe_pc.c`. |
| `EIDOS_PC_DRAG="frame:x1:y1:x2:y2:frames,..."` | Scripts mouse drags on the PC boxes (window pixels): the button goes down at x1,y1 on `frame`, moves in a line to x2,y2 and goes up `frames` later. A UI script's `cdown`, `cmove` and `cup` do the same through the interface's own pointer. |
| `EIDOS_UI_SKIP=name,name` | One-screen interface: leaves those recipes out, so their screens show as the game's own two screens. For checking what a recipe changes. |
| `EIDOS_UI_ABILITY_FLASH=0` | One-screen interface: an Ability's plate without its flash, sliding in once the game's own is in, as before (`engine/ui/battle/levelup.c`). |
| `EIDOS_CATCH_LOG=1` | One-screen interface, the Pokedex registration after a catch: logs the game's state, step and fade level as they change and each A or B (`eidos: catch: ...`, `engine/ui/menus/catch.c`). A species the save owns starts at state 1: no registration. |
| `EIDOS_MP_UI_LOG=1` | Logs the Play Together screens' steps (`eidos: mp ui: ...`, `engine/platform/settings_ui/input.c`) and when a game mode starts with a new game, is asked for by a mod, and ends (`eidos: mode: ...`, `sdk/mod_menu.c`). |
| `BMAP_CLEAR_LOG=1` | Real-map battles: logs each frame what the camera's clearance goes by: the sprites reported, the nearest one's distance, the camera's place the places kept and each sprite's place and size (`clear: ...`, `sdk/battle_view.c`). |
| `BMAP_SIGHT="ex ey ez x y z half height"` | Research: how much of an upright picture at (x, y, z) of the battle's stage, `half` to each side and `height` tall, the placed map hides from an eye at (ex, ey, ez): 25 lines, by the faces drawn and the camera's clearance (trees taken out for the camera still count as in the way). `7.5 6.63 16.91 4.24 0.4 -9 3 10` is a beaten trainer in the shot after the battle (`bmap_sight_log`, `engine/world/place/research.c`). |
| `EIDOS_BATTLE_SPRITE_LOG=1` | Real-map battles: logs each battle sprite's place and size as the map's pass sees it (`sdk/battle_view.c`). |
| `BMAP_LEAF_LOG=1` | Real-map battles: logs each frame how many hand-made grass leaves the leaf rule puts under a sprite (`engine/world/bmap_leaf.c`). A count that changes while nothing moves but the camera shows leaves changing sides. |
| `RM_SETTLE_LOG=1` | Remade rooms: logs what `settle` moved down, and an `apart` line for each piece it moved away from a piece it stood on (`engine/world/remade/mesh.c`). |
| `EIDOS_AUDIO_WAV=FILE` | With `EIDOS_NO_AUDIO=1`, writes the game's sound to a WAV (16-bit stereo, 32768 Hz). Each frame writes its own share, so the sound lines up with `--screenshot` frames at any speed: frame N starts at N x 560190 / 33513982 s. |
| `EIDOS_AUDIO_WAV_DEVICE=1` | With `EIDOS_AUDIO_WAV`: the file holds what a device would play, fast forward included. A model of the device's queue is filled as the setting Controls > Fast-forward sound fills a real one, and drained by each frame's real time, so the file runs on the wall clock: at a steady speed S, frame N starts at N x 560190 / 33513982 / S s. A hidden test window has no device, so this is how a test hears fast forward. Only for the fixed speeds: max has no frame time of its own, and the model drains it as 1000x, so with Normal sound a wait for a sound at max never ends. |

## Pacing

| Variable | What it does |
|---|---|
| `EIDOS_REFRESH_HZ=RATE` | The pacer acts as if the display ran at RATE Hz. `60` turns VSync on for a test on a display at another rate (the frames then wait for that display's own vblank). |
| `EIDOS_SLEEP_LOG=1`, `EIDOS_SLEEP_PLAIN=1` | The 64-bit Windows program (`host/fiber.c`). The first logs every wait that ended more than 2 ms late (`eidos: wait asked ... took ...`) and, each 2000 waits, a count by the length asked for. The second makes the waits through `Sleep()` again, which ends on the 15.6 ms system tick: the program as it was before 0.2.9, to compare (#71). |
| `EIDOS_SLEEP_NO_HIRES=1` | The 64-bit Windows program as on a system with no high resolution waitable timer (Windows before 10 1803): its waits go through `Sleep()` with the system timer's tick set to 1 ms (`finer_tick`, `host/fiber.c`). |
| `EIDOS_HITCH_MS=N` | A sampler for slow frames (Windows, the 32-bit build). A thread looks at every other thread about once a millisecond; when the game's own threads took N ms or more between two frames, that frame's samples are printed (`eidos: hitch frame ...`, then `eidos: hs THREAD EIP CALLER...`). A link map names the addresses. |
| `EIDOS_NOWAIT=1` | No pacing at all: every frame runs as soon as the last one ends. |

## Two games in one session

`EIDOS_MP_TEST=host:FILE` makes a game host at frame `EIDOS_MP_TEST_AT`
(default 300), write its code to FILE and start when the lobby is ready.
`EIDOS_MP_TEST=join:FILE` makes another game join with that code. See
`docs/multiplayer.md`, section Tests.

A joiner's save comes from the host. To give each player a prepared save,
put these files in the host's `saves/multiplayer` folder before the run:

- `host.sav`: the host's game.
- `host_id.txt`: a fixed 32-digit hexadecimal id.
- `FINGERPRINT.sav`: the joiner's game.

Then put `HOSTID SECRET` in the joiner's `saves/multiplayer/secrets.txt`.
FINGERPRINT is the host's name for that secret (`fingerprint()` in
`sdk/mp.c`). The host's `shared.txt` holds the mods' shared table (a Soul
Link's starter pair) and can be copied with the saves.

A multiplayer game does not fast forward, so a two-game test plays at the
game's own speed. Make a long scene (the opening, the starter) once, save
both games, and start each test from those saves.

## A standalone game and its two versions

| Switch | What it does |
|---|---|
| `EIDOS_WINDOW_HIDDEN=1` | The game's window never shows (a test run). It also keeps the setup window from opening: a run that finds no game data says what is missing and stops, as `--no-window` does. |
| `EIDOS_USER_DIR=<folder>` | The user folder a standalone game uses: `profiles/Black`, `profiles/White` and a plain start's old `saves/` and `mods/` are looked for there, not in the player's own folder. With `EIDOS_HOME` (the game data and `config.txt`) a test touches nothing of the player's. |
| `EIDOS_NO_BUILT_DATA=1` | A development build leaves out the data root compiled into it, as a release build has none: the install's own folders are used. |
| `EIDOS_GAME_SWITCH_AT=<frame>[,<frame>...]` | The other version of the game at those frames (the frame count starts again at each switch). |
| `EIDOS_GAME_SWITCH_LOOP=<frames>:<game>,<game>,...` | After that many frames of a run, the game after this one in the list, round and round: 1 Black, 2 White, 3 Black 2, 4 White 2. Each one's data has to be in the install. |
| `EIDOS_DISCORD_TEST_ENDPOINT=NAME` | The player's status goes to the pipe `NAME` (on Linux and macOS the socket of that name in the runtime folder) and never to Discord, with or without an application id. A name with `discord-ipc` or a slash in it is not taken. Code: `sdk/discord_ipc.c`. |
| `EIDOS_DEBUG_UPDATE=<x.y.z>` | Stands for the update check's answer: the title menu shows that version as out, and nothing is asked. |
| `EIDOS_GAME_ADD_ROM=<file>` | The file the title menu's add-a-version window takes, with no file dialog. |

`--import-old-saves` copies a plain start's old saves into their game's
profile and ends (the launcher's call). The test programs are
`tests/test_profiles.c` (the rules, on made-up folders) and, outside the
repository's tests, whole starts of the game on a test home.

## The mods index

The game's own mod manager (a standalone game's, `docs/distribution.md`)
reads the mods index and installs from it (`sdk/mod_catalog.h`).

| Switch | What it does |
|---|---|
| `EIDOS_MODCAT_TEST=list` | Reads the index at frame `EIDOS_MODCAT_TEST_AT` (default 300), with no screen, and prints the mods that fit this game: one line each, then how long it took and the longest frame meanwhile (`eidos_boot: mod catalog test: ...`). |
| `EIDOS_MODCAT_TEST=get:ID` | The same, then installs the mod ID (`katalogos/nuzlocke`, `owner/name` in lower case), or updates it, and prints the mod menu's rows and how many code mods are loaded. |
| `EIDOS_MODCAT_TEST=remove:ID` | Removes the installed mod ID and prints how many code mods were loaded before and after. |
| `EIDOS_MODCAT_TEST=idle:MS` | Asks for nothing and prints the longest frame of MS milliseconds: the number to compare the others' longest frames with. |
| `EIDOS_MOD_INDEX=URL` | The index to read in place of katalogos's (https only). |
| `EIDOS_MOD_RELEASES=URL` | The server the release files are asked of, in place of `https://github.com`: `URL/OWNER/REPO/releases/download/TAG/FILE`. |
| `EIDOS_TLS_CA=FILE` | One more certificate root (a PEM file), for a test server with a certificate of its own. It also counts for a TLS relay. |
| `EIDOS_NET_LOG=1` | Native builds (32-bit Windows, the Vita): each connection's steps go to stderr (`net: ...`): the network start, the socket, the name lookup, the connect. Shows where a connection stops. |

A test of this part needs a server that answers as GitHub does (the index, a
redirect to each release file) and can answer wrongly on purpose: a package
with another hash, a longer one, a connection that breaks off or goes
silent, a 404, a 503. The tests of `sdk/net_https.c` and of the index's
rules need no network (`test_https`, `test_mod_catalog`).

## The style chooser

The title menu asks for the interface style the first time it is up with no
style chosen (`ui_theme` is not in `settings.ini`).  `EIDOS_UI_THEME` skips
the question.  SELECT on the title menu opens the chooser at any time.

The chooser's preview plays on a save built into the program
(`sdk/preview_save.c`, written by `tools/preview_save.py`): it is unpacked
into memory, given to the backup chip from there, and nothing of the
preview is written to any file.  It is no save slot.  The cards' pictures
are the player's own: the game takes one of its battle screen in each style
while the preview runs and keeps them in
`<save folder>/style-cards/<style>.bmp`; until then a card shows its
style's sign.  A test may name a folder with `EIDOS_DEMO_DIR`: its
`demo.sav` is played in the built-in save's place (held in memory), and its
`kosmos.bmp`, `plasma.bmp`, `harmonia.bmp` (uncompressed 24 or 32 bit) are
card pictures.
The preview (Y) is the real game on that save, started with no title menu
and none of its questions, on four screens in turn (Y): the X menu, the
party, the Bag, a battle's command menu.  SELECT is the next style, START
goes back to the chooser (the game starts again at the title menu, not at
the logos).

## Set by the platform

A phone's, a console's or a front end's start sets these before the game
starts. They can be set by hand to try that behaviour on a desktop.

| Variable | What it does |
|---|---|
| `EIDOS_PHONE=1` | Offers the on-screen controller (`engine/ui/touchpad.c`). The Android and iOS hosts set it. |
| `EIDOS_TOUCH_DEVICE=1` | The device is a touch screen: no pointer hover (`engine/boot/vita.c` sets it). |
| `EIDOS_CONSOLE=<name>` | The first-run screen names the console and the folder for the ROM in place of a file dialog (`install/picker.c`). |
| `EIDOS_SETUP_KEYS="Right,pick:FILE,Return"` | The first-run setup window opens in a hidden run too and gets these keys, one every second and a half (`Return`, `Escape`, `Tab`, `Left`, `Right`, `O`); `pick:FILE` is what its file dialog answers from then on, `file:FILE` a file dragged onto it. The run needs a `--data-root` without playable data. `EIDOS_SETUP_SHOTS=FILE` beside it writes each of its screens to `FILE-<screen>.bmp`. Code: `engine/platform/wizard.c`. |
| `EIDOS_ROM_FOLDER=<dir>` | The folder searched for a `.nds` file when the other version's ROM is wanted (`engine/boot/profile.c`). |
| `EIDOS_EDGE_MARGIN=<percent>` | Keeps the interface that many percent of the width off each side, for a phone whose screen curves (`engine/platform/platform.c`). The Android host sets it. |
| `EIDOS_PUBLIC_DIR=<dir>` | Android: the public folder for screenshots and exported saves (`host/main.c`). |
| `EIDOS_MOBILE_CONSOLE=1` | Phones: the log stays on the console's output instead of going to `stderr.txt` (`host/main.c`). |
| `EIDOS_EMBED=<name>` | Windows: the game draws into another program's window through the named shared memory, with its keys and mouse (`engine/platform/plat_embed.c`). The spot editor's Preview uses it. |
| `BW_SAVE_DIR`, `EIDOS_MODS_DIR`, `EIDOS_SETTINGS`, `BW_MOD_ROOT`, `BW_DATA_ROOT` | The saves folder, the mods folder, the settings file, extra mod folders and the game data. `--profile-dir` and `--data-root` set them (`engine/boot/launcher.c`). |
| `EIDOS_OLD_PROFILE=<dir>` | A phone's or a console's one profile folder of older versions, copied into the game's profile once (`engine/boot/profile.c`). |
| `EIDOS_AP_HOST=<host>` | The Archipelago server a numeric room code joins (default `archipelago.gg`; `engine/platform/settings_ui/session.c`). |

## More test runs

| Variable | What it does |
|---|---|
| `EIDOS_BATTLE_ONLY=1` | With `EIDOS_DEBUG_BATTLE`, runs the battle alone and ends when it ends (`engine/ui/core/debug_battle.c`). |
| `EIDOS_DEBUG_FLAGS="hex,hex"` | Sets those event flags at start (`0x961` and `0x962` give the field menu its POKEMON and POKEDEX buttons; `engine/ui/core/debug_game.c`). |
| `EIDOS_HELD_TEST=<file>` | While a multiplayer game is held no test script runs: lines added to this file are the keys then (`T`, `F9`, `START`; `engine/access/test/held_test.c`). |
| `EIDOS_DEBUG_ERROR=net` or `halt` | The error screen of a connection that broke, or the one the game stops on for good (`engine/ui/core/debug_game.c`; `sdk/busy_wait.c`). |
| `EIDOS_DEBUG_CGEAR=1` | Gives the save the C-Gear and puts it on the lower screen of the next field. |
| `EIDOS_DEBUG_SEEK=1` | Lists the field's moving objects (id, code, place) once a zone, 200 frames after it is entered. |
| `EIDOS_DEBUG_PICK="Battle,Confirm"` | Picks the next named entry when a list holding it opens, as a click would (`engine/ui/choice_list.c`). |
| `EIDOS_DEBUG_MYSTERY_CARDS=<files>` | Adds those Wonder Cards to the save as if received (`engine/ui/recipe_mystery.c`). |
| `EIDOS_DEBUG_AVATAR_CODE=N` | Multiplayer: other players' avatars use that object code (`sdk/mp.c`). |
| `EIDOS_UI_FIELD_CGEAR=<frame>` | Clicks the C-GEAR button at that frame (`engine/ui/field/field.c`). |
| `EIDOS_UI_FIELD_RIGHT=<frame>` | A right click on the field at that frame. |
| `EIDOS_UI_FORCE_WORLD=1` | The one-screen view shows the world whatever the screen (`engine/ui/core/frame.c`). |
| `EIDOS_UI_PAGES=0` | One-screen interface: Kosmos, Harmonia and Plasma keep the plain arrangement on the pages they draw whole, for before-and-after pictures (`engine/ui/theme_pages.c`). |
| `EIDOS_UI_BARE=1` | Mock-ups: the world alone, with no interface and none of the game's 2D, to draw designs over. |
| `EIDOS_UI_PLAIN_FIELD=1` | Before-and-after pictures: the game's own windows, lists, banners and lower cards stay on the field. |
| `EIDOS_DS_SCREENS=1` | Both DS screens are made every frame, also where the layout shows one (`engine/boot/capture.c`). |
| `EIDOS_DEBUG_CRASH=N:trap\|fault\|panic\|hang` | At frame N the game stops on purpose: `trap` an illegal instruction, `fault` a store through a wild pointer (past the module's memory in the 64-bit program), `panic` through `bw_panic`, `hang` a loop with no end for `--watchdog` (native builds only: the 64-bit program has no watchdog) (`engine/boot/frame.c`). For the crash report's test: the report goes to stderr and to `crashes/` beside the profile's settings.ini (`sdk/crash_log.h`). |
| `EIDOS_KEEP_GOING=1` | A fault the port can survive is logged and the game goes on, instead of stopping (`sdk/panic.c`). |
| `EIDOS_FAST_FORWARD=2\|3\|4\|max` | The fast forward speed for tests, held from the start (`engine/platform/platform.c`). Never for a run that measures or checks the part under test. |
| `EIDOS_TEST_FAST=FROM-TO` | Fast forward's control is held from the game's step FROM to step TO: what comes after it is under test (`engine/platform/platform.c`). |
| `EIDOS_TEST_CLICK_LATE=N` | A scripted finger's events come N pumps later, so between two steps of the game too (`engine/platform/platform.c`). |
| `EIDOS_FAST_UNTIL_BATTLE=1\|start` | Fast forward until a battle's transition (`start`: until its first frame), then the game's own speed. The sound is sped up with the game whatever `Settings > Controls > Fast-forward sound` says, so waits for a sound do not slow the jump. |
| `EIDOS_SPOTS_SIZE=WxH` | The spot editor's window size (`tools/spot-editor/eidos_spots.c`). |

## More logs

| Variable | What it logs |
|---|---|
| `EIDOS_UI_TRACE=1` | Which recipe runs each frame (`engine/ui/core/frame.c`). |
| `EIDOS_UI_TIME=1` | The interface's mean and worst time a frame, every 300 frames, by screen (`engine/boot/render.c`). |
| `EIDOS_UI_DEBUG=1`, `EIDOS_UI_BATTLE_DEBUG=1`, `EIDOS_TITLE_DEBUG=1` | The menus', the battle's and the title menu's states (`engine/ui/menus/`, `engine/ui/battle/scene.c`, `engine/ui/title/menu.c`). |
| `EIDOS_UI_FIELD_LOG=1`, `EIDOS_UI_FIELD_DEBUG=1`, `EIDOS_UI_EVENT_LOG=1` | The field screen's state, its registers each frame, and when a field event starts and ends (`engine/ui/field/field.c`). |
| `EIDOS_UI_DARK_LOG=1` | How dark the game's screen is and why (`engine/ui/core/motion.c`). |
| `EIDOS_UI_SOUND_LOG=1` | Each sound the interface plays (`engine/ui/core/script.c`). |
| `EIDOS_UI_TRY_LOG=1` | How long the style chooser's preview ran (`engine/ui/core/preview.c`). |
| `EIDOS_UI_MYSTERY_LOG=1\|2`, `EIDOS_UI_ENTREE_LOG=1`, `EIDOS_UI_SURVEY_LOG=1`, `EIDOS_STARTER_LOG=1` | Mystery Gift (every 20 frames, `2` every frame), Entralink, the survey and the starter choice. |
| `EIDOS_INTRO_LOG=1` | The multiplayer intro's steps (`sdk/mp_trainer.c`). |
| `EIDOS_AVATAR_LOG=1` | The avatar's pictures that could not be read (`engine/avatar/avatar.c`). |
| `EIDOS_BATTLE_VIEW_LOG=1` | The real-map battle's steps: map, camera, sprites (`sdk/battle_view.c`). |
| `EIDOS_SHEET_LOG=1` | Battle sheets of more than one page: each load, and each page as it is copied to the texture memory (`sdk/mcss_pages.c`). |
| `EIDOS_LINK_RATE_LOG=1`, `EIDOS_WM_LOG=1` | The wireless link's rate, and the DS wireless library's calls (`sdk/link.c`, `sdk/arm7/wm.c`). |
| `EIDOS_LANG_LOG=1` | Each data word that points at the cartridge language's own data (`sdk/armdata.c`). |
| `EIDOS_LANG_AUDIT=<dir>` | Compares every overlay's language data with the files in that folder (`sdk/langmap.c`). |
| `EIDOS_RENDERER_REPORT=1` | Which presenter and video driver came up (`engine/platform/platform.c`), and at the end how many pictures and turns of the sound the threads of `engine/boot/beside.c` did. |
| `EIDOS_DEBUG_CAP=1` | OpenGL errors round the display capture, for 40 frames (`engine/platform/plat_gl.c`). |
| `EIDOS_IO_DUMP=1`, `EIDOS_PEEK=addr:words` | The DS registers, and DS memory beside them, with each screenshot (`engine/boot/shots.c`). |
| `EIDOS_DEBUG_IO=1`, `EIDOS_WASI_TRACE=1` | 64-bit builds: the module's file reads, and each file it fails to open (`host/wasi.c`). |

## Speed and faults

| Variable | What it does |
|---|---|
| `EIDOS_FPS=1` | 64-bit builds: every 120 frames the frame rate, and how much of a frame went to the game and to the swap (`host/sdl.c`). |
| `EIDOS_SAMPLE=<file>` | Windows: samples the game thread's stack into the file while the game runs (`sdk/plat_crash.c`). |
| `EIDOS_SAMPLE_EVERY=N`, `EIDOS_SAMPLE_FROM=<frame>` | The frame profiler's lists every N frames, from that frame on (`engine/frame/prof.c`). |
| `EIDOS_HOST_STALL=<ms>` | Windows, 64-bit: logs the main thread's stack when it stalls that long (`host/main.c`). |
| `EIDOS_PAR_WORKERS=N` | 64-bit builds: the number of worker threads (default: the cores less one; `host/par.c`). |

## Drawing

| Variable | What it does |
|---|---|
| `EIDOS_GL_ES=1` | The OpenGL renderer acts as on OpenGL ES (`engine/platform/plat_gl3d.c`). |
| `EIDOS_GPU_DEBUG=1` | The SDL GPU device with its debug layer (`engine/platform/plat_sdlgpu.c`). |
| `EIDOS_GPU_NO2D=1`, `EIDOS_GPU_NO3D=1` | The SDL GPU renderer leaves the 2D, or the 3D, to the CPU. |
| `EIDOS_G3D_DUMP=1` | Keeps a snapshot of the 3D hardware's state for tests (`engine/boot/run.c`). |
| `EIDOS_G3D_POLYS=lo-hi`, `EIDOS_G3D_SKIP=lo-hi` | The 3D engine draws only, or leaves out, those polygons of the frame (`engine/g3d/hw3d.c`). |
| `EIDOS_G3D_BADMTX=1` | Logs matrices that are not invertible. |

## The battle map: research

All off unless set. Most print with `BMAP_PLACE_LOG`'s other lines.

| Variable | What it does |
|---|---|
| `EIDOS_BMAP_NO_WAIT=1` | The battle's first frame does not wait for its map (`sdk/battle_view.c`). |
| `EIDOS_BATTLE_SPOTS=<file>` | The spot table read in place of the user's own (`engine/world/bmap_spots.c`). |
| `EIDOS_DEBUG_ROW=<id>`, `EIDOS_DEBUG_VIEW=N` | The spot editor's Preview: that row of the spot table, and that view of it. |
| `EIDOS_DEBUG_BMAP_NOGIMMICK=1` | Leaves the gym devices out (`engine/world/bmap_gimmick.c`). |
| `EIDOS_FORCE_CLOUDS=1` | Clouds in every zone, inside ones too (`engine/world/map/scene.c`). |
| `EIDOS_REMADE_STORE=<dir>`, `EIDOS_NO_REMADE_STORE=1` | Another folder for the stored remade models, or none: each is made again in each run (`engine/world/map/store.c`). |
| `BMAP_STORE_LOG=1` | Each stored model read, with its hash. |
| `BMAP_REMADE_IN=1` | Writes what each remade model's builder is given, for `tools/rmrun.c` (`engine/world/map/make.c`). |
| `BMAP_BUILD_TIME=1` | Where the map's build time went (`engine/world/map/scene.c`). |
| `BMAP_ALL_CELLS=1` | Builds every cell of an outside map, not only those joined to the player's. |
| `BMAP_DARK=r0:r1:least` | Battles in a dark cave where Flash was not used: the light round the Pokemon ends between r0 and r1 (battle units), and `least` of it is left beyond (6:15:0.03). 13:0:1: no darkness (`battle_dark`, `sdk/battle_view.c`). |
| `BMAP_DROP=<n>` | Furniture is lowered onto the room's floor up to n units, in place of 6 (`engine/world/map/chunk.c`). |
| `BMAP_MAT_LOG=1` | Each material's name, texture and palette (`engine/world/map/mesh.c`). |
| `BMAP_NAME_LOG=1`, `BMAP_NO_WATER_LAY=1` | The floor pictures laid on the ground (`engine/world/place/decals.c`), the pictures that change (`map/pattern.c`) and the rocks with foam round them (`place/rock_foam.c`), and leaves pictures over water where the map has them. |
| `BMAP_ENC_LOG=1` | Level pictures on tiles where wild Pokemon appear (`engine/world/place/place.c`). |
| `BMAP_TREE_LOG=1`, `BMAP_DEBUG_TREES=1` | The objects and trees found, and the trees painted in colours (`engine/world/place/trees.c`). |
| `BMAP_TUFT_LOG=1` | The tall grass tufts placed (`engine/world/place/grass.c`). |
| `BMAP_DEBUG_IDS=1` | Paints each draw in its own colour (`engine/world/place/research.c`). |
| `BMAP_TOPVIEW=<file>`, `BMAP_FOOT_LOG=1` | The scene seen from above for `tools/topview.py`, and objects in a Pokemon's footprint during the search. |
| `RM_DEBUG=1`, `RM_MESH_TIME=1` | Remade models: the chair builder's steps, and the time each mesh part took. |
| `BCAM_TRACE=1` | The battle camera simulation's steps (`engine/world/bcam_sim.c`). `BCAM_ALIGN`, `BCAM_DUMP` and `BCAM_WEIGHT` are options of `demo/bcam_check.c`. |

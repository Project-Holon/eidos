# Scenes on a wide screen

The game's scenes add, move and remove characters just outside the DS
screen. The one-screen layout shows more of the world to the sides, so a
character that the DS never shows popping in, standing still or vanishing
does so in view (issue #66). Single commands of the game's scripts are
changed for that layout. With two screens nothing changes.

## The parts

| Part | What it does |
| --- | --- |
| `tools/scene_walks.py gen` | Plays every script of the game's data from every tile that starts it, and lists what each character does and which screens show it (`scenes.tsv`, made from the player's data, never committed). |
| `tools/scene-editor/` | The scene editor (`eidos_scenes`): the scenes on their own maps, six screen shapes side by side, and what to do differently. It keeps the choices in a file of its own (`--walks`). |
| the editor's `export` | Writes what the game has to do, one line a command (which walk a removal goes on from, at what pace, along which tiles). |
| `tools/scene_walks.py table` | Turns those lines into `engine/world/scene_walks.tsv` and `scene_walks_tsv.inc`, which are built in. |
| `sdk/scene_walks.c` | Does the changes while the scripts run. |

`sdk/scene_walks.c` is called from three places: the script machine's
dispatch (`stubs/reimpl_vm_control.c`, before each field command), the load
of a script file (`stubs/ov/patch_ov010_script_sys.c`) and the field's step
(`stubs/ov/patch_ov021_fieldmap.c`).

## A line of the table

A line names the script file, the place of the command in it (the byte its
command number begins at), the character and the tile it stands on. The
file's length and CRC are in an `F` line: a script file that a mod replaced
is left alone. `M` lines say what each movement command moves by.

| Kind | Command | What happens |
| --- | --- | --- |
| `w` | StartMmdlAnime | Another way: the list's steps are replaced. Its waits, marks and turns stay. |
| `g` | StartMmdlAnime | After its last step the character walks on at the same pace: off screen (`l`), into a door (`d`), to where another one appears (`j`), to where a command moves it (`J`). The script's own wait ends when it would have. |
| `d` | DeleteMmdl | The same for a character with no walk before its removal. |
| `p` | DeleteMmdl, AddMmdl | One character removed and another added are one walk. |
| `t` | DeleteMmdl | One removed and one that stands there already are one walk. The one that stands there is not seen until then. |
| `e` | AddMmdl | An arrival walks in from the last tile the screen does not show. |
| `h` | AddMmdl | An arrival is there from when the scene can start. |
| `f` | AddMmdl | An arrival is not seen before its recorded flight begins. |
| `i` | InitMmdlGridPosition | A move into view is a walk in. |
| `j` | InitMmdlGridPosition | A move is walked. |
| `s` | | A character stands on another tile while the scene can start. |

A walk off screen ends two tiles after the screen stops showing the
character, through the camera of that moment and the layout's view scale. A
character that the script has removed and that still walks is not written
into a save, and is removed at once when the field closes or the zone
changes. One that is there already cannot be talked to before its scene and
is not written into a save: it is added again when the save is loaded.

## Tests

`EIDOS_SCENE_TRACE=1` logs each changed command. `EIDOS_SCENE_WALKS=FILE`
reads the table from a file. `EIDOS_SCENE_NO_BATTLE=1` skips a scene's
trainer battle, won. `EIDOS_DEBUG_WARP` and `EIDOS_DEBUG_SCRIPT`
([test-switches.md](test-switches.md)) start a scene on its map.

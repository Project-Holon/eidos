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
| `tools/scene_walks.py check` | Checks that the ways of the table are free. |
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
| `a` | StartMmdlAnime | An arrival comes in with its own first walk, from outside the screen's view. It names the command that adds it; until its walk it waits out of view. |
| `e` | AddMmdl | An arrival walks in from the last tile the screen does not show, as it is added. |
| `f` | AddMmdl | An arrival is not seen before its recorded flight begins. |
| `i` | InitMmdlGridPosition | A move into view is a walk in. |
| `j` | InitMmdlGridPosition | A move is walked. |
| `s` | | A character stands on another tile while the scene can start. |

A walk off screen ends two tiles after the screen stops showing the
character, through the camera of that moment and the layout's view scale. A
character that the script has removed and that still walks is not written
into a save, and is removed at once when the field closes or the zone
changes.

## Who a scene adds

The game adds people just outside the DS screen and walks them in when their
part comes. So the player sees them for the first time as they walk. On a
wider screen:

- Nobody whom a scene adds is on the map before the scene starts. The player
  can walk up to any such place first, and would find people who cannot be
  talked to and who block the way (Route 3's west road, up to 0.3.0).
- Nobody stands in view and waits for a later part of the scene. In the
  editor that is "Come in with its first walk" (`a`). The person waits out of
  view at the far end of its way. When the script walks it, the view of that
  moment decides where it starts: the last tile that is not shown and one
  more. It comes at the pace of its own walk and goes on into it, and ends
  where the game's walk ends.
- The script waits for the walk, so the scene goes on as much later as the
  way in is longer. Frames that the walk only waits for before its first step
  are used up first.
- People who come in at the same moment all start as much further out as the
  one with the farthest to come. They keep their distances and their order.

An old choice "already there" is read as "Come in with its first walk", or as
"Walk in as it appears" for one with no walk of its own.

## Tests

`EIDOS_SCENE_TRACE=1` logs each changed command. `EIDOS_SCENE_WALKS=FILE`
reads the table from a file. `EIDOS_SCENE_NO_BATTLE=1` skips a scene's
trainer battle, won. `EIDOS_DEBUG_WARP` and `EIDOS_DEBUG_SCRIPT`
([test-switches.md](test-switches.md)) start a scene on its map.

`tools/scene_walks.py check` follows every way of the table through its
scene. No tile of a way may be the tile of somebody or something that is
there at that moment, blocked, or water. It names the line and the tile.
It does not compare two people who walk at the same time. `--table FILE`
checks another table.

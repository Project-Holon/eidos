# The move preview for kenon (`--preview-serve`)

Status: every command here works (0.3.2).

eidos runs the game's own battle for kenon's move animation editor, without a
window of its own. kenon sends commands and shows the pictures.

## Starting

    eidos --preview-serve NAME --game black|white|black2|white2 --profile-dir DIR [--mod PATH]... [--preview-size WxH] [--preview-sound]

- `NAME`: letters, digits and `-`, 1 to 30, made by kenon for each start. eidos
  creates the shared memory with it: `Local\eidos-NAME` on Windows,
  `/eidos-NAME` (`shm_open`) on Linux and macOS.
- `--preview-size`: 960x540 when it is not given. At most 1920x1080.
- `--preview-sound`: plays sound. Without it no sound device is opened.
- `--profile-dir`: the game's files and the look of the interface are taken from it.
- `--mod`: a mod's folder, in the order given. Only these mods are on, whatever
  the profile's list says. Without one: no mod.

It opens in the battle: no title, save, field, transition, send-out or text. No
save is needed, and the profile is never written: saves, settings and lists of
the run are in a folder of its own. It ends at `quit`, or when its
stdin closes.

## Pictures

All numbers are little endian. The memory is 64 bytes of header, then three
buffers of 1920 * 1080 * 4 bytes, whatever the size in use.

| Offset | Type | |
|---|---|---|
| 0 | u32 | `0x50444945` ("EIDP") |
| 4 | u32 | version, 1 |
| 8 | u32, u32 | width and height of the newest picture |
| 16 | u32 | bytes a row: width * 4 |
| 20 | u32 | the newest buffer, 0 to 2 |
| 24 | u64 | the number of the newest picture, 0 before the first |
| 32 | u32 | offset of buffer 0 |
| 36 | u32 | bytes from one buffer to the next |
| 40 | u32[3] | for each buffer a counter, odd while it is written |
| 52 | u32 | the animation's frame in the newest picture, `0xFFFFFFFF` when nothing plays |

Pixels are R, G, B, A, a byte each, the top row first, A always 255. eidos never
writes into the newest buffer. To read: take `newest` and its counter, copy the
buffer, take the counter again. The copy is good when both are the same and even.

While something loads, no new picture comes, so the last one stays.

## Commands

One JSON object a line on stdin. `id` is any number, and comes back in the answer:
`{"id":1,"ok":true}` or `{"id":1,"ok":false,"error":"..."}`.

The answer comes when the command has taken effect: the first picture with it is in
the memory. A command that fails changes nothing, so the last animation stays.

| Command | |
|---|---|
| `{"do":"play","move":33}` | plays a move's animation. `"variant"`: 0 on, `"from"`: 0 your side, 1 the foe's |
| `{"do":"play","script":"<base64>"}` | plays this effect script: the bytes of a member of `a/0/6/6`, in base64. `"move"`, `"variant"` and `"from"` as above. Nothing is written to the mod |
| `{"do":"pause"}`, `{"do":"resume"}` | |
| `{"do":"step","n":1}` | while paused: n frames on |
| `{"do":"seek","frame":120}` | the animation at that frame, paused |
| `{"do":"loop","on":true,"from":0,"to":180}` | plays the range again and again. Without `from` and `to`: the whole |
| `{"do":"speed","value":0.5}` | 0.25 to 1 |
| `{"do":"scene",...}` | any of `zone`, `x`, `z`, `facing`, `season` 0 to 3, `hour` 0 to 23, `weather`, `terrain`, `view` `"map"` or `"original"`, `background`, `scroll_x`, `scroll_y`. What is left out stays. A `zone` alone: the place where its battles begin |
| `{"do":"pokemon","side":0,"place":0,...}` | any of `species`, `form`, `shiny`, `gender`, `substitute`, `hp` (0 to 1) |
| `{"do":"format","value":"single"}` | or `"double"` |
| `{"do":"camera","yaw":0,"pitch":0,"distance":1,"fov":0,"target":[0,0,0]}` | turns the battle's own camera, see below. What is left out stays. `{"do":"camera","reset":true}`: the battle's own |
| `{"do":"show",...}` | any of `plates`, `messages`, `shadows`, `anchors`, each true or false |
| `{"do":"size","width":960,"height":540}` | at any time |
| `{"do":"reload","files":["a/0/2/9/12.bin"]}` | files of a mod changed on disk, see below |
| `{"do":"stop"}` | the view at rest, nothing plays |
| `{"do":"quit"}` | |

The scene's values:

- `view`: `"map"` is eidos's battle on the real map, `"original"` the game's own battle background for that zone.
- `weather`: 0 none, 1 sun, 2 rain, 3 hail, 4 sandstorm.
- `terrain`: `"none"`, `"misty"`, `"grassy"`, `"electric"`, `"psychic"`, or 0 to 4 in that order. Only its `background`
  shows, the one the mods' line of the terrain's move gives it (`docs/battle-handlers.md`). Without one nothing changes.
- `background`: a picture of its own instead, by the first of its three files in `a/0/9/5`. -1: the terrain's again.
  `scroll_x` and `scroll_y`: its movement, -120 to 120 pixels a second to the left and up.

The camera's values. They come on top of the battle's own camera, so the moves of a script's camera still show.

- `yaw`: -360 to 360 degrees round the point looked at. `pitch`: -90 to 90 degrees up.
- `distance`: 0.1 to 10 times the battle's own.
- `fov`: the angle of view from bottom to top, 5 to 120 degrees. 0: the battle's own, 26.
- `target`: how far the point looked at moves, in battle units, -100 to 100.

What `show` turns on and off. At the start only `shadows` is on.

- `plates`: names, levels and HP, in the theme of the profile.
- `messages`: "Pikachu used Flamethrower!" while a move plays, by the `move` of `play`.
- `shadows`: those of the Pokemon and of the map.
- `anchors`: a cross where the scripts have each Pokemon's place, blue for your side, red for the foe's.

`reload` takes files of the archives (`a/...`), up to 64 archives at once: new, changed or deleted ones. The view stands
again afterwards and nothing plays. Everything else of a mod (`eidos/tables`, rules, code) is read at the start only, and
`reload` answers so.

## Events

One JSON object a line on stdout. Nothing else is written there, the log goes to
stderr.

| Event | |
|---|---|
| `{"event":"ready","version":1,"commands":["play",...]}` | the first picture is there: both Pokemon stand. Only the commands it lists work |
| `{"event":"frame","n":12,"at":84}` | the animation's frame, and the offset of the script command that runs |
| `{"event":"command","at":84,"frame":12,"end":30}` | one script command is over: when it ran, and until when it waited |
| `{"event":"sound","id":1801,"frame":12}` | |
| `{"event":"ended","frames":180}` | |
| `{"event":"error","text":"...","at":84}` | the script could not go on |

`at` counts bytes in the script that was sent, as the offsets of the effect scripts
do. kenon compiles the text itself, so it knows the line of each byte, and a line
that does not compile never reaches eidos.

## Times

The targets, from the user's wish that it must not feel slow. None is measured
yet.

| | Target |
|---|---|
| first picture after the start | 2 s |
| another move, or an edited script | 100 ms |
| another Pokemon | 300 ms |
| another place, season or time | 1 s |
| a seek in an animation of 5 seconds | 300 ms |

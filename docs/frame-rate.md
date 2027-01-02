# The field at any frame rate

The DS shows 59.83 pictures a second, and the field works out one step of
everything in every second one. With a frame rate set, the field shows a new
picture for each one of the display, at 60, 97, 120, 144, 165, 240 or any
other number, and the player answers a direction key at the next picture. The
speeds and the times stay the game's: a step takes the time it took.

Without a frame rate the game runs in its own order, and nothing here does
anything. The setting is `Settings > Display > Frame rate`: Display,
the rate of the screen and the default, or Original. `EIDOS_FRAME_RATE=N` sets one for a test
([test-switches.md](test-switches.md)).

Code: `sdk/field_time.c`, `engine/boot/refresh.c`,
`stubs/ov/patch_ov021_fieldmap_update.c`, `stubs/ov/patch_ov021_fieldmap_draw.c`,
`stubs/ov/patch_ov010_fldmmdl.c`, `stubs/ov/patch_ov021_field_camera.c`.

## The rule: what counts, what moves

**What counts stays on the game's tick.** A timer, a script's wait, a random
draw, an event, the clock, a counter of steps, the picture of a walk, a
swapped texture: 59.83 ticks a second, or one in every second tick, as on the
DS. The frame rate never changes how often such code runs, so nothing has to
be converted and nothing is rounded.

**What moves is spread over the time of its step.** The game works out where a
thing is after its next step. The pictures between two updates show the part
of the step that is done at their moment. Both ends are the game's: there is
no guess, and nothing is corrected later.

**The player starts at the next picture.** From rest, a direction key starts
the player's part of the field's next update at once, at most two ticks early.
That update then does the rest and leaves the part out. The number of updates,
their order, and what each one leaves behind are the original's.

There is one mechanism for all of it, in `sdk/field_time.c`. A door, a boat or
an effect has no smoothing of its own.

**What goes with a person goes with its picture.** The Pokémon surfed on, its
wake, the rings in the water and the marks over a head are worked out from a
person's place. Their distance to the person is what is spread, so they stand
exactly where the person is shown, on the player's clock too.

## New code: which side is it on?

| Your code | What to do |
| --- | --- |
| counts frames, waits, draws a random number, starts an event | nothing: it runs on the tick at every frame rate |
| moves a person with the game's movement commands | nothing: people are spread |
| sets a person's place with `FLDMMDL_InitPosition` | nothing: the person is there at once, as before |
| moves the camera with the field camera's functions | nothing: the camera is spread; `FIELD_CAMERA_ReloadSetting` is a cut |
| makes an effect that goes with a person (a mark over the head, a thing ridden) | add its functions to `RIDERS` in `sdk/field_time.c`: it is then shown where the person is shown |
| moves a model's animation on with `G3D_SYSTEM_IncObjectAnimeFrame` or `LoopObjectAnimeFrame` | nothing: the step of the animation is spread. A frame that is set stays set |
| draws in the field's 3D pass | draw from the game's values and change nothing: the pass runs once for each picture |
| moves something else of its own in steps, in the field's update | call `eidos_field_moved_by(&value, step)` after each step that is a move, and not after one that puts the thing somewhere else (`stubs/ov/patch_ov058_lane_trains.c`); do not smooth it yourself |

Drawing code must not count or move anything. It can run once in two ticks or
eight times. These places of the game's field drawing do both:

- the particles (`FLD_PARTICLE_Main`) are split: drawn for each picture, moved
  once in two ticks;
- a hidden trainer's cover (`FLDEFF_HIDE_Draw`) and the electric rocks' spark
  (`FLDEFF_D06DENKI_SparkDraw`) count only when `eidos_field_draw_counts()`
  says so: in the first draw of an update;
- the flag that lets a water ring's animation go on is cleared by a draw. Each
  update has at least one, whatever the frame rate.

The port's own drawing does the same: the fade of the shadows with the weather
and at the change from sun to moon (`sdk/field_sun.c`) takes its step only
when `eidos_field_draw_counts()` says so. What the port adds to a finished
picture (`sdk/field_clouds.c`) is asked for once a picture, while the game's
camera is that picture's.

A mod that counts frames in its frame handler counts the same number in the
same time at every frame rate. The player's place is the true one: when a step
began early, a frame handler sees the player in his new place up to two ticks
sooner than at the original rate, and the step's event comes with the step.

## Battles

A battle updates in every tick and draws once after it. With a frame rate set
the draw moves between this tick and the next, once for each picture, and the
same list of steps is shown on its way:

- the camera's moves and shakes (`stubs/ov/patch_ov094_btlv_camera_step.c`);
- the Pokémon and trainers: the way, size and turn an effect gives them, a
  shake, a bounce, the turn of a rotation battle
  (`stubs/ov/patch_ov094_btlv_mcss_moves.c`);
- the animations of the ground and the platforms, like any model's.

Many of these steps have a wait after them: a camera that moves in every third
tick. `eidos_moved_over(&value, step, ticks)` says for how many ticks a step
stands, and it is spread over all of them.

A camera or a place that an effect script sets is there at once. The scripts,
their waits, the random draws, the tints, the pictures of a Pokémon's movement
and all sprites stay on the tick.

## A key in a menu or a battle

A menu and a battle read the keys in every tick, so a key waits for the next
tick, on average half of one. With a frame rate set, a key, a click or a touch
that comes between two ticks brings the next tick on: it runs at that refresh,
and the tick after it comes when it was due all along
(`engine/boot/refresh.c`, `key_brings`). The game runs the same ticks with the
same keys, one of them up to a tick sooner. So every count, wait and random
draw is the original's, in every menu, and no menu has code for it.

- What is on its way in a battle goes on from where it is shown, at the same
  speed.
- It never happens twice before the time a tick was due, so holding or
  hammering a key does not make the game faster.
- It never happens in a multiplayer game, whose ticks the others see.
- In the field the player has its own clock (above).
- A button pressed and let go between two ticks stays held up to the pump of the
  tick that reads it (`eidos_platform_pump_between`), as it does at the original
  rate, however many pictures lie between.

## How the pictures are placed

At a frame rate that is a whole multiple of the tick (57 to 63 for each 60, as
the frame pacer counts), the pictures divide each tick evenly, and each shows
what is done when it goes: the first one after an update already moves and the
last one shows the end of the step, which is the picture of the original.

At any other rate, picture `n` is due at `n / rate` seconds and shows its own
moment. Its end would now and then lie in a step the game has not worked out
yet.

**One rate for a whole tick.** The setting can change and the window can move
to another display in play. The rate is taken once in a tick, when the tick is
done and owes no picture (`boot_refresh_take`, `engine/boot/refresh.c`); a
change counts from the next tick on.

## The player's clock

While the player walks, its updates keep the distance to the field's that the
first one had, and each step lasts two ticks. At rest, or when an event starts,
the player is on the field's clock again. The part that runs early is, in the
game's own order: the check for an event, the change of zone, the control
(keys, collision, the start of a step), the player's place in the save's work
and the player's movement.

The camera is not part of it, because rails and camera areas write to it later
in the update. The early part runs the update's camera calls once to see where
the camera will be, spreads that, and puts every record back. The update then
works the camera out in its own place, as always. If something else in the
update has moved the camera too, the picture goes on from what it shows to the
update's camera, in the time the step has left.

An event found early is given to the game by the field's update itself, so
nothing between two updates sees it.

An update that changes the zone is never run early. It loads the zone's people,
music, weather and scripts, and all of those belong to the tick. It runs whole
at its own time, and the player's step before it lasts until then: the walk
does not stop, that one step is up to two ticks longer.

Code in the port that looks at the player in every tick
(`sdk/zone_people.c`) asks `eidos_field_player_was` for the tile of the
field's last update. `FLDMMDL_GetGridPosX` can already be one step further.

What the player's early part makes, an effect or a 3D object, is in no picture
before the update has worked on it once: in the original it is never drawn
earlier either.

The keys of an update are those since the last update that took keys. They are
read at every picture with the game's own code on a copy of its key work, so a
press between two clocks is neither lost nor seen twice.

## Who draws and who waits

The main thread draws the pictures where its loop has finished a tick
(`GFL_USE_PostIrqUpdate`). The window belongs to the thread that runs while the
game's sleeps, so the main thread asks it to show, wait and read the keys
(`EidosRefresh`) and sleeps on a queue of its own. No vblank comes between: for
the game no time passes. In fast forward, while the display capture is on and
outside the field's normal 3D pass, a tick has one picture as before.

After the last picture of a tick the camera of the 3D system is the field's
(`camera_rests`, `sdk/field_time.c`). At the original rate it is the field's
only in one tick out of two, and the cut-in effect's in the other, so port
code that asks what is in view must not ask the 3D system.

## Tests

`EIDOS_RATE_LOG` writes a record of a field run and `EIDOS_RATE_KEYS` presses
keys by time. A run at a frame rate must leave the same record as the original
rate: people, camera, save, random draws, events, script commands and sounds,
after every update. With a player that starts between two ticks,
`EIDOS_RATE_PADS` gives the original the keys each update had, and the records
must be the same again.

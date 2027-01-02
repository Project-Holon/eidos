# The next zone's people on a wide screen

The game creates the people of the zone the player stands in, and no
others. On the DS the next zone is never in view. The one-screen layout
shows the next zone's ground, so its people appeared only once the player
crossed the zone line, and the ones left behind vanished (issue #69).

In the one-screen layout, `sdk/zone_people.c` adds the people of the zones
in view as copies. With two screens nothing changes.

## Copies

A copy is one of the game's own people. It comes from the zone's event
file and is created the way the game creates its people, with the same rule
for who is there: a person whose event flag is set is not.

A copy:

- has an id of its own, from `0x9000` up (the game's ids are small, the
  player's is `0xFF`, co-op avatars' start at `0x8000`), so no script finds it;
- cannot be talked to and does not spot the player (its event type is
  cleared);
- is not written into a save (`MMDL_MOVEBIT_ATTR_EFFECT_OFF`, the mark the
  game puts on link players and city crowds);
- stays through a zone change (`MMDL_STABIT_ZONE_DEL_OFF`).

Copies are made for the people within 34 tiles across and 24 tiles up or
down of the player. Once the field has been open for 30 steps, a copy is
made only where its place is off screen, so nobody pops in. A copy goes when
it is more than 40 tiles across or 30 up or down away and off screen.
Copies always leave 24 of the field's 64 people slots free: the game's own
adds assume a free slot.

The field also keeps one picture for each kind of person in a table. The
game makes it with 32 entries, and a picture that finds no free one is never
entered: whoever waits for it waits for good. In Accumula Town, with the
people of Route 2 there as copies, the table was full or nearly so, and the
player who used the Bicycle heard its music, stayed on foot and could do
nothing more. The table has 64 entries here
(`stubs/ov/patch_ov021_fldmmdl_blact.c`, Black 2's
`games/bw2/ov/patch_ov036_fldmmdl_blact.c`), and a copy whose picture is not
there yet is made only while more than 16 are free (`picture_room`).

Which zones are near comes from the map's zone grid as the game has it now,
so a zone the story replaces is read as the new one. People placed on a
rail are left out.

## At the zone line

The same person goes on, so nobody blinks or jumps, even in the middle of a
step.

| Hook | What happens |
| --- | --- |
| `stubs/ov/patch_ov010_fldmmdl.c` | Before the game deletes the old zone's people, the ones its event file lists, and that are there, become copies. People a script added, the scene people of `sdk/scene_walks.c`, co-op avatars and the player are left to the game. |
| `stubs/ov/patch_ov021_fieldmap.c` (`FIELDMAP_AddZoneNpcs`) | Where the game adds the new zone's people, the copy of one becomes that person again (its id, its talk script, its event type, saved again). The ones with no copy are added as the game adds them. |

Who is there is decided again at the second hook: the zone's own script runs
between the two and can set flags. A copy whose person is gone now, or looks
different, is removed and the game adds its own.

A warp deletes every person, copies too. A battle keeps them where they are.

## Tests

`EIDOS_ZONE_PEOPLE_TRACE=1` logs each copy made, kept, handed back and
removed, and the number of people when the field opens.

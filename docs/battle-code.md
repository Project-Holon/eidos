# Battle code

A mod can give a move, an ability or a held item battle behaviour of its
own: code that runs at the game's own battle events, reads and changes the
values of the event, and queues effects that the game shows with its own
text and animation. A code mod (native on the 32-bit build, wasm on every
build) and a rules-only mod use the same events and the same services.

Mod API version 7. Code: `sdk/battle_code.c`; the table lines:
`sdk/battle_handlers.c`; the game patches:
`stubs/ov/patch_ov093_hand_tokusei.c`, `patch_ov093_hand_waza.c`,
`patch_ov093_hand_item.c` and `patch_ov093_btl_event.c`.

## Declaring it: the handler tables

The id gets a `code` part in its table line
(`eidos/tables/ability_handlers.txt`, `move_handlers.txt`,
`item_handlers.txt`, as in `docs/battle-handlers.md`), followed by the
battle events it answers:

```
# an ability of its own: code at entry and at the end of each turn
300 = code entry turn_end
# a move that works like Tackle, with code at its power and after its damage
600 = 33 + code power damage_dealt
# an ability that Mold Breaker ignores
301 = code damaged breakable
```

- One `code` part per line, at most 24 events in it, each named once. An
  event is a name from the table below or its number (`0x4d`).
- The code rows join the line's other bases in line order, in the one
  factor the game adds for the id. A built-in base keeps its own
  behaviour; the code runs at its own events beside it.
- `breakable` (abilities): Mold Breaker, Teravolt and Turboblaze skip the
  code, as they skip the game's guarding abilities.
- `while=<state>` (`code turn_end while=rain`): the code runs only while the
  state of the field holds (`docs/battle-handlers.md`, "Conditions"). Every
  event of the part obeys it, `leave` too. What must always be undone goes in
  the code of a line without `while`.
- A later mod's line for the same id replaces the earlier one, as with
  every handler table line.
- The code goes to the mod whose table line it is, and to no other mod.

## The events

`point` in the payload is the game's own battle event. The values each one
carries are listed by their key (`BW_BVAR_*`); after the semicolon, the
values a handler is expected to change.

| Name | Id | When | Values |
|---|---|---|---|
| `priority` | 0x11 | a move's priority | ATTACKER, MOVE; PRIORITY |
| `speed` | 0x13 | a Pokemon's speed | POKE; RATIO |
| `accuracy` | 0x34 | a move's accuracy | ATTACKER, DEFENDER, MOVE; ACCURACY, RATIO |
| `hit_count` | 0x35 | a multi-hit move | ATTACKER; HIT_COUNT |
| `critical` | 0x36 | the critical-hit roll | ATTACKER, DEFENDER; CRIT_RANK, BLOCK |
| `power` | 0x37 | a move's base power | ATTACKER, DEFENDER, MOVE, MOVE_TYPE; POWER |
| `power_ratio` | 0x38 | the power multiplier | ATTACKER, DEFENDER, MOVE, MOVE_TYPE, CATEGORY; POWER_RATIO |
| `attack_stat` | 0x39 | the attack stat | ATTACKER, DEFENDER; RESULT (1: ignore the stages) |
| `defense_stat` | 0x3A | the defense stat | ATTACKER, DEFENDER; RESULT (1: ignore the stages) |
| `affinity` | 0x3E | the type matchup | DEFENDER, DEFENDER_TYPE, MOVE_TYPE; IMMUNITY_OFF |
| `same_type` | 0x41 | the same-type bonus | POKE, SAME_TYPE; RATIO |
| `hit` | 0x45 | a move hit | ATTACKER, DEFENDER, MOVE, MOVE_TYPE |
| `fixed_damage` | 0x46 | fixed damage | ATTACKER, DEFENDER, MOVE; FIXED_DAMAGE |
| `damage_ratio` | 0x47 | the final damage multiplier | ATTACKER, DEFENDER, MOVE_TYPE, AFFINITY; RATIO |
| `damaged` | 0x4B | the target reacts to the damage | ATTACKER, DEFENDER, MOVE |
| `damage_dealt` | 0x4D | after the damage | ATTACKER, MOVE, MOVE_TYPE, DAMAGE |
| `switch_out` | 0x54 | a Pokemon switches out | POKE |
| `entry` | 0x55 | a Pokemon enters the field | POKE |
| `stat_block` | 0x5B | a stat change is about to happen | POKE, ATTACKER, STAT, STAGES; BLOCK |
| `stat_changed` | 0x5D | after a stat change | POKE, ATTACKER, STAT, STAGES |
| `status_block` | 0x65 | a status is about to be added | ATTACKER, DEFENDER, STATUS; BLOCK |
| `status_added` | 0x69 | after a status was added | ATTACKER, DEFENDER, STATUS |
| `flinch_chance` | 0x6C | the flinch chance | ATTACKER; EFFECT_CHANCE |
| `item_use` | 0x72 | a held item is used | POKE |
| `endure` | 0x74 | a hit would faint the target | DEFENDER; ENDURE (1: keeps 1 HP) |
| `turn_end` | 0x76 | end of turn (the Leftovers step) | POKE |
| `turn_end_late` | 0x77 | end of turn (the Flame Orb step) | POKE |
| `turn_forms` | 0x78 | the last step of the turn's end | |
| `move_used` | 0x81 | a move is used | ATTACKER, MOVE, MOVE_TYPE |
| `move_done` | 0x88 | a move is done | ATTACKER, MOVE |
| `status_move` | 0xA0 | a status move acts on its targets | ATTACKER, TARGET, DEFENDER_COUNT |
| `status_move_all` | 0xA1 | a status move with no target | ATTACKER |
| `move_type` | 0xA2 | a move's type | ATTACKER, MOVE; MOVE_TYPE |
| `leave` | 0xA3 | a Pokemon leaves the field | POKE |
| `turn_begins` | 0x01 | a Pokemon's turn to act begins | POKE |
| `flee_block` | 0x0C | a Pokemon wants to leave | POKE |
| `never_misses` | 0x1C | whether the move hits for sure | ATTACKER, DEFENDER, MOVE; RESULT |
| `move_fails` | 0x1F | before the move: does it fail | POKE, MOVE (`battle fail`) |
| `before_move` | 0x22 | just before "X used Y!" | POKE, MOVE |
| `move_worked`, `move_failed`, `move_over` | 0x25, 0x26, 0x27 | the move worked, failed, is over either way | POKE, MOVE |
| `target_change` | 0x2A | who the move is drawn to | ATTACKER, MOVE; TARGET |
| `target_blocks` | 0x2D | does the move do nothing to a target | ATTACKER, DEFENDER, MOVE (`battle fail`) |
| `pp_cost` | 0x4E | the PP a move costs | ATTACKER, MOVE |
| `recoil` | 0x50 | the HP a move drains or costs | ATTACKER |
| `effect_chance` | 0x51 | the chance of the added effect | ATTACKER, DEFENDER; EFFECT_CHANCE |
| `weather_changed`, `weather_damage` | 0x7D, 0x7F | the weather changed, or hurts a Pokemon | WEATHER; POKE, DAMAGE |
| `knock_out` | 0x83 | the move knocked Pokemon out | ATTACKER |
| `ability_changed` | 0x8A | a Pokemon has a new ability | POKE |
| `force_out_block` | 0x8B | a Pokemon is about to be forced out | POKE |
| `heal_amount` | 0x8F | how much a healing move heals | RATIO |
| `item_change_block`, `item_gained`, `item_lost` | 0x9A, 0x9C, 0x9D | the held item is about to change, came, went | POKE |
| `terrain` | 0x100 | the terrain changed (eidos's own event) | TERRAIN, TERRAIN_OLD |

`terrain` runs once after each change, whoever made it: a start, an end, and
one terrain taking another's place (one event, not two). `TERRAIN` is the
terrain that is up now and `TERRAIN_OLD` the one before, as `BW_TERRAIN_*`:
0 none, 1 Misty, 2 Grassy, 3 Electric, 4 Psychic. The end of the battle fires
none. The factor that made the change does not hear it, as the game never
runs one factor inside itself. Code may start a terrain from this event. Four
such changes may run inside one another. After that the terrain still
changes, but the event stays quiet until the first change is done, and the log
says so. When one change happens inside another's event, code that comes later
in the order hears the later change first: `battle_terrain_get` always tells
what is up now.

A terrain started at `turn_end` counts that turn: with 5 turns, 4 are left
when the next turn begins.

Every factor on the field hears every Pokemon's event, as the game's own
handlers do: an `entry` ability hears both Pokemon come in, a `turn_end`
ability hears every Pokemon's turn end. Answer only the events about the
owner: compare `POKE` (or `ATTACKER` for a move, `DEFENDER` for a reaction
to a hit) with `owner`:

```c
int32_t who = -1;
eidos_battle_var(EIDOS_BVAR_POKE, &who);
if (who != c->owner) {
    return EIDOS_EVENT_CONTINUE;
}
```

A move's factor lives only while the move runs, so a move answers the
events of its own use. An effect that outlasts the move is a field or side
effect (below).

## The event: battle.code

`BW_EVENT_BATTLE_CODE` (134), payload `BwBattleCode`:

| Field | Meaning |
|---|---|
| `mon` | the Pokemon the move, ability or item belongs to |
| `point` | the battle event (`BW_BC_*`, the table above) |
| `id` | the move, ability or item, or the effect's id |
| `kind` | `BW_BC_MOVE` (0), `BW_BC_FIELD` (1), `BW_BC_SIDE` (2), `BW_BC_ABILITY` (4), `BW_BC_ITEM` (5) |
| `owner` | the Pokemon's battle id (0 to 23): what the services take |
| `side` | a side effect's side, else 0 |

The event cannot be refused. It reaches only the mod whose code it is: its
handlers, and its rules on `battle.code`.

## The services

Each service answers 0, or -1 when no battle code runs or the call is
refused (a value the event does not carry, a Pokemon not in the battle, a
number out of range). They work only inside a battle.code handler.
Effects are queued in call order and shown as the game shows its own.

| Service | What it does |
|---|---|
| `battle_var(key, &out)` | reads a value of the event |
| `battle_var_set(key, value)` | sets a value (the event's bounds and set-once rules hold) |
| `battle_var_mul(key, ratio)` | multiplies a ratio value by `ratio` / 4096 |
| `battle_mon(id, &ref)` | the `BwMonRef` of a battle id, for the state calls |
| `battle_banner(id, show)` | shows (1) or hides (0) the Pokemon's ability banner |
| `battle_line(set, line, id)` | a battle text line naming the Pokemon: bank 15 (`set` 0) or the three-line bank 14 (`set` 1) |
| `battle_heal(id, hp)` | restores HP, with the game's line |
| `battle_damage(id, hp)` | takes HP |
| `battle_stat(id, stat, stages)` | a stat change, -6 to 6 (stat 1 Attack to 7 Evasion), with the game's line |
| `battle_status(id, status, turns)` | adds a status; `turns` 0 gives the status's own length |
| `battle_cure(id, status)` | cures a status; 0 cures the major one |
| `battle_types(id, type1, type2)` | sets the Pokemon's types (one type: the same twice) |
| `battle_weather_set(weather, turns)` | starts a weather; `turns` 0 keeps it |
| `battle_flinch(id, chance)` | the Pokemon flinches, `chance` percent |
| `battle_counter(id, counter, value)` | sets one of the game's per-Pokemon battle counters |
| `battle_item(id, item)` | sets the held item |
| `battle_work(slot, &out)`, `battle_work_set(slot, value)` | four numbers (slots 0 to 3) the factor keeps while it is on the field, 0 when it comes on |
| `battle_field_add(kind, side, id, points, count)` | adds a field (`BW_BC_FIELD`) or side (`BW_BC_SIDE`, `side` 0 or 1) effect of the mod's own that answers `points` |
| `battle_field_remove(kind, side, id)` | removes it |
| `battle_terrain_get(&terrain, &turns)` | the terrain that is up (`BW_TERRAIN_*`, 0 none) and its turns left |
| `battle_weather_get(&weather, &turns)` | the weather that counts (0 none, 1 sun, 2 rain, 3 hail, 4 sand; Cloud Nine and Air Lock make it 0) and its turns left, 0 for a weather with no end |
| `battle_grounded(id, &out)` | 1 when the Pokemon is on the ground, as the terrains count it |
| `battle_terrain_start(terrain, turns, ratio, hp)` | starts a terrain with its line. 0 for the last three gives its normal values: 5 turns, its own ratio (4096 is 1) and heal (`hp` 16 is 1/16). -1 when that terrain is up already. Another one is replaced. It shows the `background` of that terrain's move, if its line has one (`docs/battle-handlers.md`) |
| `battle_terrain_end()` | ends the terrain with its line; -1 when none is up |

A field or side effect fires battle.code with its own `kind` and `id`, for
the Pokemon whose code added it. The same mod can have one effect per kind,
side and id; up to 32 effects are on the field at once.

## More actions

Rules have these as well (eidos 0.3.2 or later). They are the game's own battle
commands, with its checks, lines and animations. `id` is a battle id, or
`battler[...]`, `battle_attacker` or `battle_defender`. Code mods do not have
them as services yet.

| Action | What it does |
|---|---|
| `battle switch_out <id>` | the Pokemon switches out, as after U-turn |
| `battle form <id>, <form>` | changes its form, 0 to 31 |
| `battle ability <id>, <ability>` | gives it an ability; its entry effect runs |
| `battle stages_reset <id>` | its stat stages back to 0 |
| `battle stages_copy <id>, <from>` | it gets the other's stages |
| `battle stages_swap <id>, <id>` | the two swap theirs |
| `battle asleep <id>, <0 or 1>` | it counts as asleep for moves and abilities, and still acts (Comatose), while the code's ability or item is there |
| `battle ability_lock <id>, <0 or 1>` | its ability cannot be changed or ignored (Ability Shield), as long |
| `battle hide <id>, <0 or 1>` | nothing reaches it, as while it dives, and its picture is gone (Commander) |
| `battle substitute <id>, <hp>` | a substitute of that HP stands in front of it; 0 takes one away (Shed Tail, Tidy Up) |
| `battle pp_move <id>, <move>, <amount>` | as `pp`, by the move (Eerie Spell, with `last_move`) |
| `battle weather_for <id>, <weather>, <reach>` | the weather counts as 0 to 4 for it until it leaves: `reach` 0 for its own moves and itself (Mega Sol), 1 for what hits it too (Utility Umbrella), 2 takes it back |
| `battle terrain_turns <id>, <turns>` | a terrain it starts lasts that long (Terrain Extender), until it leaves |
| `battle cure_party <id>` | the whole party of its trainer loses its major status (Sparkly Swirl) |
| `battle bad_poison <id>` | poison that hurts more each turn |
| `battle sides_swap` | the effects of the two sides change places with the turns they have left (Court Change) |
| `battle move_class <1 or 2>` | at `before_move`: the move is physical (1) or special (2) (Tera Blast, Shell Side Arm) |
| `battle resort_order` | recalculates Speed and resorts the remaining actions of the current turn (Gen 8+ dynamic Speed) |
| `battle fail_quiet` | at `move_fails`: it does not move, and nothing is said |
| `battle ball_taken` | the failed Ball is taken (Ball Fetch): `failed_ball` is 0 for the rest of the battle |
| `battle stat_set <id>, <stat>, <value>` | sets a stat itself, without its stages: 1 Attack, 2 Defense, 3 Sp. Atk, 4 Sp. Def, 5 Speed |
| `battle pp <id>, <slot>, <amount>` | restores PP of move 1 to 4, or takes it with an amount below 0 |
| `battle use_item <id>` | it uses its held item now |
| `battle item_effect <id>, <item>` | the effect of an item on it, which it need not hold |
| `battle swap_items <id>, <id>` | the two swap held items |
| `battle revive <id>, <hp>` | a fainted Pokemon of the party gets HP |
| `battle act_next <id>`, `battle act_last <id>` | its move comes next, or last, this turn |
| `battle side_add <side>, <effect>, <turns>` | starts an effect on side 0 (the player's) or 1, with the game's line; 0 turns: until something ends it |
| `battle side_end <side>, <effect>` | ends it |
| `battle room_add <room>, <turns>`, `battle room_end <room>` | 1 Trick Room, 2 Gravity, 6 Wonder Room, 7 Magic Room; 0 turns: 5 |
| `battle use_move <id>, <move>, <target>` | it hits the target with a move at once |
| `battle ignore <what>, <id>, <whose>` | the code switches others off while it lives (a move's while it runs, an ability's or item's until it is lost): `what` 0 the abilities Mold Breaker ignores, 1 every ability, 2 held items, 3 a side's effects (screens, hazards) in what happens to or by the code's own Pokemon, 4 what moves do past their own turn (Follow Me). 10 more (10 to 14) is the same in what happens to or by the code's own Pokemon alone. `id`: one ability, item, side effect or move, -1 all. `whose`: a Pokemon, for a side's effect the side, -1 everybody's (never its own ability or item) |
| `battle forbid <id>, <what>, <move>` | the Pokemon may not pick, until it leaves the field: `what` 1 status moves, 2 every move but this one, 3 this move, 4 this move next turn alone. 0 takes all of it back. The AI goes by it too |
| `battle forbid_line <id>, <line>` | the line that says so, by its number in the battle's text (`battle_line` set 0), with the Pokemon and the move. Without one the game's line of a sealed move, or of a forced one for 2 |
| `battle move_flag <flag>, <0 or 1>` | at `before_move`: the move acts as if this flag of its record were so, until the next move: 0 contact, 3 Protect stops it, 13 it hits through a Substitute, the numbers of the move's flags |
| `battle matchup <n>`, `battle matchup_all <n>` | at `affinity`: how the move meets the type the event is about, or the whole Pokemon: the times its damage doubles, -3 to 3 (0 neutral, -1 half), 99 no effect |
| `battle status_any <0 or 1>` | at `before_move`: a major status of this move takes hold on any type (Corrosion), until the next move |
| `battle prize` | the prize money of this battle is doubled |
| `battle weather_end` | ends the weather that is up, a `strong` one too (`docs/game-tables.md`, weathers.txt) |
| `battle ignore_end` | the running code's `ignore` is over |
| `battle fail` | at `move_fails` the move fails with "But it failed!", at `target_blocks` it has no effect on that target |

`battle field_add 6, <id>, <number> <events>` puts an effect on one Pokemon: it
answers the events, keeps its own four `battle_work` numbers, and goes when the
Pokemon leaves the field or with `battle field_remove 6, <id>, <number>`. In its
rules `event.kind` is 6, `event.side` the Pokemon's battle id and `event.owner`
the one that put it there. Salt Cure, as two rules:

    rule salt on battle.code
        when event.point == 77 && battle_value[3] == event.owner
        do battle field_add 6, battle_defender, 1 turn_end

    rule salted on battle.code
        when event.kind == 6 && event.id == 1 && battle_value[2] == event.side
        do battle damage event.side, max(max_hp[battler[event.side]] / 8, 1)

The effects of a side: 0 Reflect, 1 Light Screen, 2 Safeguard, 3 Mist, 4
Tailwind, 5 Lucky Chant, 6 Spikes, 7 Toxic Spikes, 8 Stealth Rock, 9 Wide Guard,
10 Quick Guard.

### Ways without an action of their own

- To move first or last among equals (Quick Draw, Mycelium Might): the event `0x0F`, set value 17 (`0x11`) to 2 or 0, as
  Quick Claw and Lagging Tail do.
- Accuracy for each hit (Population Bomb): `hit_count`, set value 66 to 1. A miss then ends the move.
- A stance from the start of the turn (Beak Blast, Shell Trap): name the event `0x15` on the move's line. It comes before
  anybody moves. A `field_add 6` there answers the hits until the move comes.
- The reach of a move (Tera Starstorm): the event `0x28`, set value 27 to the reach as the move's record writes it.

An action that cannot be done (a heal at full HP, a `side_end` with nothing there) ends its rule. What has to happen in any
case goes before it, or in a rule of its own.

## Rules

A rules-only mod writes its code as rules on `battle.code`:

- the event's fields: `event.point`, `event.id`, `event.kind`,
  `event.owner`, `event.mon`, `event.side`;
- the state fields `battle_value[key]` (read and set a value),
  `battle_ratio[key]` (set multiplies the value by N / 4096) and
  `battle_work[slot]`;
- the field, read only: `battle_terrain`, `battle_terrain_turns`,
  `battle_weather`, `battle_weather_turns` and `battle_grounded[id]`;
- the action `battle <verb> <values>`, one verb per service: `heal`,
  `damage`, `stat`, `status`, `cure`, `types`, `weather`, `flinch`,
  `counter`, `item`, `line`, `banner`, `field_add` (its event names after
  the three values), `field_remove`, `terrain` (terrain, turns, ratio, hp)
  and `terrain_end` (no values). Commas may part the values; a
  negative value needs one (`1 -1` reads as 1 minus 1).

Two rule files, each named in the manifest
(`rule = battle.code rules/overgrow.rule`):

```
language 1
rule overgrow on battle.code
    when event.point == 56 && battle_value[3] == event.owner && battle_value[22] == 12
    do set battle_ratio[49] 6144
```

```
language 1
rule leftovers on battle.code
    when event.point == 118 && battle_value[2] == event.owner
    do battle heal event.owner, 10
    do battle stat event.owner, 1, -1
```

```
language 1
rule overcharge on battle.code
    when event.point == 85 && battle_value[2] == event.owner && battle_terrain != 3
    do battle terrain 3, 8, 0, 0
```

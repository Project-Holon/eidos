# The rule language

A rule lets a mod act on an event without writing C: "on a faint, subtract
1000 money", "refuse a second catch on a route". This document fixes the
language: its scope, grammar, names, execution and storage.
`docs/mod-rules.md` records why rules run on a small interpreter in the port.

## 1. Scope

A rule is a guarded action at one event. It has exactly three parts: the event
it binds, zero or more guards, and one or more actions. It has no loop, no
function, no local variable and no branch; it has arithmetic and comparison in
flat expressions. This keeps the interpreter small, makes every rule finish in
a bounded number of steps, and lets the port check a rule completely when it
loads.

A run that needs more (walking the whole party, a search, a fallback chain)
is written as a code mod. The two mix: a mod can ship rules and a library.

## 2. The grammar

A rule is one text file, and a file holds one rule. The manifest binds it to
its event; a mod with several rules has several files and several `rule`
lines:

```
rule = <event> <path>
```

The file:

```
language 1
rule <name> on <event>
    when <expr>
    do <action>
```

- `language 1` is the rule-language version. A rule written for another
  version is refused at load.
- `rule <name> on <event>` names the rule for reports and repeats the event.
  The port refuses the rule when the manifest's event and the file's disagree.
- `when <expr>` is a guard. Several guards are a conjunction. No guard means
  the actions run at every firing.
- `do <action>` is an action. A rule has one or more.

### Actions

| Action | Meaning |
|---|---|
| `refuse` | refuse the event; valid only at an event with a refused outcome (`docs/mod-events.md`, section 1) |
| `set <target> <expr>` | assign a target |
| `add <target> <expr>` | add to a target |
| `sub <target> <expr>` | subtract from a target |
| `message <expr>` | show a line of text to the player (`docs/mod-services.md`) |
| `send <expr>` | send a value to the peers of the current session (`docs/mod-services.md`) |
| `release <expr>` | release a Pokemon of the player's party for good: a mon (a party or a player-side battle reference) or a party position. Applied at the next field step; refused if it would leave no Pokemon that is not an egg (version 4) |
| `give <item> <count>` | put `count` of `item` in the bag, all or nothing (version 4) |
| `box <mon> <n>` | move a party Pokemon (or party position) to box `n` (0 first); applied at the next field step (version 4) |
| `withdraw <box> <slot>` | move the Pokemon at (`box`, `slot`) to the party; applied at the next field step (version 4) |
| `gift "<file>"` | put the Wonder Card of `<file>` in the Mystery Gift album, once per save (version 7, below) |
| `battle <verb> <values>` | in a `battle.code` rule: one of the battle code services, `heal`, `damage`, `stat`, `status`, `cure`, `types`, `weather`, `flinch`, `counter`, `item`, `line`, `banner`, `field_add`, `field_remove`, `terrain` and `terrain_end`, with the service's values in its order; commas may part them, and a negative value needs one (`battle stat event.owner, 1, -1`). `field_add` names its events after its three values (version 7, `docs/battle-code.md`) |
| `ask <expr> [<tag>]` | ask the player a yes/no question with the game's own menu (version 7). The answer is the event `confirm.done` (`event.answer` 1 yes, 0 no; `event.tag` the tag, 0 when none); a rule on it sees only its own mod's answers, so `when event.tag == 2 && event.answer == 1` picks the yes to `ask @q.trade 2` |

### Targets

A target is a modifiable payload field, a game state field or a mod cell:

```
<target> = "event" "." <field>
         | <state-field> [ "[" <expr> "]" ]
         | "state" "." <ident> [ "[" <expr> "]" ]
```

- `event.<field>` writes a payload field the event marks *mod*
  (`docs/mod-payloads.md`). Writing any other payload field is a load error.
- A state field (section 3) is written through the port's state call. Fields
  that name one Pokemon take a subscript: `hp[event.mon]`.
- `state.<cell>` is the mod's own cell, saved with the game save
  (`docs/mod-state.md`). With a subscript it is a keyed table:
  `state.route_used[zone]`.

### Expressions

```
<expr>    = <or>
<or>      = <and> { "||" <and> }
<and>     = <not> { "&&" <not> }
<not>     = [ "!" ] <cmp>
<cmp>     = <sum> [ ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) <sum> ]
<sum>     = <product> { ( "+" | "-" ) <product> }
<product> = <unary> { ( "*" | "/" | "%" ) <unary> }
<unary>   = [ "-" ] <atom>
<atom>    = <number> | "true" | "false" | <text> | <name> | <string>
          | "(" <expr> ")"
<name>    = "event" "." <field> | <state-field> [ "[" <expr> "]" ]
          | "state" "." <ident> [ "[" <expr> "]" ]
          | "setting" "." <ident>
          | "table" "." <ident> "[" <expr> "]"
<string>  = "@" <key> [ "(" <expr> { "," <expr> } ")" ]
```

The two-character operators are `==`, `!=`, `<=`, `>=`, `&&` and `||`. Any
other pair of operator characters reads as two tokens, so `x*-1` and `a<-1`
mean what they look like. `=`, `&` and `|` alone are errors.

- `setting.<key>` reads one of the mod's own settings (the settings
  declaration in its manifest); a key the mod does not declare reads -1.
- `table.<name>[key]` reads the mod's own data table (`docs/mod-tables.md`);
  a key the table does not list reads the table's default. A rule that names
  a table its mod does not declare is refused at load.
- `terrain.<name>`, `weather.<name>` and `battle_text.<name>` are the numbers of
  the names in the tables of `docs/game-tables.md` (eidos 0.3.2). A name that is
  not there is refused at load. `do battle terrain volcanic` and
  `do battle weather snow` take the name alone.
- A text in quotes can have names in it: `"{mon:event.mon} can't hold {item:event.item}!"`.
  `mon` (a nickname, else the species), `species`, `move`, `item`, `ability`,
  `type` and `trainer` show the name of a number or a Pokemon in the game's
  language, `number` a number and `text` a text. Up to 9 of them; `{{` is one
  brace (eidos 0.3.2).
- `@<key>` is a text of the mod's strings files in the game's language
  (`strings.<lang>.txt`, else `strings.txt`, `docs/mod-strings.md`), and
  `@<key>(<value>, ...)` puts the values, texts or numbers, in its `{1}` to
  `{9}` places: `do message @nuz.dead(state.lost, 3 - state.lost)`. A key
  neither file has is refused at load (version 7).

### Types

| Type | Values |
|---|---|
| `int` | a 32-bit signed value; every numeric payload and state field |
| `bool` | true or false; comparisons and flag fields |
| `text` | a string literal, a nickname or a `@<key>` text |
| `mon` | a Pokemon reference, a `BwMonRef` payload field |

A comparison needs the same type on both sides; arithmetic needs `int`. A
mismatch is a load error.

### Examples

```
language 1
rule faint_penalty on battle.faint
    when event.side == 0
    do sub money 1000
```

```
language 1
rule one_catch_per_route on catch.attempt
    when state.route_used[zone] == 1
    do refuse
    do message "You already caught a Pokemon on this route."
```

```
language 1
rule mark_route_used on catch.result
    when event.caught == 1
    do set state.route_used[zone] 1
```

```
language 1
rule level_cap on mon.exp
    when level[event.mon] >= state.cap
    do set event.amount 0
```

```
language 1
rule no_evolution on mon.evolve
    do refuse
```

## 3. Names

### Events

A rule binds any stable event of `docs/mod-events.md`, section 1. The event's
payload fields (`docs/mod-payloads.md`) are readable as `event.<field>`; those
marked *mod* are also writable.

### State fields

The state fields are the values of `docs/mod-events.md`, section 4, under rule
names:

| Rule name | Value | Direction |
|---|---|---|
| `money` | the player's money | read, write |
| `badges` | the number of badges | read |
| `badge[n]` | whether badge `n` (0 to 7) is held | read |
| `zone` | the current zone | read |
| `player_x`, `player_z` | the cell the player stands on (version 5) | read |
| `party_count` | how many Pokemon the party holds | read |
| `species[m]` | a Pokemon's species | read |
| `level[m]` | a Pokemon's level | read |
| `hp[m]` | a Pokemon's current HP | read, write |
| `max_hp[m]` | a Pokemon's maximum HP | read |
| `type1[m]` | a Pokemon's first type | read |
| `type2[m]` | a Pokemon's second type (the first again for a single type) | read |
| `shiny[m]` | whether a Pokemon is shiny | read |
| `held_item[m]` | a Pokemon's held item, 0 for none; written for a party or box Pokemon (version 9) | read, write |
| `personality[m]` | a Pokemon's personality value (the number its nature, gender and shininess come from) (version 4) | read |
| `ot_id[m]` | the id of a Pokemon's original trainer (version 4) | read |
| `exp[m]` | a Pokemon's experience points (version 4); written for a party or box Pokemon (0 to 16777215, recalculates party level and stats) | read, write |
| `friendship[m]` | a Pokemon's friendship, 0 to 255 (version 4); written for a party or box Pokemon (version 9) | read, write |
| `ability[m]` | a Pokemon's ability (version 4); written for a party or box Pokemon (version 9) | read, write |
| `move1[m]` | a Pokemon's first move, 0 for none (version 4); written for a party or box Pokemon | read, write |
| `move2[m]` | a Pokemon's second move, 0 for none (version 4); written for a party or box Pokemon | read, write |
| `move3[m]` | a Pokemon's third move, 0 for none (version 4); written for a party or box Pokemon | read, write |
| `move4[m]` | a Pokemon's fourth move, 0 for none (version 4); written for a party or box Pokemon | read, write |
| `is_egg[m]` | whether a Pokemon is an egg (version 4) | read |
| `gender[m]` | a Pokemon's gender: 0 male, 1 female, 2 none (version 4) | read |
| `form[m]` | a Pokemon's form, 0 for the first (version 4); written for a party or box Pokemon (0 to 255, recalculates party stats) | read, write |
| `nature[m]` | a Pokemon's nature, 0 to 24 (version 4); written for a party or box Pokemon (version 9) | read, write |
| `has_nickname[m]` | whether a Pokemon has a nickname (version 4) | read |
| `met_location[m]` | where a Pokemon was met (the place name) (version 4) | read |
| `met_level[m]` | the level a Pokemon was met at (version 4) | read |
| `origin_game[m]` | the game a Pokemon comes from (version 4) | read |
| `fateful[m]` | whether a Pokemon came from a fateful encounter (an event gift) (version 4) | read |
| `ball[m]` | the ball a Pokemon was caught in (version 4); written for a party or box Pokemon (1 to 255) | read, write |
| `place[m]` | where a reference points: `BW_MON_PARTY`, `BW_MON_BOX`, `BW_MON_BATTLE` or `BW_MON_WILD` (version 4) | read |
| `side[m]` | in a battle, the side of a Pokemon: 0 the player's, 1 the opponent's (version 4) | read |
| `atk[m]`, `def[m]`, `spatk[m]`, `spdef[m]`, `speed[m]` | a Pokemon's stats; in a battle the battle's, its stat stages counted in. A box Pokemon has none (version 9) | read |
| `stage_atk[m]`, `stage_def[m]`, `stage_spatk[m]`, `stage_spdef[m]`, `stage_speed[m]`, `stage_accuracy[m]`, `stage_evasion[m]` | in a battle, a stat's stage, -6 to 6 (version 9) | read |
| `status[m]` | in a battle, the major condition: 0 none, 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison (version 9) | read |
| `battle_ability[m]` | in a battle, the ability in force (Skill Swap and the like change it) (version 9) | read |
| `pp1[m]`, `pp2[m]`, `pp3[m]`, `pp4[m]`, `max_pp1[m]`, `max_pp2[m]`, `max_pp3[m]`, `max_pp4[m]` | the PP left of each move (writable 0 to 255 on a party or box Pokemon), and the PP when full (version 9) | read, write (`pp1`..`pp4`) |
| `iv_hp[m]`, `iv_atk[m]`, `iv_def[m]`, `iv_speed[m]`, `iv_spatk[m]`, `iv_spdef[m]` | the individual values, 0 to 31 (version 9); written for a party or box Pokemon (recalculates party stats) | read, write |
| `ev_hp[m]`, `ev_atk[m]`, `ev_def[m]`, `ev_speed[m]`, `ev_spatk[m]`, `ev_spdef[m]` | the effort values, 0 to 252 (version 9); written for a party or box Pokemon (recalculates party stats) | read, write |
| `weight[m]` | in a battle, the weight that counts, in 0.1 kg (version 9) | read |
| `turns_out[m]` | in a battle, the turns since the Pokemon came in (version 9) | read |
| `last_move[m]`, `move_streak[m]` | in a battle, the last move it used, 0 for none, and how often it used that one in a row (version 9) | read |
| `hits_taken[m]` | in a battle, the hits it took this turn (version 9) | read |
| `species_type1[s]` | a species' first type | read |
| `species_type2[s]` | a species' second type | read |
| `species_ability1[s]`, `species_ability2[s]`, `species_ability_h[s]` | a species' first, second and hidden ability, 0 for none (version 9) | read |
| `species_bst[s]` | a species' base stat total | read |
| `species_base[s]` | the first stage of a species' evolution line; two species are in one line when their bases are equal (version 4) | read |
| `species_stage[s]` | a species' stage in its evolution line, as the species data stores it (version 4) | read |
| `catch_rate[s]` | a species' catch rate, 0 to 255 (version 4) | read |
| `gender_ratio[s]` | a species' gender ratio: 0 always male, 254 always female, 255 no gender, the share of females out of 254 otherwise (version 4) | read |
| `growth[s]` | a species' experience growth group (version 4) | read |
| `egg_group1[s]` | a species' first egg group (version 4) | read |
| `egg_group2[s]` | a species' second egg group (version 4) | read |
| `caught[s]` | whether a species is registered caught in the Pokedex | read |
| `owned[s]` | whether the party or a box holds a Pokemon of the species that is not an egg (version 4) | read |
| `party_max_level` | the highest level in the party, eggs left out (version 4) | read |
| `party_alive` | how many party Pokemon have HP left, eggs left out (version 4) | read |
| `party_has_type[t]` | whether a party Pokemon (not an egg) has type `t` (version 4) | read |
| `item_count[i]` | how many of item `i` the bag holds | read |
| `work[w]` | script work variable `w`: the saved ones (0x4000 to 0x413D, in Black 2 and White 2 to 0x41AE), and the script's own (0x8000 to 0x805F) while a field script runs a command (version 6) | read, write |
| `item_pocket[i]` | the bag pocket of item `i` (version 4) | read |
| `move_type[v]` | a move's type (version 4) | read |
| `move_power[v]` | a move's power, 0 for a move that does no direct damage (version 4) | read |
| `move_class[v]` | a move's damage class (physical, special or status), as the move data stores it (version 4) | read |
| `move_accuracy[v]` | a move's accuracy, 0 to 100 | read |
| `move_priority[v]` | a move's base priority, signed (-7 to 6) | read |
| `area` | the current area: the place name the game shows on entry; every floor of a cave and every building of a town share it (version 4) | read |
| `area_of[z]` | the area of zone `z` (version 4) | read |
| `wild_battle` | whether the battle in progress is a wild one (version 4) | read |
| `battle_trainer` | the first opposing trainer of the battle in progress, 0 for none (version 4) | read |
| `battle_trainer2` | the second opposing trainer (a multi battle), 0 for none (version 4) | read |
| `play_seconds` | the play time in seconds (version 4) | read |
| `battle_style` | the battle style option: shift or set | read |
| `in_battle` | whether a battle is in progress | read |
| `national_dex` | whether the Pokedex has its National mode; a rule can write 1 only (version 7) | read, write |
| `tera_type[m]` | the Tera type of a Pokemon in the party or a box, -1 when none is set; a rule writes a type id 0 to 30, or -1 to clear it (`docs/battle-gimmicks.md`) | read, write |
| `dynamax_level[m]` | its Dynamax level, 0 to 10 | read, write |
| `gigantamax[m]` | whether it can Gigantamax, 0 or 1 | read, write |
| `battle_turn` | the battle's turn (version 9) | read |
| `fainted[n]` | in a battle, how many Pokemon of side `n` (0 the player's, 1 the opponent's) have no HP left (version 9) | read |
| `spikes[n]`, `toxic_spikes[n]`, `stealth_rock[n]` | the layers of a hazard on side `n`, 0 for none (version 9) | read |
| `reflect[n]`, `light_screen[n]`, `safeguard[n]`, `mist[n]`, `tailwind[n]`, `lucky_chant[n]` | whether the effect is on side `n` (version 9) | read |
| `move_contact[v]`, `move_punch[v]`, `move_sound[v]`, `move_bite[v]`, `move_pulse[v]`, `move_ball[v]`, `move_powder[v]`, `move_slicing[v]`, `move_wind[v]`, `move_dance[v]`, `move_heals[v]` | 1 when move `v` is of that kind (`docs/battle-handlers.md`, "Move kinds") (version 9) | read |
| `base_hp[s]`, `base_atk[s]`, `base_def[s]`, `base_speed[s]`, `base_spatk[s]`, `base_spdef[s]` | a species' base stats (version 9) | read |
| `species_height[s]`, `species_weight[s]`, `species_color[s]` | in 0.1 m and 0.1 kg, and the Pokedex colour (version 9) | read |
| `knows[m, v]` | 1 when the Pokemon knows move `v` (version 9) | read |
| `learns[m, v]` | how it can learn move `v`: 1 by level, 2 by TM or HM, 4 as an egg move, added up; 0 when it cannot (version 9) | read |
| `party_types[t]`, `party_moves[v]`, `party_species[s]` | how many of the player's party have the type, know the move or are of the species (version 9) | read |
| `item_kinds` | how many different items the Bag holds (version 9) | read |
| `dex_seen[s]` | 1 when the Pokedex has the species as seen (version 9) | read |
| `hour`, `weekday`, `season`, `night` | 0 to 23, 0 (Sunday) to 6, 0 (spring) to 3, and 1 when the game counts it as night (version 9) | read |
| `time_offset` | clock hour offset (-23 to 23, default 0); shifts the game's RTC for lighting, encounters, evolutions and `hour`/`night` (resets on `game.new`/`save.load`) | read, write |
| `repel_steps` | remaining Repel steps, 0 to 255 | read, write |
| `player_back_sprite`, `player_front_sprite` | override for the player's battle back or front sprite graphic index (-1 for default, 0 to 65535; resets on `game.new`/`save.load`) | read, write |
| `battle_crit_ratio` | critical-hit damage multiplier in 4096ths (default 8192 = 2x; 6144 = 1.5x; resets on `game.new`/`save.load`) | read, write |
| `battle_para_percent` | paralyzed Speed percentage (default 25; 50 for Gen 7+; resets on `game.new`/`save.load`) | read, write |
| `battle_status_phys_ratio[k]`, `battle_status_spec_ratio[k]` | physical or special damage multiplier in 4096ths for major status `k` (1 paralysis to 5 poison; defaults 4096, Burn physical 2048) | read, write |
| `battle_status_chip_divisor[k]` | end-of-turn max-HP chip divisor for major status `k` (1 to 5; 0 none; defaults Burn 8, Poison 8; e.g. 16 for Gen 7+ Burn or Frostbite on 3) | read, write |
| `chance[n]` | in a `battle.code` rule or an `if`: 1 in `n` of 100 cases, from the battle's random numbers. Asked twice it may answer twice (version 9) | read |
| `moved[b]` | there: 1 when the Pokemon has had its move this turn (version 9) | read |
| `stats_rose[b]`, `stats_fell[b]` | there: 1 when a stat stage of it went up, or down, this turn (version 9) | read |
| `highest_stat[b]` | there: its highest stat with its stages, 1 Attack to 5 Speed as in `battle stat` (version 9) | read |
| `last_move[b]`, `last_target[b]` | there: the last move it used, and whom that was aimed at, as a subscript, 0 none (Instruct) (version 9) | read |
| `missed[b]` | there: 1 when a move of it missed this turn (version 9) | read |
| `fainted_member[b]` | there: the first Pokemon of the same trainer without HP, as a subscript for `battle revive`, 0 none (version 9) | read |
| `failed_ball` | there: the first Ball that did not hold a Pokemon in this battle, 0 none (version 9) | read |
| `picked_move[b]`, `picked_priority[b]` | there: the move it picked this turn, 0 for something else, and that move's priority (version 9) | read |
| `hp_before[b]` | there: the HP it had before the last hit (version 9) | read |
| `eaten[b]` | there: the item it has used up, a Berry it ate for example, 0 none (version 9) | read |
| `dynamaxed[b]`, `terastallized[b]` | there: 1 while it is (version 9) | read |
| `ability_on_field[a]` | there: 1 when a Pokemon on the field has the ability (version 9) | read |
| `battle_contact` | there: 1 when the running move makes contact (version 9) | read |
| `battle_priority` | there: the running move's priority, -7 to 6, with what an ability adds (version 9) | read |
| `ally[b]`, `ally2[b]` | there: the other Pokemon on its side of the field, as a subscript like `battler[b]`; 0 when there is none, so test that it is not 0 (version 9) | read |
| `on_field[b]` | there: 1 while the Pokemon is on the field (version 9) | read |
| `battle_weather_id` | there: the number of the weather that is up, a mod's own too (`docs/game-tables.md`, weathers.txt; version 9) | read |
| `battle_trick_room`, `battle_gravity`, `battle_wonder_room`, `battle_magic_room` | there: 1 while it is up (version 9) | read |
| `battler[b]` | in a `battle.code` rule: the Pokemon of battle id `b`, as a subscript `m` of the fields above: `def[battler[event.owner]]` (version 9) | read |
| `battle_attacker`, `battle_defender` | in a `battle.code` rule: the event's attacker and defender, as a subscript `m`: `atk[battle_attacker]` (version 9) | read |
| `battle_value[k]` | in a `battle.code` rule: the running battle event's value of key `k` (`BW_BVAR_*`, `docs/battle-code.md`) | read, write |
| `battle_ratio[k]` | the same value; a write multiplies it by N / 4096 | read, write |
| `battle_work[n]` | one of the four numbers (0 to 3) the code's factor keeps | read, write |
| `battle_terrain` | in a `battle.code` rule: the terrain that is up, 0 none, 1 Misty, 2 Grassy, 3 Electric, 4 Psychic | read |
| `battle_terrain_turns` | its turns left | read |
| `battle_weather` | in a `battle.code` rule: the weather that counts, 0 none, 1 sun, 2 rain, 3 hail, 4 sand | read |
| `battle_weather_turns` | its turns left, 0 for a weather with no end | read |
| `battle_grounded[b]` | in a `battle.code` rule: whether the Pokemon of battle id `b` (`event.owner`) is on the ground | read |

`m` is a Pokemon reference, usually `event.mon`, or a party position (0 to
5); `s` a species; `i` an item; `v` a move; `t` a type; `z` a zone. A name not
in the table is a load error.

`battle_style` is read-only: the battle reads it once when it starts, so a
write would not reach the battle in progress.

`national_dex` takes the value 1 only: the game has a call that turns the
National mode on and none that turns it off. A write of another value
fails, as a write the port cannot make does.

### The `gift` action (version 7)

```
language 1
rule liberty_pass on save.load
    when setting.liberty_pass == 1
    do gift "cards/liberty_pass.pgf"
```

- The file is a Wonder Card as the game stores it: a `.pgf` file of 204
  bytes. Its name is in quotes and is relative to the mod's folder (to the
  rule file's folder for a rule bound with no mod folder). It cannot leave
  that folder.
- The port reads the file when the rule loads. A file that is missing, or
  that is not a card (the size, the gift type, a card id past 2047), is a
  load error.
- The action does what `mystery_card_add` does (`docs/mod-services.md`,
  "Version 7"): the card goes in the album dated today, and the delivery man
  in a Pokemon Centre hands its gift over. It is once per save: when the
  save received a card of that id before, or the album holds one, nothing
  changes and the action does not fail. So a rule can run it at every
  `save.load` and `game.new`.
- The action fails (a report, once) when the album is full or no game is
  loaded.

## 4. Execution

A rule is a handler like any other. The port compiles it at load and binds it
to its event in the mod's load order (`docs/mod-events.md`, section 3). It sees
the same payload as a C handler, and a `refuse` counts like a handler's refusal.
Writes to `event.<field>` chain with the other handlers' writes.

**Totality.** A loaded rule cannot fail while it runs. Division or modulo by
zero gives 0. An unset mod cell reads 0. Every name, type and target was
checked at load.

**The step budget.** Each firing of a rule may execute at most 256 steps; a
step is one operator or one action. A rule that reaches the budget stops for
that firing without refusing, and the port reports it once. With no loops a
rule rarely comes near the budget; it exists so the bound is stated.

**Writes the game overrides.** The port does not arbitrate a write, and the
game's later write wins (`docs/mod-events.md`, section 4). A change that must
stick is made through a modifiable payload field at the event the game derives
the value from.

## 5. Storage and loading

A rule is stored as text in the mod and compiled by the port at load. The
compiled form exists only in memory, so it is not part of the ABI and can
change between port versions. kenon checks rules against this grammar and the
names when it packs a mod, so a rule that would fail at load fails at pack
time instead.

A mod's cells live in its saved data (`docs/mod-state.md`), so they follow the
game save. A value a rule sets goes to the file when the player saves. A
reset without saving takes it back to what it was at the last save. A new game
starts with every cell at 0. A keyed cell holds up to 1024 keys.

## 6. The implementation

| Piece | File | Test |
|---|---|---|
| The header: compiled form, values, errors | `sdk/rule.h` | a compile-only size check |
| Parser and checker | `sdk/rule_parse.c` | the examples above, and one malformed rule per error class |
| The name table: events, payload fields, state fields | `sdk/rule_names.c` | every name of section 3 resolves |
| The interpreter | `sdk/rule_vm.c` | guards, actions, refusal, the budget, division by zero |
| Binding to the event layer | `sdk/rule_run.c` | two rules on one event: order and refusal |
| Mod cells | `sdk/rule_state.c` | read and write a cell over a temporary save folder |

The header lands first; the parser, the name table, the interpreter and the
cells are then independent; the binding wires them.

## Related documents

- `docs/mod-rules.md`: why a small interpreter in the port.
- `docs/mod-events.md`: the events, the state values and the handler contract.
- `docs/mod-payloads.md`: the payload fields a rule reads and writes.
- `docs/mod-state.md`: where a mod's cells are saved.
- `docs/mod-services.md`: messages and peer sessions.

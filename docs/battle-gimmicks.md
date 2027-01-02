# Battle gimmicks

A battle gimmick is a once-a-battle choice a trainer makes beside a move:
Mega Evolution, Z-Moves, Dynamax and Terastallization in the later games.
eidos has one framework for all of them, and the logic of these four ships
with eidos, so no mod repeats it. eidos ships no content: no Mega forms,
Z-Moves or Max Moves of its own. A mod adds any Mega, Z-Move, Max Move or
Tera type with a table line, beside its own forms, items and moves. With no
table a gimmick is off. A new kind of gimmick is built on the framework in
a code mod.

Status: Mega Evolution, Z-Moves, Dynamax (with Gigantamax) and
Terastallization run in one-screen and two-screen battles, with the
per-Pokemon data. Still to do: a way for mods and items to set the
per-Pokemon data, a mod's own gimmick kinds and the visuals. The table
formats below are drafts until all four gimmicks run on them.

## Layer A: the framework

### The choice

The move screen shows one control for the gimmick the Pokemon can use this
turn: a Pokemon has one gimmick, so there is never a row of them. In
one-screen mode the control carries the gimmick's icon, 32 x 32
(`engine/ui/gimmick_icons.c`), grey while it is off and in its colours
while it is on. Its place is the style's (`theme.h`, `UI_GIM_*`, the
theme's `battle_gimmick`; the code is `engine/ui/battle/`,
`gimmick_place` and `gimmick_draw`):

- Kosmos: a button of the sheet at the left of the four moves.
- Plasma: the icon alone, with no frame, at the inner end of the Pokemon's
  own plate. The plate keeps its width.
- Harmonia: a button between the Pokemon's plate and the move folders.

In the two-screen layouts the game draws its own move menu, so the port
paints the same icon on the lower screen, below the moves at the left
(`engine/boot/gimmick_icon.c`, `boot_ds_gimmick_step` and `boot_ds_gimmick_paint`;
beside the rotate buttons in a rotation battle). R or a stylus tap on the
icon switches it. While it is up the CPU composes the lower screen, since
the icon is painted on that picture.

In the one-screen layout four things switch it: a click, a tap, A with the arrows' cursor on it
(the arrows reach it from the moves), and R from anywhere on the screen.
The hint bar names the key and the gimmick: R Mega Evolution. Where a
mod's tables give one Pokemon more than one kind, each press steps to the
next kind and then to off. A gimmick is offered when all of these are true:

- its kind's check passes for the Pokemon (held item, species and form,
  a known move, the move's type),
- the trainer has not used this kind in this battle,
- the Pokemon is not already in a gimmick state of a kind that blocks it,
- the turn's action is chosen in the menu (a forced action, such as the
  second turn of Dig or an Encore, has no menu and no button).

The move picked next carries the choice.

### The action word

The choice travels in the fight action word (ov093 `union BtlAction`),
so link battles and battle recordings carry it with no new message:

| Bits  | Field                         |
|-------|-------------------------------|
| 0-3   | kind (1, fight)               |
| 4-6   | target position               |
| 7-22  | move id                       |
| 23-25 | gimmick kind, low 3 bits      |
| 26    | slot flag (the game's)        |
| 27-31 | gimmick kind, high 5 bits     |

Gimmick kind 0 is none. The game writes 0 to bits 23-25 and 27-31 of every
fight word it builds, and reads none of them.

The bits are set at one place: when a client's choice step ends, just
before its words are sent (the step `BTL_CLIENT_FindCommandStepFn` gives
for the turn's choice command, `stubs/ov/patch_ov093_btl_client_auto.c`).
For the player's client, eidos adds the choice made on the move screen. A
trainer's client uses a gimmick at the first chance, of the kinds its
member's line allows (`eidos/tables/trainer_mons.txt`, `gimmicks=mega,tera`:
`docs/trainer-mons.md`): Mega Evolution, else Dynamax, else Terastallization,
else a Z-Move of the move its AI chose. A member with no `gimmicks` key
uses none, so a mod's tables alone change no trainer. A wild Pokemon uses
none.
A remote client's and a recording's words are their own.

### eidos's server command

The server tells the clients' copies of the battle about a gimmick with a
command of eidos's own: id 0x60, past the game's last (0x5F), with the
game's packing 0x54 (a byte, a byte, two halfwords: the sub-op, the
Pokemon, two values). `BTL_SERVER_CMD_ReadNext` gives the id its layout
(`stubs/ov/patch_ov093_btl_server_cmd_gimmick.c`) and the client runs it
before it looks the id up in the game's table
(`stubs/ov/patch_ov093_btl_client_gimmick.c`). Values are absolute, so a
replay changes nothing.

| Sub-op | Values | What the client does |
|---|---|---|
| 1 started | kind | the move screen offers the kind no more |
| 2 HP | max HP, HP | sets the copy's |
| 3 ended | kind | (none yet) |
| 4 Dynamax | max HP ratio (4096ths), HP | scales the copy's max HP by the ratio, sets its HP and notes the ratio |
| 5 Dynamax over | max HP, HP | sets the copy's and drops the ratio |
| 6 background | the first file in `a/0/9/5` + 1 (0: none), the movement (a signed byte to the left, one up) | the view holds the picture, or none (no gimmick: a terrain's `background`, `docs/battle-handlers.md`). The scenery goes to black, the picture changes, the scenery comes back; at once with battle animations off |
| 7 animation next | the move, 1 to keep the message on screen | holds the sprite and the HP box back until sub-op 8; empties the message window unless told to keep it |
| 8 animation | the move (0: none), the size from its end on (4096ths, 0: no change) | plays it and shows the changes |

The move screen offers a kind until the server's "started" arrives, so a
gimmick a mod refused can be chosen again.

### The gimmick step

The server runs the gimmick step once per turn, at the first move of the
turn, before Focus Punch's check (`BTL_SERVER_FLOW_ProcPreTurnMoveCheck`).
Switches and items are already done at that point. The step takes every
fight action of the turn with a gimmick kind, in speed order, and for each
one:

1. checks again that the gimmick is allowed (the AI or a link partner
   cannot force one the rules refuse),
2. sends the event `battle.gimmick` (a mod can refuse it),
3. runs the kind's start: battler changes, a message, and the animation
   its table names ("The start animation"),
4. marks the kind used for the trainer.

The step is the same code on every machine of a link battle and in a
recording's replay.

### Battler changes

Every change goes through a server command, so the clients' copies of the
battle and the recordings stay in step:

- **Form:** the game's form change command (0x39) with the stats and types
  of the new form's data.
- **Ability:** the game's set-ability command (0x1F). The old ability's
  handlers go and the new one's come in, as for Skill Swap.
- **Types:** the game's set-types command.
- **Move swap:** a move replaced by another for one use (Z-Move) or for the
  gimmick's length (Max Moves). When the move's turn comes, the game asks
  whether another move runs in its place (`QueryForcedMoveEvent`, the
  question Metronome and Sleep Talk answer); the gimmick answers. The chosen
  move's PP is used, and the power comes from the chosen move by the later
  games' tables (`CalcMovePower`). No command: the clients see the move used.
- **HP scale:** the server's copy is scaled at once, the clients' with
  sub-op 4. The party record keeps the Pokemon's own values: the write-back
  (`WriteBackToParam`), a level gained (`AddExp`) and the client's reload
  (`ReloadFromParam`) unscale and scale again.
- **Type rule:** the Pokemon's original types still count for the
  same-type bonus (Terastallization), and a move of the Tera type that was
  one of them gets twice the power in place of 1.5 times
  (`CalcTypeMatchMultiplier`). Each copy notes its Tera type (the server's
  at the step, a client's with sub-op 1) and takes it again when it comes
  back in (`ReloadAndResetEffects`).

### The start animation

A gimmick has no animation of its own: a Mega Evolution and a Gigantamax
show the game's own change of form (the mosaic of Transform), a Z-Move its
line, a Dynamax its HP box, a Terastallization nothing. A table's `anim`
names a move whose script plays in place of that ("anim, anim_end and
size" below).

The server sends sub-op 7, then the changes as always, then sub-op 8, then
the line. A client that can play the animation holds the picture back from
7 on: its copies change, the sprite and the HP box do not. Sub-op 8 plays
the script on the Pokemon as its own move's (a Substitute steps aside
first), and the sprite and the HP box change where the script says so:

- at **ShowNewForm** (80, `docs/game-tables.md`), a command of eidos's
  own. The game's Transform (144) uses CopyDefenderLookToAttacker (66),
  which takes the picture from the move's target. A gimmick has no target,
  and the command would turn the user into its foe where the script plays as
  a move, so it stays the game's.
- at the script's end where it has no ShowNewForm.

A tint the script has left on the Pokemon (TintPokemon) stays on the new
sprite. (The game's change of sprite drops it: it loads the new palette
plain.)

Each client decides for itself. With battle animations off, with no script
for the move (said once in the log) or in a turn it catches up on, it shows
the gimmick as without `anim`. So partners in a link battle with other
settings or files stay in step, and so does a recording: only the picture
differs.

### Battler handlers

A gimmick can add event handlers to the battler for as long as it lasts,
beside its ability and item handlers: Dynamax's immunity to flinching and
weight moves, Tera's same-type rule. They go when the gimmick ends.

### How long it lasts

- **Battle:** Mega Evolution, Terastallization. Kept on switch-out.
- **Turns:** Dynamax, 3 turns counted at each turn's end
  (`BTL_POKEPARAM_AdvanceTurn` on the server's copy), then the battler
  changes back (sub-op 5). Also ends on switch-out and on fainting (the
  resets, which every copy runs).
- **One move:** Z-Move. Used once it runs: a Pokemon that cannot move that
  turn keeps it.

Dynamax scales max HP and HP by the Pokemon's Dynamax level (the record's
spare word: 150% at level 0, 200% at level 10). A Pokemon that can
Gigantamax takes its Gigantamax form (a `max_moves.txt` species line) for
the Dynamax's length, and its G-Max Move in place of the Max Move of that
type.

### Dynamax's immunities

The later games' rules, for the moves this game has. A mod's move that
works like a listed move (`move_handlers.txt`) counts as it.

| What | Result against a Dynamaxed Pokemon |
|---|---|
| Flinching (a move's chance, Fake Out, King's Rock) | It does not flinch. The damage is done. |
| Low Kick, Grass Knot, Heavy Slam, Heat Crash | "The move was blocked by the power of Dynamax!" |
| Roar, Whirlwind | The same line. It stays in. |
| Dragon Tail, Circle Throw, a Red Card | The damage is done and it stays in. |
| One-hit KO moves | "It doesn't affect X..." |
| Skill Swap, Entrainment | "But it failed!" |
| Disable (also from Cursed Body), Encore, Torment | "But it failed!", or nothing for the ability |
| Destiny Bond | It is not taken down. |

A Dynamaxed Pokemon's Choice item does nothing (no boost, no lock), and
its Sheer Force does nothing. When the Dynamax starts, a Choice lock, an
Encore and a Torment on the Pokemon end. So with Dynamax switched on, the
move screen lets the player choose any move through those three
(`BTL_CLIENT_IsMoveSelectionBlocked`,
`stubs/ov/patch_ov093_btl_client_moves.c`). Taunt, Disable, Heal Block,
Imprison and Gravity still stop a move's choice.

The code: `BTL_SERVER_FLOW_ProcNoEffectChecks` (the moves),
`BTL_SERVER_FLOW_CheckSickImmunity` (the conditions),
`BTL_SERVER_FLOW_RollFlinch`, `BTL_SERVER_FLOW_QueryForceSwitchBlockedEvent`,
and the handlers in `stubs/ov/patch_ov093_hand_*_gimmick.c`. The list of
moves is `bw_gimmick_dyn_blocks` (`sdk/battle_gimmick.c`).

Nothing a gimmick changes reaches the save: at the battle's end the party
gets back its form, ability, moves and max HP, and HP in proportion.
Capture, Transform and the experience screens read the battler as it was
before the gimmick.

### Per-Pokemon data

The box record has room in block B: `spareWord` (32 bits), which the game
reads and writes with its own value id 0x72 (`POKE_TOOL_PARAM_SPARE_WORD`)
and never uses, and `spareBits` (15 bits, kept free).

| Field           | Bits         | Values                                    |
|-----------------|--------------|-------------------------------------------|
| Ability high    | 0-7          | (for mods past ability 255)               |
| Tera type       | 8-12         | type + 1; 0 the table's or species' type  |
| Dynamax level   | 13-16        | 0 to 10: max HP 150% and 5% a level       |
| Gigantamax      | 17           | 1: the Pokemon can Gigantamax             |
| Allowed kinds   | 18-31        | a trainer's member: bit 17 + kind, the gimmicks its trainer may use with it (kinds 1 to 14) |

A Tera type of 0 means "the table's or the species' first type", so every
Pokemon caught before has a Tera type. A game with no mods reads none of
these bits, and a Pokemon traded to it loses nothing it can show. The test
switch `EIDOS_DEBUG_SPARE` sets the word of the party's members.

### Events

- `battle.gimmick` before the start (refusable), with the kind, the
  Pokemon and its trainer.
- `battle.gimmick_end` when it ends (turns out, switch-out, battle end).

### AI

`battle.ai` mods choose a gimmick with the move. With no AI mod, a trainer
uses its gimmick on the first turn it can.

## Layer B: our four as data

eidos reads these tables and ships none (decided 2026-12-10). Each table
is a mod file, `<mod>/eidos/tables/<name>.txt`. `#` starts a
comment. Species and forms are `<species>` or `<species>.<form>`.

### anim, anim_end and size

    anim <move>             # mega.txt, z_moves.txt, max_moves.txt, tera.txt
    anim_end <move>         # max_moves.txt
    size <4096ths>          # max_moves.txt

`anim` is the start animation of the table's gimmick, `anim_end` the one
when a Dynamax ends after its turns. The value is a move with a script, as
in `move_anims.txt`: a base-game move, or a script the mod ships at
`a/0/6/6/<move>`. Without the line, eidos plays none ("The start
animation"). The later line wins, also between mods.

`size` is the size a Dynamaxed Pokemon has for as long as it lasts, 1 to
16384 (4096 is its own size, 6144 one and a half times). Moves that scale
the Pokemon scale it from there. Without it the Pokemon keeps its size.
A start animation ends with `ScalePokemon 14 1 <size> <size> ...`, the same
value, and there is no jump. An end animation starts at the held size, so
it shrinks the Pokemon to `4096 * 4096 / size` (2731 for 6144). With no
animation the Pokemon grows and shrinks in 16 frames, and with battle
animations off at once.

A line of the table can have its own, `anim=<move>`, which wins: a
`mega.txt` line, a Z-Move's line, a Gigantamax line (also `anim_end=` and
`size=`) and a `tera.txt` line.

    anim 900
    6.0 = form=1 item=641
    6.0 = form=2 item=642 anim=901

### mega.txt

    <species>[.<form>] = form=<form> item=<item>
    <species>[.<form>] = form=<form> move=<move>

The Pokemon becomes `form` when it holds `item` (or knows `move`, as
Rayquaza). The form's stats, types and first ability come from the
species' data for that form. A species can have more than one line
(Charizard X and Y).

### z_moves.txt

    type <type> = item=<item> zmove=<move>
    <species>[.<form>] = item=<item> move=<move> zmove=<move>

A type line turns any damaging move of the type into `zmove` while the
Pokemon holds `item`. A species line turns one move of one species into
its own Z-Move. The power comes from the base move by the later games'
table, or from `power=<n>` on the line. A type line's Z-Move is physical or
special as the chosen move is, a species line's as its own record says.

    status <move> = effect=<0..8> [stat=<1..7>] [stages=<1..3>]

A status move of a type line's type runs as itself while the Pokemon
holds the line's item, and before it the user gets the move's Z-Power
effect. eidos has the later games' effect for 190 of this game's status
moves. A `status` line sets the effect of a mod's own move, or changes
one:

| effect | What the user gets |
|---|---|
| 0 | nothing |
| 1 | `stat` rises by `stages` (1 Attack, 2 Defense, 3 Sp. Atk, 4 Sp. Def, 5 Speed, 6 accuracy, 7 evasiveness) |
| 2 | Attack, Defense, Sp. Atk, Sp. Def and Speed rise one stage |
| 3 | its critical-hit ratio rises two stages (as Focus Energy) |
| 4 | its lowered stats go back to normal |
| 5 | its HP is restored in full |
| 6 | the HP of the Pokemon that comes in for it is restored in full |
| 7 | it becomes the centre of attention |
| 8 | Curse: 5 for a Ghost type, Attack one stage for any other |

The lines shown for a stat rise, the critical-hit boost and the heal are
the game's own ("X's Attack rose!"). The reset has the later games' line
("X returned its decreased stats to normal using its Z-Power!").

Effect 6 is a place effect, as Healing Wish's: it waits at the user's
place, and the next Pokemon that comes into it gets its HP back in full
with the game's "X's HP was restored." line. Its status stays, where
Healing Wish cures that too. Effect 7 is Follow Me's hold on the foes'
moves for the turn, with the game's "X became the center of attention!"
line. It does nothing in a single or a rotation battle, as Follow Me.
Both use the game's own event tables (`z_power_effect`,
`stubs/ov/patch_ov093_btl_server_flow_gimmick.c`).

### max_moves.txt

    type <type> = move=<move>
    guard = move=<move>
    <species>[.<form>] = gmax=<form> type=<type> move=<move>

A type line names the Max Move of the type, and a table with one turns
Dynamax on. `guard` names Max Guard, which every status move becomes. A
species line gives a Gigantamax form and the G-Max Move that replaces its
Max Move of one type, for a Pokemon whose record says it can Gigantamax.
A Max Move is physical or special as the chosen move is, and its power
comes from that move by the later games' table (Fighting and Poison moves have their own).

### gimmick_items.txt

    <item> = [tera=<type id>] [dynamax=<1..10>] [gigantamax=on|off|switch]

An item that changes a Pokemon's gimmick values when used on it from the
Bag: `tera` sets its Tera type, `dynamax` raises its Dynamax level by that
much (10 at most), `gigantamax` turns Gigantamax on, off or over. The item's
own data must make it usable on a party Pokemon. It is used up when it
changes something; else the game says "it won't have any effect". It does
nothing to an Egg. The port answers the party screen's check
(`sdk/mod_event_items.c`, after `item.use`, so a mod can refuse first) and
makes the change (`stubs/ov/patch_ov091_plist_demo.c`).

### Trainers and rules

A trainer's member gets its values and the gimmicks its trainer may use
from `eidos/tables/trainer_mons.txt` (`tera=`, `dynamax=`, `gigantamax=`,
`gimmicks=`: `docs/trainer-mons.md`). A rule reads and writes a party or
box Pokemon's values with the state fields `tera_type[m]`,
`dynamax_level[m]` and `gigantamax[m]` (`docs/mod-rules-language.md`), for a
gift or a traded Pokemon at `mon.receive`. A code mod reads and writes the
spare word itself (the state table's `party_get` and `party_set` with field
0x72, the layout above).

### tera.txt

    <species>[.<form>] = type=<type>

A mod with this file turns Terastallization on, even with no line. A line
gives a Tera type the species always has (Ogerpon's masks). Other Pokemon
use the Tera type in their record (to do; until then their species' first
type).

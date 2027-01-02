# Game tables a mod extends

Some game data lives in hardcoded tables in the binary, sized for the
original game with one row per ID. Mods add or override rows using text
files in their `eidos/tables/` directory. eidos merges base and mod rows
into a copy read by the game (`sdk/bw_limits.c`). Later mods override
earlier rows for the same ID. Invalid lines are logged and skipped.

Other files in the same directory: `trainer_mons.txt` ([trainer-mons.md](trainer-mons.md))
and `ability_handlers.txt`, `move_handlers.txt`, `item_handlers.txt`,
`move_kinds.txt` ([battle-handlers.md](battle-handlers.md)).

## Level-up lists and evolutions

Each species and each form with its own stats has a level-up list
(`a/0/1/8/<stats id>`, pairs of move and level up to `FFFF FFFF`). A form
without one uses its species' list. A species without one learns nothing.
For a form that learns nothing, ship a list with only `FFFF FFFF`. The game
has room for 25 moves, further ones are left out.

A species without evolution data (`a/0/1/9/<species>`) does not evolve.

The log names every list that is missing or cut (`sdk/learnsets.c`).

## Text lines

A mod adds or changes game text line by line with `a/0/0/2/<bank>.msg`
files (`<line> = <text>`, format in `sdk/vfs_msg.h`), without shipping the
whole bank. Later mods win per line.

    a/0/0/2/203.msg       572 = Crafty Shield
    a/0/0/2/203.fr.msg    572 = Vigilance

`<bank>.<lang>.msg` (`en`, `fr`, `de`, `it`, `es`) holds lines for that
language's game only. It applies after the mod's `<bank>.msg`, so a line it
lacks keeps the plain file's text. eidos runs the English, French, German,
Italian and Spanish games, which share the same banks and line numbers.

Some lines are whole sentences with a name inside: a move's "used" lines
(bank 13, three per move at `3 × move`: the player's, a wild and a foe's
Pokémon), its name in capitals (bank 286), and an item's article and plural
lines (banks 279 and 280; the article line is empty in every language but
English). The manifest's `lang` (`en`, `fr`, `de`, `it` or `es`; English
when omitted) says which language a mod's plain files are written in. In a
game of another language, eidos makes these lines for the moves and items a
mod adds (moves from 560, items from 627) that have no line in the game's
language: it takes the game's own line of a source entry and swaps in the
mod's name in the game's language (bank 203 or 54, the `.<lang>.msg` line
first). A move's source is the move it works like in `move_handlers.txt`,
else Pound. An item's source is TM95 for a TM, the Flame Plate for a plate,
the Douse Drive for a drive. A move or item a mod adds with no such line at
all, in any language, gets one made the same way.

A Pokémon's Pokédex height and weight lines (banks 245 and 268, at its
Pokédex record: `727 + slot - 715` for an added species or form slot) use
the game language's units: `2'04"` and `15.2 lbs.` in English, `0,7 m` and
`6,9 kg` in French, German, Italian and Spanish. In a game of another
language than the mod's, eidos makes these lines for the mod's slots that
have no line in the game's language, from the height and weight in the
slot's stats record. A slot with no line at all gets one the same way.
Inches and tenths of a pound are rounded to the nearest.

`eidos/tables/text_from.txt` names a move's or an item's source:

    move.572 = 469        # Crafty Shield's lines from Quick Guard's
    item.630 = 17         # item 630's lines from the Potion's

## Replaced sounds

A mod changes a sound of the game without shipping the 51 MB archive: it
has a folder `wb_sound_data.sdat/` with a `sdat.txt` in it and the files the
text names (the lines that add sounds are in `sdk/vfs_sdat.h`).

    replace wavarc WAVE_ARC_PV025 = pikachu.swar
    replace bank   #1351 = message.sbnk
    replace seq    SEQ_BGM_VS_N = battle.sseq
    replace wave   WAVE_SE_WB_MESSAGE:0 = blip.swav

- The third word is one of the game's own entries: its name in the archive,
  or `#<id>`. The cries are the wave archives 1 to 650, by species ID (650 is
  Shaymin's Sky Forme). Use the number for a cry: from species 494 on, the
  number in a cry's name is another one. `#1351` there is the entry, not a
  comment. A comment can follow the file name:
  `replace bank #1351 = message.sbnk   # softer`.
- Only the file changes. The ID, the name, a sequence's volume, priorities
  and player, and a bank's wave archives stay. An added bank or sequence
  that uses the entry plays the new file too.
- `replace wave <wavarc>:<index>` swaps one wave of a wave archive, counted
  from 0. The archive is built from the player's own file, so the mod ships
  only its wave, and two mods can change different waves of one archive.
- Whole files go in first, in load order, then single waves on top of them,
  in load order. When two mods replace the same thing, the later one wins and
  the log names both.
- When a mod brings a whole `wb_sound_data.sdat`, the entries are those of its
  archive. The sounds of a mod that loads before it are left out, and the log
  names both mods: such a mod has to load after it.
- A line with a fault (no such entry or wave, a missing file, a file that is
  not a SWAR, SBNK, SSEQ or SWAV) is left out, and the other lines stand. The
  log names the mod, the line and the reason. A line that does not have the
  form above is an error of the whole `sdat.txt`, as for the lines that add
  sounds: none of the mods' sounds are loaded then.
- An effect or a song may be larger than the game's: the heap it plays from
  grows with it. A cry may not: its wave archive has 23600 bytes (0x5C30) at
  most, the size of the game's largest cry. A line that makes a cry larger is
  left out, and the cry stays the game's (or that of the mod before).

## item_icons.txt

Maps each item's bag icon to its tile member and palette member in a/0/2/5.

    <item id> = <tile member> <palette member>

Items beyond the base game's 627 require raising `limit.items` in the
manifest.

## icon_palette.txt

Sets the palette for a Pokemon's party and box icon using one of the three
icon palettes in a/0/0/7.

    <icon index> = <palette> [<female palette>]

    130 = 2          # Gyarados's icon in palette 2
    593 = 0 1        # palette 0, and palette 1 for the female icon

The icon index is the same n used for the icon's members in a/0/0/7
(`7 + 2n` and `8 + 2n`): the species number, 650 and 651 for eggs, and
alternate forms starting at 652 in the game's internal order. When
omitted, the female palette defaults to the primary palette. The base game
uses palettes 0 to 2 (values 0 to 15 are accepted). Rows beyond the base
game's 712 are preserved for icons added by a later species limit.

## overworld.txt

Gives a field object code (a person or Pokémon in the overworld) a sprite
from a PNG file in the mod, without editing a/0/4/8 or a/0/4/9.

    <code> = <picture.png> [like <code>]

    0x1001 = sprites/youngster.png          # replaces code 0x1001's sprite
    0x3100 = sprites/guard.png like 0x0D    # a new code: 0x0D's row, this sprite

A game code keeps its row (size, shadow, footprints, walking animation)
and gets the new sprite. A new code from `0x3000` to `0x3EFF` needs
`like <code>`: it copies that code's row and starts from its sprite.
A zone's event data places a new code like any other. `like` also works on
a game code, which then takes the other code's row. A later mod's line
for the same code wins. A code no mod adds draws as the game's fallback
code (row 10).

A mod can also add codes in the same range as rows of its own a/0/4/8
appended after the game's 799 (each row holds its code in its first two
bytes), with its sprites in a/0/4/9. eidos finds those rows by that code.
An `overworld.txt` line for such a code replaces its sprite and keeps its
row. Codes from `0x3F00` are eidos's own, and codes from `0x4000` are read
as variables by the game's scripts.

Some zones load their people's sprites ahead from a/0/5/8, which holds a
copy of each listed code's a/0/4/8 row. eidos rewrites those copies from
the final table, so a changed row (from a line here or from a mod's own
a/0/4/8) shows in those zones too. A mod does not need to edit a/0/5/8.

The sprite is built from its template, the code's own or the `like`
code's: the same number of frames of the same size (32 × 32, or 64 × 64
for large ones) and 16 colours. The PNG holds those frames left to right,
then top to bottom, in the order of the template's textures. Any number of
frames per row works as long as the frame count matches. With palette
colours, colour 0 is see-through and colours 0 to 15 are used. Without a
palette, each pixel must be fully see-through or fully opaque, and the
opaque colours (at most 15) are numbered in the order they appear.
Colours are stored at the DS's 5 bits per channel.

Only codes the field draws as flat sprites can be changed. Codes drawn as
3D models or not at all are refused. A line that does not fit is left out
with a message naming the file and line. `EIDOS_OW_EXPORT=<folder>`
(docs/test-switches.md) writes every code's sprite as `<code>.png` in this
layout, so a sheet can start from the game's.

## followers.txt

The first Pokémon of the party walks behind the player on the field. This is
off in the plain game. A mod turns it on with this file:

    following = on

    501 = sprites/501.png                   # the mod's own picture
    501 shiny = sprites/501s.png
    521 female = sprites/521f.png
    550 form 1 = sprites/550b.png like 0x1003
    25 = 0x1019                             # an object code
    151 = none                              # does not follow

`following = on` is all a mod needs. With several mods the last `following`
line decides, `on` or `off`. A mod for both pairs of games has a second copy of
the file in `games/bw2/eidos/tables/` ([mods.md](mods.md)).

The other lines give a species a walking picture, or replace the one it has:

    <species> [form <n>] [male|female] [shiny] = <picture.png> [like <code>] [flies|walks]
    <species> [form <n>] [male|female] [shiny] = <object code> [flies|walks]
    <species> [form <n>] [male|female] [shiny] = none

- The words after the species stand in any order. A line without `form` is for
  form 0, a line without `male` or `female` for both, and a line without
  `shiny` for shiny Pokémon too.
- A picture gets an object code from eidos, so two mods never clash. An object
  code is one of the game's or of the mod's `overworld.txt`, up to `0x3EFF`.
- `flies` is for a picture in the air: the Pokémon makes no splash or ring in
  water and leaves no footprints. `walks` is for one on its feet. Without either
  word eidos goes by the species.
- `none` without a `form` is for every form. A later line for the species
  brings it back.
- For the same species, form, sex and `shiny`, the last mod's line wins.
- A species a mod adds is written with its number, from 715 on ("New species"
  below).

A picture is looked up in this order: a mod's for the form, the game's for the
form, a mod's for form 0, the game's for form 0. A shiny Pokémon takes a mod's
`shiny` picture where there is one, else the normal picture. The games have no
shiny ones. A Pokémon without a picture does not walk along, and no other takes
its place.

A line that cannot be used is left out, and the log names the file, the line
and the reason. `--check-mod` and the Mods tab list these lines too.

### The picture

A picture is made like the one of the object code after `like`, 0x101A
(Pikachu's) when there is none. It has the same number of frames of the same
size, by the rules of `overworld.txt` above. The frames are two from behind, two
from the front and two facing left. The left ones are mirrored for the right,
or two more frames face right.

| `like` | frames | the PNG | of Black's 566 |
|---|---|---|---|
| `0x101A` (Pikachu), or none | 6 of 32 × 32 | 192 × 32 | 394 |
| `0x1000` (Bulbasaur) | 8 of 32 × 32, the last two face right | 256 × 32 | 141 |
| `0x10EF` (Steelix) | 6 of 64 × 64 | 384 × 64 | 31 |

### The games' own pictures

Black and White have pictures for species 1 to 493. Black 2 and White 2 also
have 53 species of Unova. The list is member 0 of `a/2/1/1` in Black and White
and of `a/2/0/8` in Black 2 and White 2. It is an array of records of 8 bytes
with no header, four little-endian u16 each:

| offset | value |
|---|---|
| 0 | species |
| 2 | sex: 0 male, 1 female, 2 either |
| 4 | form |
| 6 | object code, from `0x1000` |

Black and White have 566 records, Black 2 and White 2 have 620. The object
code's row is in the parameter table, member 0 of `a/0/4/8` (`a/0/4/7` in Black
2 and White 2): a u32 with the number of rows, then rows of 0x1C bytes. The u16
at 0x00 is the code, the u16 at 0x10 the sprite's member in `a/0/4/9` (`a/0/4/8`
in Black 2 and White 2).

Each game uses its own list only. A Pokémon of Unova that the running game has no
picture of follows when a mod brings one.

### How it moves

This is the same for every mod (`sdk/follow.c`):

- It is the first Pokémon that is not an Egg and has not fainted.
- It takes the player's own steps, one behind, at the player's speed. It jumps
  the same ledges and catches up afterwards.
- When the player turns back onto its cell, it lets the player pass and is
  behind the player again with the next step.
- After a door, a warp or a loaded save, it steps out from behind the player
  at the player's first step.
- It stands still while a menu, a talk or a scene is open. When a scene moves
  the player, it fades out and comes back at the player's next own step.
- It is away while the player cycles, surfs or dives, and in the Union Room.
- It blocks nobody, cannot be talked to and is never written into the save.

## machine_moves.txt

Sets the move each TM and HM teaches.

    TM35 = 53        # TM35 teaches Flamethrower
    HM03 = 57
    TM96 = 605       # a TM a mod adds

Keys are `TM01` to `TM95`, `HM01` to `HM06`, or custom TMs `TM96` to `TM122`
(see `machine_items.txt`). Values are move IDs up to `limit.moves`. The Bag
and move-teaching screens show the assigned move. Item descriptions are
separate: update the TM's description in the item text when changing its
move. TM and HM compatibility is set in each species' data.

## machine_items.txt

Maps each custom TM to an item ID.

    TM96 = 627

Keys are `TM96` to `TM122`. Values are custom item IDs (627 up to
`limit.items`) assigned to the TM pocket in the item data, like base TMs.
The taught move comes from `machine_moves.txt`. A species can learn the TM
when bit `TM number + 5` of its machine compatibility bitfield is set
(`TM96` is bit 101, `TM122` is bit 127). The Bag lists custom TMs by number
after base TMs and before HMs, and both the Bag and shops display their TM
number. Custom TMs are never HMs. While a mod adds TMs, the TM pocket
holds all 27 alongside the 101 base TMs and HMs. The save's own pocket
keeps only the base machines. eidos stores each custom TM the player has
in a file of the mod that adds it, beside the save
(`saves/mods/<mod folder>.bag/`), written with each game save. With the
mod off, the save's bag shows only the base machines.

## shops.txt

Sets shop inventories and Battle Subway BP prize lists.

    mart.5 = 1 2 3 50          # the Poke Mart with eight badges
    bp.1 = 50:48 213:32        # a BP prize list, each item with its price

A `mart` list is one of the game's 26 shop lists (0 to 25). Each item sells
at its price from the item data, minus any Pass Power discount. The Poke
Mart main clerk selects lists 0 to 5 by badge count: list 0 at 0 badges,
list 1 at 1 or 2, list 2 at 3 or 4, list 3 at 5 or 6, list 4 at 7, and
list 5 at 8. Lists 6 to 25 cover other clerks, such as second Mart counters
and department store floors. A `bp` list is one of the 3 Battle Subway prize
lists and sets each item's price in BP. Each list holds up to 40 items.
Omitted lists keep their base-game inventories.

## item_heal.txt

Sets how much HP an item heals past what its item record can hold.

    600 = hp=500                 # a bag item that heals 500 HP
    601 = hp=1/3                 # a third of the Pokemon's max HP
    602 = hp=full
    155 = held_hp=300            # Oran Berry, held, heals 300 HP

The item record holds the HP an item restores in one byte: 1 to 252 HP, with
253, 254 and 255 for a quarter, a half and all of the Pokemon's HP. A held
berry's fixed heal is its hold effect parameter, 1 to 255. `hp` (1 to 65535,
`1/2` to `1/16` of max HP, or `full`) replaces the record's amount when the
item is used from the Bag in battle or on a party member, and when it
revives. The item still needs its HP-restore or revive flag in the record.
`held_hp` (1 to 65535) replaces the amount of a held item that heals a fixed
amount when eaten (the Oran Berry's handler, or an item that works like it in
`item_handlers.txt`). An item never heals more than the HP the Pokemon is
missing. Omitted items keep their record's amounts.

## pickup.txt

Replaces items a Pokemon with Pickup may find (eidos 0.3.2 or later).

    common.3 = 288               # the third common item: a Great Ball's place
    rare.1 = 53

A roll of 0 to 97 takes one of the 18 common items, 98 and 99 one of the 11
rare ones. The Pokemon's level picks the window: at level 1 to 10 the roll
chooses among `common.1` to `common.9` and `rare.1` to `rare.2`, and each ten
levels move both windows up by one, to `common.10` to `common.18` and `rare.10`
to `rare.11` from level 91 on. The chance of each place in the window is the
game's. Omitted places keep their item.

## special_spots.txt

The special spots of the field: shaking grass, dust clouds, rippling water and
the shadows on bridges (eidos 0.3.2 or later).

    steps = 0                    # steps before a spot is rolled for
    chance = 100                 # percent, or x200: twice the place's own
    dust = 72, 73, 74, 75        # what a dust cloud holds 85% of the time
    dust.rare = 80 81 82 83 84 85 107 108 109 238     # 10%
    dust.last = 229              # 5%
    shadow = 565 566 567 568 569 570                  # 90%
    shadow.rare = 571            # 10%

`steps` (0 to 65535) and `chance` (0 to 100) hold in every place. With `steps =
0` and `chance = 100` a spot appears at each step while there is none. `chance =
xN` takes N percent of the place's own chance. In Black 2 and White 2 the Pass
Powers still raise the result. A list holds 1 to 64 items, one as likely as the
next: name an item twice to make it twice as likely. Dust clouds in the zones of
Black 2 and White 2 that hold shards keep them.

## species_abilities.txt

Gives a species or a form abilities past 255, which its stats record
(a/0/1/6) has no room for (eidos 0.3.2 or later).

    700 = 300 0 301              # first, second (0 none), hidden
    6.1 = 256 0 0                # a form: Charizard's first added form

Ability IDs are 0 to 65534. IDs up to 254 still belong in the stats record;
255 is the game's "none" in several places, so added abilities go on at 256. A
line replaces all three. A form without a line keeps its record's, not the
species' line. Several lines for the same species are asked in their order, each
with a condition but the last: the first that holds counts.

    25 = 9 0 31 if=[setting.hidden_abilities == 1]
    25 = 9 0 0

`if=[...]` is the condition of the handler tables (`docs/battle-handlers.md`),
with the mod's own `setting.` and `state.`. It is asked when a Pokemon's record
is read, so a Pokemon that is made afterwards gets its ability by it, and one
that has its ability already keeps it. An ability past 255 takes its lines in `ability_handlers.txt`
and its name and description (banks 182 and 183) like any other.

In the save such a Pokemon keeps the number's low byte where the game has it
and the high byte in bits the game never reads. Without eidos or without the
mod it shows the ability of the low byte alone (300 is then 44).

## weathers.txt

Weathers of a mod's own, for battles (eidos 0.3.2 or later).

    snow = hail calm start=@flakes end=@melts code defense_stat
    6 = rain strong start=302 end=303 code move_fails   # heavy rain
    7 = none strong start=304 end=305 code affinity     # strong winds

A weather is a name (letters, digits and `_`), or a number of 5 to 63, the same in
every mod that means the same weather. A name gets a number of its own when the
mods load. After it comes the game's weather it counts as, which the game's own code goes by
(Blizzard never misses in a weather that counts as hail, Weather Ball is Ice):
`sun`, `rain`, `hail`, `sand`, or `none`.

| Word | |
|---|---|
| `strong` | only another `strong` weather takes its place. Moves and abilities that bring a game weather fail |
| `calm` | it hurts nobody |
| `start=<line>`, `end=<line>` | its lines, by their number in the battle's text (`a/0/0/2`, bank 15 of Black and White), or `@` and a name of `battle_text.txt`. `-1` or nothing: the game's own line of the weather it counts as. `-2`: no line |
| `code <event> ...` | the battle events its rules answer while it is up, last on the line. In a `battle.code` rule `event.kind` is 7 and `event.id` its number |

A rule starts one with `battle weather <name or number>, <turns>` (0 turns: no end) and
ends any weather with `battle weather_end`. `battle_weather` is the weather it
counts as, `battle_weather_id` its own number, `weather.snow` the number of a name. One that counts as `none` has no
turns: it stays until a rule ends it.

## terrains.txt

Terrains of a mod's own, for battles (eidos 0.3.2 or later). One at a time is up, eidos's four included.

    volcanic = start=@glow end=@fade blocked=@shielded background=12 scroll=20,0 power=fire:1.3 taken=water:0.5
        hurt=16 spare=fire,rock block=sleep,freeze code turn_end

(on one line). Left stands its name: letters, digits and `_`, a letter first.

| Word | |
|---|---|
| `turns=<n>` | how long it stays, 5 without it. 0: until something ends it |
| `affects=grounded`, `affects=all` | `all`: Pokemon in the air too |
| `power=<type>:<factor>,...` | the power of moves of that type, by a Pokemon it affects. 0.1 to 4, up to 8 types |
| `taken=<type>:<factor>,...` | the damage of moves of that type to one it affects |
| `heal=<n>`, `hurt=<n>` | at each turn's end 1/n of the HP |
| `spare=<type>,...` | types it does not hurt |
| `block=<word>,...` | `sleep`, `freeze`, `burn`, `paralysis`, `poison`, `status` (those five), `confusion`, `infatuation`, `drowsy`, and `priority`: another side's moves of raised priority |
| `start`, `end`, `blocked`, `hurts` | its lines: `@` and a name of `battle_text.txt`, or a number as in weathers.txt |
| `background=<n>`, `scroll=<x>,<y>` | as in `docs/battle-handlers.md`, "A terrain's background" |
| `code <event> ...` | the battle events its rules answer while it is up, last on the line. In a `battle.code` rule `event.kind` is 8 and `event.id` its number |

Where a terrain is named: `start_terrain terrain=volcanic` and `while=volcanic` in the handler tables,
`do battle terrain volcanic, 5` and `battle_terrain == terrain.volcanic` in rules, and the preview's `scene`.

## battle_text.txt

A mod's own lines for the battle's message window (eidos 0.3.2 or later).

    glow = {mon} sets\nthe field aglow!
    glow.de = {mon} bringt\ndas Feld zum Glühen!

Left stands a name, with `.en`, `.fr`, `.de`, `.it` or `.es` for that language alone. Every player reads a line in the
language of their own game, else the one without a language. `\n` starts the second line, `{mon}` is the Pokemon and
`{move}` the move it is about, `{{` one brace. A terrain's `end` has neither.

Tables name a line with `@glow`, rules with `battle_text.glow`: `do battle line 0, battle_text.glow, event.owner`.

## evolutions.txt

Evolutions the game's seven rows a species (a/0/1/9) have no place or no method
for (eidos 0.3.2 or later). One evolution a line, several lines for a species.

    133 = 765 level happiness=220 knows_type=fairy     # any level-up
    704 = 705 level=40 rain                            # from level 40
    848 = 849.1 level=30 nature=1,5,7,10,12,15,16      # into a form
    52.2 = 863 level=28                                # from one form alone
    25 = 26.1 item=83 zone=100,101

    585.1 = none                                       # this form does not evolve

Left: the species, with `.<form>` for one form alone. Right: the target, with
`.<form>` (0 without), then exactly one trigger and any conditions, which must
all hold. `none` in the place of the target: the game's own evolutions do not
count while the line holds, the mods' lines do. It may go without a trigger, for
all of them.

| Trigger | |
|---|---|
| `level`, `level=<n>` | a level-up, from level n on |
| `trade`, `trade=<species>` | a trade, for that species |
| `item=<id>` | the item is used on it |

| Condition | |
|---|---|
| `happiness=<n>` | n or more |
| `knows=<move>`, `knows_type=<type>` | a move, or a move of a type |
| `hold=<item>` | holds the item, which is used up |
| `day`, `night`, `hour=<from>-<to>` | the time, as the game's own evolutions; `hour=20-4` goes past midnight |
| `male`, `female`, `nature=<list>` | |
| `party=<species>`, `party_type=<type>` | in the party |
| `rain` | it rains where the player is |
| `zone=<list>` | the player is in one of the zones |
| `steps=<n>` | walked with it first in the party |
| `used=<move>:<times>` | it has used the move that often in battle |
| `ko=<species>:<times>` | it has knocked out that many of the species |
| `crits=<n>` | critical hits in the last battle |
| `damage_taken=<n>` | it has lost at least that much HP now |
| `recoil=<n>` | HP its own moves cost it since it last fainted |
| `bag=<item>:<n>`, `pay=<item>:<n>` | the Bag holds that many; `pay` uses them up when it evolves. One of the two a line |
| `moon=full` | a full moon, by the clock |
| `coop` | another player is in the game |
| `partner` | a partner trainer fought beside the player in the last battle |
| `upside_down`, `spin`, `spin=left`, `spin=right` | the device is turned over or spun. Without a sensor for it: hold L and Down, or L and Left or Right, as the battle ends or the item is used |
| `chance=<percent>` | of the Pokémon's own number: the same Pokémon always gives the same answer |

Types are names or numbers, lists have commas. The lines are tried before the
game's rows, top to bottom, a later mod's first. An Egg does not evolve, and an
Everstone stops all but an item. A rule on `mon.evolve` still runs after them.

## grottoes.txt

The Hidden Grottoes of Black 2 and White 2 (eidos 0.3.2 or later). Black and
White do not read it.

    steps = 1                    # every how many steps an empty one may fill (256)
    chance = 100                 # the percentage it fills then (5)
    all = 1 1 1 0 0 0 0 0 0 0 0  # the eleven kinds' weights, in every grotto
    4 = 0 0 1 0 0 0 0 0 0 0 1    # grotto 4 alone

The Pass Powers still raise `chance`. Each of the 20 grottoes, 0 to 19, has
eleven kinds of content: 0 to 2 are its Pokemon, 3 to 6 its items in balls and 7
to 10 its hidden items. Their weights are 0 to 1000, and only how they compare
counts: the sum need not be 100. The game's own are `1 4 15 1 4 10 25 1 4 10 25`
in every grotto. A
grotto's own line wins over `all`. Omitted keys keep the game's numbers.

## balls.txt

Makes an item a Poke Ball of its own, or tunes one of the game's balls.

    <item> = <base ball item> [ball=<26..255>] [key=value ...]

    630 = 3 ball=26                          # works like the Great Ball
    631 = 6 ball=27 ratio=4 type=fire type.2=grass
    632 = 10 ball=28 per_turn=0.5 ratio=5    # a faster Timer Ball
    633 = 3 ball=29 particles=733,734,735,736,737,738 sprite=165,166 icon=172,173
    634 = 14 ball=30 friendship=200          # heals, and starts at 200 friendship
    3 = 3 ratio=1.75                         # the game's Great Ball, tuned

The base is one of the game's 25 ball items (1 to 16, 492 to 499, 576): the
ball the item works like. An added item needs `ball`, the ball id its caught
Pokemon keep (the game's balls are 1 to 25; the box record holds one byte).
The Pokemon keeps the id in a trade, the box and the day care. A line for a
game ball has no `ball`. The item also needs its record (a/0/2/4) with the
Poke Balls pocket, as a copy of the base's has, and `limit.items` when it is
past the game's items.

The battle Bag puts each item in its pockets by a table with one byte per
item (a/2/3/2 member 0), the same bits as the record's battle pockets. The
game's table ends at its last item, so eidos makes it as long as
`limit.items` and takes the bytes of every item past its end from that
item's record. This applies to any item a mod adds, not only balls. A mod
that ships its own table keeps it, and only the items past its end are
added.

The catch keys, by base:

| Base | Rule | Keys (the game's value) |
|---|---|---|
| 1 Master Ball | always catches, three shakes | none |
| 2 Ultra Ball, 3 Great Ball | always | `ratio` (2.0, 1.5) |
| 6 Net Ball | on a Pokemon of `type` or `type.2` | `ratio` (3.0), `type` (water), `type.2` (bug) |
| 7 Dive Ball | a fishing encounter, or the battle's ground attribute 6 | `ratio` (3.5) |
| 8 Nest Ball | below `level`: (41 - level) / 10 | `ratio`, the most (4.0), `level` (30) |
| 9 Repeat Ball | a species the Pokedex has caught | `ratio` (3.0) |
| 10 Timer Ball | 1 + `per_turn` each turn | `ratio`, the most (4.0), `per_turn` (0.3) |
| 13 Dusk Ball | on battle backgrounds 4 and 5 at any time, or at night (time zones 3 and 4) on the backgrounds the game lists for it | `ratio` (3.5) |
| 15 Quick Ball | while the turn count is below `turns` | `ratio` (5.0), `turns` (1) |
| any other | always | `ratio` (1.0) |

`ratio` and `per_turn` are 0.1 to 255 (`per_turn` from 0). `type` takes a
type name, an added type's `name` from `types.txt`, or a type number.
`level` is 1 to 101 and `turns` 1 to 255. A key the base has no place for is
refused.

The keys every ball takes:

| Key | Values | What it does (the default) |
|---|---|---|
| `heal` | 0 or 1 | full HP and no status on the catch (1 for the Heal Ball, 0 for others) |
| `friendship` | 0 to 255 | the caught Pokemon's friendship (no change). The game has no such ball: eidos's own |
| `friendship_bonus` | 0 to 10 | added to each friendship gain (1 for the Luxury Ball, 0 for others) |
| `particles` | six a/0/0/6 members | the throw, opening and send-out particles, in key order: 3, 0x1D, 0x2E, 0x2F, 0x30, 0x31 |
| `sprite` | two a/0/9/5 members | the 2D ball that shakes after the throw: character file, palette |
| `icon` | two a/0/8/3 members | the ball in the summary and the trade screen: palette, character file |

A file key a line does not give is the base's file. The base's files, by
its ball id b (1 to 25):

- a/0/0/6: 3 + (b - 1); 0x1D + (b - 1), except balls 16 to 24, which use
  the Poke Ball's 0x20, and ball 25, which uses 0x2D; 0x2E + 4 × (b - 1) and
  the next three.
- a/0/9/5: character 0x81 + 2 × s and palette 0x82 + 2 × s, where s is b,
  or 17 for ball 25 (17 slots). The cell 0x81 and animation 0x82 are shared.
- a/0/8/3: palette 0x56 + b and character file 0x6F + b.

A new ball's own files are copies of these, as new members past each
archive's end. The game picks no sound by ball, and Black and White have no
ball seals.

A later mod's line for the same item replaces an earlier one. Two items
that take the same `ball` id: the later line keeps it. A line whose base is
not a game ball, or an added item with no `ball`, is said in the log and
left out. A Pokemon in a ball id that no line gives (its mod is off) shows
the Poke Ball's files and has no ball effects.

## move_anims.txt

Maps a move to a base-game move's battle animation.

    53 = 85          # Flamethrower plays Thunderbolt's animation
    600 = 236        # a new move (Moonblast) plays Moonlight's

The value is a move ID with an animation script: a base-game move (1 to 559) or a move whose script a mod provides. Mods can supply a battle animation script for any move, including custom moves, at `a/0/6/6/<move id>` (in the game's raw battle effect script format), for every move up to `limit.moves`. A move's animation resolves in order: its `move_anims.txt` entry, its own script (base-game or mod-supplied), the script of the base move in `move_handlers.txt`, and finally Pound. Scripts reference shared battle effects (a/0/6/7) as `0x231 + n`, preserving the base game's numbering. Custom sound effects added to the sound archive play on the player specified by their sequence.

A few game moves get special handling while their animation plays: Transform, Mirror Move and Nature Power keep the HP gauges shown, and they and Future Sight and Doom Desire (on the hit turn) skip the Substitute doll swap. Baton Pass leaves the doll away, Ally Switch resets the user's sprite, and Tailwind places its particles per side. A new move gets the handling of the game move its `move_handlers.txt` line names, whatever script it plays. A new move with no base line gets the handling of the game move whose script it plays, or none for a script of its own. A game move keeps its own handling.

A move's script plays the variant its turn picks: 0, or 1 on a two-turn move's strike turn, or the value the base's handler sets (Weather Ball 0 to 4 by weather, Techno Blast 0 to 4 by the game's drives and the type number for an added type's drive: 17 on, Judgment the type number of its plate: 0 to 16, and 17 on for added types). A script with fewer variants plays variant 0, so the game's Judgment script (449, one variant) plays the same look for every type, and a mod's 449 with a variant per type gives each type its own (variant 17 is type 17).

A script that scrolls its effect background sideways needs a picture that fills the layer. The layer is 512 pixels wide and wraps round. A picture made for one screen (files 0, 3, 60 and 75 of `a/0/9/5`, for example) fills half of it and leaves the other half empty, so black comes in from the side, on the DS too. These base-game pictures fill all 512: 12, 15, 18, 21, 24, 27, 33, 63, 66, 84, 87, 90, 96 and 102.

Mods add members past the game's counts to every archive an animation reads: move scripts (`a/0/6/6`, 601), shared effects (`a/0/6/7`, 98), particle files (`a/0/0/6`, 733; `.spa`), effect backgrounds and cell actors (`a/0/9/5`, 165), and sounds (`wb_sound_data.sdat/sdat.txt`). A particle file gets a work area of its own size (the game's files use 0x4800 bytes) and may hold any number of textures (the game's hold up to 64). A script may hold up to 64 particle files at once (the game's 16) and cell actors in slots 0 to 5 (the game's 0 to 3; the battle's OBJ palette has room for six). Texture memory stays the DS's (128 KB of textures, 16 KB of palettes for the battle), shared by every loaded file. A sound effect may be larger than its player's heap (10200 bytes for players 1, 2, 3 and 5, 2000 for player 4): the player's heap grows to fit the largest mod sound on it, and the sound heap grows with it, so the game's own sounds and music keep their room.

### Effect script commands of eidos

Scripts can use these commands past the game's 78 (0 to 77):

| Id | Name | Arguments | What it does |
|---|---|---|---|
| 78 | PlaySoundByName | name, slot, pan, delay, pitch, volume, modDepth, modSpeed | Plays the sound sequence named `<mod>:<seq>` (a `seq` of a mod's `sdat.txt`). `<mod>` is the mod's `name` (else its folder's name) with every character other than a letter, a digit, `_`, `-` and `.` changed to `_`: a mod named `Fairy Type` has `Fairy_Type:zap`, and `Fairy Type:zap` finds it too. When two mods give the same key, the later one in load order uses `<key>_2`. `name` is the byte offset of the NUL-terminated name from the end of the command, like a jump offset. The other arguments are PlaySoundEffect's (52), without its last unused word. An unknown name plays nothing. |
| 79 | ParticleColor | file, source, value | Colors every emitter of the loaded particle file `file` (a key, as LoadParticles takes it), including emitters it starts later, until the file is unloaded or the script ends. The color multiplies each particle's own colors (header color, color animation, children), as the emitter color does in the game, where it is always white: white and grey particles take the color, and colored ones darken toward it. `source` 0: `value` is the color (BGR555, `7FFF` white removes the tint). 1: the color of the type numbered by the script's variant (Judgment's variant is its type, and so is Techno Blast's from 17 on; its variants 1 to 4 are the game's drives, so give those source 2 with the drive's type). 2: the color of type `value`. 3: the color of the type of the move whose animation plays (its move data type). |
| 80 | ShowNewForm | none | In a gimmick's animation (`anim`, `docs/battle-gimmicks.md`), the Pokemon takes its new look here: the sprite of its new form and its HP box. The Pokemon is not drawn for the two frames its files load in, as in the game's own form changes, so use it while an effect covers the Pokemon. The new sprite has the tint and the size the script has put on it. A script without it shows the new look at its end. In any other animation the command does nothing. |

A type's color is its `types.txt` `color`. Without one, a base-game type's color is the base shade of its battle move button (color 8 of palette row 0 of its `a/0/1/1` member, read at run time, so a mod's button palette changes it too): Normal `6B5A`, Fighting `0978`, Flying `7E2F`, Poison `6113`, Ground `0E37`, Rock `29F2`, Bug `0E93`, Ghost `494B`, Steel `6AFA`, Fire `14DF`, Water `7DE4`, Grass `12C5`, Electric `171F`, Psychic `351F`, Ice `7F09`, Dragon `7D2B`, Dark `252E` (BGR555). An added type without `color` uses its first `colors` entry.

A mod's sound numbers depend on the mods loaded, so scripts name a mod's sounds. Game sounds keep their numbers: play them with PlaySoundEffect (52). A sound effect loads its bank, wave archives and sequence into its player's memory: 10200 bytes for players 1, 2, 3 and 5, 2000 for player 4. A larger one does not play.

To preview an animation, run eidos with `--preview-move <move id>` (and
optionally `--preview-species <attacker> <defender>`, defaulting to
Pikachu attacking Patrat). It loads a copy of the profile's save without
modifying the original, opens a battle, and loops the animation until
the window closes. No turns execute and no damage is dealt. An unknown
move ID exits with code 2 and prints an error to stderr. The preview, like
`--test-saves`, opens in the layout the player last played in (one screen,
or two screens stacked or side by side), unless `--layout` or
`--two-screens` names one.

## particles.txt

Sets how many emitters and particles a battle particle file (a member of `a/0/0/6`) can have live at once.

    733 = emitters 48 particles 4000
    734 = particles 600          # emitters stay 24

A file's particle system holds 24 live emitters and 200 live particles (the base game's counts for every file). All emitters of the file share the particle pool with their children. When a pool is full, an emitter start does nothing and a new particle is not made. `emitters` is 1 to 1000 and `particles` is 1 to 10000. A value below the base game's count uses the base game's count. A file with no line keeps 24 and 200. A later mod's line for the same file replaces an earlier one.

## Testing a mod on its own saves

`eidos --test-saves <folder>` runs the game with saves, per-save mod files, and settings in `<folder>` instead of the profile. The first run copies the profile's save (the one `--preview-move` uses), its per-save mod files, and settings into `<folder>`, or starts a new game if the profile has no save. Later runs continue the save in `<folder>`, carrying one playthrough across mod edits. Profile saves are never modified.

## New species

Mods add species past 649 by raising `limit.species` (up to 2047) in the
manifest. Species IDs 650 to 714 are unused because the base game's
archives store eggs and alternate forms at those positions. An ID from
715 onward counts as a species once a mod provides its stats record
(a/0/1/6 member), unless it is a form's stats slot. Each alternate form of an added species uses the stats
slot `formStatsIndex + form - 1`, also starting at 715. A form's sprites, icon, and icon palette row follow its slot (sprites at `slot × 20` in a/0/0/4, icons at `slot × 2 + 7` in a/0/0/7). A palette-only form (`formSpriteShared`) keeps its species' sprites and uses its slot's palettes (`slot × 20 + 18` and `+ 19`). A form's stats record keeps its species' form count (`formCount`), as the base game's form records do, and sets `formStatsIndex` and `formSpriteIndex` to 0. The Pokedex page shows the first form in place of a form its own record does not count.

Pokedex form names, heights, and weights (banks 244, 245, and 268 of
a/0/0/2) are indexed by Pokedex record. Base species use their species ID,
and base forms use records 651 to 726. An added species or form slot uses
record `727 + (ID - 715)`. This includes the forms of a base species that a
mod moves to its own slots. Species names, categories, and entries use the
species ID.

The Pokedex lists every form of a species whose forms are at a mod's slots
(`formStatsIndex` from 715), up to 64 forms. The game's form page holds
64 entries, one for each form in each color seen, so a species with more
than 32 forms seen in both colors lists its first 64 entries. Seen flags
of forms past 64 are still kept. Each form shows its own
pictures, types (its stats record), height, weight, and name (the bank 244
line of its record). Other base species keep the base game's form list:
Arceus and Genesect show one form. A form is marked as seen when the player
sees or catches a Pokemon in that form, or gives Arceus a plate or Genesect
a drive in the party or the PC Box.

Added archive members must use the same compression as the base game's
member in the same slot.

The save's Pokedex holds 672 species and the forms of the base game's form
list. eidos stores seen and caught flags for later species, and the seen
and shown flags of forms the save has no room for, in one file per mod
beside each save (`saves/mods/<mod folder>.dex/`), keeping the save valid
for the base game and other tools. A form's flags go to the file of the
mod that ships its species' stats record. A new game resets these files to
empty.

A Pokemon's record keeps forms 0 to 31. A Pokemon in form 32 or higher (up
to 255) keeps form 0 in its record, and eidos keeps the real form in the
same file, keyed by the Pokemon's personality value and trainer ID. Every
screen, the battle, and the Pokedex see the real form. With the mod off,
the Pokemon is in form 0. A Pokemon traded to another game and a battle
video keep form 0.

Hall of Fame entries and Musical photos do not hold forms 32 and higher
yet: such a member can show the wrong form there.

## wild_forms.txt

Sets the form of a wild encounter slot.

    77.grass.3 = 40                  # table 77, grass slot 3: form 40
    77.surf.* = 33                   # every surf slot of table 77
    12.fishing.0 = 2 season=winter   # in winter only

A slot of an encounter table (a/1/2/6, one member per table) keeps the form
in 5 bits, and 31 there means a random form, so the table itself names forms
0 to 30 only. A line gives a slot any form from 0 to 255. The key is the
table (the a/1/2/6 member a zone names), the slot group (`grass`,
`doubleGrass`, `shakingGrass`, `surf`, `surfRipple`, `fishing`,
`fishingRipple`), and the slot (0 to 11 in the grass groups, 0 to 4 in the
others, or `*` for every slot of the group). `season` (`spring`, `summer`,
`autumn`, `winter`, or 0 to 3) limits the line to one season. A line for
the season wins over a line without one, whatever their order or slot form
(in winter, `77.grass.* = 5 season=winter` wins over `77.grass.3 = 40`).
`*` stands for one line per slot of the group, not a weaker default: between
two lines for the same slot and season, the later line in the file wins
(`77.grass.3 = 40` then `77.grass.* = 33` gives slot 3 form 33). The slot's species and levels stay
the table's. A form the species does not have gives form 0, as in the base
game. Magnet Pull and Static read the types of the line's form. A later
mod's line for the same slot and season wins.

A wild battle a script starts (`WildBattle`, command 376) takes the form from
its third number, the flags: add `form * 512`, for forms 0 to 31. The base
game leaves those bits at 0.

A wild Pokémon, or one a script gives, in a form whose stats slot a mod adds
has the ability of that form. The base game's own forms are unchanged: a wild
blue-striped Basculin has the red-striped form's ability, as on the DS.

## regional_dex.txt

Sets a species' Unova Pokedex membership and number.

    715 = unova      # in the Unova Pokedex, numbered after the last one
    716 = 157        # a number of its own
    717 = none       # not in the Unova Pokedex

`unova` assigns numbers after the highest number in the table, in species
ID order. Numbers start at 0 (Victini) and set the Unova Pokedex order.
Omitted base-game species keep their original numbers. Added species are
excluded from the Unova Pokedex until assigned a number or `unova`.

## pokedex.txt

Sets Pokedex search fields stored outside species data.

    715 = shape 3 letter 21
    716.1 = shape 5      # form 1

`shape` sets the body shape filter (0 to 13) for a species or one of its
forms. `letter` sets the letter group of the species' name for name
search (A is 0, Z is 25). Omitted values keep their base-game defaults.
For an added species, an omitted `letter` defaults to the first letter of
its name, and an omitted `shape` matches no shape. An added form without
a `shape` inherits its species' shape.

## cries.txt

Sets the cry for a species or form.

    715 = 25         # Pikachu's cry
    716.1 = 134      # form 1 plays Vaporeon's cry
    717 = My Mod:yveltal            # a wave archive the mod adds
    718 = WAVE_ARC_PV133            # Eevee's cry, by name

The value is a wave archive in the sound archive: its ID (a base-game species' cry has its species ID) or its name. `<mod>:<name>` is a `wavarc` line of a mod's `sdat.txt` (`sdk/vfs_sdat.h`), with the mod's `name` or its folder's. A name without a colon is the archive's own. Use names for added cries: their IDs change with the mods that are loaded. A line with a name that is not there is left out, with a line in the log.

A cry is a wave archive with one 8-bit PCM wave and no loop, 23600 bytes (0x5C30) at most, the size of the game's largest cry (Jynx's) and of the buffer it plays from. The limit is the whole file: 64 bytes are the archive's head and 12 the wave's, so one wave has 23524 samples at most. The format is not checked: another one plays as noise. A larger one, or one without a whole wave, is not played: the species keeps the base game's cry, or has none when it is an added one, with a line in the log.

Omitted forms inherit their species' cry. Omitted base-game species keep their own cries. Omitted added species play no cry.

## trainer_sprites.txt

Maps trainer classes (vanilla or added, lifting Black/White's 0x69 cap) to front or back sprite graphic indices (8 archive members per graphic in `a/0/7/2` / `a/0/7/3` in Black/White, `a/0/7/1` / `a/0/7/2` in Black 2/White 2).

    106 = 106        # trainer class 106 uses front graphic 106
    back.0 = 12      # male player uses back graphic 12

A later mod overrides an earlier one. For runtime switching (e.g. multiple playable characters), rules can also write `player_back_sprite` and `player_front_sprite`.

## type_chart.txt

Sets type effectiveness for each attacking type against each defending type.

    12 = 8                           # Electric hits Normal for double
    9 = 4 4 4 4 4 2 8 4 8 2 2 8 4 4 8 2 4    # Fire's base-game line in full

The ID is the attacking type (0 Normal to 16 Dark, in game order: Normal, Fighting, Flying, Poison, Ground, Rock, Bug, Ghost, Steel, Fire, Water, Grass, Electric, Psychic, Ice, Dragon, Dark). Values are effectiveness codes against each defending type in the same order: 0 (no effect), 2 (not very effective), 4 (normal), 8 (super effective). A shorter line changes only the defending types it reaches. Omitted types keep their base-game values. Later mods override earlier ones per value. With added types (`limit.types`, below), lines and values run up to the last type, and every pair with an added type defaults to 4.

## New types

Mods add types past the base game's 17 by raising `limit.types` (up to 30) in the manifest (`limit.types = 17` adds type 17). Type 31 is reserved internally for "no type", so 30 is the maximum. Each added type requires a name at line `<type>` of text bank 199 (`a/0/0/2/199.msg`), matchups in `type_chart.txt`, and graphics and colors in `types.txt`. Added types appear in battles, the Bag's TM pocket, the Summary screen, the PC Box, the Pokédex (entry pages, registration, and search), the battle party list, and the Move Reminder.

## types.txt

Defines each added type's graphics and colors.

    17 = name fairy icon 172 colors F6A5D5 9C4A7B label 113 button F6A4D5 D594BD BD7BA4 9C6A8B 835273 624152 hof 47 17 color F6A5D5

- `icon`: Member of a/0/8/3 (32x16 4bpp RGCN, matching member 0x22). Uses palette indices 0 (transparent), 1 and 2 (from `colors`), 14 (outline), and 15 (white text).
- `colors`: One or two RRGGBB colors for icon palette indices 1 and 2.
- `label`: Member of a/1/5/9 containing the six Pokédex labels for other languages (Japanese, French, German, Italian, Spanish, Korean), 32x16 each, using the icon's palette. Defaults to `icon`.
- `button`: Six RRGGBB shades for the battle move button. Defaults to Normal's button.
- `hof`: Hall of Fame particle and palette members in a/2/1/6. Defaults to Normal's.
- `color`: RRGGBB color for the one-screen interface, and the type's color for effect scripts (ParticleColor). Defaults to the first `colors` entry. A base-game type (0 to 16) may have a line with only this key (`10 = color 3890F0`): effect scripts use it in place of the type's move button shade. The one-screen interface keeps the base-game types' own colors.
- `name`: A lowercase word (`a` to `z`, `0` to `9`, `_`) that battle handler tables use for the type (`type=fairy`, see `docs/battle-handlers.md`). The type's displayed name comes from text bank 199.
- `plate`: The item that is this type's plate. Arceus with Multitype holding it takes the type, Judgment becomes the type, and giving it to Arceus in the party or the PC Box sets Arceus's form to the type number (form 17 for type 17). Make the item boost the type's moves like a plate with an `item_handlers.txt` line (`628 = 298 type=fairy`).
- `drive`: The item that is this type's drive, and the Genesect form it gives (5 or more; 1 to 4 are the base drives): `drive 629 5`. Techno Blast becomes the type and plays the variant of the type number (17 for type 17). The game's Techno Blast script (546) has variants 0 to 4, so it plays the plain look; a mod's 546 with variants up to the type number gives the drive its own look.

Arceus and Genesect show an added form only when the mod adds it. Without one they keep their base form's look and stats, and their type still follows the plate. The base game stores every species' alternate forms in one block, so a mod adds a form to Arceus or Genesect by moving the species' forms to its own stats slots: set `formStatsIndex` and `formSpriteIndex` in the species' stats record to a slot from 715, raise its form count, and provide every form's stats record and pictures at those slots (see New species below).

A type without an entry or a valid icon falls back to Normal's icon. A later mod's entry for a type overrides an earlier one. Each screen allocates colors for the added types it displays, so up to six added types can appear on one screen at a time.

## In Black 2 and White 2

The tables have the same names and the same lines there and lie in the mod's `games/bw2/eidos/tables/` ([mods.md](mods.md), "Black 2 and White 2"). The numbers in them are that pair's own: where this page names a number of Black and White, it is this one in both Black 2 and White 2.

| | Black, White | Black 2, White 2 |
|---|---|---|
| first number of an added species or form, item, move | 715, 627, 560 | 754, 639, 560 |
| text banks: species, items, moves, types | 70, 54, 203, 199 | 90, 64, 403, 398 |
| text banks: a move's "used" lines, its name in capitals | 13, 286 | 16, 488 |
| text banks: an item's article and plural | 279, 280 | 481, 482 |
| text banks: Pokedex heights, weights | 245, 268 | 451, 471 |
| the Pokedex record of an added species or form `n` | `727 + n - 715` | `733 + n - 754` |
| `shops.txt`: `mart` and `bp` lists | 26, 3 | 32, 2 |
| move scripts, shared effects, effect pictures | a/0/6/6, a/0/6/7, a/0/9/5 | a/0/6/5, a/0/6/6, a/0/9/4 |
| members of those three, and of the particles (a/0/0/6) | 601, 98, 165, 733 | 601, 115, 267, 739 |
| the overworld sprites' table and pictures | a/0/4/8, a/0/4/9 | a/0/4/7, a/0/4/8 |
| the sound archive | `wb_sound_data.sdat` | `swan_sound_data.sdat` |

All tables of this page are read there, and those of the [battle gimmicks](battle-gimmicks.md) and the [trainers' Pokemon](trainer-mons.md).

Added TMs share the 8 free places of that game's TM pocket, and an added item cannot be put into the Free Space ([bw2.md](bw2.md), "What mods add").

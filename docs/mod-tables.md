# Mod data tables

A mod can ship its own tables of numbers: level caps per badge, banned
species, gym trainer ids, a zone-to-area map. Rules and code read them by
key. The port only reads the files; what a table means is the mod's own
business.

## Declaring a table

One manifest line per table (`eidos_mod.txt`):

    table = caps tables/caps.txt

- The name is letters, digits and `_`, starts with a letter or `_`, and is
  at most 31 characters.
- The path is relative to the mod's folder.

The port holds up to 128 tables, counting every loaded mod. A
table that fails to load is reported on stderr (or in the `--mod-log`
file) with the mod's name, file and line, and the mod's other tables and
rules still load. A rule that reads a missing table is refused when it is
bound.

## The file

Text, one entry per line:

    # level cap per badge count
    0 = 12
    1 = 20        # after the first gym
    0x2 = 25
    -1 = 0
    default = 100

- A key and a value are signed 32-bit numbers, decimal or `0x` hex.
- `#` starts a comment, to the end of the line. Blank lines are skipped.
- `default = N` is the value of every key the table does not list. With no
  `default` line it is 0.
- When a key appears twice, the later line wins.
- A value can be the name of a song or sound (below).
- At most 65536 entries per table, and the file is at most 16 MiB.

### A song by its name

    12 = Battle Songs:battle1
    13 = SEQ_BGM_VS_N

The value is the number of that sequence in the sound archive the game plays
from.

- `<mod>:<seq>` is a sequence a mod adds in its `sdat.txt`
  (`sdk/vfs_sdat.h`): the mod's `name` (else its folder's name) and the
  `seq` line's name, as PlaySoundByName takes it
  ([game-tables.md](game-tables.md)). A mod names its own songs the same
  way. The order of the mod that has the table and the mod that has the song
  does not matter.
- A name without a colon is the archive's own: one of the game's, or one in
  the whole `wb_sound_data.sdat` a mod brings. It never finds a sequence of
  a mod's `sdat.txt`. It is made of letters, digits, `_`, `-` and `.`, and
  starts with a letter or `_`.

Use names for added songs. Their numbers are given out in load order, so with
another sound mod loaded first the same number plays that mod's song. The
name stays.

When there is no song of that name (its mod is missing or switched off, for
example), the line is left out and its key reads the default. The rest of
the table loads. The log says so once, when the mods load:

    mod My Mod: table 'trainer_music' (.../trainer_music.txt line 5): 12 = Battle Songs:battle1: there is no song of this name, the line is left out

The sounds of a mod's `sdat.txt` are added only when the mod loads after
every mod that brings a whole `wb_sound_data.sdat`. The log names both mods
when it does not.

eidos before 0.3.1 refuses a table with a name in it, and with it every rule
that reads the table: give the mod the line `eidos = 0.3.1`.

## Reading a table

**Rules** (`docs/mod-rules-language.md`):

    table.caps[badges]

The key is any number expression. A key the table does not have reads
the default.

**Code** (services table, interface version 4):

    s32 cap;
    int found = host->services->table_get("caps", badges, &cap);

`table_get` answers 0 when the key is in the table, 1 when it is not
(`*out` then holds the default), and -1 when the calling mod has no table
with that name (`*out` is then 0).

## Whose table

A table belongs to the mod that declares it. Two mods can each have a
table called `caps`, and each one reads its own. A mod cannot read another
mod's table.

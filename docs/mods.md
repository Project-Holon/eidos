# Mods

This is the user-facing guide to the data layer: how to lay a mod over the
game's own extracted files, and what a mod can replace. The design account is
docs/files.md, "The file layer"; `docs/modding.md` is the overview of the whole mod
surface. Every rule below is attributed to the code that enforces it.

A mod is a directory laid out like the data root. The port reads the data
root and every mod root through one resolver, so a mod never edits the
game's files: it adds a layer the resolver prefers.

## The layering model

There is one base layer, the **data root**, and zero or more **mod roots**
over it in a **load order**. A later layer wins.

| Layer | Where it comes from | Set by |
|---|---|---|
| data root | the extraction's `data/` tree (`sdk/vfs.c` default is `extract/data`) | `bw_set_data_root`, else `BW_DATA_ROOT`, else the compiled-in default (`sdk/port.h`, `sdk/vfs.c`) |
| mod roots | zero or more directories laid at the same relative layout | `bw_set_mod_root`, `bw_add_mod_root`, else `BW_MOD_ROOT` |

The layers are checked in reverse load order, so the latest mod holding a
file wins (`sdk/vfs.c`, `bw_vfs_file_layer`). With no mods the resolver
answers from the data root alone.

The mod list is in load order: index 0 loads first and wins least, the last
index wins most. The order is the list order, re-sorted by each mod's
manifest `order` key (`sdk/vfs.h`, "The mod list"). The player may choose
another order: the mod menu's model keeps it and hands the list to the vfs
as it is (`bw_mod_set_order`), and the player's own record carries it
(`<save dir>/mods.ini`, an `order` key per mod). A mod the record does not
name keeps the manifest's order and comes before the mods the player did
order, so a mod the player has never seen does not take a win away from one
they have.

| Function | Declared in | Returns |
|---|---|---|
| `bw_mod_count` | `sdk/vfs.h` | number of mod roots |
| `bw_mod_root_at(i)` | `sdk/vfs.h` | the root of mod `i` in load order, or NULL |
| `bw_mod_name_at(i)` | `sdk/vfs.h` | the manifest name, or the directory name |
| `bw_mod_order_at(i)` | `sdk/vfs.h` | the manifest order value, else 0 |
| `bw_mod_root()` | `sdk/port.h` | the root that wins most (the last in load order), or `""` with no mods |

Every change to the roots drops the cached merged archives, so a tool that
changes the list at run time sees the new view at the next open
(`bw_vfs_flush`, called by `bw_set_mod_root`, `bw_add_mod_root`,
`bw_clear_mods` and `bw_set_data_root`).

## The per-mod manifest

A mod root may hold `eidos_mod.txt`. A missing manifest is not an error: the
defaults apply (`sdk/vfs.c`, `read_manifest`). The format is `key = value`
lines.

| Key | Value | Default |
|---|---|---|
| `name` | a display name | the directory name |
| `order` | a signed integer, the load order key | `0` |
| `uses` | the other games it takes files from ("Files of another game") | none |

These are the keys the data layer reads. A mod with code or rules adds more
keys (`api`, `port`, `code`, `state`, `override`, `rule`, `settings`), which
the mod loader reads (`docs/mod-interface.md`, section 3).

Rules (`sdk/vfs.c`, `read_manifest`):

- `#` starts a comment: the rest of the line, from the `#` on, is dropped.
- A line with no `=` is ignored.
- A key the data layer does not read is ignored here, so the loader's keys
  and later keys do not disturb it.
- `name` needs a non-empty value; an empty one leaves the default.
- `order` is parsed as a decimal integer in `-1000000` to `1000000`. A value
  that is empty, not a number, or out of that range is reported on stderr and
  ignored, so the default `0` stands rather than a guessed value.
- Mods load in ascending `order`. Mods with equal `order` keep the order
  they were added in.

Example:

```
# First mod
name  = Fairy type
order = 10
```

## Setting the roots

| Call | Declared in | What it does |
|---|---|---|
| `bw_set_mod_root(path)` | `sdk/port.h` | replaces the whole list with the roots in `path`, which may name several separated by `;`; NULL or `""` clears the list |
| `bw_add_mod_root(path)` | `sdk/vfs.h` | appends one root and re-sorts, returns 0 or -1 (empty path or no memory) |
| `bw_mod_set_order(roots, count)` | `sdk/vfs.h` | replaces the whole list with the roots in the order given, without sorting them by the manifest's `order` key: this is the order the player chose, and it is the order the mods load in |
| `bw_clear_mods()` | `sdk/vfs.h` | clears the list |

The separator is `;` on every host, because a Windows drive letter uses `:`
(`sdk/vfs.h`). Each entry is trimmed; an empty entry is skipped
(`sdk/vfs.c`, `set_mod_list`). A trailing separator on a root is stripped,
so resolution never produces a doubled slash (`copy_root`).

`BW_MOD_ROOT` in the environment is parsed the same way, as a `;` separated
list. It is read the first time the list is consulted, unless a call set the
list first: an explicit call wins over the environment, and after the first
consult the environment is not read again (`sdk/vfs.c`, `mods_init`).

```
BW_MOD_ROOT=mods/fairy-type;mods/qol eidos_boot --window
```

In C:

```c
bw_set_mod_root("mods/fairy-type");      /* one mod */
bw_set_mod_root("mods/a;mods/b");        /* a load order, then a clear */
bw_set_mod_root(NULL);                   /* off again */
```

`BW_DATA_ROOT` works the same way for the data root: it wins over the
compiled-in default, and an explicit `bw_set_data_root` call wins over both
(`sdk/port.h`).

## Whole-file overrides

A mod replaces a game file by holding a **regular file** at the same
NitroFS-relative path. A path resolves to the latest layer holding a regular
file there, the data root last.

| Call | What it answers |
|---|---|
| `bw_data_path(out, n, rel)` | the resolved path, joined to the winning root |
| `bw_vfs_file_layer(rel)` | which layer holds a regular file: `-1` for the data root, `0` to `bw_mod_count()-1` for a mod, `BW_LAYER_NONE` (`-2`) when no layer does |
| `bw_data_exists(rel)` | 1 if the resolved path is a readable file, else 0 |

Two points the code makes:

- The check is for a *regular file*, not merely something `fopen` accepts. A
  directory at an archive's path is a member override (below), not a
  replacement file (`sdk/vfs.c`, `bw_vfs_file_layer`).
- `bw_data_path` writes the resolved path even when the file is absent; it
  does not fail on a missing file. `bw_data_exists` is the reader that tells
  the two apart (`sdk/port.h`).

## Black 2 and White 2

One mod can hold files for both pairs of games (`games` in its manifest,
`docs/mod-interface.md`, section 3). Black's and White's files lie at the
mod's root. Black 2's and White 2's lie in its folder `games/bw2/`, laid out
like a root:

```
eidos_mod.txt                  the manifest, for every game
settings.txt  strings.txt      for every game
a/0/1/6/25.bin                 Black and White
games/bw2/a/0/1/6/25.bin       Black 2 and White 2
```

In Black and White `games/bw2/` is not looked at. In Black 2 and White 2, for
a mod that has the folder, or that is for Black or White too
(`sdk/vfs.c`, `bw_mod_reads_own`):

- **The game's data** comes from `games/bw2/` only (`bw_mod_game_path`):
  whatever has a path in the game's own files (archives and their members,
  text banks, the sound archive), and the tables of `eidos/tables/`
  (`bw_mod_table_path`), which name members, banks and ids of the game. A
  member at the root was made from Black's, and the two games' members
  differ: laid over Black 2's it would take away what Black 2 changed, or
  bring a map of Black's. The log says what is at the root only.
- **The mod's own files** (the settings, `strings*.txt`, the rules and the
  tables they read, the code, the interface's words) come from `games/bw2/`
  where the file is there, and from the root where it is not, file by file
  (`bw_mod_own_path`). A rule that names an item or a map by a number the
  games do not share needs its own file there.
- **The manifest** is the root's for every game.

A mod without the folder that names `black2` or `white2` and neither `black`
nor `white` is read from its root as it is. So a mod for Black 2 or White 2
alone needs no `games/bw2/`.

The games number some things apart (`sdk/game_numbers.h`,
`games/bw2/game_numbers.h`). What a mod adds starts at the first free number:

| | Black, White | Black 2, White 2 |
|---|---|---|
| species and forms | 715 | 754 |
| items | 627 | 639 |
| moves | 560 | 560 |
| the icons of species `n` in a/0/0/7 | `n * 2 + 7` | `n * 2 + 8` |
| the names of species, items, moves in a/0/0/2 | 70, 54, 203 | 90, 64, 403 |
| bytes of a stats record in a/0/1/6 | 60 | 76 |

A mod for all four games can use the higher numbers in both parts. One that
is out for Black keeps its numbers there, because saves hold them, and may
use others in `games/bw2/`.

Most archives have another number in Black 2 and White 2. As one number
(`a/1/2/3` is 123), Black's and White's archive `n` is there `n` plus:

| `n` | |
|---|---|
| 0 to 29, 136 to 148 | 0 |
| 31 to 99, 151 to 153 | -1 |
| 102 to 133 | +1 |
| 155 to 179 | -2 |
| 181 to 208, 212 to 216 | -3 |
| 218, 228, 233, 234 | -4 |
| 221 to 225 | -5 |

The others have no counterpart that is known. The table comes from comparing
the members of the two games' archives (`sdk/mod_check.c`, `k_shifts`); that
two archives stand for each other does not say their members have the same
numbers.

Black 2 and White 2 load a mod only when all of it works there. One with a
rule, a table, code, a text or a file of the game that does not is not loaded
at all: the log says so in one line, the Mods tab lists it without a switch,
and nothing of the mod or its saved data is changed. The files for the other
pair of games do not count: a mod that names both pairs and has a `games/bw2/`
is whole when what is there and what the games share works. One that names
them, has files or tables for Black and White and no `games/bw2/` is not.
Black and White load a mod without the part that does not work, and the log
names it. A mod that names them and holds nothing beside its manifest but
`games/bw2/` is not loaded there: it is one for Black 2 and White 2.

`eidos --check-mod` compares a mod with all four games
(`docs/mod-interface.md`, "Checking a mod").

## Member overrides

A mod changes one member of a NARC by holding a **directory** at the
archive's NitroFS path. Each file in it named `<index>` or `<index>.<ext>`
replaces that member, or adds it past the archive's end (`sdk/vfs_narc.c`).

The naming rule (`sdk/vfs_narc.c`, `member_index`):

- `<index>` or `<index>.<ext>` with no further dot: `12`, `0012`, `12.bin`,
  `12.nclr`. Leading zeros are allowed; the extension is free.
- Anything else is not a member and is ignored: `README.txt`,
  `12.bin.bak`, a dotfile. A subdirectory whose name looks like an index is
  also not a member.
- Two files naming the same index in one mod is an error. It is reported on
  stderr and the archive fails to open rather than pick one
  (`collect`, `collect_one`).
- The format's limit applies: `BW_NARC_MAX_MEMBERS` is `0xFFFF`, so indices
  `0` to `65534`. A larger index is refused with a message
  (`sdk/vfs.h`, `member_index`).

How the pieces combine (`sdk/vfs.c`, `bw_vfs_build_merged` and `collect`):

- The **latest layer holding a regular file** at the archive's path supplies
  the base archive. A whole-file replacement therefore discards every
  earlier mod's members of that archive.
- Every **later** mod holding a directory at that path contributes members
  on top of it. For one index, the latest mod wins.
- A member index past the base archive's count extends it. An index between
  the base end and a mod's index that no mod fills is an empty member.
- A directory at a path where no layer holds a regular file is just a
  directory, not a new archive. A brand-new archive ships as a whole NARC
  (`bw_vfs_build_merged` returns 0; docs/files.md, "The file layer").
- The base file must be a NARC. Members over a file that is not a NARC are
  an error, reported on stderr (`parse_narc`).

The sprite files a mod brings are checked at the merge, because the game
follows their offsets without a check (`sdk/vfs_pokegra.c`):

- A cell bank (NCER) whose cells begin at 16 has no string and extended data
  offsets in its head. It gets the whole 24-byte head, both offsets 0, and
  one line on stderr. Kenon 0.2.6 to 0.2.8 wrote such files.
- In `a/0/0/4` the NCER, NANR, NMCR, NMAR and NCEC of each Pokemon a mod
  touches are checked: every offset inside its file, every index inside the
  file it points into. When one is wrong, stderr names the member and the
  fault, and the Pokemon keeps the game's own 20 members. A Pokemon a mod
  adds gets those of slot 0. The same goes for a sheet of more than one page
  that breaks the rules of [battle-sheets.md](battle-sheets.md).

Every reader sees the same archive. The port synthesises the merged archive
as a whole NARC in memory, laid out the way the cartridge's are (header,
BTAF, BTNF, GMIF, 4-byte member alignment padded with `0xFF`), and the FS
shim serves it as a memory file. The matched readers that read the NARC's
own header and tables cannot tell a merged archive from a shipped one
(`sdk/vfs_narc.c`, file header; docs/files.md, "The file layer"). Repacking any
real archive from its own tables reproduces it byte for byte
(`bw_narc_pack`; `tests/test_vfs_members.c`).

The interfaces a tool can call directly (`sdk/vfs.h`):

| Call | What it does |
|---|---|
| `bw_narc_pack(...)` | pack members into a NARC image; a real archive's members with its own BTNF reproduce it byte for byte |
| `bw_vfs_member_overrides(rel)` | how many member files the mods contribute, 0 for none, `-1` for a malformed mod directory |
| `bw_vfs_build_merged(rel, &out, &size)` | build the merged archive from scratch: 1 with a malloc'd image, 0 when no mod contributes a member, `-1` on an error |
| `bw_vfs_acquire(rel, &data, &size, &handle)` | the cached form the FS shim uses; release with `bw_vfs_release(handle)` |
| `bw_vfs_flush()` | forget every cached merged archive, and which archives no mod changes |

A merged image is cached per path with a reference count held by the open
files reading it. An open file keeps its image across a change to the mod
list; an image nobody holds is rebuilt after a change (`sdk/vfs_narc.c`, the
cache; confirmed in `tests/test_vfs_members.c`). That no mod changes an
archive is remembered the same way, so a file added to a mod's folder while
the game runs is seen after a flush.

## Files of another game

A mod can use files of another of the player's games, for example a Black mod
with Black 2's sprites. The package holds no copy of them: eidos reads them
from the data made of the player's own ROM (`sdk/vfs_borrow.c`, eidos 0.3.2 or
later). The mod needs two things.

**1. A `uses` line in `eidos_mod.txt`**, next to an `eidos` line so that an
older version refuses the mod:

```
name  = Sequel sprites
games = black white
eidos = 0.3.2
uses  = bw2
```

| Value | The player needs |
|---|---|
| `bw` | Black or White |
| `bw2` | Black 2 or White 2 |
| `black`, `white`, `black2`, `white2` | that game |

Several values, with blanks or commas between, are all needed. The game that is
played counts, so a mod for all four games may say `uses = bw bw2`.

**2. A file `borrowed.txt`** beside the mod's own game files: at the root for
Black and White, in `games/bw2/` for Black 2 and White 2. Each line says what
the game gets, and from where:

```
# the game's file   = the other game's
a/0/0/4/20          = bw2:a/0/0/4/20     # one member of an archive
a/0/0/4/100-119     = bw2:a/0/0/4/100    # 20 members, from 100 on
a/0/1/4             = bw2:a/0/1/4        # a whole file
```

- The game before the colon is one the `uses` line names. It may be left out
  when `uses` has a single value.
- A path is a member when its last part is a number and the rest is a file of
  the game. A member stands for a member, a whole file for a whole file.
- A member number past the archive's end adds the member, as a file would.
- The mod's own file wins over a borrowed one for the same member. Later mods
  win over both.
- The two pairs of games number many archives differently. A file's format is
  the same, but a file may name others by number (a map its textures), and those
  numbers are the other game's.
- The bytes come from the language the player has. Borrowed text may be in
  another language than the game.
- Single sounds cannot be borrowed, only a whole sound archive.

A wrong line is left out and the log names it. `--check-mod` lists it as
`borrow-line`.

**Without the other game** the mod is not loaded. The mod list in the game shows
it as `Unavailable` with the game it needs, and so does the launcher. With the
ROM in the launcher's library nothing else is needed: the launcher has eidos
make that game's data before the first start.

`tests/test_vfs_borrow.c` checks these rules.

## Members in memory

A mod with code can also change a member without a file
(`vfs_member_set`, mod API version 6; `docs/mod-services.md`). The bytes
go to the mod's **memory layer**, which joins the merge above where the
mod's folder sits in the load order, and wins over the folder's own member
files for the same index (`sdk/vfs_narc.c`, `collect`). The merged archive
of that path is dropped (`bw_vfs_flush_path`), so the next open sees it.
The port keeps one more layer of its own over every mod (the root `""`),
for what it puts in for a moment (the title of a mod's text input).

An archive the game already holds open is reached too. The game's handle
keeps the member count, the FAT offset and the image base from the open
and reads the FAT entry again on each load, so between frames the port
gives every file that has the archive open a layout-stable image
(`bw_narc_restamp`, `sdk/fs.c` `bw_fs_archive_swap`): the same header, name
table, count and image base, each changed member written after the end
with only its FAT entry changed. The old image is freed when its last
reader closes. A member past the end of an open archive cannot be added.

`tests/test_mod_v6.c` checks both: a closed archive, and two files that
hold an archive open while its members change.

## A worked example

The eidos home folder holds the extraction and is the place the installer
means the mod overlay root to sit, as `mods/` beside `extract/` and
`config.txt` (`docs/installer.md`, "Where the data goes"). On Windows that
is `%LOCALAPPDATA%\eidos`.

Data root (the extraction's `data/`):

```
extract/data/a/0/0/2          a plain file
extract/data/a/0/1/6          a NARC (the port's personal-data archive)
```

A mod that replaces the whole of `a/0/0/2`, replaces member 25 of
`a/0/1/6`, and adds member 10007 past its end:

```
mods/first-mod/eidos_mod.txt
mods/first-mod/a/0/0/2                the replacement file, whole
mods/first-mod/a/0/1/6/25             member 25, replaced
mods/first-mod/a/0/1/6/10007.bin      member 10007, added
```

`mods/first-mod/eidos_mod.txt`:

```
# First mod
name  = First mod
order = 10
```

Turn it on with the environment:

```
BW_MOD_ROOT=mods/first-mod eidos_boot --window
```

or in C:

```c
bw_set_data_root("extract/data");
bw_set_mod_root("mods/first-mod");
```

The results:

- `bw_data_path("a/0/0/2")` resolves to `mods/first-mod/a/0/0/2`, because
  that is the latest layer holding a regular file there.
- `bw_vfs_file_layer("a/0/0/2")` is `0`.
- `bw_data_path("a/0/1/6")` resolves to `extract/data/a/0/1/6`. The mod holds
  a *directory* there, not a regular file, so the base archive is the file
  the members apply to.
- `bw_vfs_file_layer("a/0/1/6")` is `-1` (the data root).
- `bw_vfs_member_overrides("a/0/1/6")` is `2`.
- Reading `a/0/1/6` through the FS gives the base archive with member 25 and
  member 10007 replaced, and the neighbour members untouched.

Keep the member files in the game's own format (an NCGR, a compressed blob,
a data record). Converting from a readable format is a tool's job, not the
file layer's (docs/files.md, "The file layer").

## What the tests verify

The two tests are the evidence for the rules above.

`tests/test_vfs.c` (whole-file resolution, 13 checks; no game data). It
writes a base root and one mod root that disagree about one file, then
checks:

- with no mod root, a path resolves under the base root;
- a file in both resolves to the overlay and reads back as the overlay's
  bytes;
- a file only in the base falls through to the base;
- a file only in the overlay resolves to the overlay;
- `bw_data_exists` agrees, absent file included;
- clearing the mod root restores base-only resolution;
- a trailing separator on a root is stripped, so no doubled slash appears.

`tests/test_vfs_pokegra.c` (the sprite checks): made files with one offset
or index wrong, every set of the game accepted, and a mod folder with a
short head and broken sets.

`tests/test_vfs_members.c` (member overrides and the mod list; the
synthetic half needs no game data, the data half runs when a data root is
given). It builds a base tree and seven mod trees and reads every case three
independent ways: `sdk/narc.c`'s reader plus the matched `func_02049578` on
its handle, the matched readers by archive id (`func_02048DDC`,
`func_02048E34`, `func_02048F4C`), and `FS_OpenFile` of the archive, whose
whole image must equal a NARC packed from the expected member list. Cases:

- no mods, and an empty mod whose member directory holds only non-member
  names;
- one mod replacing a member and adding members past the end, with a hole;
- two mods overriding the same member in both load orders;
- a manifest's `order` and `name`, including that a mod listed first but
  with a higher `order` wins, and that `bw_mod_root()` is that winning root;
- a whole-file replacement superseding earlier member directories, and a
  later member directory applied on top of a whole file;
- two files naming one index in one mod: the member count is `-1`, the
  archive refuses to open;
- member files over a base that is not a NARC;
- a mod directory over a path no layer holds is not an archive;
- an open file keeping its merged image across a mod list change, and the
  repeated-acquire cache returning the same image and handle;
- the `;` list form.

With game data (`argv[1]`), it also repacks every real archive byte for byte,
then replaces member 5 of the real `a/0/1/6` and adds one past its end, and
reads both through the real ARM9 archive table and `func_02048E34` /
`func_02048F4C`, by file id and by ROM range.

Not yet covered by either test:

- `bw_add_mod_root` and `bw_clear_mods` are not called; the tests use
  `bw_set_mod_root` only.
- `BW_MOD_ROOT` is not read; the tests set the list from C.
- `bw_vfs_file_layer`'s return value and `BW_LAYER_NONE` are not asserted
  directly; the tests check the resolved path instead.
- `bw_mod_root_at` and the default manifest name (the directory name) are
  not asserted; the manifest `name` is.
- A malformed or out-of-range `order` value, and an unknown manifest key,
  are not asserted.
- A member index at or past `BW_NARC_MAX_MEMBERS` (`0xFFFF`) is not
  asserted.
- `bw_vfs_flush` is not called directly.
- `bw_data_path` returning a path for a file that does not exist is not
  asserted; only `bw_data_exists` is.

## Limits

- BTAF's member count is a `u16`, so an archive holds at most 65535 members
  (`BW_NARC_MAX_MEMBERS`). This is the cartridge format's limit, not one the
  port adds (`sdk/vfs.h`).
- The ROM FAT the boot copies (`FS_LoadArchiveTables`) still holds the
  cartridge sizes, and a strict sub-range of an archive opened by ROM offset
  keeps the cartridge layout's offsets. No matched caller does either with
  an archive (docs/files.md, "The file layer").
- Paths are narrow strings throughout, as `fopen` takes them; `sdk/plat_dir.c`
  is the one platform file that tells a file from a directory and lists one.

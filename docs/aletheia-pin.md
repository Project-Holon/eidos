# The pinned aletheia revision

eidos compiles aletheia's matched C, its `layout/` manifests and its `tools/`
scripts out of the checkout at `ALETHEIA_ROOT` (CMakeLists.txt, "Where the
aletheia decompilation checkout lives"). That checkout is edited by its own
lanes, so the port's build is only reproducible against one revision of it.
This file records that revision.

## The pin

- Revision: `59ea5f706d1ffd03c8f3b027a09a344ad43175ee`
- Date: 2026-12-28
- Subject: The ROM builds on Linux and without a DSi key

On 2026-12-23 aletheia's history was rewritten, and every commit got a new
hash. The hashes in this repository's files are the new ones. Commit messages
before that day still name the old ones.

The step from `8775258b42`, four commits. Only `ae8a863db4` changes the game's
source, the other three are aletheia's own tools and its README. No function has
another name.

- 15 files read a variable under two names, and each has one name now. On the
  DS both are one address. In the port seven of the files had two variables,
  and what was written through one name was not seen through the other: the
  Wi-Fi settings' work data (`dwc_backup.c`), the game code of the Wi-Fi login
  (`dwc_init.c`), the network driver's state (`cps_network.c`), the infrared
  buffer (`irc.c`), two screens of the Wi-Fi settings (`dwc_mov_wh.c`,
  `scenesetlist.c`) and the photo encoder's results (`exifenc.c`). The current
  thread (`OSi_ThreadInfo`) was bound to the port's own under both names.
- `dwc_error.c` has one record too, so the port compiles the game's five
  functions. Its own copy, `sdk/boot/dwc_error.c`, is gone.
- `os_interrupt.c` calls its callback table `OSi_IrqCallbackInfo`, as
  `os_irqtable.c` does. In the port the name is bound to its own table,
  `g_02150F38` (sdk/os_interrupt.c, tools/armdata_exclusions.txt).

The step before, from `ef95029cbe`, 18 commits.

- Names. 295 functions have another name (`5d99a8f7a5`, `bf919f231b`,
  `ef3ec34d49`, `9a198bc4cb`), most of them found through Black 2. No function
  moved. For 17 of them the old name now belongs to another function, so a
  use of it still compiles and calls the wrong one: `GAME_DATA_GetMapMatrix`
  was 0x02012924 and is 0x02012974, `MOVE_POKEMON_CheckSurf` was 0x0215EB4C
  and is 0x0215EAC8. Every use in eidos was changed by its address. A mod's
  hook names stay on their addresses (`tests/test_hook_names.py`);
  `MOVE_POKEMON_CreateDiveEvent` is 0x0215EC40 for a mod, which aletheia calls
  `MOVE_POKEMON_CreateSweetScentEvent`.
- `8775258b42`: `TrainerCardProfile` names all 32 bits of its flag word. GCC
  put the greeting right behind the five flags in use, two bytes early, and
  the signature with it, while the card's screen reads both at the DS
  offsets. The greeting showed other words and the signature stood two rows
  off.
- `4f0f3bb3df`, `efe23a3a6b`, `91ddc1c424`: the code of Korean Black and White,
  under `LANGUAGE_KOREAN` and in one file of its own. The port builds none of
  it (`tools/cartridge.py`).
- `0510451b3b`: the key of the integrity check comes from the user's own ROM
  when aletheia builds. The port has no use for it and cuts that code out.
- `6e9b8dd36a`: `_fp_init` and `__call_static_initializers` have one name each,
  and the model command NODEMIX clears its sums as one struct.
- `bf919f231b` also renames six struct members. The rest are comments, licence
  notes and aletheia's own tools.

The step before, from `0e405aba9e`, two commits, names and comments only.

- `486f975bf0`: the Dream World's save block, the Game Sync downloads and
  Loblolly's script commands.
- `ef95029cbe`: the functions named `BLOCK20_SAVEDATA_` are `CGEAR_SAVE_` (the
  C-Gear's block) and `DREAM_WORLD_SAVE_` now. eidos used two of them.

The step before, from `68b42c9c90`, two commits. The rewrite also changed that
commit's own files, so against the revision eidos was pinned to before
(`c020493bea` in the old history) the step holds both.

- `73a8e19a31`: 18 SDK functions written anew from the binary: the save chip's
  and the card's reads, file paths and archive commands, a 4x4 matrix product,
  alarms, threads, the text formatter, the reset and the interrupt handler.
- `0e405aba9e`: names for the flags of the text reader `STD_TVSScanf` (no code
  change).

The step before, from `f294c50428`, two commits.

- `8a517a42e7`: names for field script commands 33, 200, 310, 416 and 417 (no
  code change).
- `68b42c9c90`: two calls passed a value by address to one argument and read it
  in another. C leaves the order open. The DS compiler makes the inner call
  first, GCC read the value first. Metronome took a stale word as the length of
  its exclusion list, so it could call Struggle, Chatter or itself. The Wi-Fi
  2D map drew each strip of tiles with the size of the strip before.

The step before, from `811bebad25`, three commits, all divides whose divisor can be 0.
The DS's runtime divide returns the dividend there. A PC build stopped with
an integer divide exception. Each guard gives the DS result on the host.

- `a0c6e1e3a5`: the Battle Subway builds a trainer's Pokemon from a record
  with an empty EV mask (Ferroseed, Trubbish and Gothorita of the first
  trainers, and an Electrode): 510 was divided by 0.
- `f294c50428`: the field camera's yaw refine step
  (`FIELD_CAMERA_RefineAngles`) with a yaw near a quarter turn and a vector
  one rounding step off the axis.
- `754dc5cad8`, eight sites. The first two were run on the 32-bit build:
  both stopped the game before and pass now.
  - the battle party list's summary page of a level 100 Pokemon (the exp
    bar, `BGWINFRM_ScaleRatio`)
  - Gyro Ball from a user with speed 0 and Electro Ball at a target with
    speed 0 (a paralysed Pokemon with a speed of 3 or less)
  - the Musical's bonus split and score comparison, the first tick of a
    spin tile, the compatibility checker's floaters, the dress-up pose with
    slot 0, and the research list's scroll of 0 frames

The step before, from `08d9cb9961`, four commits: three guards for the host build
against original bugs the DS does not trap on, and a README line.

- `222ae51be5`: the party ball bar's slide-in task ends before a trainer
  intro frees the bar (the task ran on the freed bar).
- `929521724a`: the action menu takes an empty partner position as
  fainted (the DS reads the HP of a null Pokemon at address 0x10).
- `811bebad25`: `BTL_SERVER_FLOW_CalcPartyExpShares` gives no share when
  every Pokemon that fought the defeated one has fainted. Before, a
  Destiny Bond that took the attacker down stopped the game (a division
  by zero).

The step from `b80ccc4b0c`, four commits, all for the French, German,
Italian and Spanish cartridges, which eidos lays out as English Black's
(`sdk/langmap.c`). Before, the Italian Poke Mart stopped the game as it
opened, and the easy chat word input stopped the game on Italian, French and
Spanish Black:

- `847469e860`: the beacon's passed-by and times-thanked counts by their
  right names (no code change).
- `1a93137fa4`: the objects inside a cartridge's raw data blocks are placed
  by label, by pointer and by neighbour. Italian ov021 had no row for
  0x021D9430..0x021D98D0 (the shop's window templates and item lists), which
  eidos read as zeros: a window of width 0, a division by zero.
- `0ed0b3f589`: every ov110 easy chat object has a place; d_021C1E80 (the
  word groups: a collect function, a list and a count each) had none on
  French and Spanish, a call through a null pointer. A word list of another
  length is listed with its cartridge size in `size_changed.tsv`.
- `08d9cb9961`: the ARM9's easy chat tables (pms_word.c: bank sizes, file
  ids, similar groups, the sort tables) are placed from the code's own
  literal pools. The rows before named them by position and copied the
  wrong tables. Data at an odd address no longer sits a byte low.

A word list that is longer on the cartridge than in English has rows only
up to the English length, so the game read past it into the next list
(Italian, drawing a group's words). `tools/langmap_c.py` now writes out the
plain-data objects of `size_changed.tsv` that are longer on the cartridge
(`BwLangGrown`: kind raw or numeric in `layout/data_objects.json`, so no
pointer is in them), and `sdk/langmap.c` takes a word that points into one
to the cartridge's own copy of its bytes, whole. The sub-procedure table,
the field heap buffer and the secure area pieces are longer too, but they
are not plain data, and keep their English place.

The step from `ec440a717a`, three commits, for the same kind of build (the
Vita, `BW_DS_IDENTITY=0`), which stopped in every battle in Vita3K:

- `94992ec984`: `layout/data_objects.json` types 244 data words as code
  pointers: each holds the entry of a function of its own overlay or of the
  ARM9 that no source line names, so the word is the function's only
  reference (240 in 32 overlays, the three words of ov093's battle proc
  data at 0x021EFDAC, and ov213's jump literal to G3D_SYSTEM_DrawEnd).
  Before, each was a number, and a call through it was a jump to a DS code
  address: a battle jumped to 0x021B6100 through its proc data.  Six objects
  that began at a half-word are cut at their first and last whole word.  The
  port's scan (a word of an overlay's data range that is a function's
  address and has no row in the overlay's relocation table) now counts none
  in an overlay's own functions.  Three words it still lists as ARM9
  functions are table bytes that happen to equal an address (ov034
  0x021F0A84, ov093 0x021F048C, ov137 0x021E1F68).
- `da326ccb56`: the battle gauges' OBJ VRAM base is a byte pointer on the
  host (btlv_gauge_types.h), which tools/dsaddr.py rewrites.  Before,
  BTLV_GAUGE_DrawBar wrote to the DS address 0x06401B60.
- `b80ccc4b0c`: the same for the sub screen's OBJ VRAM base, an enum
  constant at four sites (ov094 btlv_input.c: the move buttons and the
  back button's actor; ov119 pokemontrade_2d.c: the box icons' copy).
  Before, the move buttons wrote to 0x06602xxx in every battle.

Every ROM is byte-identical.

The step before, from `4c14eed41d`, five commits, all for a build whose DS memory is
not at the DS's own addresses (the Vita, `BW_DS_IDENTITY=0`), where a word
the registry calls a number stays a DS address:

- `layout/data_objects.json` types the tables that pair an overlay id with a
  pointer into that overlay.  `fedf3696e2`: the proc tables, each row's proc
  data a pointer into the row's overlay: the field menu's (ov010
  `d_021712CC`, 12 rows, the party screen's and the Bag's among them), the
  IR compatibility steps
  (ov101), the Battle Recorder's scenes and proc operations (ov187, ov186)
  and the Wi-Fi battle match steps (ov199).  Before, PROCSYS_StepProc read a
  screen's proc data through a DS address: the Bag and the party screen
  stopped the game in Vita3K.  `86921fe187`: the field gimmicks' init, exit
  and update tables and the encounter effects' table (ov021), and the SDK's
  three-word jump functions as functions.  An extern's `region` there is a
  name or a sorted list of names (a target in overlays that load at the same
  address); the port's tools read an extern's `kind` only.
- `d63afcba82`, `ec440a717a`: the Pokédex list's and the Hall of Fame's
  VBlank tasks (ov209 ZUKAN_LIST_VBlankTask, ov171 DENDOU_VIEW_VBlankTask)
  reach the IRQ check word as `SDK_AUTOLOAD_MAIN_TWL_START + 0x3ff8`, with
  the symbol's row in each file's header, like the 47 other sites.  Before,
  an enum-typed base (0x02FE0000) that tools/dsaddr.py did not rewrite: an
  invalid read and write at 0x02FE3FF8 every frame of the Pokédex list.
- `e36f4f5448`: the Battle Subway gimmick's exit and update functions have
  their names back the right way round (ov052).

Every ROM is byte-identical.

The step before, from `aad1985977`: the field's weather table (ov021 `gWeatherTable`,
0x021D8868) has its 15 task parameters marked as pointers into the weather
overlays ov024 to ov028 (each entry's own overlay id says which).  The port
relocates them like any data pointer: the target's bytes in main RAM are the
same whichever weather overlay is loaded.  Before, each was a number, and
with the DS memory in movable blocks (the Vita, `BW_DS_IDENTITY=0`) the
field's weather set-up read through a DS address
(WEATHER_TASK_LoadArchive).  With this and the step below the field loads
and runs in that mode on Windows.  The ROM is byte-identical.

The step before, from `1ac0ea601c`: `layout/data_objects.json` marks a data word
that holds the entry of a function in another overlay loaded with its own as
a pointer (463 words in 71 objects of ov010, ov021 and ov054), each target
with its overlay in the object's externs.  Before, such a word was a number:
the port did not relocate it, and every call through it was a call to a DS
code address (the field models' move procedures and attribute checks, each
frame for each walking character), caught by the fault handler on Windows and
on a Vita and not at all in Vita3K.  The port's overlay plan now rereads the
file when it changes (cmake/overlays.cmake).  Also in the step: three ov198
cursor callbacks recorded as matched.  The ROM is byte-identical.

The step before, from `72a93b25c9`: battle var 0x1F is named
`WAZAVAR_RANK_EFFECT_STAT` (the stat a move's stat change raises, 10 for
all five; the chance is var 0x26), so Ancient Power, Silver Wind and Ominous
Wind's handler sets the stat, not a chance (sdk/handler_params.json follows
it).  The battle party list's two bytes read from party values 0xAE and
0xAF are named `type1` and `type2`.  The ROM is byte-identical.

The step before, from `002b3fc4cc`: 725 symbol lines in 167 files that name a
function of another overlay (or of twl) now carry its region, as the ARM9
stub list showed was missing: ovlink took each such call for an ARM9
function and linked a panicking stub, so the call panicked (any Mold
Breaker attack and Entrainment, ov093 calling ov095's BTL_ID_* sets; ov095
calling ov093; ov010 and ov021 calling each other; ov009's Wi-Fi functions;
the twl functions).  The ROM is byte-identical.

The step before, from `455e3a978c`: the day care's TM scan (ov021 sodateya.c)
runs to `ITEM_LAST` in place of a literal 626, so on the PC build it
reaches a TM a mod adds under `limit.items` (sdk/machines.c,
machine_items.txt); the ROM is byte-identical.  `8ec19eaed9` on the way is
names: BTL_SERVER_FLOW_IsPokeFloating (was IsPokeGrounded, its result
inverted in name only), the sick add and end messages, WAZA_RANGE_ALL_OTHERS
4 and ALL_ENEMIES 5, BTL_STRTYPE_STD and BTL_STRTYPE_SET; the port names
none of them.

The step before, from `f442bc82f3`: types past the game's 17 for mods, and names; the
ROM is byte-identical.  port_limits.h names BW_LIMIT_TYPE_LAST, and
arm9/poke_type.h gives POKETYPE_LAST, POKETYPE_COUNT and POKETYPE_NONE.  The
PC build reads the type chart as [attacker * POKETYPE_COUNT + defender] and
takes 31 as "no type" at every place the DS writes or tests 17 (Roost, a
typeless move, Conversion 2, Color Change, the last move type, the Pokedex
info page), so the port can give the game a larger chart (sdk/type_chart.c,
limit.types).  CMakeLists.txt turns limit.types on only for a tree that has
BW_LIMIT_TYPE_LAST.  Renames the port meets in comments only:
BtlPokeParam.lastTargetPos is lastMoveType, and the battle effect values
that were called type codes are ball ids (BTLV_EFFVM_CmdSetBallSource,
params.ballItem, BTLV_EFFECT_StartBallThrowEffect).  The six commits on the
way (`dc644d1950` to `a8024130fb`) are names from the game's data and its
battle handler tables; the port's patches name none of them.

The step before, from `58702c9d73`: one host guard and names; the ROM is byte-identical.
WEATHER_DIAMOND_DUST_UpdateParticle (ov025) takes a sparkle's age modulo two
intervals that its spawn function can make 0 (remainders of a negative random
number plus a constant).  The DS runtime divide gives 0 for a divisor of 0;
the host build trapped, about a second after the weather began: Icirrus City
on 31 December, the calendar's one diamond dust day, ended the program.  The
host now takes the DS's result.  CLACT_GetActorAnimIndex (was
CLACT_GetActorAnimSeqCount) returns an actor's current frame, and its ov127
wrapper is WIFI_2DCHAR_GetActorAnimIndex; the port names neither.  `4b84d33910`
on the way is a tool (tools/assets/waza.py), not game source.

The step before, from `7a8609c5c3`: five sites read a stream pointer in the same
expression as the call that moves it (`vm->pc + VM_GetU32(vm)`).  The DS
calls first; the host GCC read the pointer first, 4 bytes short.  On PC
SCRCMD_POKEMON_FLD_SetWarpTable's table then had no end marker where
SCRCMD_POKEMON_FLD_CountWarpEntries looked, so every elevator's floor list
held only "Cancel" (issue #33), and TR_AI_CmdIfValueInList and
TR_AI_CmdIfValueNotInList compared against a list that began with their own
jump offset.  Each read is its own statement now; the ROM is byte-identical.
SCRIPT_SYS_CreateVm and BTL_SERVER_CMD_ReadNext are written the same way
(GCC had them right; another compiler may not).

The step before, from `f80d1d39cf`: names only, the ROM is byte-identical. The
event every lost battle ends in is SCRCMD_NETWORK_CreateWhiteOutEvent (was
SCRCMD_NETWORK_CreateCommProcEvent, ov010 0x0215F6E8), the function the
port's `whiteout` event is bound to (mod/declared_set.txt), with
SCRCMD_NETWORK_WhiteOutEventMain and the script commands
SCRCMD_WORK_CmdEndScriptWhiteOutA and B.

The step before, from `471089560c`: four host guards where the DS runtime divide
gives the dividend for a divisor of 0 and the host build trapped.
SCROLLBAR_GetPosFromValue (arm9 comm_history.c) divides by a list's scroll
range, 0 for a list with nothing to scroll, which crashed the Pokedex's
first opening (issue #22); CircleGraph_ComputePercents (ov217) when every
count is 0; and the download progress of Mystery Gift (ov121) and the Wi-Fi
competition (ov175) while the total length is unknown.

The step before, from `4d41d213fa`: the language maps' word_pairs.tsv lists every
data pointer word that two rows of its region read back as different
English addresses (overlays sharing a window), with the English value.
On another cartridge, ov010's shortcut table pointed at the party screen's
process data through ov021's reference row (the overlay loaded at the time)
instead of ov091's, so Pokemon and Options in the field menu crashed on
every European Black cartridge.

The step before, from `5d972e9238`, is below.

The step from `5d972e9238`: four host fixes.  Three in ov121 mystery_album.c, for a
received Pokemon gift's card.  MYSTERY_ALBUM_SetupIcons passed a palette's colours where
CLACT_TransferPalette takes its header; the host build read a colour as an
address and stopped when the card opened (046545fdcb); MYSTERY_ALBUM_PathAnimStep
divides by a step's x distance, 0 on a step with no x movement, where the
DS divide gives 0 (86e603506e), and by a step's frame count, 0 for one
step, where the DS divide gives the dividend (24b29593f9).  And arm9 OS_InitLock's
"initialized" flag is a global on the host (bw_os_lock_initialized), which
sdk/port_reset.c clears, so a soft reset fills the lock words again
(4d41d213fa).

The step before, from `ba4d778afe`: an overlay's reference rows in
`layout/langmap/<target>.tsv` are now the owning region's own runs, with an
owner column, and `word_pairs.tsv` lists the pointer words no run covers.
Before, a reference run could bridge overlays that share a window: German
ov010's script table pointed into ov021 with ov010's shift, and a script
command jumped into the middle of a function.  sdk/langmap.c reads a word
that leaves its region by those rows, the loaded owner first.

The step from `b137ffc2b3`: a PC build picks the cartridge's language
(`g_pm_language`, 60abd747eb) and version (`g_pm_version`) at run time,
and `layout/langmap/` maps English Black's addresses to White's and the
French, German, Italian and Spanish cartridges'. eidos defines both
variables and lays the other cartridges out as English Black's
(sdk/langmap.c). All twelve cartridges still build byte-identical.

The step before, from `488f1b36ac`: symbols rows for calls into other overlays
that had none, so the port routes them instead of stopping at a stub: the
trade screens (ov117 into ov119), the wireless setup (ov016 into ov009), a
field script command (ov021 into ov010) and the Global Trade Station
(ov135 into ov114).  The DS bytes are unchanged.

The step before, from `97d0bcae17`: all twelve cartridges build byte-identical,
Japanese included.  `BTLV_SCU_Create` takes its stack arguments as one
struct on the DS only (the host keeps the eight parameters); a
Japanese-only panic print gains an argument.  The English port is
unchanged.

The step before, from `722f64a8ea`: issue #6.  `BTL_CLIENT_HasMonParamDropped`
(ov093) picks the recall message from how much HP the foe lost, divided by
the foe's HP; switching after the foe's Pokemon fainted divided by zero.
The DS divide (`_u32_div_f`) returns the dividend for a zero divisor, so the
host build now returns that too; the DS line is unchanged.  The step also
takes aletheia's Japanese sites (`#if LANGUAGE == LANGUAGE_JAPANESE`, the
English bytes unchanged): tools/gamecut.py now resolves those conditions for
the English build, as it did `__MWERKS__`, because btlv_core.c gives one
`if (...) {` per language.  scrcmd_gimmick.c's door command names its real
ov046 callee (`FIELD_GIMMICK_ROTATING_ROOM_StartButtonEvent`, the same
English address).

The step before, from `af30cc5499`: the same `src/game` builds the French, German,
Italian and Spanish cartridges. `version.h` gains `LANGUAGE` (English by
default, so an unchanged build is the English game), `PM_LANG_ID`,
`PM_LANG_MONTH_AS_NAME` and `PM_LANG_VERSION_KEY`; about 140 `#if LANGUAGE`
sites keep the English code in their `#else`. For the host:
`WORDSET_SetSlotFromMsg119` takes a u16 (ov021's
`SCRCMD_BufferSpeciesEntryName` has a host u32 wrapper, as
`SCRCMD_BufferSpeciesName` does); ov218's `UN_SELECT_DrawFrameListRow` has
one typed definition; ov125's GdsRap client field `protocolVersion` is
`language`. The port builds the English game as before.

The step before, from `d0dcff7c3a`: BTLV_INPUT_CreateWazaCursorActors' host branch read
the move cursors' animation sequence 0x20 bytes past the right slot, a
leftover byte that crashed the 32-bit build at a trainer battle's second
action menu (the 64-bit build read a harmless value by luck); the DS bytes
are unchanged.

The step before, from `09b1de5b57`: functions the DS returned a value from but the C
typed void (the sprite renderer's OAM entry callbacks, the dex skin tile
getter, the screen wipes' pattern handlers, the GTS category input and the
online battle reports) return it, which the 64-bit
build needs (a void function returns 0
there, where a 32-bit build kept a leftover register by luck); two that
returned a leftover register value have a host form; every header declares
the struct tags its prototypes use; size_t is the host C library's on a
host; register addresses are spelled
`IOREG_ADDR(...)` (tools/dsaddr.py reads it as the number) and some data is
declared in per-file headers (tools/armdata.py reads those too).

The step from `81bee6c096`: the 64-bit ready source (real pointer types,
recovered structs, host layout fixes), side-effecting operands read in DS
order, and defined host forms for loops that read past an array. Every
build of the port is 64-bit from this pin on.

The step from `35757dff7f`: the battle view's split between move effects
and other effects is a name, `BTLV_EFFECT_MOVE_END` (0x231), and the field
object code table count is `FLDMMDL_OBJCODE_TABLE_COUNT` (799). The port
keeps both at their DS values for now (sdk/bw_limits.c): the split follows
the move limit once the battle server's effect ids are named too.

The step from `007ff772c4`: the move limit is a name, `MOVE_LAST`, that the
DS build keeps as 559 and the port answers with bw_limit_get, and the
battle's per-move work table (BTL_CALC_Init) is sized from it.

The step from `ee858de0cf`: the item limit is a name, `ITEM_LAST`, that the
DS build keeps as 626 and the port answers with bw_limit_get
(sdk/bw_limits.c), so a mod can raise it.

The step from `7341756a45`: 9760237ef0 gives the ov198 bag cursor
callbacks real functions (they were filed as data, and the battle bag and
Pokemon list panicked in an overlay stub), and ee858de0cf makes every
header self-contained, so a function tools/ovlink.py cuts out of its unit
needs only that unit's includes.

At this pin every overlay compiles (EIDOS_OVERLAYS=ALL).  Each place the
DS and the host differ is a whole-statement `#ifdef __MWERKS__` guard with
a row in aletheia's docs/ORIGINAL_BUGS.tsv, so tools/gamereturns.txt is
empty and every variadic function takes the host <stdarg.h> through
src/game/sdk_stdarg.h.

The port compiles this revision's `src/game` (the only tree the build
compiles, docs/game-tree.md).  tools/gametree.py takes each function's
address from `layout/function_addrs.tsv`, so the manifest gaps that
tools/gametree_extra.txt used to fill are gone.  The previous pin, `f1406b96ff` (cleanup wave
10), is the last one the `src/matched` build was run against; at the new pin
some tests name src/matched functions by their wave 19 names (TP_, MIC_,
RtcSendPxiCommand), so `matched` is kept for comparison runs against that
older export only.

To move an export to a newer pin without losing the generators' caches,
`tools/syncexport.py REPO COMMIT DEST` rewrites only the files the two
commits differ in (docs/game-tree.md, "Build speed").

The pin lives in `cmake/aletheia_pin.cmake` as `EIDOS_ALETHEIA_PIN`.

## What it is for

- A reproducible build. The same revision of aletheia gives the same matched
  sources, so a difference in a build is a difference in eidos.
- A deliberate update. A rename or a split in an aletheia lane shows up as a
  warning at configure time, so moving the port to a new revision is a
  recorded act rather than a surprise.

## How the check fires

`cmake/aletheia_pin.cmake` runs at configure time. `cmake/dsaddr.cmake`
includes it, and CMakeLists.txt includes `cmake/dsaddr.cmake`
unconditionally, so the check runs on every configure. It compares
`git -C $ALETHEIA_ROOT rev-parse HEAD` against the pin and warns, without
failing the build, when either holds:

- HEAD is another commit. The warning names the pin and the checkout.
- Tracked files have uncommitted changes. The pin names a clean tree, so the
  compiled sources are not that revision even when HEAD matches it. The
  warning counts the changed tracked files. A warning that names many of them
  means a wave is in flight: the port is compiling a tree that is not the pin,
  so the result is not the pin's result. The clean copy below exists for
  exactly this case. Untracked files do not warn, because the build compiles
  only the files `CMakeLists.txt` names, and those are tracked.

A build against a newer checkout is allowed. The warning is a record, not a
gate. The check prints a `STATUS` line when the checkout is the pin and is
clean.

When `ALETHEIA_ROOT` is a clean copy made by `tools/pinned_checkout.py`, it
has no `.git`. The check reads the revision from the copy's
`.eidos-aletheia-rev` stamp instead, and prints a `STATUS` line when it is the
pin.

## Building against a clean copy

A wave in an aletheia lane leaves uncommitted changes, and the port then
builds something other than the pin. `tools/pinned_checkout.py` exports the
pin to a read-only copy outside the repository and prints the path to pass as
`ALETHEIA_ROOT`:

```
python tools/pinned_checkout.py            # make or reuse the copy
python tools/pinned_checkout.py --where    # print the copy's path
python tools/pinned_checkout.py --check    # report the copy, export nothing
python tools/pinned_checkout.py --force    # rebuild the copy
```

The copy lands at `%LOCALAPPDATA%\eidos\aletheia-<short-rev>` on Windows
(`~/Library/Caches/eidos/...` on macOS, `$XDG_CACHE_HOME/eidos/...` or
`~/.cache/eidos/...` elsewhere). The revision is in the directory name, so a
second run reuses a copy that is already the pin, and a moved pin makes a
second directory. The tool reads the revision from `EIDOS_ALETHEIA_PIN` in
`cmake/aletheia_pin.cmake` and never writes to the source checkout.

The copy holds the tracked files at the pin and nothing else. `extract/data`
is not tracked, so pass `BW_DATA_ROOT` when the extracted assets live in the
working checkout:

```
cmake -S . -B build \
    -DALETHEIA_ROOT=%LOCALAPPDATA%\eidos\aletheia-f1406b96ff \
    -DBW_DATA_ROOT=<working checkout>/extract/data
```

## Updating the pin

Move the pin when the port is verified against a new aletheia revision. Edit
`EIDOS_ALETHEIA_PIN` in `cmake/aletheia_pin.cmake`, update the revision, the
date and the subject above, and rebuild. `tools/pinned_checkout.py` reads the
same name, so run it once for the new revision to make the clean copy.
Nothing else reads the pin.

This file is about the aletheia revision and the build's reproducibility.
`docs/archive/status.md` is the port's own status and is a separate document.

Note: this file is named `docs/aletheia-pin.md`, not `docs/STATUS.md`.
`docs/` is case-insensitive on Windows, so a `docs/STATUS.md` is the same
file as the port's `docs/archive/status.md`; the two cannot both exist.

# Compiling aletheia's src/game

aletheia keeps its matched code twice. `src/matched/` is the record of the
matching work: one function, or one small unit, per file. `src/game/` is the
program as it was most likely written: one `.c` per original source file
(translation unit, TU), with real names, one declaration per function and the
fixes the restructure made. The port compiles `src/game/`. This document is
the plan for that move and its state.

## Why

- The fixes live only in `src/game/`. A call that relied on a register passing
  through on the DS (`PARTICLE_KillAllEffects()` in `PARTICLE_DeleteSystem`,
  which reads its argument from r0) passes the argument there; on a host the
  callee otherwise reads garbage. Measured on calls whose argument count is
  below the callee's parameter count: 231 call sites in the `src/matched/`
  files the boot compiles, 65 in the whole of `src/game/`.
- The renames, the corrected manifests and the merged declarations are made in
  `src/game/`; `src/matched/` keeps the names it was matched under.
- The finished decompilation is `src/game/` (aletheia's `src/game/README.md`).

## What changes

| Part | `src/matched/` today | `src/game/` |
|---|---|---|
| The unit of compilation | one function or small unit per file | one original source file, often dozens of functions |
| Where a function's file is found | the manifest's `source` field | `tools/gametree.py`: the file headers' `function:` lists, each name's address from the manifests |
| The ARM9 boot closure | files pulled in one by one | whole TUs pulled in, so more code compiles and more callees are reached |
| A function the port supplies itself (a shim in `sdk/`, an `sdk/asm/` body, a `stubs/reimpl_`) | the whole matched file is left out (`EIDOS_BOOT_SHIM_REPLACED`, by path) | the function's definition is cut out of the TU's copy, by name; the rest of the TU compiles |
| An `asm` body | the file is replaced by `sdk/asm/<file>.c` | the body is cut out of the copy and supplied by name from `sdk/asm/` |

## The steps

1. `tools/gametree.py`: src/game's TUs as manifest-shaped entries. Done.
   1367 TUs, 35189 functions, 34919 with an address; the rest are veneer
   spellings and runtime routines, found by name.
2. The cut: a copy step beside `tools/dsaddr.py` that removes named function
   definitions and every `asm` body from a TU's copy, leaving a prototype, so
   the port's own definition is the only one in the link.
3. `tools/closure.py`, `tools/bootlink.py`, `tools/ovlink.py`: an index built
   from `tools/gametree.py` when the build compiles src/game, keyed the same
   way, so the walk, the boot generator and the overlay linker run unchanged
   above it.
4. `cmake/boot.cmake` and `CMakeLists.txt`: the boot's seeds, the shim list
   and the eidos library's matched files named by function instead of by
   `src/matched/` path; a CMake switch, `EIDOS_SOURCE_TREE` (matched or game),
   while both work.
5. The pin moves to an aletheia revision with src/game, the tests run, the
   title and NEW GAME runs reach at least where they do from src/matched, and
   the switch's default becomes `game`.  Done at aletheia `c83b7b91d2`
   (2026-10-20): 61 of 61 tests pass, and a NEW GAME run reaches the Nuvema
   Town scene at frame 10,900 as the src/matched build did.
6. `stubs/` and `sdk/asm/` drop what src/game made unnecessary.
7. The switch is gone (2026-12-20): the build compiles src/game only.  The
   build tools still read `EIDOS_SOURCE_TREE=game`, which CMakeLists.txt
   sets for them.

## What compiling src/game needed

- **One cartridge.** src/game holds the code of every cartridge.  What only
  the Japanese or the Korean ones have is marked: an `#if LANGUAGE`, a `ja`
  or `ko` at the end of a `symbols:` row, or a `cartridge:` line for a whole
  file.  `tools/cartridge.py` is the one place that reads these marks, and
  every tool asks it.  The addresses of such a row or file are the other
  cartridge's, so the tools leave them out.  A mark it does not know stops
  the build.
- **Cuts.** Each unit compiles as a copy with its mwcc `asm` bodies and the
  functions the port defines removed (tools/gamecut.py, `boot_cuts.txt`).
  Every tool that reads a unit reads that copy: the boot generator, the
  overlay linker (`--cut-list`) and the data tool (`--cut-list`).  A
  replacement in `sdk/asm/` is found by name or by address (`func_0200421A.c`
  is `SVC_CpuSet`).
- **Patches.** `stubs/ov/patch_ovNNN_<name>.c` names a unit and functions
  (` * patches: src/game/... NameA NameB`): those are cut from the unit and
  the patch compiled beside it.  For a fix aletheia keeps out of its source
  (the u16 font pointer of NAMEIN_GRAPHIC_InitInputField) or has not landed.
  A patch declares the game's types and prototypes itself, and they must be
  the game's exactly: a struct or union passed or returned by value is
  declared whole, every member, because its shape decides how WebAssembly
  passes it (a one-member union is a plain i32, the game's `union SickCont`
  goes through a hidden pointer).  A call across the two shifts every
  argument through the overlay slots instead of failing: a patch's
  one-member `SickCont` made `BTL_POKEPARAM_GetSickContRaw` write over a
  trapped Pokemon's battle data (Bad Eggs after Sand Tomb, 0.2.8 and 0.2.9).
  tools/build64.py fails the 64-bit build when wasm-ld reports a patch with
  other parameters than the game's definition.
- **Old spellings.** The port's own C keeps src/matched's names; a generated
  header maps them (tools/gamespell.py, `gamespell.h`, and
  tools/gamespell_extra.txt for names src/matched no longer has).  The boot
  generator applies the same map.
- **Addresses.** A src/game unit lists its functions in no address order.
  Each function's address comes from aletheia's `layout/function_addrs.tsv`,
  and failing that from the manifests (tools/gametree.py).
  tools/gametree_extra.txt can add a row that neither has.
- **Narrow returns.** mwcc extends an 8- or 16-bit return value in the
  callee, so on the DS a caller that declares the function `u32` still reads
  the right value.  GCC on x86 leaves the upper bits of eax undefined: ov021
  declared `u32 EVENTDATA_SYSTEM_SearchBgEventScriptIdTalk` (defined `u16`),
  saw 0xFFFF ("no script") as a script id and crashed.  The compile copy
  declares the definition's type instead (tools/gamecut.py `fix_returns`).
- **Missing returns.** A non-void function that falls off its end returns
  what r0 holds on the DS and garbage on x86 (ZONEDATA_GetChangedZoneId, so
  a new game started on a random map).  aletheia adds the explicit return;
  GCC's `-Wreturn-type` finds them.
- **Scanner forms.** Old-style (K&R) definitions, types from included
  headers (`../types.h`), `static` from an earlier declaration, `ovNNN_id`
  pasted by a macro, linker symbols in static initialisers.
- **Data bytes.** A few units include `build/gen/*.inc` game bytes;
  tools/aletheiagen.py runs aletheia's generator against the player's
  extract at configure time.
- **The ARM9 closure.** Every src/game ARM9 unit is seeded (a function only a
  data table reaches, such as TRIAL_HOUSE_SAVE_GetSize, has no other way in);
  `crt0.c` is left out (stubs/game_crt0.c keeps OSi_ReferSymbol).

## Build speed

The generators read tens of thousands of aletheia files.  tools/alcache.py
keeps what they derive (manifest addresses, symbol rows, each file's parse)
keyed by the files' paths, sizes and times, so a configure after the first
re-reads only what changed: about 2 minutes, from 26.  tools/syncexport.py
moves an export to a newer commit in place, which keeps those caches warm;
an antivirus exclusion for the export and build folders makes a cold run
several times faster.

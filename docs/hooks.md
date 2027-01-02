# Replacing a function of the game

eidos never edits aletheia. Where it must change what the game does, or where
the DS's version of a function cannot run on a host, a function of its own is
compiled in the original's place. This page says how that works, how it is
checked and what is replaced today.

This is the port's own mechanism. A player's mod works at run time instead:
game files ([mods.md](mods.md)), events ([mod-events.md](mod-events.md)) and
overrides ([mod-overrides.md](mod-overrides.md)).

## The three ways

| The function is in | The replacement is in | How it takes the place |
|---|---|---|
| an overlay | `stubs/ov/patch_ovNNN_<name>.c` (141 files) | `tools/ovlink.py` cuts the named functions out of the game's file and compiles the patch beside it |
| the ARM9 program, game code | `stubs/reimpl_*.c`, or the `sdk/` file the feature is in | the boot plan (`tools/bootlink.py`) leaves out a function eidos defines; `boot_cuts.txt` in the build lists them |
| the Nintendo libraries | `sdk/` (files, threads, heap, graphics, the DS address space) | the same; most talk to hardware a host does not have ([boot.md](boot.md)) |

Calls bind by name, so every other function of the game reaches the
replacement without a change.

Prefer an event of the mod layer where one fits: it changes nothing while no
mod asks. Prefer reading the game's state from `sdk/` or `engine/` where the
feature only needs to know something.

## An overlay patch

```c
/*
 * patches: src/game/ov119/pokemontrade_nego.c POKETRADE_NEGO_StepSendReply
 * keeps declarations
 *
 * What it changes and why, and what it does when the feature is off.
 *
 * symbols:
 *   POKETRADE_NEGO_SetStep  0x02199F2C  thumb  ov119
 */
```

- **`patches:`** names the game file and one or more functions in it. The
  build stops when a name is not there, so a rename in aletheia is seen.
- **`keeps declarations`** leaves the cut functions' prototypes in the game's
  file, for functions above them that call them.
- **`symbols:`** gives the address of each name the patch uses that the
  game's file does not declare, data included.
- Copy the original function and change as little as possible. What needs
  state or logic of its own goes in `sdk/`; the patch calls it.
- Spell each function of eidos as an `extern` in the patch, not through a
  header: the generated link header declares every unknown callee as
  `int f()`, and a prototype hidden in a header would clash with it.
- With the feature off, or with no mod asking, the patch does exactly what
  the original does. The header says so.

## An ARM9 replacement

Define the function under the game's name in the `sdk/` file of the feature,
or in `stubs/` when it belongs to none. The boot plan then leaves the
original out. `stubs/reimpl_<address>.c` files exist for one of these reasons,
named in each header:

- the original passes an argument in a register without naming it in C
  ([boot.md](boot.md#arguments-in-registers));
- it holds an address of DS memory the build cannot rewrite;
- it is a stand-in for the 64-bit test build of `libeidos`, which the game
  does not use.

## The check

`tools/patch_originals.tsv` holds a fingerprint of every replaced original,
comments and spacing left out. The test `patch_originals` compares them with
the aletheia checkout. When it fails, the game's function changed after the
copy was made:

1. read what changed in aletheia;
2. bring the copy up to date where it matters;
3. record the new original:
   `python tools/patch_originals.py <aletheia> --accept NAME`.

A new replacement is recorded the same way. A right fingerprint says the
original is the one that was read. It does not say that the copy is right.

## Switching one off

A replacement that changes how the game plays has a name and asks
`bw_hook_enabled("<name>")` (`sdk/mod_hooks.h`). `EIDOS_HOOKS_OFF=name,name`
(or `all`) and `--no-hook NAME` turn it off for a run, to see whether a fault
is ours.

| Name | What it does |
|---|---|
| `title_settings` | the SETTINGS row of the title menu and the settings screen |
| `ingame_settings` | the field menu's OPTIONS opens the same settings screen; off, the game's own Options with the port's pages |
| `mp_intro` | a new multiplayer game takes the player's own name and look and skips the questions ([multiplayer.md](multiplayer.md)) |
| `mystery_gift` | Mystery Gift's downloads come from the relay |
| `battle_yesno` | keeps the battle's yes / no answers for the one-screen interface |
| `battle_fixed_points` | on the real map, effects at a fixed point of the DS's battle ground go to where the fighters stand |
| `key_repeat_wait` | a held key repeats no sooner than the game's default (#55, #50) |
| `move_known` | the event `move.known` for mods |

## Replacements without a switch

These do the game's own work when the feature is not in use, so there is
nothing to switch.

| What | Where |
|---|---|
| A mod's moves, abilities and items that work like a built-in one ([battle-handlers.md](battle-handlers.md)) | `patch_ov093_*`, the `*_ability.c` patches of overlays 21, 92, 93, 95 and 96; `sdk/battle_handlers.c`, `sdk/move_kinds.c`, `sdk/poke_value.c` |
| Battle gimmicks ([battle-gimmicks.md](battle-gimmicks.md)) | `patch_ov093_*`; `sdk/battle_gimmick.c` |
| Forms past the 31 a box record can hold ([game-tables.md](game-tables.md)) | `patch_ov093_btl_pokeparam_form.c`, `patch_ov021_field_encount_form.c`; `sdk/mon_form.c`, `sdk/dex_save.c`, `sdk/wild_forms.c` |
| The ability of a wild or given Pokemon in a form a mod adds, and the form in the script command `WildBattle` ([game-tables.md](game-tables.md)) | `patch_ov021_field_encount_ability.c`, `patch_ov010_scrcmd_proc_gift.c`; `sdk/mon_form.c` |
| The events of mods at places a call alone does not reach ([mod-events.md](mod-events.md)) | several `patch_ov*`; `sdk/mod_event*.c`, `stubs/reimpl_vm_control.c` |
| Link trades and battles a mod may refuse, and a joiner's save after a trade | `patch_ov119_*`, `patch_ov019_union_oneself.c`; `sdk/mod_event_link.c`, `sdk/mp.c` |
| Pictures made for a window wider than a DS screen (the Hall of Fame, effects, cameras) | `patch_ov180_*`, `patch_ov094_*` and others; `sdk/ui_hof.c` |
| A mod's text line that passes its window's edge is drawn up to 1 px a character tighter (`EIDOS_TEXT_FIT_LOG=1` logs each, [test-switches.md](test-switches.md)) | `PRINTSYS_PrintStep` in `sdk/text_fit.c` |
| Guards where the DS reads past a table or divides by zero and goes on, and a host stops | named in each file's header |

The list of every file is the folder itself: each header says what it changes.

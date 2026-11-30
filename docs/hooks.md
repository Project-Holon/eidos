# Code hooks

A code hook is port C that is compiled in place of one matched function, so
eidos can change what the game does without editing aletheia. There are two
kinds, and both exist already (docs/boot.md, docs/overlays.md):

| Where the function lives | File | Replaces |
|---|---|---|
| ARM9 | `stubs/reimpl_<addr>.c` | the matched file of that address |
| overlay NNN | `stubs/ov/reimpl_ovNNN_func_<addr>.c` | the file named in its `replaces:` line |

`tools/ovlink.py` leaves the matched file out of the overlay and compiles the
port file in its place. Calls inside the overlay bind by name, so every other
function of the overlay calls the replacement. The `replaces:` line is
mandatory (ovlink stops without it, and reports a file that replaces nothing,
which is how a renamed or deleted aletheia file shows up).

## How to write an overlay hook

1. Copy the matched file. Keep its whole header comment, `symbols:` block
   included: the link header resolves `d_...` and `ovNNN_id` names from it,
   so a data symbol the new code uses must be added to the block
   (`d_021BD66C 0x021BD66C data ov088 a4`).
2. Add ` * replaces: src/matched/ov/ovNNN_func_<addr>.c` to the header.
3. Spell every port function the file calls as an `extern` in the file, not
   through an included header: the generated link header declares each
   undeclared callee as `int f()`, and a prototype from a header that the
   scan does not see conflicts with it. Give port functions an `int` return
   (or `void` with no clash) and plain `int` or pointer parameters.
4. Gate each change on `bw_hook_enabled("<name>")` (via a small accessor in
   `sdk/`, as `sdk/mod_title.c` does). With the hook off the function must
   do exactly what the matched one did.
5. A hook that needs state or logic that is not game code lives in `sdk/`
   (compiled into the library), not in the overlay unit.

## Switching a hook off

`sdk/mod_hooks.h`: a hook is on unless named in the environment variable
`EIDOS_HOOKS_OFF` (comma separated, or `all`) or switched with
`bw_hook_set(name, 0)`; `eidos_boot --no-hook NAME` does the second.

## Limits

- A hook is compiled in. It is the port's own mechanism for its own features;
  a player's mod changes data through the VFS (member overrides, `sdk/vfs.h`)
  and logic through events and raw hooks at run time (`docs/modding.md`,
  `docs/mod-overrides.md`). A later step is a data-driven row table
  (docs/settings-design.md, "What is left") so most menu changes
  need no hook.
- A hook replaces a whole function. Two hooks cannot patch the same one.
- When aletheia renames or re-splits the file, ovlink reports it and the hook
  must be rebased by hand.

## Hooks in the tree

| Name | Files | What it does |
|---|---|---|
| `title_settings` | `stubs/ov/reimpl_ov088_func_021BB4B4.c`, `_021BA338.c`, `_021BA014.c`, `_021BAD08.c`, `_021BB608.c`, `_021BA2C8.c`; `sdk/mod_title.c`; `engine/platform/settings_ui.c` | the SETTINGS row of the title menu and the settings screen (sections Display, Layout, Controls, Sound) |
| `mystery_gift` | `stubs/ov/patch_ov121_mystery_net.c`, `stubs/ov/patch_ov121_mystery.c`; `sdk/mod_net.c` (`bw_mod_net_gift_*`); `engine/ui/recipe_mystery.c` | Mystery Gift's WFC download and wireless search answered from the relay's event list (metaxy docs/SPEC.md section 4b): no Nintendo WFC login, the gifts up today for the cartridge's language and game, a pick list when there are several |
| (battle tables) | `stubs/ov/patch_ov093_btl_event.c`, `_btl_server_flow.c`, `_btl_calc.c`, `_hand_tokusei.c`, `_hand_item.c`, `_hand_waza.c`, the `*_ability.c` patches of overlays 21, 92, 93, 95 and 96 and `patch_ov093_btl_pokeparam.c`, `patch_ov021_field_encount.c`, `patch_ov092_event_battle_return.c`; `sdk/battle_handlers.c`, `sdk/move_kinds.c`, `sdk/poke_value.c` (ARM9 `POKE_TOOL_GetBoxValue` and `POKE_TOOL_GetPartyValueRaw`) | a mod's moves, abilities and items that work like a built-in one, with their own numbers (docs/battle-handlers.md); no switch: with no table lines the functions are the game's own |
| (forms past 31) | `sdk/mon_form.c` (ARM9 `POKE_TOOL_SetBoxValue` and `POKE_TOOL_SetPartyValueRaw`; `sdk/poke_value.c`'s getters ask it), `sdk/dex_save.c` (the records beside the save), `stubs/ov/patch_ov093_btl_pokeparam_form.c` (`BTL_POKEPARAM_Create`, `ChangeForm`, `WriteBackToParam`), `stubs/ov/patch_ov021_field_encount_form.c` (`FIELD_ENCOUNT_LoadSlots`, `RollSlotMon`, `PickSlotByType`; `sdk/wild_forms.c`, a mod's wild_forms.txt) | a Pokemon's form of 32 or more, which the box record's 5 bits cannot hold (docs/game-tables.md, "New species"); no switch: with no Pokemon in such a form the functions are the game's own |
| (one-screen Hall of Fame) | `stubs/ov/patch_ov180_hall_of_fame_scene.c` (`HALL_OF_FAME_DrawParticles`, `SetActorVisible`, `StateTrainerScene`), `stubs/ov/patch_ov180_hall_of_fame_sprites.c` (`CreateTrainerSceneObjects`, `SpawnSparkles`, `SetPlateEnabled`); `sdk/ui_hof.c`; `engine/ui/recipe_menus.c` (the scene "ending") | while the one-screen interface shows the Hall of Fame: a type's effect through one camera of the window's shape, the champion's sprites on a stage as wide as the window, the game's bands and their text off (the style draws its own), and a wait of 90 frames for the game's 300 before the party comes (the interface shows the whole party at once; the game's parade of one Pokemon at a time runs unseen); no switch: in the two-screen layout the functions are the game's own |
| `mp_intro` | `stubs/ov/reimpl_ov088_func_021BC230.c` (and its `patch_ov088_STARTMENU_NewGameIntroMain.c` copy), `stubs/ov/patch_ov204_intro_cmd.c` (`INTRO_CMD_GetScenarioRow`); `sdk/mp_trainer.c` | in the one-screen layout, a new game of the Multiplayer screen takes the multiplayer name and the avatar's body: no name entry, and the professor's scenes without the boy or girl question and the name lines (docs/multiplayer.md, "The intro") |
| (link trades and battles) | `stubs/ov/patch_ov119_pokemontrade_nego.c` (`POKETRADE_NEGO_StepSendReply`), `stubs/ov/patch_ov019_union_oneself.c` (`UNION_ONESELF_CheckEntryParties`); `sdk/mod_event_link.c` | the events `trade.link` and `battle.link` (docs/mod-events.md, "Version 7"); no switch: with no mod refusing, the functions are the game's own |
| (a joiner's link trade save) | `stubs/ov/patch_ov119_pokemontrade_save.c` (`POKETRADE_SAVE_StepWaitSaveDone`); `sdk/mp.c` (`bw_mp_link_save_settled`) | on a joiner of a multiplayer game the trade's "Stopping communications" stays up after the save until the host has kept it, for a limited time (docs/multiplayer.md, "Saving"); no switch: outside a multiplayer game and on the host the step is the game's own |
| (whose Trainer Card) | `stubs/ov/patch_ov111_viewer_main.c` (`VIEWER_MAIN_SetupBgSlot`); `sdk/mp_trainer.c` (`bw_mp_trainer_card_shown`) | the card's picture takes the player's own look on the player's own card, another player's look on that player's card in a multiplayer game, the game's colours on any other card (docs/multiplayer.md, "The intro"); no switch: after the call the function is the game's own |
| `key_repeat_wait` | `sdk/key_repeat.c` (the link wraps the ARM9 `KEY_SetRepeatSpeed`, CMakeLists.txt) | a screen that sets its own key repeat (the Bag: every 3 frames after 6, the PC Box: every 6 after 6) starts to repeat a held key no sooner than the game's default 15 frames, so one press of a key or a controller button moves one row (#55, #50); how fast it repeats after that is the screen's own |
| `ingame_settings` | `stubs/ov/patch_ov010_event_shortcut_menu.c` (`EVENT_SHORTCUT_MENU_ProcEventMain`, `EVENT_SHORTCUT_MENU_CreateProcEvent`); `sdk/mod_title.c` (`bw_ingame_settings_*`), `sdk/game_options.c`, `engine/platform/mod_options_proc.c` | the field menu's OPTIONS opens the port's Settings screen (the title menu's, with a Game tab for the game's own five options and no Mods or Network tab) in place of the game's Options screen, so controls are bound from inside the game; B returns to the field menu. Off: the game's Options screen with the port's pages (docs/settings-design.md) |

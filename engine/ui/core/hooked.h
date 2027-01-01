/*
 * engine/ui/core/hooked.h -- the game's functions a page calls in the place of
 * the game's own screen, with a mod's hook on them.
 *
 * On the DS the screen itself calls these, so a hook runs there.  A page that
 * draws the screen in its place, or does its work (the PC boxes), calls the
 * same function, and a mod must see the call too: else it works on the DS
 * screens and not on ours.  Include this after the file's own declarations.
 * The names stay functions everywhere but in a call, so a test for NULL is
 * still one.  What eidos asks for itself (the mod services, a repair of a
 * save, the test tools) calls the function without this.
 */
#ifndef EIDOS_UI_HOOKED_H
#define EIDOS_UI_HOOKED_H

/* sdk/mod_slot.h: the hook of a mod, else `fn`.  No event fires. */
extern void *bw_mod_slot_or(unsigned int region, unsigned int addr, void *fn);
#ifndef BW_MOD_REGION_ARM9
#define BW_MOD_REGION_ARM9 0xFFFFFFFFu
#endif

#define UI_HOOKED_PARTY_VALUE \
    ((__typeof__(&POKE_TOOL_GetPartyValue))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02017E1Cu, (void *)POKE_TOOL_GetPartyValue))
#define POKE_TOOL_GetPartyValue(pp, id, arg) UI_HOOKED_PARTY_VALUE((pp), (id), (arg))
#define POKE_TOOL_ChangeForm(pp, form) \
    ((__typeof__(&POKE_TOOL_ChangeForm))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02017988u, (void *)POKE_TOOL_ChangeForm))( \
        (pp), (form))
#define POKE_TOOL_IsShinyOtIdPersonality(id, pid) \
    ((__typeof__(&POKE_TOOL_IsShinyOtIdPersonality))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02017ED8u, \
        (void *)POKE_TOOL_IsShinyOtIdPersonality))((id), (pid))
#define POKEPARTY_Add(party, mon) \
    ((__typeof__(&POKEPARTY_Add))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x0201A98Cu, (void *)POKEPARTY_Add))((party), (mon))
#define POKEPARTY_SwapMembers(party, a, b, heap) \
    ((__typeof__(&POKEPARTY_SwapMembers))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x0201AB8Cu, (void *)POKEPARTY_SwapMembers))( \
        (party), (a), (b), (heap))
#define ZUKAN_SAVE_RegisterSeen(zukan, mon) \
    ((__typeof__(&ZUKAN_SAVE_RegisterSeen))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x0200CFA0u, \
        (void *)ZUKAN_SAVE_RegisterSeen))((zukan), (mon))
#define MYITEM_SAVEDATA_AddItem(bag, item, n, heap) \
    ((__typeof__(&MYITEM_SAVEDATA_AddItem))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02007E50u, \
        (void *)MYITEM_SAVEDATA_AddItem))((bag), (item), (n), (heap))
#define GAME_DATA_GetMiscSave(gd) \
    ((__typeof__(&GAME_DATA_GetMiscSave))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02012F08u, (void *)GAME_DATA_GetMiscSave))((gd))
#define GAME_DATA_ContainsRecentId(gd, id) \
    ((__typeof__(&GAME_DATA_ContainsRecentId))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02012BF8u, \
        (void *)GAME_DATA_ContainsRecentId))((gd), (id))

#endif /* EIDOS_UI_HOOKED_H */

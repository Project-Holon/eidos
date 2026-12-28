/*
 * games/bw2/ui/sets/battle/effect_bg.c -- whether a move's effect background
 * shows (sdk/move_anims.c answers it for Black from a patch; here the effect
 * script's own work is read: BtlvEff.effvm is the script machine, its user
 * the BtlvEffVmWork, whose first word has gfxReloadPending while a script's
 * picture is in BG3).
 */

#include "battle/battle.h"

#define EFF_EFFVM             0x188u
#define FLAG_GFX_RELOAD       0x10u

extern void *VM_GetContext(void *vm);

int bw_anim_effect_bg_shown(void);
int bw_anim_effect_bg_shown(void)
{
    Bt b;
    void *vm;
    const u8 *work;

    if (!bt_read(&b)) {
        return 0;
    }
    vm = rdp(b.eff, EFF_EFFVM);
    work = gptr_ok(vm) ? VM_GetContext(vm) : NULL;
    return gptr_ok(work) && (rd32(work, 0) & FLAG_GFX_RELOAD) != 0;
}

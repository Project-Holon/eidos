/* level_diff.c -- the level difference of Black 2 and White 2's difficulty
 * (Easy and Challenge Mode), for battle.exp: BTL_SERVER_FLOW_CalcPartyExpShares
 * reads it from the battle's setup. */
#include <stddef.h>

struct BattleSetupParam;
extern struct BattleSetupParam *ov167_BTL_MAIN_GetSetup(void *btlMain) __attribute__((weak));
int bw2_level_diff(void *btlMain);

int bw2_level_diff(void *btlMain)
{
    const signed char *setup = btlMain != NULL && ov167_BTL_MAIN_GetSetup != NULL
                                   ? (const signed char *)ov167_BTL_MAIN_GetSetup(btlMain) : NULL;

    return setup != NULL ? setup[0x13C] : 0;    /* BattleSetupParam.levelDiff (arm9/btl_setup_types.h) */
}

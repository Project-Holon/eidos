/*
 * patches: src/game/ov010/fldmmdl_move.c FLDMMDL_MOVE_AttrEffectSplashOldPos FLDMMDL_MOVE_AttrEffectSplashNowPos
 * keeps declarations
 *
 * The rings in a puddle as a person leaves a cell and arrives on one.  The Pokemon behind the player has them where it
 * is drawn, one for each part of its feet, and none when it flies (sdk/follow.c).
 *
 * symbols:
 *   MAP_ATTR_IsRippleWater  0x021AB2F8  thumb  ov021
 *   FLDMMDL_GetGridOldX  0x0216D804  thumb  ov010
 *   FLDMMDL_GetGridOldZ  0x0216D81C  thumb  ov010
 *   FLDMMDL_GetGridNowX  0x0216D83C  thumb  ov010
 *   FLDMMDL_GetGridNowZ  0x0216D86C  thumb  ov010
 *   FLDMMDL_GetPosY  0x0216D8AC  thumb  ov010
 *   FLDEFF_RIPPLE_Start  0x021C484C  thumb  ov021
 */

typedef unsigned short u16;

struct Mmdl;
struct FieldEffectSys;

/* src/game/ov010/fldmmdl_move.c's, its first members */
typedef struct EventInfo {
    int nowAttr, oldAttr;
    u16 nowAttrValue, oldAttrValue, nowAttrFlag, oldAttrFlag;
    void *objCodeParam;
    struct FieldEffectSys *effectCtrl;
} EventInfo;

enum { RIPPLE_PARTS = 8 };

extern int MAP_ATTR_IsRippleWater(int terrainId);
extern short FLDMMDL_GetGridOldX(struct Mmdl *mmdl);
extern short FLDMMDL_GetGridOldZ(struct Mmdl *mmdl);
extern short FLDMMDL_GetGridNowX(struct Mmdl *mmdl);
extern short FLDMMDL_GetGridNowZ(struct Mmdl *mmdl);
extern int FLDMMDL_GetPosY(struct Mmdl *mmdl);
extern void FLDEFF_RIPPLE_Start(struct FieldEffectSys *fieldEffect, int gridX, int gridZ, int height);

/* sdk/follow.c */
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);
extern void eidos_follow_shift(const int *at);

static void ripples(struct Mmdl *mmdl, struct FieldEffectSys *effects, int x, int z)
{
    const int y = FLDMMDL_GetPosY(mmdl);
    int at[RIPPLE_PARTS][4], n = eidos_follow_feet(mmdl, at, RIPPLE_PARTS), i;

    if (n < 0) {
        FLDEFF_RIPPLE_Start(effects, x, z, y);
        return;
    }
    for (i = 0; i < n; i++) {
        eidos_follow_shift(at[i]);
        FLDEFF_RIPPLE_Start(effects, x, z, y);
    }
    eidos_follow_shift(0);
}

void FLDMMDL_MOVE_AttrEffectSplashOldPos(struct Mmdl *mmdl, EventInfo *info)
{
    if (MAP_ATTR_IsRippleWater(info->nowAttrValue) == 1) {
        ripples(mmdl, info->effectCtrl, FLDMMDL_GetGridOldX(mmdl), FLDMMDL_GetGridOldZ(mmdl));
    }
}

void FLDMMDL_MOVE_AttrEffectSplashNowPos(struct Mmdl *mmdl, EventInfo *info)
{
    if (MAP_ATTR_IsRippleWater(info->oldAttrValue) == 1) {
        ripples(mmdl, info->effectCtrl, FLDMMDL_GetGridNowX(mmdl), FLDMMDL_GetGridNowZ(mmdl));
    }
}

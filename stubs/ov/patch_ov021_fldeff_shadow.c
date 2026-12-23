/*
 * patches: src/game/ov021/fldeff_shadow.c FLDEFF_SHADOW_Update
 * keeps declarations
 *
 * The small round shadow under each person.  While the renderer draws the
 * shadows of the sun or the moon (sdk/field_sun.c) the person has one of
 * those, so the round one is thinned away with it: gone while the new one
 * is whole, back where there is none (indoors, in the rain, for the minutes
 * between sun and moon).  With the shadows off it is the game's.
 *
 * symbols:
 *   FLDMMDL_CheckCheckInfo  0x0216E1C4  thumb  ov010
 *   FLDMMDL_GetMmdlSys  0x0216D67C  thumb  ov010
 *   FLDMMDL_SysIsDrawEnable  0x0216D98C  thumb  ov010
 *   FLDMMDL_CheckStatusBitVanish  0x0216DAB4  thumb  ov010
 *   FLDMMDL_CheckMoveBit  0x0216D57C  thumb  ov010
 *   FIELD_EFFECT_DeleteObject  0x021AC154  thumb  ov021
 *   BILLBOARD_SetElemAlpha  0x0204F6B4  arm
 *   FLDMMDL_GetDrawOffset  0x0216D8B0  thumb  ov010
 *
 * FldeffShadow and FldeffShadowWork are src/game/ov021/fldeff_shadow.c's.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;

typedef struct FldeffShadow {
    void *fieldEffect;
    int baseOffset[3];
    void *billboardAct;
    void *board;
    u32 slotId;
} FldeffShadow;

typedef struct FldeffShadowWork {
    u32 hidden;
    FldeffShadow *shadow;
    struct Mmdl *mmdl;
    u16 mmdlCheck[4];
    u32 entryId;
} FldeffShadowWork;

#define SHADOW_HIDE_MOVE_BIT 0x8000
#define SHADOW_ALPHA 0x13               /* FLDEFF_SHADOW_ENTRY_LAYER: the alpha the game makes it with */

extern int FLDMMDL_CheckCheckInfo(struct Mmdl *mmdl, void *check);
extern void *FLDMMDL_GetMmdlSys(struct Mmdl *mmdl);
extern int FLDMMDL_SysIsDrawEnable(void *sys);
extern int FLDMMDL_CheckStatusBitVanish(struct Mmdl *mmdl);
extern int FLDMMDL_CheckMoveBit(struct Mmdl *mmdl, u32 bit);
extern void FIELD_EFFECT_DeleteObject(void *obj);
extern void BILLBOARD_SetElemAlpha(void *board, int elemIndex, u8 *alpha);
extern void FLDMMDL_GetDrawOffset(struct Mmdl *mmdl, int offset[3]);
extern void FLDMMDL_ACMD_GetDrawPos(struct Mmdl *mmdl, int out[3]);
extern void eidos_sun_person(const int drawn[3], int jump);     /* sdk/field_sun.c */
extern int eidos_sun_blob_alpha(int alpha);     /* sdk/field_sun.c; -1: leave it as it is */

void FLDEFF_SHADOW_Update(void *obj, FldeffShadowWork *work)
{
    int alpha, drawn[3], offset[3];

    if (FLDMMDL_CheckCheckInfo(work->mmdl, work->mmdlCheck) == 0) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    if (FLDMMDL_SysIsDrawEnable(FLDMMDL_GetMmdlSys(work->mmdl)) == 0) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    if (FLDMMDL_CheckStatusBitVanish(work->mmdl) == 1 || FLDMMDL_CheckMoveBit(work->mmdl, SHADOW_HIDE_MOVE_BIT) != 0) {
        work->hidden = 1;
    } else {
        work->hidden = 0;
    }
    FLDMMDL_ACMD_GetDrawPos(work->mmdl, drawn);
    FLDMMDL_GetDrawOffset(work->mmdl, offset);
    eidos_sun_person(drawn, offset[1]);
    alpha = eidos_sun_blob_alpha(SHADOW_ALPHA);
    if (alpha >= 0) {
        u8 a = (u8)alpha;

        if (a == 0) {
            work->hidden = 1;           /* (alpha 0 is an outline on the DS, not nothing) */
        } else {
            BILLBOARD_SetElemAlpha(work->shadow->board, (int)work->entryId, &a);
        }
    }
}

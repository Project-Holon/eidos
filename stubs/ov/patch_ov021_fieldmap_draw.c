/*
 * patches: src/game/ov021/fieldmap.c FIELDMAP_Draw3dNormal
 * keeps declarations
 *
 * The field's 3D draw.  The port says what each part of it is and gives the
 * camera (sdk/field_sun.c), for the shadows of the sun and the moon.  The
 * same things are drawn in the same order as by the game's function, and
 * with the shadows off the calls do nothing.
 *
 * symbols:
 *   FIELD_G3D_MAPPER_Draw  0x0218CC64  thumb  ov021
 *   FIELD_MSGBG_DrawTalkSys  0x0219047C  thumb  ov021
 *   FIELDSKILL_MAPEFF_Apply  0x021C7FB4  thumb  ov021
 *   MIi_CpuCopyFast  0x02082B0C  arm
 *   NNS_G3dGlbFlush  0x0206A854  arm
 *   NNS_G3dGeFlushBuffer  0x0206DB80  arm
 *   FIELD_EFFECT_Draw  0x021ABE0C  thumb  ov021
 *   FIELD_G3DOBJ_DrawAll  0x021C64E0  thumb  ov021
 *   BILLBOARD_ACT_Draw  0x02050790  arm
 *   UNION_EFF_Draw  0x0217F928  thumb  ov019
 *   FIELD_SUBPROC_MGR_RunDraw  0x021BB954  thumb  ov021
 *   WEATHER_Draw  0x021A1B38  thumb  ov021
 *   FLD_EXP_OBJ_Draw  0x021BE4F8  thumb  ov021
 *   FLD_PARTICLE_Exit  0x021C1AEC  thumb  ov021
 *   FLD3D_CI_DrawEffect  0x021C1C4C  thumb  ov021
 *   g_DefaultProjectionMtx  0x02148B54  data
 *   SCREENTEX_CameraState  0x02148BCC  data
 *
 * The game's own records
 * ----------------------
 *
 * FieldMap (src/game/ov021/fieldmap_types.h) by the offsets of the members
 * read here (they are 32-bit words on the DS and in the 32-bit program).
 */

typedef unsigned int u32;
typedef int fx32;
typedef struct MtxFx44 { fx32 m[4][4]; } MtxFx44;
typedef struct G3dGlobalState { unsigned char otherState[0x7C]; u32 flag; } G3dGlobalState;

struct FieldMap;

enum {
    FM_WEATHER = 0x020, FM_MSGBG = 0x028, FM_EXPOBJ = 0x034, FM_MAPPER = 0x048, FM_EFFECT = 0x094, FM_UNIONEFF = 0x098,
    FM_MAPEFF = 0x0A0, FM_CAMERA = 0x0A4, FM_LIGHT = 0x0A8, FM_BBD_MMDL = 0x0B0, FM_BBD_EFFECT = 0x0B4,
    FM_BBD_GROUND = 0x0B8, FM_MAPFUNC = 0x0BC, FM_PROJ_OFFSET = 0x104, FM_FLD3DCI = 0x124, FM_G3DOBJ = 0x130
};
#define FM(at) (*(void **)((char *)fieldMap + (at)))

extern MtxFx44 g_DefaultProjectionMtx;
extern G3dGlobalState SCREENTEX_CameraState;

extern void FIELD_MSGBG_DrawTalkSys(void *msgBg);
extern void FIELD_G3D_MAPPER_Draw(void *mapper, void *camera, int pass);
extern void FIELDSKILL_MAPEFF_Apply(void *mapEff);
extern void MIi_CpuCopyFast(const void *src, void *dst, u32 size);
extern void NNS_G3dGlbFlush(void);
extern void NNS_G3dGeFlushBuffer(void);
extern void FIELD_EFFECT_Draw(void *effect);
extern void FIELD_G3DOBJ_DrawAll(void *ctrl);
extern void BILLBOARD_ACT_Draw(void *act, void *camera, void *light);
extern void UNION_EFF_Draw(void *unionEff);
extern void FIELD_SUBPROC_MGR_RunDraw(void *mgr);
extern void WEATHER_Draw(void *weather);
extern void FLD_EXP_OBJ_Draw(void *expObj);
extern void FLD_PARTICLE_Exit(void);
extern void FLD3D_CI_DrawEffect(void *ci);

/* sdk/field_sun.c; the tags are G3D_TAG_* (engine/g3d/g3d.h) */
extern void eidos_sun_begin(void *fieldMap);
extern void eidos_sun_camera(void);
extern void eidos_sun_tag(u32 tag);
enum { TAG_NONE = 0, TAG_MAP = 1, TAG_OBJECT = 2, TAG_BOARD = 3, TAG_GROUND = 4, TAG_EFFECT = 5 };

static void shift_projection(const MtxFx44 *saved, fx32 offset)
{
    MtxFx44 proj = *saved;

    proj.m[3][2] += (fx32)(((long long)proj.m[2][2] * offset + 0x800) >> 12);
    MIi_CpuCopyFast(&proj, &g_DefaultProjectionMtx, 0x40);
    SCREENTEX_CameraState.flag &= ~0x50u;
    NNS_G3dGlbFlush();
}

void FIELDMAP_Draw3dNormal(struct FieldMap *fieldMap)
{
    const fx32 offset = *(const fx32 *)((char *)fieldMap + FM_PROJ_OFFSET);
    MtxFx44 savedProj;

    eidos_sun_begin(fieldMap);
    if (FM(FM_MSGBG) != 0) {
        FIELD_MSGBG_DrawTalkSys(FM(FM_MSGBG));
    }
    eidos_sun_tag(TAG_MAP);
    FIELD_G3D_MAPPER_Draw(FM(FM_MAPPER), FM(FM_CAMERA), 1);
    eidos_sun_tag(TAG_NONE);
    FIELDSKILL_MAPEFF_Apply(FM(FM_MAPEFF));
    savedProj = g_DefaultProjectionMtx;
    shift_projection(&savedProj, offset);
    NNS_G3dGeFlushBuffer();
    eidos_sun_camera();
    eidos_sun_tag(TAG_EFFECT);
    FIELD_EFFECT_Draw(FM(FM_EFFECT));
    eidos_sun_tag(TAG_OBJECT);
    FIELD_G3DOBJ_DrawAll(FM(FM_G3DOBJ));
    eidos_sun_tag(TAG_BOARD);
    BILLBOARD_ACT_Draw(FM(FM_BBD_MMDL), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_GROUND);
    BILLBOARD_ACT_Draw(FM(FM_BBD_GROUND), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_NONE);
    if (FM(FM_UNIONEFF) != 0) {
        UNION_EFF_Draw(FM(FM_UNIONEFF));
    }
    shift_projection(&savedProj, offset / 2);
    NNS_G3dGeFlushBuffer();
    eidos_sun_tag(TAG_EFFECT);
    BILLBOARD_ACT_Draw(FM(FM_BBD_EFFECT), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_NONE);
    MIi_CpuCopyFast(&savedProj, &g_DefaultProjectionMtx, 0x40);
    SCREENTEX_CameraState.flag &= ~0x50u;
    NNS_G3dGlbFlush();
    FIELD_SUBPROC_MGR_RunDraw(FM(FM_MAPFUNC));
    WEATHER_Draw(FM(FM_WEATHER));
    FLD_EXP_OBJ_Draw(FM(FM_EXPOBJ));
    FLD_PARTICLE_Exit();
    FLD3D_CI_DrawEffect(FM(FM_FLD3DCI));
}

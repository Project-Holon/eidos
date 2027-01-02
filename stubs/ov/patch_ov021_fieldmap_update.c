/*
 * patches: src/game/ov021/fieldmap.c FIELDMAP_SeqUpdate
 * keeps declarations
 *
 * One update of the field, every second tick.  The order is the game's.
 *
 * With a frame rate set (sdk/field_time.c) the player's part of an update
 * can have run already, at the picture that showed the key: then the update
 * does everything but that part.  eidos_fieldmap_player_part is that part,
 * the same calls in the same order.  Without a frame rate it is never early.
 * The camera is not part of it: the update works the camera out in its own
 * place, after everything else.  The early part only looks where it will be.
 *
 * The game also gives the main CPU the memory's bus around the people and
 * the draw (REG_EXMEMCNT bit 15): there is no second CPU to hold it here.
 *
 * symbols:
 *   GAMESYSTEM_GetEvent  0x02012104  thumb
 *   GAMESYSTEM_IsEventActive  0x020120D8  thumb
 *   GAMESYSTEM_GetGameComm  0x02012138  thumb
 *   GAME_DATA_GetMoveModelSys  0x02012B38  thumb
 *   GAME_DATA_IsSaving  0x02012E40  thumb
 *   GAME_DATA_GetEventState  0x02012ED0  thumb
 *   FIELD_STATUS_SwapSeasonDispFlag  0x0201447C  thumb
 *   CLACT_DrawSystem  0x0204A600  arm
 *   UI_ResetFrameCounter  0x02035648  arm
 *   FIELDMAP_UpdateZoneChange  0x021892CC  thumb  ov021
 *   FIELDMAP_CheckPlayerMoved  0x0218932C  thumb  ov021
 *   FIELDMAP_CheckZoneBoundary  0x02189370  thumb  ov021
 *   FIELD_CLOCK_Update  0x02168EEC  thumb  ov010
 *   FIELD_PLACE_NAME_Main  0x021BC484  thumb  ov021
 *   FIELDSKILL_MAPEFF_Update  0x021C7FAC  thumb  ov021
 *   FIELD_PLAYER_SaveToPlayerWork  0x021A2EB8  thumb  ov021
 *   FIELD_PLAYER_GetMmdl  0x021A3074  thumb  ov021
 *   ZONEDATA_IsUnionRoom  0x02013CC8  thumb
 *   ZONEDATA_IsZone96Pair  0x02013CE0  thumb
 *   UNION_MAIN_UpdateField  0x021737A4  thumb  ov012
 *   INTRUDE_FIELD_Update  0x0217AE20  thumb  ov018
 *   FIELD_SUBSCREEN_Main  0x021A0D68  thumb  ov021
 *   FLDMMDL_UpdateSysProc  0x0216CD64  thumb  ov010
 *   FLDMMDL_ExecMove  0x0216D38C  thumb  ov010
 *   FLDMMDL_CheckPossibleAcmd  0x0216D3CC  thumb  ov010
 *   FIELD_GIMMICK_RunMapCallback  0x021BE258  thumb  ov021
 *   FIELD_EFFECT_Update  0x021ABE04  thumb  ov021
 *   UNION_EFF_Main  0x0217F914  thumb  ov019
 *   FIELD_SUBPROC_MGR_RunUpdate  0x021BB948  thumb  ov021
 *   FIELD_MSGBG_Main  0x021903E0  thumb  ov021
 *   TCB_Main  0x02030D28  arm
 *   FIELD_TASK_MANAGER_Update  0x021C6D90  thumb  ov021
 *   FIELD_G3D_MAPPER_SetFocusPos  0x0218D158  thumb  ov021
 *   FIELDMAP_UpdateG3d  0x02189004  thumb  ov021
 *   PLEASURE_BOAT_AckEvent  0x021C8660  thumb  ov021
 *   FIELDMAP_UpdateCameraAndDraw  0x021888C8  thumb  ov021
 *   FIELD_NOGRID_MAPPER_Main  0x021BB36C  thumb  ov021
 *   FLD_SCENEAREA_Update  0x021AB660  thumb  ov021
 *   FIELD_CAMERA_Main  0x0218E104  thumb  ov021
 *   KEY_GetCont  0x0203630C  arm
 */

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef struct VecFx32 { int x, y, z; } VecFx32;

struct GameSystem;
struct FieldMap;
struct Mmdl;

/* FieldMap (src/game/ov021/fieldmap_types.h) by the offsets of the members read here */
enum {
    FM_GAMESYSTEM = 0x004, FM_GAMEDATA = 0x008, FM_CAMERA = 0x010, FM_SUBSCREEN = 0x024, FM_MSGBG = 0x028, FM_PLACENAME = 0x030,
    FM_MMDLSYS = 0x038, FM_NOGRID = 0x03C, FM_SCENEAREA = 0x040, FM_MAPPER = 0x048, FM_PLAYER = 0x08C, FM_EFFECT = 0x094, FM_UNIONEFF = 0x098, FM_MAPEFF = 0x0A0,
    FM_MAPFUNC = 0x0BC, FM_MAINSTATE = 0x0C0, FM_ZONEID = 0x0D0, FM_LOCATION = 0x0D4, FM_TARGETPOS = 0x0F0, FM_NOWPOS = 0x0F4,
    FM_CTRLFUNCS = 0x108, FM_TCBLSYS = 0x110, FM_DRAWMODE = 0x12C, FM_TASKMANAGER = 0x134, FM_UPDATESTOPPED = 0x140
};
#define FM(at)     (*(void **)((char *)fieldMap + (at)))
#define FM_INT(at) (*(int *)((char *)fieldMap + (at)))

typedef struct FieldMapCtrlFuncs {
    u32 ctrlType;
    void (*create)(struct FieldMap *fieldMap, VecFx32 *pos, int dir);
    void (*main)(struct FieldMap *fieldMap, VecFx32 *pos);
    void (*destroy)(struct FieldMap *fieldMap);
} FieldMapCtrlFuncs;

extern void *GAMESYSTEM_GetEvent(const struct GameSystem *gameSystem);
extern int GAMESYSTEM_IsEventActive(struct GameSystem *gameSystem);
extern void *GAMESYSTEM_GetGameComm(const struct GameSystem *gameSystem);
extern void *GAME_DATA_GetMoveModelSys(const void *gameData);
extern u8 GAME_DATA_IsSaving(const void *gameData);
extern void *GAME_DATA_GetEventState(void *gameData);
extern void FIELD_STATUS_SwapSeasonDispFlag(void *status, int flag);
extern void CLACT_DrawSystem(void);
extern void UI_ResetFrameCounter(void);
extern u32 FIELDMAP_UpdateZoneChange(struct FieldMap *fieldMap);
extern int FIELDMAP_CheckPlayerMoved(struct FieldMap *fieldMap);
extern u32 FIELDMAP_CheckZoneBoundary(struct FieldMap *fieldMap);
extern void FIELD_CLOCK_Update(void *gameData);
extern void FIELD_PLACE_NAME_Main(void *placeName);
extern void FIELDSKILL_MAPEFF_Update(void *mapEff);
extern void FIELD_PLAYER_SaveToPlayerWork(void *player);
extern struct Mmdl *FIELD_PLAYER_GetMmdl(void *player);
extern int ZONEDATA_IsUnionRoom(u16 zoneId);
extern int ZONEDATA_IsZone96Pair(u16 zoneId);
extern void UNION_MAIN_UpdateField(void *gameComm, struct FieldMap *fieldMap);
extern void INTRUDE_FIELD_Update(struct FieldMap *fieldMap, struct GameSystem *gameSystem, void *player);
extern void FIELD_SUBSCREEN_Main(void *subscreen);
extern void FLDMMDL_UpdateSysProc(void *mmdlSys);
extern void FLDMMDL_ExecMove(struct Mmdl *mmdl);
extern int FLDMMDL_CheckPossibleAcmd(struct Mmdl *mmdl);
extern void FIELD_GIMMICK_RunMapCallback(struct FieldMap *fieldMap);
extern void FIELD_EFFECT_Update(void *effect);
extern void UNION_EFF_Main(void *unionEff);
extern void FIELD_SUBPROC_MGR_RunUpdate(void *mgr);
extern void FIELD_MSGBG_Main(void *msgBg);
extern void TCB_Main(void *tcbSys);
extern void FIELD_TASK_MANAGER_Update(void *taskManager);
extern void FIELD_G3D_MAPPER_SetFocusPos(void *mapper, const VecFx32 *pos);
extern void FIELDMAP_UpdateG3d(struct FieldMap *fieldMap);
extern void PLEASURE_BOAT_AckEvent(void *boat);
extern void FIELDMAP_UpdateCameraAndDraw(struct FieldMap *fieldMap);
extern void FIELD_NOGRID_MAPPER_Main(void *mapper);
extern int FLD_SCENEAREA_Update(void *sceneArea, VecFx32 *pos);
extern void FIELD_CAMERA_Main(void *camera, u32 keys);
extern u32 KEY_GetCont(void);
extern void *memcpy(void *to, const void *from, unsigned int size);

/* sdk/field_time.h */
typedef struct EidosFieldGame {
    int  (*running)(void *fieldMap);
    int  (*still)(void *fieldMap);
    int  (*whole)(void *fieldMap);
    void (*player_part)(void *fieldMap);
    void (*look)(void *fieldMap, void (*seen)(void *fieldMap));
} EidosFieldGame;
extern int eidos_field_update_begin(void *fieldMap, const EidosFieldGame *game);

/* ------------------------------------------------------------------ */

/* An update would let the player move: the field runs, with no event. */
static int running(void *fieldMap)
{
    return FM_INT(FM_MAINSTATE) == 1 && FM_INT(FM_UPDATESTOPPED) == 0 && FM_INT(FM_DRAWMODE) == 0
        && FM(FM_PLAYER) != 0 && FM(FM_MMDLSYS) != 0
        && GAMESYSTEM_GetEvent((const struct GameSystem *)FM(FM_GAMESYSTEM)) == 0
        && GAME_DATA_IsSaving(FM(FM_GAMEDATA)) == 0;
}

/* The player has no movement under way. */
static int still(void *fieldMap)
{
    return FLDMMDL_CheckPossibleAcmd(FIELD_PLAYER_GetMmdl(FM(FM_PLAYER))) == 1;
}

/* The next update changes the zone (FIELDMAP_UpdateZoneChange, the same
 * checks; the first one writes the location, which is put back).  That is the
 * world's work, not the player's: people, music, weather, a script. */
static int whole(void *map)
{
    struct FieldMap *fieldMap = (struct FieldMap *)map;
    char *location = (char *)fieldMap + FM_LOCATION, was[0x1C];
    int changes;

    memcpy(was, location, sizeof was);
    changes = FIELDMAP_CheckPlayerMoved(fieldMap) == 1 && FIELDMAP_CheckZoneBoundary(fieldMap) == 1;
    memcpy(location, was, sizeof was);
    return changes;
}

/* What an update does for the player, after the check for an event
 * (GAMESYSTEM_Main), when no event runs. */
static void player_part(void *map)
{
    struct FieldMap *fieldMap = (struct FieldMap *)map;

    FIELDMAP_UpdateZoneChange(fieldMap);
    ((const FieldMapCtrlFuncs *)FM(FM_CTRLFUNCS))->main(fieldMap, (VecFx32 *)((char *)fieldMap + FM_NOWPOS));
    FIELD_PLAYER_SaveToPlayerWork(FM(FM_PLAYER));
    FLDMMDL_ExecMove(FIELD_PLAYER_GetMmdl(FM(FM_PLAYER)));      /* (the first of the people's tasks) */
}

/* The records the camera's work writes: FieldCamera with its G3D camera and
 * its delay, the scene areas, the rail camera's flag. */
enum {
    CAMERA_SIZE = 0x1B0, CAMERA_G3D = 0x0C, CAMERA_DELAY = 0xEC, G3DCAM_SIZE = 0x44, DELAY_SIZE = 0x30, DELAY_COUNT = 0x00,
    DELAY_TARGETLOG = 0x20, DELAY_EYELOG = 0x24, DELAY_MAX = 64, SCENEAREA_SIZE = 0x20, NOGRID_RAILMAN = 0x00, RAILMAN_FORCECAMERA = 0x18
};
#define AT(p, at) (*(void **)((char *)(p) + (at)))

/* Where the update's camera will be with the player where it is now: the
 * same calls in the same order (FIELDMAP_UpdateG3d, FIELDMAP_UpdateCameraAndDraw),
 * then `seen`, then everything they wrote as it was. */
static void look(void *map, void (*seen)(void *fieldMap))
{
    static struct {
        char camera[CAMERA_SIZE], g3d[G3DCAM_SIZE], delay[DELAY_SIZE], area[SCENEAREA_SIZE];
        VecFx32 targets[DELAY_MAX], eyes[DELAY_MAX];
    } was;
    struct FieldMap *fieldMap = (struct FieldMap *)map;
    VecFx32 *now = (VecFx32 *)((char *)fieldMap + FM_NOWPOS);
    const VecFx32 before = *now;
    void *camera = FM(FM_CAMERA), *g3d = AT(camera, CAMERA_G3D), *delay = AT(camera, CAMERA_DELAY);
    void *area = FM(FM_SCENEAREA), *railMan = AT(FM(FM_NOGRID), NOGRID_RAILMAN);
    const int force = *(int *)((char *)railMan + RAILMAN_FORCECAMERA);
    const u32 logs = delay != 0 ? *(const u32 *)((const char *)delay + DELAY_COUNT) : 0u;
    const u32 size = logs * (u32)sizeof(VecFx32);

    if (logs > DELAY_MAX) {
        return;                 /* (the update moves the camera) */
    }
    memcpy(was.camera, camera, CAMERA_SIZE);
    memcpy(was.g3d, g3d, G3DCAM_SIZE);
    memcpy(was.area, area, SCENEAREA_SIZE);
    if (delay != 0) {
        memcpy(was.delay, delay, DELAY_SIZE);
        memcpy(was.targets, AT(delay, DELAY_TARGETLOG), size);
        memcpy(was.eyes, AT(delay, DELAY_EYELOG), size);
    }

    if (FM(FM_TARGETPOS) != 0) {
        *now = *(const VecFx32 *)FM(FM_TARGETPOS);
    }
    FIELD_NOGRID_MAPPER_Main(FM(FM_NOGRID));
    FLD_SCENEAREA_Update(area, now);
    FIELD_CAMERA_Main(camera, (u16)KEY_GetCont());
    seen(map);

    *now = before;
    memcpy(camera, was.camera, CAMERA_SIZE);
    memcpy(g3d, was.g3d, G3DCAM_SIZE);
    memcpy(area, was.area, SCENEAREA_SIZE);
    *(int *)((char *)railMan + RAILMAN_FORCECAMERA) = force;
    if (delay != 0) {
        memcpy(delay, was.delay, DELAY_SIZE);
        memcpy(AT(delay, DELAY_TARGETLOG), was.targets, size);
        memcpy(AT(delay, DELAY_EYELOG), was.eyes, size);
    }
}

static const EidosFieldGame g_game = { running, still, whole, player_part, look };

int FIELDMAP_SeqUpdate(struct GameSystem *gameSystem, struct FieldMap *fieldMap)
{
    const u16 zoneId = *(const u16 *)((const char *)fieldMap + FM_ZONEID);
    int early;

    if (GAMESYSTEM_GetEvent((const struct GameSystem *)FM(FM_GAMESYSTEM)) == 0) {
        FIELD_STATUS_SwapSeasonDispFlag(GAME_DATA_GetMoveModelSys(FM(FM_GAMEDATA)), 0);
    }
    if (GAME_DATA_IsSaving(FM(FM_GAMEDATA)) != 0) {
        return 0;
    }
    if (FM_INT(FM_UPDATESTOPPED) != 0) {
        FIELDMAP_UpdateCameraAndDraw(fieldMap);
        CLACT_DrawSystem();
        return 0;
    }
    UI_ResetFrameCounter();
    early = eidos_field_update_begin(fieldMap, &g_game);
    if (!early) {
        FIELDMAP_UpdateZoneChange(fieldMap);
    }
    if (GAMESYSTEM_IsEventActive(gameSystem) == 0) {
        if (!early) {
            ((const FieldMapCtrlFuncs *)FM(FM_CTRLFUNCS))->main(fieldMap, (VecFx32 *)((char *)fieldMap + FM_NOWPOS));
        }
        FIELD_CLOCK_Update(FM(FM_GAMEDATA));
    }
    if (FM(FM_PLACENAME) != 0) {
        FIELD_PLACE_NAME_Main(FM(FM_PLACENAME));
    }
    FIELDSKILL_MAPEFF_Update(FM(FM_MAPEFF));
    if (!early) {
        FIELD_PLAYER_SaveToPlayerWork(FM(FM_PLAYER));
    }
    if (ZONEDATA_IsUnionRoom(zoneId) == 1 || ZONEDATA_IsZone96Pair(zoneId) == 1) {
        UNION_MAIN_UpdateField(GAMESYSTEM_GetGameComm(gameSystem), fieldMap);
    } else {
        INTRUDE_FIELD_Update(fieldMap, (struct GameSystem *)FM(FM_GAMESYSTEM), FM(FM_PLAYER));
    }
    FIELD_SUBSCREEN_Main(FM(FM_SUBSCREEN));
    if (FM(FM_MMDLSYS) != 0) {
        FLDMMDL_UpdateSysProc(FM(FM_MMDLSYS));
    }
    FIELD_GIMMICK_RunMapCallback(fieldMap);
    FIELD_EFFECT_Update(FM(FM_EFFECT));
    if (FM(FM_UNIONEFF) != 0) {
        UNION_EFF_Main(FM(FM_UNIONEFF));
    }
    FIELD_SUBPROC_MGR_RunUpdate(FM(FM_MAPFUNC));
    if (FM(FM_MSGBG) != 0) {
        FIELD_MSGBG_Main(FM(FM_MSGBG));
    }
    TCB_Main(FM(FM_TCBLSYS));
    FIELD_TASK_MANAGER_Update(FM(FM_TASKMANAGER));
    if (FM(FM_TARGETPOS) != 0) {
        *(VecFx32 *)((char *)fieldMap + FM_NOWPOS) = *(const VecFx32 *)FM(FM_TARGETPOS);
    }
    FIELD_G3D_MAPPER_SetFocusPos(FM(FM_MAPPER), (const VecFx32 *)((char *)fieldMap + FM_NOWPOS));
    FIELDMAP_UpdateG3d(fieldMap);
    PLEASURE_BOAT_AckEvent(*(void **)GAME_DATA_GetEventState(FM(FM_GAMEDATA)));
    CLACT_DrawSystem();
    FIELDMAP_UpdateCameraAndDraw(fieldMap);
    return 0;
}

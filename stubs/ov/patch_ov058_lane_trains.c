/*
 * patches: src/game/ov058/field_gimmick_lane_trains.c FIELD_GIMMICK_LANE_TRAINS_Update
 *
 * The trains under the bridge go 16 units in each update of the field.  Every
 * step but the first of a run is a move that the pictures between two updates
 * show (sdk/field_time.c); the first puts the train at the track's start.
 * Nothing else is changed.
 *
 * symbols:
 *   FIELD_PLAYER_GetPos  0x021A3038  thumb  ov021
 */

typedef unsigned short u16;
typedef unsigned int u32;
typedef struct VecFx32 { int x, y, z; } VecFx32;
typedef struct G3dObjectStatus { VecFx32 trans, scale; int rotate[9]; } G3dObjectStatus;
typedef struct FldExpObjCnt FldExpObjCnt;
struct FieldMap;
struct GameData;
struct FieldSoundSystem;

/* field_gimmick_lane_trains_types.h */
#define FIELD_GIMMICK_LANE_TRAINS_MODELS_PER_LANE  4
#define FIELD_GIMMICK_LANE_TRAINS_TRACK_MIN_X      0x1770000
#define FIELD_GIMMICK_LANE_TRAINS_TRACK_MAX_X      0x1C60000
#define FIELD_GIMMICK_LANE_TRAINS_TRAIL_GAP        0x60000
#define FIELD_GIMMICK_LANE_TRAINS_HEAR_MIN_Z       0x2020000
#define FIELD_GIMMICK_LANE_TRAINS_HEAR_MAX_Z       0x2140000
#define FIELD_GIMMICK_LANE_TRAINS_HEAR_DISTANCE    0x40000

typedef struct FieldGimmickLaneTrainsTrain { int step; u16 waitFrames, lane; } FieldGimmickLaneTrainsTrain;
typedef struct FieldGimmickLaneTrainsWork {
    unsigned char pad00[8];
    FieldGimmickLaneTrainsTrain eastbound;
    int eastSoundPlayed;
    FieldGimmickLaneTrainsTrain westbound;
    int westSoundPlayed;
} FieldGimmickLaneTrainsWork;

extern void *FIELDMAP_GetGameSystem(struct FieldMap *fieldMap);
extern struct GameData *GAMESYSTEM_GetGameData(void *gameSystem);
extern void *GAME_DATA_GetFieldSave(struct GameData *gameData);
extern FldExpObjCnt *FIELDMAP_GetExpObj(struct FieldMap *fieldMap);
extern void *FIELDMAP_GetCommonWork(struct FieldMap *fieldMap, int id);
extern void *FIELDMAP_GetFieldPlayer(struct FieldMap *fieldMap);
extern G3dObjectStatus *FLD_EXP_OBJ_GetModelStatus(FldExpObjCnt *expObj, int unit, int model);
extern void FIELD_PLAYER_GetPos(void *player, VecFx32 *pos);
extern struct FieldSoundSystem *GAME_DATA_GetBgmInfo(struct GameData *gameData);
extern u32 GFL_USE_GetRandom(u32 range);
extern int GFL_USE_GetSeSlot(u32 seqNo);
extern int GFL_USE_IsSeSlotBusy(u32 slot);
extern void FIELD_SOUND_SYSTEM_ClaimSlot(struct FieldSoundSystem *sound, u32 soundId);
extern void eidos_field_moved_by(void *at, int step);     /* sdk/field_time.c */

void FIELD_GIMMICK_LANE_TRAINS_Update(struct FieldMap *fieldMap)
{
    VecFx32 playerPos;
    int eastLeadX;
    int westLeadX;
    struct GameData *gameData;
    FldExpObjCnt *expObj;
    FieldGimmickLaneTrainsWork *work;
    FieldGimmickLaneTrainsTrain *train;
    int modelIndex;
    G3dObjectStatus *model;
    void *fieldSound;
    int delta;

    gameData = GAMESYSTEM_GetGameData(FIELDMAP_GetGameSystem(fieldMap));
    GAME_DATA_GetFieldSave(gameData);
    expObj = FIELDMAP_GetExpObj(fieldMap);
    work = FIELDMAP_GetCommonWork(fieldMap, 1);

    train = &work->eastbound;
    if (train->waitFrames != 0) {
        train->waitFrames--;
    } else {
        modelIndex = train->lane * FIELD_GIMMICK_LANE_TRAINS_MODELS_PER_LANE;
        train->step++;
        model = FLD_EXP_OBJ_GetModelStatus(expObj, 0, (u16)modelIndex);
        model->trans.x = (train->step << 16) + FIELD_GIMMICK_LANE_TRAINS_TRACK_MIN_X;
        if (train->step > 1) {
            eidos_field_moved_by(&model->trans.x, (1 << 16));
        }
        if (model->trans.x >= FIELD_GIMMICK_LANE_TRAINS_TRACK_MAX_X) {
            train->step = 0;
            work->eastSoundPlayed = 0;
            train->waitFrames = GFL_USE_GetRandom(30) + 30;
            train->lane = GFL_USE_GetRandom(3);
        }
        eastLeadX = model->trans.x;
        model = FLD_EXP_OBJ_GetModelStatus(expObj, 0, (u16)(modelIndex + 1));
        model->trans.x = (train->step << 16) + (FIELD_GIMMICK_LANE_TRAINS_TRACK_MIN_X - FIELD_GIMMICK_LANE_TRAINS_TRAIL_GAP);
        if (train->step > 1) {
            eidos_field_moved_by(&model->trans.x, (1 << 16));
        }
        if (model->trans.x >= FIELD_GIMMICK_LANE_TRAINS_TRACK_MAX_X)
            train->step = 0;
    }

    train = &work->westbound;
    if (train->waitFrames != 0) {
        train->waitFrames--;
    } else {
        modelIndex = train->lane * FIELD_GIMMICK_LANE_TRAINS_MODELS_PER_LANE + 2;
        train->step++;
        model = FLD_EXP_OBJ_GetModelStatus(expObj, 0, (u16)modelIndex);
        model->trans.x = FIELD_GIMMICK_LANE_TRAINS_TRACK_MAX_X - (train->step << 16);
        if (train->step > 1) {
            eidos_field_moved_by(&model->trans.x, -(1 << 16));
        }
        if (model->trans.x <= FIELD_GIMMICK_LANE_TRAINS_TRACK_MIN_X) {
            train->step = 0;
            work->westSoundPlayed = 0;
            train->waitFrames = GFL_USE_GetRandom(30);
            train->lane = GFL_USE_GetRandom(3);
        }
        westLeadX = model->trans.x;
        model = FLD_EXP_OBJ_GetModelStatus(expObj, 0, (u16)(modelIndex + 1));
        model->trans.x = (FIELD_GIMMICK_LANE_TRAINS_TRACK_MAX_X + FIELD_GIMMICK_LANE_TRAINS_TRAIL_GAP) - (train->step << 16);
        if (train->step > 1) {
            eidos_field_moved_by(&model->trans.x, -(1 << 16));
        }
        if (model->trans.x <= FIELD_GIMMICK_LANE_TRAINS_TRACK_MIN_X)
            train->step = 0;
    }

    FIELD_PLAYER_GetPos(FIELDMAP_GetFieldPlayer(fieldMap), &playerPos);
    if (playerPos.z >= FIELD_GIMMICK_LANE_TRAINS_HEAR_MIN_Z && playerPos.z <= FIELD_GIMMICK_LANE_TRAINS_HEAR_MAX_Z) {
        fieldSound = GAME_DATA_GetBgmInfo(gameData);
        delta = playerPos.x - eastLeadX;
        if (delta >= 0 && delta <= FIELD_GIMMICK_LANE_TRAINS_HEAR_DISTANCE && work->eastSoundPlayed == 0) {
            if (GFL_USE_IsSeSlotBusy(GFL_USE_GetSeSlot(0x77e)) == 0) {
                work->eastSoundPlayed = 1;
                FIELD_SOUND_SYSTEM_ClaimSlot(fieldSound, 0x77e);
            }
        }
        delta = westLeadX - playerPos.x;
        if (delta >= 0 && delta <= FIELD_GIMMICK_LANE_TRAINS_HEAR_DISTANCE && work->westSoundPlayed == 0) {
            if (GFL_USE_IsSeSlotBusy(GFL_USE_GetSeSlot(0x77f)) == 0) {
                work->westSoundPlayed = 1;
                FIELD_SOUND_SYSTEM_ClaimSlot(fieldSound, 0x77f);
            }
        }
    }
}

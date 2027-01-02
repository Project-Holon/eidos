/*
 * patches: src/game/ov021/scrcmd_trainer_audio_item.c SCRCMD_GetTrainerMessageIds
 *
 * The lines of a trainer the player talks to.  The two people of a Double
 * trainer have lines of their own; one who stands alone on the map
 * (patch_ov021_event_trainer_eye.c) says those of everybody else, the same
 * ones as when the trainer sees the player first.
 *
 * symbols:
 *   EVENT_TRAINER_GetTrainerIdFromScriptId  0x0215A460  thumb  ov010
 *   EVENT_TRAINER_IsSecondaryScriptId  0x0215A4A0  thumb  ov010
 *   EVENT_TRAINER_IsDoubleBattle  0x0215A4B4  thumb  ov010
 *   SCRCMD_WORK_GetGameSystem  0x0215A5DC  thumb  ov010
 *   SCRCMD_WORK_GetScriptWork  0x0215A5F4  thumb  ov010
 *   SCRIPT_WORK_GetScriptId  0x02158F8C  thumb  ov010
 *   SCRIPT_WORK_ReadWorkPointer  0x02159AE8  thumb  ov010
 *   GAMESYSTEM_GetFieldMap  0x0201210C  thumb
 *   FIELDMAP_GetMmdlSys  0x02188C7C  thumb  ov021
 *   FLDMMDL_SysSearchUseMmdl  0x0216DD1C  thumb  ov010
 *   EVENT_TRAINER_EYE_GetSightType  0x021AE79C  thumb  ov021
 *   EVENT_TRAINER_EYE_GetTrainerId  ov021
 */

typedef unsigned short u16;
typedef unsigned int u32;

typedef struct ScriptVm ScriptVm;
typedef struct ScrcmdWork ScrcmdWork;
typedef struct ScriptWork ScriptWork;
typedef struct GameSystem GameSystem;
typedef struct FieldMap FieldMap;
typedef struct MmdlSys MmdlSys;
typedef struct Mmdl Mmdl;

extern u32 EVENT_TRAINER_GetTrainerIdFromScriptId(u32 scriptId);
extern int EVENT_TRAINER_IsSecondaryScriptId(int scriptId);
extern int EVENT_TRAINER_IsDoubleBattle(int trainerId);
extern GameSystem *SCRCMD_WORK_GetGameSystem(ScrcmdWork *cmdWork);
extern ScriptWork *SCRCMD_WORK_GetScriptWork(ScrcmdWork *cmdWork);
extern u16 SCRIPT_WORK_GetScriptId(ScriptWork *scriptWork);
extern u16 *SCRIPT_WORK_ReadWorkPointer(ScriptVm *vm, ScrcmdWork *cmdWork);
extern FieldMap *GAMESYSTEM_GetFieldMap(GameSystem *gameSystem);
extern MmdlSys *FIELDMAP_GetMmdlSys(FieldMap *fieldMap);
extern int FLDMMDL_SysSearchUseMmdl(MmdlSys *mmdlSys, Mmdl **mmdl, u32 *iter);
extern int EVENT_TRAINER_EYE_GetSightType(Mmdl *mmdl);
extern int EVENT_TRAINER_EYE_GetTrainerId(Mmdl *mmdl);

int SCRCMD_GetTrainerMessageIds(ScriptVm *vm, ScrcmdWork *cmdWork);

/* Two people of the map have this trainer id (EVENT_TRAINER_EYE_FindPartner's rule). */
static int is_pair(ScrcmdWork *cmdWork, u32 trainerId)
{
    MmdlSys *mmdlSys = FIELDMAP_GetMmdlSys(GAMESYSTEM_GetFieldMap(SCRCMD_WORK_GetGameSystem(cmdWork)));
    Mmdl *mmdl = 0;
    u32 iter = 0;
    int people = 0;

    while (FLDMMDL_SysSearchUseMmdl(mmdlSys, &mmdl, &iter) == 1) {
        int sight = EVENT_TRAINER_EYE_GetSightType(mmdl);

        if ((sight == 1 || sight == 2) && (u32)EVENT_TRAINER_EYE_GetTrainerId(mmdl) == trainerId) {
            people++;
        }
    }
    return people >= 2;
}

/* Script command: the numbers of a trainer's lines before and after the battle and with too few Pokemon. */
int SCRCMD_GetTrainerMessageIds(ScriptVm *vm, ScrcmdWork *cmdWork)
{
    u32 scriptId = SCRIPT_WORK_GetScriptId(SCRCMD_WORK_GetScriptWork(cmdWork));
    u32 trainerId = EVENT_TRAINER_GetTrainerIdFromScriptId(scriptId);
    u16 *before = SCRIPT_WORK_ReadWorkPointer(vm, cmdWork);
    u16 *after = SCRIPT_WORK_ReadWorkPointer(vm, cmdWork);
    u16 *tooFew = SCRIPT_WORK_ReadWorkPointer(vm, cmdWork);

    if (EVENT_TRAINER_IsDoubleBattle((int)trainerId) == 0 || !is_pair(cmdWork, trainerId)) {
        *before = 0;
        *after = 2;
        *tooFew = 24;
    } else if ((u16)EVENT_TRAINER_IsSecondaryScriptId((int)scriptId) == 0) {
        *before = 3;
        *after = 5;
        *tooFew = 6;
    } else {
        *before = 7;
        *after = 9;
        *tooFew = 10;
    }
    return 0;
}

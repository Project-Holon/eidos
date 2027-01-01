/*
 * patches: src/game/ov021/fldeff_reflect.c FLDEFF_REFLECT_DrawTask
 * keeps declarations
 *
 * A person's reflection.  The game turns the offset a person is drawn at over with the picture: one drawn higher is
 * reflected lower.  The Pokemon behind the player stands that much further down the ground (sdk/follow.c), and its
 * reflection goes there with it.
 *
 * symbols:
 *   FLDMMDL_CheckCheckInfo  0x0216E1C4  thumb  ov010
 *   FLDEFF_REFLECT_UpdateActor  0x021BC138  thumb  ov021
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectObj;

/* src/game/ov021/fldeff_reflect.c's */
typedef struct ReflectTaskHead {
    void *effWork;
    u32 type;
    struct Mmdl *mmdl;
    void *mmdlSys;
    void *bbActSys;
} ReflectTaskHead;

typedef struct ReflectTaskWork {
    int baseAngle;
    int angleY;
    int swayAngle;
    int swaySpeed;
    u8 actorAdded;
    u8 angleSet;
    u8 pad12[2];
    ReflectTaskHead head;
    u16 actorReq;
    u16 actorId;
    u8 checkInfo[4];
} ReflectTaskWork;

extern int FLDMMDL_CheckCheckInfo(struct Mmdl *mmdl, void *check);
extern void FLDEFF_REFLECT_UpdateActor(u16 actId, ReflectTaskWork *work);
extern void eidos_follow_reflected(struct Mmdl *mmdl, int on);          /* sdk/follow.c */

void FLDEFF_REFLECT_DrawTask(struct FieldEffectObj *task, ReflectTaskWork *work)
{
    (void)task;
    if (FLDMMDL_CheckCheckInfo(work->head.mmdl, work->checkInfo) == 1 && work->actorAdded != 0 && work->actorId != 0xFFFF) {
        eidos_follow_reflected(work->head.mmdl, 1);
        FLDEFF_REFLECT_UpdateActor(work->actorId, work);
        eidos_follow_reflected(work->head.mmdl, 0);
    }
}

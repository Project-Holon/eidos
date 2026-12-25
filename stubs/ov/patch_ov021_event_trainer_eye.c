/*
 * patches: src/game/ov021/event_trainer_eye.c EVENT_TRAINER_EYE_Check
 *
 * A trainer with a Double battle who stands alone on the map.
 *
 * Every Double trainer of the game is two people with one trainer id.  The
 * game's function looks for the second one and uses the answer without a
 * check, so with one person its script waits for somebody who is not there
 * and the field stays locked.  Here a lone one takes the way of a Triple
 * trainer: one record, one person who walks up, the trainer's own battle.
 * A pair is what it was.
 *
 * symbols:
 *   EVENT_TRAINER_GetBattleType  0x0215A4C8  thumb  ov010
 *   EVENT_TRAINER_SetScriptTrainerEntry  0x0215A438  thumb  ov010
 *   FIELDMAP_GetGameSystem  0x02188C80  thumb  ov021
 *   FIELD_EVENT_CHECK_CountAlivePartyMembers  0x0218B6AC  thumb  ov021
 *   EVENT_TRAINER_EYE_FindTrainer  ov021
 *   EVENT_TRAINER_EYE_FillHit  0x021AE8B4  thumb  ov021
 *   EVENT_TRAINER_EYE_FindPartner  0x021AE8D4  thumb  ov021
 *   EVENT_TRAINER_EYE_CreateScriptWork  0x021AE930  thumb  ov021
 */

typedef unsigned short u16;
typedef unsigned int u32;

typedef struct FieldMap FieldMap;
typedef struct Mmdl Mmdl;
typedef struct GameSystem GameSystem;
struct GameEvent;
struct RecordHead24;

/* A trainer that sees the player (event_trainer_eye_types.h). */
typedef struct TrainerEyeHit {
    Mmdl *trainer;
    int distance;       /* tiles between the trainer and the player */
    u32 direction;      /* the direction the trainer sees along */
    u32 eventId;        /* the object event id of the trainer */
    u32 trainerId;
    u32 hitKind;        /* TRAINER_EYE_HIT_* */
} TrainerEyeHit;

/* The battle of a trainer's data, and how the script is told who comes. */
#define TRAINER_EYE_BATTLE_SINGLE   0
#define TRAINER_EYE_BATTLE_DOUBLE   1
#define TRAINER_EYE_BATTLE_TRIPLE   2
#define TRAINER_EYE_BATTLE_ROTATION 3

#define TRAINER_EYE_HIT_SINGLE      0   /* one trainer comes */
#define TRAINER_EYE_HIT_DOUBLE_SOLO 1   /* the two people of a Double trainer */
#define TRAINER_EYE_HIT_DOUBLE_PAIR 2   /* two Single trainers fight together */

extern int EVENT_TRAINER_GetBattleType(int trainerId);
extern void EVENT_TRAINER_SetScriptTrainerEntry(struct GameEvent *event, int index, struct RecordHead24 *record);
extern GameSystem *FIELDMAP_GetGameSystem(FieldMap *fieldMap);
extern u32 FIELD_EVENT_CHECK_CountAlivePartyMembers(GameSystem *gameSystem);
extern int EVENT_TRAINER_EYE_FindTrainer(FieldMap *fieldMap, Mmdl *exclude, TrainerEyeHit *out);
extern void EVENT_TRAINER_EYE_FillHit(TrainerEyeHit *hit, Mmdl *trainer, u32 distance, u32 direction);
extern Mmdl *EVENT_TRAINER_EYE_FindPartner(Mmdl *mmdl, u16 trainerId);
extern struct GameEvent *EVENT_TRAINER_EYE_CreateScriptWork(FieldMap *fieldMap, Mmdl *trainer);

struct GameEvent *EVENT_TRAINER_EYE_Check(FieldMap *fieldMap);

/* The script of the trainers that come: the first, and the second or NULL. */
static struct GameEvent *trainers_come(FieldMap *fieldMap, TrainerEyeHit *first, TrainerEyeHit *second, u32 hitKind)
{
    struct GameEvent *event = EVENT_TRAINER_EYE_CreateScriptWork(fieldMap, first->trainer);

    first->hitKind = hitKind;
    EVENT_TRAINER_SetScriptTrainerEntry(event, 0, (struct RecordHead24 *)first);
    if (second != 0) {
        second->hitKind = hitKind;
        EVENT_TRAINER_SetScriptTrainerEntry(event, 1, (struct RecordHead24 *)second);
    }
    return event;
}

/* The event of the trainers that see the player, or 0 when nobody does. */
struct GameEvent *EVENT_TRAINER_EYE_Check(FieldMap *fieldMap)
{
    TrainerEyeHit hit;
    TrainerEyeHit partner;
    u32 partyCount;

    if (EVENT_TRAINER_EYE_FindTrainer(fieldMap, 0, &hit) != 1) {
        return 0;
    }
    partyCount = FIELD_EVENT_CHECK_CountAlivePartyMembers(FIELDMAP_GetGameSystem(fieldMap));
    switch (EVENT_TRAINER_GetBattleType((u16)hit.trainerId)) {
    case TRAINER_EYE_BATTLE_SINGLE:
        if (partyCount >= 2 && EVENT_TRAINER_EYE_FindTrainer(fieldMap, hit.trainer, &partner) != 0) {
            return trainers_come(fieldMap, &hit, &partner, TRAINER_EYE_HIT_DOUBLE_PAIR);
        }
        return trainers_come(fieldMap, &hit, 0, TRAINER_EYE_HIT_SINGLE);
    case TRAINER_EYE_BATTLE_DOUBLE:
        if (partyCount >= 2) {
            Mmdl *second = EVENT_TRAINER_EYE_FindPartner(hit.trainer, (u16)hit.trainerId);

            if (second == 0) {
                return trainers_come(fieldMap, &hit, 0, TRAINER_EYE_HIT_SINGLE);
            }
            EVENT_TRAINER_EYE_FillHit(&partner, second, (u32)hit.distance, (u16)hit.direction);
            return trainers_come(fieldMap, &hit, &partner, TRAINER_EYE_HIT_DOUBLE_SOLO);
        }
        return 0;
    case TRAINER_EYE_BATTLE_TRIPLE:
    case TRAINER_EYE_BATTLE_ROTATION:
        if (partyCount >= 3) {
            return trainers_come(fieldMap, &hit, 0, TRAINER_EYE_HIT_SINGLE);
        }
        return 0;
    default:
        return 0;
    }
}

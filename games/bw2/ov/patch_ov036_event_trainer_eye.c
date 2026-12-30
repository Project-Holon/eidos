/*
 * patches: src/game/ov036/event_trainer_eye.c EVENT_TRAINER_EYE_Check
 *
 * A trainer with a Double battle who stands alone on the map, which a mod may
 * place.  Every Double trainer of the game is two people with one trainer id:
 * the game looks for the second one and uses the answer without a check, so
 * with one person its script waits for somebody who is not there and the field
 * stays locked.  Here a lone one takes the way of a Triple trainer: one
 * record, one person who walks up, the trainer's own battle.  The rest is the
 * game's.  Black's is stubs/ov/patch_ov021_event_trainer_eye.c.
 *
 * symbols:
 *   GAMESYSTEM_GetGameData  0x02016AD8  thumb  arm9
 *   PAIR_SYS_GetNowFollowerAllyTrainerID  0x0216A4E0  thumb  ov012
 *   EVENT_TRAINER_GetBattleType  0x02155028  thumb  ov012
 *   EVENT_TRAINER_SetScriptTrainerEntry  0x02154F98  thumb  ov012
 *   FIELDMAP_GetGameSystem  0x021804BC  thumb  ov036
 *   FIELD_EVENT_CHECK_CountAlivePartyMembers  0x02182F90  thumb  ov036
 *   EVENT_TRAINER_EYE_FindTrainer  0x021A5E94  thumb  ov036
 *   EVENT_TRAINER_EYE_FillHit  0x021A65B4  thumb  ov036
 *   EVENT_TRAINER_EYE_FindPartner  0x021A65D4  thumb  ov036
 *   EVENT_TRAINER_EYE_CreateScriptWork  0x021A6630  thumb  ov036
 *   EVENT_TRAINER_EYE_UsesSpecialScript  0x021A6544  thumb  ov036
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct FieldMap;
struct GameEvent;
struct GameSystem;
struct Mmdl;

/* A trainer that sees the player (ov036/event_trainer_eye_types.h). */
typedef struct TrainerEyeHit {
    struct Mmdl *trainer;
    int distance;
    u32 direction;
    u32 eventId;
    u32 trainerId;
    u32 hitKind;
} TrainerEyeHit;

enum { BATTLE_SINGLE, BATTLE_DOUBLE, BATTLE_TRIPLE, BATTLE_ROTATION };

/* How the script is told who comes: one trainer, the two people of a Double
 * trainer, two trainers together, two trainers against the player and the one
 * who walks along. */
enum { HIT_SINGLE, HIT_DOUBLE_SOLO, HIT_DOUBLE_PAIR, HIT_WITH_ALLY };

extern void *GAMESYSTEM_GetGameData(struct GameSystem *gameSystem);
extern u32 PAIR_SYS_GetNowFollowerAllyTrainerID(void *gameData);
extern int EVENT_TRAINER_GetBattleType(int trainerId);
extern void EVENT_TRAINER_SetScriptTrainerEntry(struct GameEvent *event, int index, void *record);
extern struct GameSystem *FIELDMAP_GetGameSystem(struct FieldMap *fieldMap);
extern u32 FIELD_EVENT_CHECK_CountAlivePartyMembers(struct GameSystem *gameSystem);
extern int EVENT_TRAINER_EYE_FindTrainer(struct FieldMap *fieldMap, struct Mmdl *exclude, TrainerEyeHit *out);
extern void EVENT_TRAINER_EYE_FillHit(TrainerEyeHit *hit, struct Mmdl *trainer, u32 distance, u32 direction);
extern struct Mmdl *EVENT_TRAINER_EYE_FindPartner(struct Mmdl *mmdl, u16 trainerId);
extern struct GameEvent *EVENT_TRAINER_EYE_CreateScriptWork(struct FieldMap *fieldMap, struct Mmdl *trainer);
extern int EVENT_TRAINER_EYE_UsesSpecialScript(struct Mmdl *trainer);

/* The script of the trainers that come: the first, and the second or NULL. */
static struct GameEvent *trainers_come(struct FieldMap *fieldMap, TrainerEyeHit *first, TrainerEyeHit *second, u32 hitKind)
{
    struct GameEvent *event = EVENT_TRAINER_EYE_CreateScriptWork(fieldMap, first->trainer);

    first->hitKind = hitKind;
    EVENT_TRAINER_SetScriptTrainerEntry(event, 0, first);
    if (second != 0) {
        second->hitKind = hitKind;
        EVENT_TRAINER_SetScriptTrainerEntry(event, 1, second);
    }
    return event;
}

struct GameEvent *EVENT_TRAINER_EYE_Check(struct FieldMap *fieldMap)
{
    void *gameData = GAMESYSTEM_GetGameData(FIELDMAP_GetGameSystem(fieldMap));
    TrainerEyeHit hit, partner;
    struct Mmdl *second;
    u32 partyCount;
    int battleType;

    if (EVENT_TRAINER_EYE_FindTrainer(fieldMap, 0, &hit) != 1) {
        return 0;
    }
    partyCount = FIELD_EVENT_CHECK_CountAlivePartyMembers(FIELDMAP_GetGameSystem(fieldMap));
    battleType = EVENT_TRAINER_EYE_UsesSpecialScript(hit.trainer) == 1 ? BATTLE_SINGLE
                                                                      : EVENT_TRAINER_GetBattleType((u16)hit.trainerId);
    switch (battleType) {
    case BATTLE_SINGLE:
        if (partyCount >= 1 && PAIR_SYS_GetNowFollowerAllyTrainerID(gameData) != 0
            && EVENT_TRAINER_EYE_FindTrainer(fieldMap, hit.trainer, &partner) == 1) {
            return trainers_come(fieldMap, &hit, &partner, HIT_WITH_ALLY);
        }
        if (partyCount < 2 || EVENT_TRAINER_EYE_FindTrainer(fieldMap, hit.trainer, &partner) == 0) {
            return trainers_come(fieldMap, &hit, 0, HIT_SINGLE);
        }
        return trainers_come(fieldMap, &hit, &partner, HIT_DOUBLE_PAIR);
    case BATTLE_DOUBLE:
        if (partyCount < 2) {
            return 0;
        }
        second = EVENT_TRAINER_EYE_FindPartner(hit.trainer, (u16)hit.trainerId);
        if (second == 0) {
            return trainers_come(fieldMap, &hit, 0, HIT_SINGLE);
        }
        EVENT_TRAINER_EYE_FillHit(&partner, second, (u32)hit.distance, (u16)hit.direction);
        return trainers_come(fieldMap, &hit, &partner, HIT_DOUBLE_SOLO);
    case BATTLE_TRIPLE:
    case BATTLE_ROTATION:
        return partyCount >= 3 ? trainers_come(fieldMap, &hit, 0, HIT_SINGLE) : 0;
    default:
        return 0;
    }
}

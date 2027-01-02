/*
 * patches: src/game/ov036/field_event_check.c FIELD_EVENT_CHECK_HollowSet
 *
 * How often an empty Hidden Grotto fills, by a mod's
 * eidos/tables/grottoes.txt (sdk/found_items.h): every how many steps it is
 * rolled for, and the chance, before the Pass Powers.  With no line: every 256
 * steps, 5 percent.
 *
 * symbols:
 *   GAME_DATA_GetSaveControl  0x02017934  thumb  arm9
 *   GAME_DATA_GetStepTotal  0x0201748C  thumb  arm9
 *   MET_TRAINERS_GetFromSave  0x0200F6F4  thumb  arm9
 *   MET_TRAINERS_IsHollowFilled  0x0200F87C  thumb  arm9
 *   PASS_POWER_ApplyGrotto  0x020138A0  thumb  arm9
 *   GFL_USE_GetRandom  0x02005748  thumb  arm9
 *   HIDDEN_HOLLOW_Generate  0x021C8C34  thumb  ov036
 */

typedef unsigned char u8;
typedef unsigned int u32;

#define HIDDEN_HOLLOW_COUNT  20
#define HIDDEN_HOLLOW_STEPS  256
#define HIDDEN_HOLLOW_CHANCE 5

struct GameData;
struct SaveControl;
struct MetTrainersSave;

extern struct SaveControl *GAME_DATA_GetSaveControl(struct GameData *gameData);
extern int GAME_DATA_GetStepTotal(struct GameData *gameData);
extern struct MetTrainersSave *MET_TRAINERS_GetFromSave(struct SaveControl *saveControl);
extern int MET_TRAINERS_IsHollowFilled(struct MetTrainersSave *data, u8 hollow);
extern u32 PASS_POWER_ApplyGrotto(u32 chance);
extern u32 GFL_USE_GetRandom(u32 range);
extern void HIDDEN_HOLLOW_Generate(struct MetTrainersSave *data, u8 hollow);

/* sdk/found_items.c */
extern u32 bw_grotto_steps(u32 own);
extern u32 bw_grotto_chance(u32 own);

void FIELD_EVENT_CHECK_HollowSet(struct GameData *gameData)
{
    struct SaveControl *saveControl = GAME_DATA_GetSaveControl(gameData);
    int steps = GAME_DATA_GetStepTotal(gameData);
    struct MetTrainersSave *rivalData = MET_TRAINERS_GetFromSave(saveControl);
    int i;

    if (steps % (int)bw_grotto_steps(HIDDEN_HOLLOW_STEPS) == 0) {
        for (i = 0; i < HIDDEN_HOLLOW_COUNT; i++) {
            if (!MET_TRAINERS_IsHollowFilled(rivalData, (u8)i)) {
                u32 chance = PASS_POWER_ApplyGrotto(bw_grotto_chance(HIDDEN_HOLLOW_CHANCE));

                if (GFL_USE_GetRandom(100) < chance) {
                    HIDDEN_HOLLOW_Generate(rivalData, (u8)i);
                }
            }
        }
    }
}

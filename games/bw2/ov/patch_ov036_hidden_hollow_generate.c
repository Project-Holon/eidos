/*
 * patches: src/game/ov036/hidden_hollow_generate.c HIDDEN_HOLLOW_Generate
 *
 * What a Hidden Grotto holds next, by a mod's eidos/tables/grottoes.txt
 * (sdk/found_items.h): eleven weights for the eleven kinds, for one grotto or
 * for all.  With no line it is the game's own: ten chances that make 75, and
 * the last kind takes what is left of 100.
 *
 * symbols:
 *   GFL_USE_GetRandom  0x02005748  thumb  arm9
 *   PASS_POWER_ApplyGrottoVolume  0x020138C8  thumb  arm9
 *   MET_TRAINERS_SetHollowSlot  0x0200F830  thumb  arm9
 *   MET_TRAINERS_SetHollowGroup  0x0200F848  thumb  arm9
 *   MET_TRAINERS_SetHollowSex  0x0200F8C8  thumb  arm9
 *   MET_TRAINERS_SetHollowFilled  0x0200F860  thumb  arm9
 *   HOLLOW_SLOT_CHANCES  0x021D4818  data  ov036
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define SLOT_CHANCE_COUNT 10
#define KINDS (SLOT_CHANCE_COUNT + 1)

struct MetTrainersSave;

extern const u8 HOLLOW_SLOT_CHANCES[0x14][SLOT_CHANCE_COUNT];
extern u32 GFL_USE_GetRandom(u32 range);
extern u32 PASS_POWER_ApplyGrottoVolume(u32 volume);
extern void MET_TRAINERS_SetHollowSlot(struct MetTrainersSave *data, u32 hollow, u16 slot);
extern void MET_TRAINERS_SetHollowGroup(struct MetTrainersSave *data, u32 hollow, u16 group);
extern void MET_TRAINERS_SetHollowSex(struct MetTrainersSave *data, u32 hollow, u16 sex);
extern void MET_TRAINERS_SetHollowFilled(struct MetTrainersSave *data, u32 hollow, int filled);

/* sdk/found_items.c */
extern u32 bw_grotto_kinds(u32 grotto, u32 w[KINDS]);

void HIDDEN_HOLLOW_Generate(struct MetTrainersSave *data, u8 hollow)
{
    u8 slot = 10;
    u8 group = (u8)GFL_USE_GetRandom(4);
    u32 volume = PASS_POWER_ApplyGrottoVolume(1);
    u32 own[KINDS];
    const u32 total = bw_grotto_kinds(hollow, own);
    u32 i = 0;
    u32 roll, sum;
    int j;

    if (volume != 0) {
        do {
            roll = GFL_USE_GetRandom(total != 0 ? total : 100) + 1;
            sum = 0;
            for (j = 0; j < (total != 0 ? KINDS : SLOT_CHANCE_COUNT); j++) {
                sum += total != 0 ? own[j] : HOLLOW_SLOT_CHANCES[hollow][j];
                if (roll <= sum) {
                    slot = (u8)j;
                    break;
                }
            }
            if (slot <= 2) {
                break;
            }
        } while (++i < volume);
    }
    MET_TRAINERS_SetHollowSlot(data, hollow, slot);
    MET_TRAINERS_SetHollowGroup(data, hollow, group);
    MET_TRAINERS_SetHollowSex(data, hollow, (u8)GFL_USE_GetRandom(100));
    MET_TRAINERS_SetHollowFilled(data, hollow, 1);
}

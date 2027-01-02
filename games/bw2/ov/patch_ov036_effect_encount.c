/*
 * patches: src/game/ov036/effect_encount.c EFFECT_ENCOUNT_LoadSetting EFFECT_ENCOUNT_PickItemKind4 EFFECT_ENCOUNT_PickItemKind7
 * keeps declarations
 *
 * The special spots (shaking grass, dust clouds, ripples, shadows) and the
 * mods: a mod's eidos/tables/special_spots.txt (sdk/found_items.h) sets the
 * steps before one is rolled for, the chance of it, and the items of the dust
 * clouds (kind 4) and of the shadows (kind 7).  With no line the three are the
 * game's, and roll as often as the game's.  In the zones where
 * the dust clouds hold shards they still do.  Black's are
 * stubs/ov/patch_ov021_effect_encount.c.
 *
 * symbols:
 *   GFL_USE_GetRandomBelow  0x02005784  thumb  arm9
 *   sEffectEncountSettings  0x021D02C4  data  ov036
 *   sRareItemIds  0x021D02DC  data  ov036
 *   sShardZones  0x021D0304  data  ov036
 *   sShardItemIds  0x021D02CA  data  ov036
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* field_encount_types.h: the wild encounter table of a zone, up to what is read here */
typedef struct EncountData {
    u8 rate[7];
    u8 effectKind : 7;
    u8 enabled : 1;
} EncountData;

/* field_encount_types.h */
typedef struct FieldEncount {
    struct FieldMap *fieldMap;
    struct GameSystem *gameSystem;
    struct GameData *gameData;
    EncountData *encountData;
    struct EffectEncount *effectEncount;
} FieldEncount;

/* effect_encount_types.h: the work of the special spots, 0x5C0 bytes */
typedef struct EffectEncount {
    struct FieldEffectSys *fieldEffectSys;
    u8 candidates[0x5B0];
    struct FieldEffectObj *effectObj;       /* 0x5B4 */
    u16 stepsNeeded;                        /* 0x5B8 steps between two rolls */
    u16 spawnPercent;                       /* 0x5BA chance of a spot per roll */
    u16 itemId;
    u8 pad5BE[2];
} EffectEncount;

typedef struct EffectEncountSetting {
    u8 stepsNeeded;
    u8 spawnPercent;
} EffectEncountSetting;

extern const EffectEncountSetting sEffectEncountSettings[];
extern u16 sRareItemIds[];
extern const u16 sShardZones[15];
extern const u16 sShardItemIds[4];
extern u32 GFL_USE_GetRandomBelow(u32 range);

/* sdk/found_items.c */
extern u32 bw_spot_steps(u32 own);
extern u32 bw_spot_chance(u32 own);
extern u32 bw_spot_items(int list);
extern u32 bw_spot_item(int list, u32 i);

enum { SPOT_DUST, SPOT_DUST_RARE, SPOT_DUST_LAST, SPOT_SHADOW, SPOT_SHADOW_RARE };      /* (found_items.h) */

void EFFECT_ENCOUNT_LoadSetting(FieldEncount *encount, EffectEncount *effectEncount)
{
    unsigned int effectKind = encount->encountData->effectKind;

    if (effectKind > 2) {
        effectKind = 0;
    }
    effectEncount->stepsNeeded = (u16)bw_spot_steps(sEffectEncountSettings[effectKind].stepsNeeded);
    effectEncount->spawnPercent = (u16)bw_spot_chance(sEffectEncountSettings[effectKind].spawnPercent);
}

/* One of a mod's list, or 0 without one. */
static u16 from_list(int list)
{
    const u32 n = bw_spot_items(list);

    return n != 0u ? (u16)bw_spot_item(list, GFL_USE_GetRandomBelow(n)) : 0u;
}

/* Item of a dust cloud: 10% from the rare table, 85% from item ids 548..564, 5% item 229;
 * in the 15 zones of sShardZones one of the four shards. */
u16 EFFECT_ENCOUNT_PickItemKind4(u16 zoneId)
{
    u16 roll = (u16)GFL_USE_GetRandomBelow(1000);
    u16 item;
    u32 i;

    for (i = 0; i < 15; i++) {
        if (zoneId == sShardZones[i]) {
            return sShardItemIds[roll / 250U];
        }
    }
    if (roll < 100) {
        item = from_list(SPOT_DUST_RARE);
        return item != 0u ? item : sRareItemIds[(u16)(GFL_USE_GetRandomBelow(1000) / 100)];
    }
    if (roll < 950) {
        item = from_list(SPOT_DUST);
        return item != 0u ? item : (u16)((u16)(GFL_USE_GetRandomBelow(1700) / 100) + 548);
    }
    item = from_list(SPOT_DUST_LAST);
    return item != 0u ? item : 229;
}

/* Item of a shadow: 90% item ids 565..570, 10% item 571. */
u16 EFFECT_ENCOUNT_PickItemKind7(void)
{
    u16 item;

    if ((u16)GFL_USE_GetRandomBelow(1000) < 900) {
        item = from_list(SPOT_SHADOW);
        return item != 0u ? item : (u16)((u16)(GFL_USE_GetRandomBelow(600) / 100) + 565);
    }
    item = from_list(SPOT_SHADOW_RARE);
    return item != 0u ? item : 571;
}

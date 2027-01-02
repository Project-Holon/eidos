/*
 * patches: src/game/ov093/btl_pokeparam.c BTL_POKEPARAM_HasSick
 *
 * Whether a Pokemon has a status.  One that a mod's code counts as asleep
 * (Comatose: `do battle asleep`, sdk/battle_more.h) has sleep for every
 * handler that asks (Snore, Sleep Talk, Dream Eater, Hex ...), and not for
 * the battle's own turn: it still acts.  Else the function is the game's.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct PokemonParam;

/* btl_pokeparam_types.h: the whole union, as in patch_ov093_btl_pokeparam.c */
union SickCont {
    u32 raw;
    struct { u32 kind : 3; u32 paramLow : 6; u32 paramHigh : 6; u32 flags : 17; } byPart;
    struct { u32 kind : 3; u32 index : 6; u32 value : 16; u32 flagsWide : 7; } byValue;
    struct { u32 kind : 3; u32 skip : 12; u32 value : 16; u32 extra : 1; } wideParam;
    struct { u32 kind : 3; u32 skip : 22; u32 flag : 1; u32 extra : 6; } flagMid;
    struct { u32 kind : 3; u32 skip : 28; u32 flag : 1; } flagHigh;
    struct { u32 kind : 3; u32 index : 6; u32 extra : 23; } indexOnly;
};

/* btl_pokeparam_types.h: struct BtlPokeParam up to the fields this function uses */
struct BtlPokeParam {
    struct PokemonParam *mon;
    struct PokemonParam *illusionMon;
    u32 exp;
    u16 species;
    u16 maxHp;
    u16 hp;
    u16 heldItem;
    u16 consumedItem;
    u16 baseAbility;
    u8 level;
    u8 partyIndex;
    u8 genderRatio;
    u8 formBits;
    union SickCont sickCont[36];
    u8 sickTurn[36];
};

extern u8 BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *bpp);
extern int bw_bm_asleep(u32 who);       /* sdk/battle_more.c */

#define SICK_SLEEP 2

int BTL_POKEPARAM_HasSick(struct BtlPokeParam *bpp, int sickIndex)
{
    if (bpp->sickCont[sickIndex].byPart.kind) return 1;
    return sickIndex == SICK_SLEEP && bw_bm_asleep(BTL_POKEPARAM_GetPokeId(bpp));
}

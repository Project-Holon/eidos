/*
 * patches: src/game/ov010/scrcmd_proc.c SCRCMD_PROC_CreateMonFromSpec
 * keeps declarations
 *
 * The Pokemon a script gives.  The game makes it in form 0, which settles its
 * ability, and sets the form afterwards.  A form whose stats record a mod
 * adds now gets the ability of that record (sdk/mon_form.c,
 * bw_mon_form_ability).  The game's own forms are as the game makes them,
 * and the rest is the game's.
 */

typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;
typedef unsigned char u8;
typedef __UINTPTR_TYPE__ uptr;

struct PokemonParam;
struct MyStatus;

/* scrcmd_proc.c: the Pokemon a script command asks for (0x24 bytes) */
typedef struct PokemonSpec {
    u16 heapId;         /* 0x00 */
    u16 pad02;
    int species;        /* 0x04 */
    int form;           /* 0x08 */
    int level;          /* 0x0C */
    int heldItem;       /* 0x10 */
    int genderMode;     /* 0x14 */
    int natureMode;     /* 0x18 */
    int shinyMode;      /* 0x1C */
    int ballItem;       /* 0x20 */
} PokemonSpec;

_Static_assert(sizeof(PokemonSpec) == 0x24, "PokemonSpec");

extern struct MyStatus *GAME_DATA_GetMyStatus(void *gd);
extern u32 MYSTATUS_GetId(const struct MyStatus *mystatus);
extern u32 POKE_TOOL_CreatePersonalRnd(u32 otId, int species, u16 form, int ratioMode, int shinyWanted, int mode);
extern struct PokemonParam *POKE_TOOL_CreateEx(u16 species, u16 level, unsigned long long otId, u32 ivs,
                                               unsigned long long personality, u16 heapId);
/* sdk/mod_slot.h: a mod's hook on the function, else the function */
extern void *bw_mod_slot_or(unsigned int region, unsigned int addr, void *fn);
#define ARM9_REGION 0xFFFFFFFFu
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 paramId, uptr value);
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp);
extern u32 FILE_UTIL_GetItemParam(u32 item, u32 sel, u32 heap);
extern unsigned short ITEM_GetBallIdForItem(int value);
extern void SAVE_EVENT_Write(void *mon, u32 mode, struct MyStatus *record, u32 eventId, u32 index);
extern u32 ZONEDATA_GetPlaceNameId(u32 id);
extern u16 GAME_DATA_GetPlayerZoneId(const void *player);
extern void *GAME_DATA_GetMyPlayerWork(void *gameData);

/* sdk/mon_form.c */
extern void bw_mon_form_ability(void *pp, u32 species, u32 form);

void *SCRCMD_PROC_CreateMonFromSpec(void *gameData, PokemonSpec *spec)
{
    void *myStatus;
    u32 trainerId;
    struct PokemonParam *mon;
    u32 personalRnd;
    myStatus = GAME_DATA_GetMyStatus(gameData);
    trainerId = MYSTATUS_GetId((const struct MyStatus *)GAME_DATA_GetMyStatus(gameData));
    personalRnd = POKE_TOOL_CreatePersonalRnd(trainerId, (u16)spec->species, (u16)spec->form, (u32)spec->natureMode, (u32)spec->genderMode, (u32)spec->shinyMode);
    mon = ((struct PokemonParam *(*)(u16, u16, unsigned long long, u32, unsigned long long, u16))
               bw_mod_slot_or(ARM9_REGION, 0x02017430u, (void *)POKE_TOOL_CreateEx))(spec->species, spec->level, trainerId, -1, personalRnd, spec->heapId);
    POKE_TOOL_SetPartyValue(mon, 0x6F, spec->form);
    bw_mon_form_ability(mon, (u32)spec->species, (u32)spec->form);      /* (a form a mod adds: its own ability) */
    POKE_TOOL_SetPartyValue(mon, 6, spec->heldItem);
    if ((s32)FILE_UTIL_GetItemParam((u16)spec->ballItem, 0xF, spec->heapId) == 4)
        POKE_TOOL_SetPartyValue(mon, 0x98, (u32)ITEM_GetBallIdForItem((u16)spec->ballItem));
    SAVE_EVENT_Write(mon, 0, (void *)myStatus, ZONEDATA_GetPlaceNameId(GAME_DATA_GetPlayerZoneId(GAME_DATA_GetMyPlayerWork(gameData))), spec->heapId);
    POKE_TOOL_RecalcParam(mon);
    return mon;
}

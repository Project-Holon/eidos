/*
 * patches: src/game/ov020/event_mapchange.c EVENT_MAPCHANGE_CreateChangeFieldEvent EVENT_MAPCHANGE_CreateByMode
 * keeps declarations
 *
 * The change field event (EVENT_MAPCHANGE_ChangeFieldEvent) closes the old
 * field, swaps the zone, opens the new field and waits for the music to
 * settle, one step a frame: each step that starts a child event returns 0,
 * so the child only starts on the next frame.  The game's event loop
 * (GAME_EVENT_Control) has its own way to go on in the same frame, the
 * result 0x21, which EVENT_MAPCHANGE_EntranceEvent uses after its first
 * step.  With the "Map transitions" setting at fast or seamless
 * (sdk/field_fade.c) the event runs through a step that moved on and
 * returns 0x21 for it, so the next step or the child it started runs at
 * once; a step that waits still returns 0.  At original the event is the
 * game's own and this is the matched function.
 *
 * A save made in a map a mod added has a zone past the end of the game's
 * zone table when the mod is not there, and the game then reads whatever
 * follows the table.  EVENT_MAPCHANGE_CreateByMode sends such a Continue to
 * the last Pokemon Center, the place the game itself takes after a lost
 * battle, through the game's own way to continue somewhere else (the
 * special location with event flag 0x966).  An Escape Rope or Dig out of a
 * missing map leads there too.  The save file is not touched: with the mod
 * back and no save in between, the player stands in the added map again.
 *
 * The functions keep the game's signatures, so the unit's own prototypes
 * stay.
 *
 * The game's own records
 * ----------------------
 *
 * MapChangeWork (src/game/ov020/event_mapchange_types.h) up to changeKind
 * and ChangeFieldWork (src/game/ov020/event_mapchange.c).
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct GameEvent;
struct GameSystem;
struct GameData;
struct EventWork;

typedef struct MapChangeHead {
    struct GameSystem *gameSystem;  /* 0x00 */
    u8 reserved04[0x30 - 0x04];
    u8 changeKind;                  /* 0x30 */
} MapChangeHead;

typedef struct ChangeFieldWork {
    MapChangeHead *mapChange;
} ChangeFieldWork;

/* struct Location (src/game/arm9/zonedata_types.h) */
typedef struct Location {
    u32 type;
    u16 zoneId;                     /* 0x04 */
    u8 reserved06[0x1c - 0x06];
} Location;

/* GameInitWork (src/game/ov020/event_mapchange.c) */
typedef struct GameInitWork {
    int mode;
    u32 position[3];
    u16 zoneId;                     /* 0x10 */
    u16 direction;
} GameInitWork;

_Static_assert(sizeof(Location) == 0x1c, "Location");
_Static_assert(__builtin_offsetof(GameInitWork, zoneId) == 0x10, "GameInitWork.zoneId");

#if !defined(__LP64__) && !defined(_WIN64)
_Static_assert(__builtin_offsetof(MapChangeHead, changeKind) == 0x30, "MapChangeWork.changeKind");
#endif

/* GAME_EVENT_Control: run the current event again in this frame */
#define GAME_EVENT_RESULT_AGAIN 0x21

extern struct GameEvent *GAME_EVENT_Create(struct GameSystem *gameSystem, struct GameEvent *parent,
                                           int (*func)(struct GameEvent *, int *, void *), unsigned int workSize);
extern void *GAME_EVENT_GetWork(struct GameEvent *event);
extern int EVENT_MAPCHANGE_ChangeFieldEvent(struct GameEvent *event, int *seq, void *workPtr);
extern int eidos_field_transition(void);
extern void eidos_missing_map_log(unsigned zone, unsigned zones);
extern struct GameEvent *EVENT_MAPCHANGE_CreateFirstStartEvent(struct GameSystem *gameSystem, GameInitWork *initWork);
extern struct GameEvent *EVENT_MAPCHANGE_CreateNewGameStartEvent(struct GameSystem *gameSystem);
extern struct GameEvent *EVENT_MAPCHANGE_CreateContinueEvent(struct GameSystem *gameSystem, GameInitWork *initWork);
extern u32 ARC_TOOL_GetMemberSize(u32 archiveID, u32 memberIdx);
extern struct GameData *GAMESYSTEM_GetGameData(struct GameSystem *gameSystem);
extern u16 GAME_DATA_GetSituationWarpId(const struct GameData *gameData);
extern struct EventWork *GAME_DATA_GetEventWork(struct GameData *gameData);
extern struct Location *GAME_DATA_GetSpecialLocation(const struct GameData *gameData);
extern void GAME_DATA_SetSpecialLocation(struct GameData *gameData, const struct Location *location);
extern struct Location *GAME_DATA_GetEscapeLocation(const struct GameData *gameData);
extern void GAME_DATA_SetEscapeLocation(struct GameData *gameData, const struct Location *location);
extern void ZONEDATA_SetZoneStartLocation(struct Location *location, int zoneId);
extern void ZONEDATA_SetEventFlag(struct EventWork *eventWork, int flagId);
/* sdk/mod_slot.h: a mod's hook on the function, else the function */
extern void *bw_mod_slot_or(unsigned int region, unsigned int addr, void *fn);
#define ARM9_REGION 0xFFFFFFFFu
extern u32 ZONEDATA_CheckEventFlag(struct EventWork *eventWork, int flagId);
extern void MAP_REPLACE_ApplyWarpLocation(int warpId, struct Location *out);
extern u16 MAP_REPLACE_GetWarpFlagId(int warpId);

/* The zone headers: member 0 of a/0/1/2, 0x30 bytes a zone. */
#define ZONE_ARCHIVE        12
#define ZONE_HEADER_SIZE    0x30u
/* Continue at the special location instead of the saved place */
#define EVENT_FLAG_CONTINUE_AT_SPECIAL 0x966

/* The change field event, going on in the same frame after a step that
 * moved on (fast and seamless). */
static int ChangeFieldEventFast(struct GameEvent *event, int *seq, void *workPtr)
{
    int before = *seq;
    int result = EVENT_MAPCHANGE_ChangeFieldEvent(event, seq, workPtr);

    if (result == 0 && *seq != before) {
        return GAME_EVENT_RESULT_AGAIN;
    }
    return result;
}

struct GameEvent *EVENT_MAPCHANGE_CreateChangeFieldEvent(void *workPtr, int changeKind)
{
    MapChangeHead *work = workPtr;
    struct GameEvent *event;
    ChangeFieldWork *changeField;

    event = GAME_EVENT_Create(work->gameSystem, 0,
                              eidos_field_transition() != 0 ? ChangeFieldEventFast
                                                            : EVENT_MAPCHANGE_ChangeFieldEvent,
                              sizeof(ChangeFieldWork));
    changeField = GAME_EVENT_GetWork(event);
    changeField->mapChange = work;
    work->changeKind = (u8)changeKind;
    return event;
}

/* Places of a map that is not in the zone table become the last Pokemon
 * Center (its door outside, for the way out of a cave). */
static void LeaveMissingMaps(struct GameSystem *gameSystem, const GameInitWork *initWork)
{
    struct GameData *gameData = GAMESYSTEM_GetGameData(gameSystem);
    struct EventWork *eventWork = GAME_DATA_GetEventWork(gameData);
    u32 zones = ARC_TOOL_GetMemberSize(ZONE_ARCHIVE, 0) / ZONE_HEADER_SIZE;
    int warpId = GAME_DATA_GetSituationWarpId(gameData);
    int atSpecial = ZONEDATA_CheckEventFlag(eventWork, EVENT_FLAG_CONTINUE_AT_SPECIAL) != 0;
    u32 zoneId = atSpecial ? GAME_DATA_GetSpecialLocation(gameData)->zoneId : initWork->zoneId;
    Location location;

    if (zones == 0) {
        return;
    }
    if (GAME_DATA_GetEscapeLocation(gameData)->zoneId >= zones) {
        ZONEDATA_SetZoneStartLocation(&location, MAP_REPLACE_GetWarpFlagId(warpId));
        GAME_DATA_SetEscapeLocation(gameData, &location);
    }
    if (zoneId >= zones) {
        MAP_REPLACE_ApplyWarpLocation(warpId, &location);
        GAME_DATA_SetSpecialLocation(gameData, &location);
        ((void (*)(struct EventWork *, int))bw_mod_slot_or(ARM9_REGION, 0x02014314u, (void *)ZONEDATA_SetEventFlag))(
            eventWork, EVENT_FLAG_CONTINUE_AT_SPECIAL);
        eidos_missing_map_log(zoneId, zones);
    }
}

/* Starts the game according to the init work mode. */
struct GameEvent *EVENT_MAPCHANGE_CreateByMode(struct GameSystem *gameSystem, GameInitWork *initWork)
{
    switch (initWork->mode) {
    case 0:     /* GAMEINIT_MODE_FIRST */
        return EVENT_MAPCHANGE_CreateFirstStartEvent(gameSystem, initWork);
    case 1:     /* GAMEINIT_MODE_CONTINUE */
        LeaveMissingMaps(gameSystem, initWork);
        return EVENT_MAPCHANGE_CreateContinueEvent(gameSystem, initWork);
    case 2:     /* GAMEINIT_MODE_DEBUG */
        return EVENT_MAPCHANGE_CreateNewGameStartEvent(gameSystem);
    }
    return 0;
}

/*
 * games/bw2/debug.c -- test steps that put Black 2 in a state: a place, a
 * party, a battle.  The switches of Black's program with the same names
 * (engine/ui/core/debug_game.c, debug_battle.c) over this game's functions.
 *
 * As lines of a --live file (games/bw2/live.c):
 *
 *     say TEXT                    prints the text
 *     heap N                      prints the bytes free in the open heap N (0x6C: a 3D demo's)
 *     state                       prints where the game is, and the bytes free
 *                                 in the heap that lasts as long as the game (4)
 *     quiet N                     waits until the field takes the player's
 *                                 keys, N frames at most, then prints `state`
 *     badge N                     the player has the Badge N, 0 to 7
 *     sign                        two strokes on the Trainer Card's signature
 *     warp ZONE [EXIT]            to an exit of the zone (its first; the
 *                                 zone's start position if it has none)
 *     warp ZONE X Y Z DIR         to a place in map units, 16 per tile
 *     exits                       prints the zone's exits
 *     spots FILE [FIRST [LAST [SEASON [HOUR]]]]    every battle place built and
 *                                 measured (world/sweep.c)
 *     party SPECIES[.FORM]:LEVEL,...    the party becomes these
 *     member SLOT PARAM VALUE     a value of a party member (poke_tool_param.h: 6 the held item)
 *     moves MEMBER M,M,M,M        a member's moves
 *     dex FIRST LAST              these species count as caught, every form (the Pokedex
 *                                 lists cannot be opened with none seen)
 *     habitats                    the Pokedex has its Habitat List
 *     medals A B [STATUS]         the Medals A to B are there: 2 a hint, 3 waiting at the depot, 4 (or none) had
 *     passers N                   N trainers with other names in the Tag Log
 *     item ID COUNT
 *     money N, bp N               that much more money, Battle Points
 *     player SEX [GAME]           0 boy, 1 girl; GAME the save's own game code
 *                                 (22 White 2, 23 Black 2)
 *     form MASK                   the player's figure changes: 1 on foot, 2 the bicycle, 4 on the water,
 *                                 0x200 with the rod (FIELD_PLAYER_StartFormChange)
 *     season N                    0 spring to 3 winter, from the next map on (the
 *                                 game itself changes it at a door)
 *     camera                      prints the field camera's place and target, in
 *                                 map units
 *     flag ID [0]                 sets (resets) an event flag
 *     work ID VALUE               an event work word
 *     battle wild SPECIES LEVEL [FLAGS]
 *     difficulty N                0 Easy, 1 Normal, 2 Challenge Mode (EIDOS_DIFFICULTY_LOG=1 prints the stats it changes)
 *     battle trainer ID [RULE]    0 single, 1 double, 2 triple, 3 rotation;
 *                                 the trainer's own if left out
 *     script ID [VAR=VALUE ...]   a script of the zone or a common one, with
 *                                 script variables set first (hex)
 *     clear RRGGBB                the 3D picture's background in this colour from
 *                                 now on: what no model covers stands out.
 *                                 `clear off`: the game's own again
 *     box MODE                    the PC's boxes, as its script opens them (0 the first
 *                                 row of its menu, 4 the Battle Box)
 *     remind MEMBER               the Move Reminder with a member of the party
 *     floor                       the Unity Tower's choice of a country, every third one there
 *     entree                      the Entralink's Entree
 *     mission N MODE [SCORE]      a Funfest Mission: its page while it runs (0), its result (1)
 *     passpower [1]               the C-Gear's Pass Powers, three to choose from; 1: two work already
 *     globe                       the globe of the Pokemon Centers (Geonet)
 *     phone 0 ID, phone 1         a story call of the Xtransceiver, or the list of whom to call
 *     mails N, mailbox            made-up letters, and the PC's Mailbox
 *     manual                      the PC's Help program
 *     gear [on]                   the C-Gear; on: switched on without a radio
 *     gear N                      sends the C-Gear a button's command (12 its help, 7 the Tag Log ...), which
 *                                 the button itself does not do while the radio is off
 *     award 0|1                   the diploma of the region's or of the National Pokedex
 *     demo K [SUB [HOUR [FRAME]]] a 3D scene of the story (ov293), 1 to 26, by noon if no hour is given, from its frame FRAME
 *     hall [1]                    the Hall of Fame record of the party (1: the list the save keeps)
 *     gear                        the player gets the C-Gear (to be seen from the next map on)
 *     open N [ARG]                program N of the field's menu programs
 *                                 (sShortcutProcs of event_shortcut_menu.c)
 *
 * EIDOS_DEBUG_PARTY, EIDOS_DEBUG_WARP and EIDOS_DEBUG_BATTLE hold the same
 * words after the step's name and run in this order, each once the field is
 * quiet.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "armdata.h"
#include "dsmem.h"
#include "overlay.h"
#include "port.h"

#include "addrs.h"
#include "debug.h"
#include "world/sweep.h"

#define RETURN_AT 8      /* ScriptedBattleArgs.returnImmediately, ov012/event_battle.c */
#define OV_EVENTS    12     /* event_battle.c, eventdata_system.c */
#define OV_MAPCHANGE 35     /* event_mapchange.c */
#define OV_FIELD     36     /* fieldmap.c, field_encount.c */
#define QUIET_FRAMES 20
#define REG_CLEAR_COLOR 0x04000350u

/* arm9/gamesystem.c's _GameSystemGlobal; its first word is the GameSystem. */

/* arm9/zonedata_types.h */
typedef struct {
    u32 type;
    u16 zone;
    s16 exit, dir;
    u16 exit_offset;
    u32 pos_type;
    s32 x, y, z;
} Location;

void *ui_game_app(int overlay);           /* engine/ui/game_state.c */
void *GAMESYSTEM_GetGameData(const void *gs);
void *FIELDMAP_GetFieldPlayer(void *fm);
void FIELD_PLAYER_StartFormChange(void *player, u32 mask);
void GAMESYSTEM_SetCommBlocked(void *gs, u32 blocked);
void GAMESYSTEM_SetAlwaysNetFlag(void *gs, unsigned on);
void *CGEAR_SAVE_GetBlockFromGameData(void *gameData);
void CGEAR_SAVE_SetObtained(void *save, u8 isObtained);
void *GAMESYSTEM_GetFieldMap(const void *gs);
void *GAMESYSTEM_GetEvent(const void *gs);
void  GAMESYSTEM_SetEvent(void *gs, void *event);
void *EVENT_GAMECLEAR_Create(void *gs, int mode);
void *GAME_EVENT_CreateOverlayEvent(void *gs, u32 overlay, void *(*create)(void *, void *), void *args);
void *EVENT_FESTIVAL_Create(void *gs, void *args);
void *EVENT_PASS_POWER_Create(void *gs, void *args);
void *GAMESYSTEM_GetFunfestMission(void *gs);
void *FUNFEST_MISSION_GetArchive(void *festival);
void  FUNFEST_MISSION_Load(void *arc, u8 index, u32 level, void *mission);
void  FUNFEST_MISSION_Start(void *festival, const void *mission, u8 joined);
void  FUNFEST_MISSION_StartTimer(void *festival, u32 unused);
u32   FUNFEST_MISSION_AddMissionScore(void *gs, u32 kind, u32 value);
void *INTRUDE_GetFromSave(void *save);
void  INTRUDE_SetPassPower(void *intrude, u32 power, int slot);
void *GPOWER_LoadPowerTable(u16 heap);
void  GPOWER_FreePowerTable(void *table);
void  GPOWER_Activate(int power, const void *table, int select);
void *GAME_EVENT_GetWork(void *event);
void *GAME_DATA_GetMyPlayerWork(void *gd);
const s32 *GAME_DATA_GetPlayerPosition(void *player);
u16   GAME_DATA_GetPlayerZoneId(const void *player);
u32   GAME_DATA_GetPlayerDirectionType(const void *player);
void *GAME_DATA_GetMyParty(const void *gd);
void *GAME_DATA_GetMyStatus(void *gd);
void *GAME_DATA_GetMyItem(const void *gd);
void *GAME_DATA_GetMiscSave(void *gd);
u32   MISC_AddMoney(void *misc, u32 add);
void  BSUBWAY_SCOREDATA_AddBattlePoints(void *score, s32 add);
void *SAVE_CONTROL_GetBlock(void *save, u32 id);
void  MISC_SetBadge(void *misc, u32 badge);
void *GAME_DATA_GetTrainerCardSign(void *gd);
u32  *TRCARD_SIGN_GetBitmap(void *sign);
void *GAME_DATA_GetEventWork(const void *gd);
void *GAME_DATA_GetEventData(const void *gd);
u32   MYSTATUS_GetId(const void *status);
const u16 *MYSTATUS_GetName(const void *status);
u32   MYSTATUS_GetSex(const void *status);
void *ov036_FIELDMAP_GetCamera(void *fm);
void  ov036_FIELD_CAMERA_GetEye(void *cam, s32 *out);
void  ov036_FIELD_CAMERA_GetTarget(void *cam, s32 *out);
void  GAME_DATA_SetSeason(void *gd, u8 value);
void  POKE_TOOL_SetPartyValue(void *mon, u32 param, u32 value);
void  MYSTATUS_SetSex(void *me, u32 sex);
void  MYSTATUS_SetRomCode(void *me, u8 code);
u8    MYSTATUS_GetRomCode(const void *me);
u32   MYITEM_SAVEDATA_AddItem(void *bag, u16 item, u16 count, u16 heap);
void  ZONEDATA_SetExitLocationIdOnly(void *loc, u16 zone, u16 exit, int offset);
void  ZONEDATA_SetDirectLocation(void *loc, s32 zone, s16 dir, u32 x, u32 y, u32 z);
void  ZONEDATA_SetEventFlag(void *ev, int flag);
void  ZONEDATA_ResetEventFlag(void *ev, int flag);
u16  *ZONEDATA_GetEventWorkAddress(void *ev, u32 id);
void *GAME_DATA_GetSaveControl(const void *gd);
void *KEY_INFO_GetFromSave(void *save);
void KEY_INFO_SetDifficulty(void *keyInfo, u32 difficulty);
void *ZUKAN_SAVE_GetBlock(void *save);
void *MEDAL_BOX_GetFromSave(void *save);
extern void *POKESTAR_SAVE_GetFromSave(void *gameData);
extern void  POKESTAR_SAVE_UnlockMovie(void *save, u32 movie);
extern void  POKESTAR_SAVE_SetFlag(void *save, u32 list, int movie);
extern u8   *POKESTAR_SAVE_GetRecord(void *save, u32 movie);
extern void *GAME_DATA_GetWorldTournamentSave(void *gameData);
extern void *GAME_DATA_GetSaveBlock2A(void *gameData);
extern void *MUSICAL_SAVE_NoOp(void *musical);
void *MEDAL_BOX_WriteMedal(void *box, u16 medal);
void  MEDAL_INFO_SetStatus(void *info, u8 status);
void  MEDAL_BOX_AcknowledgeMedal(void *box, u16 medal, u8 year, u8 month, u8 day);
void  GAME_BEACON_BuildMyInfo(void *info, void *gd);
int   GAME_BEACON_ACCESSOR_TableRingAdd(void *table, const void *info, u16 time, int *is_new);
void *GAME_DATA_GetItemUseWork(void *gd);
u8   *BEACON_STATUS_GetLog(void *status);
void  ZUKAN_SAVE_RegisterCaught(void *dex, void *mon);
void  ZUKAN_SAVE_EnableHabitatList(void *dex);
u16   ZUKAN_SAVE_GetFormCount(u32 species);
void  POKEPARTY_Init(void *party);
u32   POKEPARTY_Add(void *party, const void *mon);
int   POKEPARTY_GetCount(const void *party);
void *POKEPARTY_GetMember(void *party, u32 pos);
void *POKE_TOOL_Create(u16 species, u16 level, u64 ot, int heap);
u32   POKE_TOOL_ChangeForm(void *mon, u32 form);
void  POKE_TOOL_CalcParam(void *mon);
void  POKE_TOOL_SetMoveSlot(void *mon, u16 move, u32 slot);
u32   GFL_HEAP_Free(void *block);
u32   GFL_HEAP_GetTotalFreeSizeChecked(u32 heap);
void *ov012_SCRIPT_SYS_CreateScriptEventSimple(void *gs, int script, void *target, int heap);
void *ov012_SCRIPT_SYS_GetEventScriptWork(void *event);
int   ov012_SCRIPT_WORK_SetWorkValue(void *work, u32 id, int value);
void *ov012_EVENT_SHORTCUT_MENU_CreateProcEvent(void *link, u16 id);
int   ov012_EVENT_TRAINER_GetBattleType(int trainer);
int   ov036_FIELD_EVENT_CHECK_CountAlivePartyMembers(void *gs);
void *ov012_EVENT_BATTLE_CreateEncounterTask(void *gs, void *fm, u32 rule, u32 partner, u32 trainer,
                                             u32 trainer2, u32 options);
void *ov012_EVENTDATA_SYSTEM_GetConnectData(const void *ed, unsigned i);
int   ov012_EVENTDATA_SYSTEM_IsSpecialExitConnect(void *connect);
void  ov012_EVENTDATA_SYSTEM_SetConnectExitLocationIdOnly(void *connect, void *loc, int offset);
void  ov012_EVENTDATA_SYSTEM_GetConnectExitGridPos(void *connect, int offset, s32 *pos);
int   ov012_EVENTDATA_SYSTEM_ConnectExitDirToDir(void *connect);
void *ov035_EVENT_MAPCHANGE_CreateWarpEventPlain(void *gs, void *fm, u16 zone, const s32 *pos, u16 dir);
int   ov036_FIELDMAP_IsReady(void *fm);
void *GFL_HEAP_Alloc(u32 heap, u32 size, u32 clear, const char *file, int line);
void *GAME_DATA_GetBoxManager(void *gd);
void *SYSTEM_DATA_GetConfig(void *save);
void *ZUKAN_SAVE_GetFromGameData(void *gd);
u32   ZUKAN_SAVE_IsNationalDexEnabled(void *dex);
u16  *ov012_WAZA_OSHIE_CreateMoveList(void *mon, int heap);
void *FIELD_STATUS_CreateSubProcCallbackEvent(void *gs, void *fm, u32 overlay, void *proc, void *param,
                                              void (*done)(void *), void *data);
extern void *bw_dsref_ov036_gBeaconDetailMainProcData, *bw_dsref_ov036_gLocalTvtProcData, *bw_dsref_ov036_gBox2ProcData, *bw_dsref_ov012_gMoveRelearnProcData;
u16   ov036_FIELDMAP_GetHeapId(void *fm);
u16   ov036_FIELDMAP_GetZoneId(void *fm);
void *ov036_FIELDMAP_GetEncount(void *fm);
void *ov036_FIELD_ENCOUNT_StartScriptedWild(void *encount, u16 species, u8 level, u8 form, u16 flags);
void *ov036_EVENT_FIELDMAP_CONTROL_StartFadeIn(void *gs, void *fm, int effect, int skip_wait, int restore_bg,
                                               u8 season_shown, u8 season_target);

static unsigned g_wait, g_waited, g_still;
static int g_credits = -1;          /* the layout asked for, or none */

static void *game_system(void)
{
    return *(void **)bw_ds_ptr(DS_GAME_SYSTEM);
}

/* The field map, once it runs and nothing else has the game. */
static void *quiet_field(void)
{
    void *gs = game_system(), *fm;

    if (gs == NULL || !bw_overlay_is_loaded(OV_FIELD) || !bw_overlay_is_loaded(OV_MAPCHANGE)) {
        return NULL;
    }
    fm = GAMESYSTEM_GetFieldMap(gs);
    return fm != NULL && GAMESYSTEM_GetEvent(gs) == NULL && ov036_FIELDMAP_IsReady(fm) ? fm : NULL;
}

static void say_state(const char *what)
{
    void *gs = game_system(), *gd, *player, *fm, *ev;
    const s32 *p;

    if (gs == NULL || !bw_overlay_is_loaded(OV_EVENTS)) {
        printf("live: %s: no game\n", what);
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    player = GAME_DATA_GetMyPlayerWork(gd);
    p = GAME_DATA_GetPlayerPosition(player);
    fm = GAMESYSTEM_GetFieldMap(gs);
    ev = GAMESYSTEM_GetEvent(gs);
    printf("live: %s: zone %u at %ld %ld %ld dir %u field %d event 0x%08lX free %lu\n", what,
           (unsigned)GAME_DATA_GetPlayerZoneId(player), (long)(p[0] >> 12), (long)(p[1] >> 12), (long)(p[2] >> 12),
           (unsigned)GAME_DATA_GetPlayerDirectionType(player),
           fm != NULL && bw_overlay_is_loaded(OV_FIELD) ? (int)ov036_FIELDMAP_GetZoneId(fm) : -1,
           ev != NULL ? (unsigned long)((u32 *)ev)[1] : 0ul,
           (unsigned long)GFL_HEAP_GetTotalFreeSizeChecked(4));
}

int bw2_debug_reached(char what, unsigned number)
{
    void *gs = game_system(), *fm;

    if (what != 'z') {
        return bw_overlay_is_loaded(number) ? what == 'o' : what == 'g';
    }
    if (gs == NULL || !bw_overlay_is_loaded(OV_EVENTS) || !bw_overlay_is_loaded(OV_FIELD)) {
        return 0;
    }
    fm = GAMESYSTEM_GetFieldMap(gs);
    return fm != NULL && ov036_FIELDMAP_GetZoneId(fm) == number;
}

static void refuse(const char *what)
{
    printf("live: %s: the field is not quiet\n", what);
}

static void warp(const char *s)
{
    void *fm = quiet_field(), *gs = game_system(), *ev;
    unsigned zone, exit = 0, dir = 1;
    static const s32 none[3];
    float x, y, z;
    Location loc;

    if (fm == NULL) {
        refuse("warp");
        return;
    }
    if (sscanf(s, "%u %f %f %f %u", &zone, &x, &y, &z, &dir) == 5) {
        s32 pos[3];

        pos[0] = (s32)(x * 4096.0f);
        pos[1] = (s32)(y * 4096.0f);
        pos[2] = (s32)(z * 4096.0f);
        ev = ov035_EVENT_MAPCHANGE_CreateWarpEventPlain(gs, fm, (u16)zone, pos, (u16)dir);
    } else if (sscanf(s, "%u %u", &zone, &exit) >= 1) {
        memset(&loc, 0, sizeof loc);
        ZONEDATA_SetExitLocationIdOnly(&loc, (u16)zone, (u16)exit, 0);
        /* The script's map change with a fade, its destination
         * (MapChangeWork + 0x10) an exit instead of a place. */
        ev = ov035_EVENT_MAPCHANGE_CreateWarpEventPlain(gs, fm, (u16)zone, none, (u16)dir);
        *(Location *)((u8 *)GAME_EVENT_GetWork(ev) + 0x10) = loc;
    } else {
        printf("live: warp: not a place: %s\n", s);
        return;
    }
    GAMESYSTEM_SetEvent(gs, ev);
    printf("live: warp: zone %u\n", zone);
}

static void exits(void)
{
    void *gs = game_system(), *ed, *c;
    unsigned i;
    Location loc;
    s32 pos[3];

    if (quiet_field() == NULL) {
        refuse("exits");
        return;
    }
    ed = GAME_DATA_GetEventData(GAMESYSTEM_GetGameData(gs));
    for (i = 0; (c = ov012_EVENTDATA_SYSTEM_GetConnectData(ed, i)) != NULL; i++) {
        memset(&loc, 0, sizeof loc);
        memset(pos, 0, sizeof pos);
        ov012_EVENTDATA_SYSTEM_SetConnectExitLocationIdOnly(c, &loc, 0);
        ov012_EVENTDATA_SYSTEM_GetConnectExitGridPos(c, 0, pos);
        printf("live: exit %u: to zone %u exit %d, at %ld %ld %ld dir %d%s\n", i, (unsigned)loc.zone, loc.exit,
               (long)(pos[0] >> 12), (long)(pos[1] >> 12), (long)(pos[2] >> 12),
               ov012_EVENTDATA_SYSTEM_ConnectExitDirToDir(c),
               ov012_EVENTDATA_SYSTEM_IsSpecialExitConnect(c) ? " (back)" : "");
    }
}

static void party(const char *s)
{
    void *gd, *members, *mon;
    u64 ot;

    if (quiet_field() == NULL) {
        refuse("party");
        return;
    }
    gd = GAMESYSTEM_GetGameData(game_system());
    members = GAME_DATA_GetMyParty(gd);
    ot = MYSTATUS_GetId(GAME_DATA_GetMyStatus(gd));
    POKEPARTY_Init(members);
    while (*s != '\0' && POKEPARTY_GetCount(members) < 6) {
        unsigned species = (unsigned)strtoul(s, (char **)&s, 10), form = 0, level = 50, nature = 25;

        if (*s == '.') {
            form = (unsigned)strtoul(s + 1, (char **)&s, 10);
        }
        if (*s == ':') {
            level = (unsigned)strtoul(s + 1, (char **)&s, 10);
        }
        if (*s == '/') {
            nature = (unsigned)strtoul(s + 1, (char **)&s, 10);
        }
        if (species == 0) {
            break;
        }
        mon = POKE_TOOL_Create((u16)species, (u16)level, ot, 4);
        if (form != 0) {
            (void)POKE_TOOL_ChangeForm(mon, form);
            POKE_TOOL_CalcParam(mon);
        }
        if (nature < 25) {
            POKE_TOOL_SetPartyValue(mon, 0x70, nature);
            POKE_TOOL_CalcParam(mon);
        }
        /* The player's own, so that they obey (poke_tool_param.h). */
        POKE_TOOL_SetPartyValue(mon, 0x8E, (u32)(size_t)MYSTATUS_GetName(GAME_DATA_GetMyStatus(gd)));
        POKE_TOOL_SetPartyValue(mon, 0x9A, MYSTATUS_GetSex(GAME_DATA_GetMyStatus(gd)));
        (void)POKEPARTY_Add(members, mon);
        (void)GFL_HEAP_Free(mon);
        s += *s == ',';
    }
    printf("live: party: %d members\n", POKEPARTY_GetCount(members));
}

static void dex(const char *s)
{
    void *gd, *mon;
    unsigned a = 0, b = 0, forms, i;

    if (quiet_field() == NULL || sscanf(s, "%u %u", &a, &b) != 2 || a == 0 || b > 649) {
        refuse("dex");
        return;
    }
    gd = GAMESYSTEM_GetGameData(game_system());
    for (; a <= b; a++) {
        /* every form, and a few of each: both genders come up */
        forms = ZUKAN_SAVE_GetFormCount(a);
        for (i = 0; i < 4 * (forms < 1 ? 1 : forms); i++) {
            mon = POKE_TOOL_Create((u16)a, 5, 0, 4);
            POKE_TOOL_SetPartyValue(mon, 0x6F, i / 4);     /* the form (poke_tool_param.h) */
            ZUKAN_SAVE_RegisterCaught(ZUKAN_SAVE_GetBlock(GAME_DATA_GetSaveControl(gd)), mon);
            (void)GFL_HEAP_Free(mon);
        }
    }
}

static void habitats(void)
{
    if (quiet_field() == NULL) {
        refuse("habitats");
        return;
    }
    ZUKAN_SAVE_EnableHabitatList(ZUKAN_SAVE_GetBlock(GAME_DATA_GetSaveControl(GAMESYSTEM_GetGameData(game_system()))));
}

static void moves(const char *s)
{
    unsigned member, m[4] = { 0, 0, 0, 0 }, i;
    void *mon;

    if (sscanf(s, "%u %u,%u,%u,%u", &member, &m[0], &m[1], &m[2], &m[3]) < 2 || quiet_field() == NULL) {
        refuse("moves");
        return;
    }
    mon = POKEPARTY_GetMember(GAME_DATA_GetMyParty(GAMESYSTEM_GetGameData(game_system())), member);
    for (i = 0; i < 4; i++) {
        if (m[i] != 0) {
            POKE_TOOL_SetMoveSlot(mon, (u16)m[i], i);
        }
    }
}

static void battle(const char *s)
{
    void *fm = quiet_field(), *gs = game_system(), *ev = NULL;
    unsigned a = 0, b = 5, c = 0;
    int n;

    if (fm == NULL) {
        refuse("battle");
        return;
    }
    if (sscanf(s, "wild %u %u %u", &a, &b, &c) >= 1) {
        ev = ov036_FIELD_ENCOUNT_StartScriptedWild(ov036_FIELDMAP_GetEncount(fm), (u16)a, (u8)b, 0, (u16)c);
        /* The event of the wild grass and of the scripts: without a script it
         * brings the screen back, and to the Pokemon Center after a loss
         * (ScriptedBattleArgs.returnImmediately, ov012/event_battle.c). */
        ((u8 *)GAME_EVENT_GetWork(ev))[RETURN_AT] = 0;
    } else if ((n = sscanf(s, "trainer %u %u", &a, &b)) >= 1) {
        if (n == 1) {
            b = (unsigned)ov012_EVENT_TRAINER_GetBattleType((int)a);
        }
        /* The members able to fight that the trainers' eyes ask for
         * (ov036/event_trainer_eye.c). */
        if (ov036_FIELD_EVENT_CHECK_CountAlivePartyMembers(gs) < (b == 0 ? 1 : b == 1 ? 2 : 3)) {
            printf("live: battle: %s: too few members can fight\n", s);
            return;
        }
        ev = ov012_EVENT_BATTLE_CreateEncounterTask(gs, fm, b, 0, a, 0, 0);
        /* No script waits for the result, so the task handles a loss itself
         * (BattleTask.isScripted, ov012/event_battle.c). */
        ((u32 *)GAME_EVENT_GetWork(ev))[0x14 / 4] = 0;
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
    }
    printf("live: battle: %s%s\n", s, ev != NULL ? "" : ": not a battle");
}

/* The difficulty of Unova Link, whether its key was found or not. */
static void difficulty(const char *s)
{
    const unsigned n = (unsigned)strtoul(s, NULL, 0);

    if (game_system() == NULL || n > 2u) {
        refuse("difficulty");
        return;
    }
    KEY_INFO_SetDifficulty(KEY_INFO_GetFromSave(GAME_DATA_GetSaveControl(GAMESYSTEM_GetGameData(game_system()))), n);
    printf("live: difficulty %u\n", n);
}

static void script(const char *s)
{
    void *fm = quiet_field(), *gs = game_system(), *ev, *work;
    unsigned id = 0, var, val;
    int n = 0;

    if (fm == NULL || sscanf(s, "%u%n", &id, &n) != 1) {
        refuse("script");
        return;
    }
    ev = ov012_SCRIPT_SYS_CreateScriptEventSimple(gs, (int)id, NULL, ov036_FIELDMAP_GetHeapId(fm));
    work = ov012_SCRIPT_SYS_GetEventScriptWork(ev);
    for (s += n; sscanf(s, " %x=%x%n", &var, &val, &n) == 2; s += n) {
        (void)ov012_SCRIPT_WORK_SetWorkValue(work, var, (int)val);
    }
    GAMESYSTEM_SetEvent(gs, ev);
    printf("live: script %u\n", id);
}

/* One of the programs the field menu and the registered shortcuts start,
 * the way they start it (ShortcutLink of ov012/event_shortcut_menu.c). */
static void open_program(const char *s)
{
    static struct {
        void *gs, *fm, *event;
        u32 link_mode, proc;
        s32 arg;
        void *hooks[4];
        u32 result, next, slot, target, rest[3];
    } link;
    void *fm = quiet_field();

    if (fm == NULL) {
        refuse("open");
        return;
    }
    memset(&link, 0, sizeof link);
    link.gs = game_system();
    link.fm = fm;
    link.arg = -1;
    (void)sscanf(s, "%lu %ld", (unsigned long *)&link.proc, (long *)&link.arg);
    link.event = ov012_EVENT_SHORTCUT_MENU_CreateProcEvent(&link, ov036_FIELDMAP_GetHeapId(fm));
    GAMESYSTEM_SetEvent(link.gs, link.event);
    printf("live: open %lu\n", (unsigned long)link.proc);
}

/* The programs a script opens with a record of their own. */
static void opened_done(void *data)
{
    (void)data;
}

static void open_box(const char *s)
{
    struct {
        void *game_data, *box_save, *party, *my_item, *my_status;
        int link_mode;
        void *config;
        u32 national;
        void *picker;
        int mode;
        u16 result;
        u8 box, slot;
    } *p;                       /* BoxParam (ov255/box2_param_types.h), as SCRCMD_PROC_FLD_CallBoxEvent fills it */
    void *fm = quiet_field(), *gs = game_system(), *gd;
    const int mode = atoi(s);

    if (fm == NULL || mode < 0 || mode > 3) {
        refuse("box");
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    p = GFL_HEAP_Alloc(4, sizeof *p, 1, "live box", 0);
    p->game_data = gd;
    p->box_save = GAME_DATA_GetBoxManager(gd);
    p->party = GAME_DATA_GetMyParty(gd);
    p->my_item = GAME_DATA_GetMyItem(gd);
    p->my_status = GAME_DATA_GetMyStatus(gd);
    p->config = SYSTEM_DATA_GetConfig(GAME_DATA_GetSaveControl(gd));
    p->national = ZUKAN_SAVE_IsNationalDexEnabled(ZUKAN_SAVE_GetFromGameData(gd));
    p->mode = mode;
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 255, bw_dsref_ov036_gBox2ProcData, p,
                                                                    opened_done, NULL));
    printf("live: box %d\n", mode);
}

/* The program's own table of its three functions, in the overlay itself (ov311, ov143). */
#define PROC_FLOOR  ((void *)(uintptr_t)0x0219E440u)
#define PROC_ENTREE ((void *)(uintptr_t)0x0219FE70u)

static void open_choice(int entree)
{
    void *fm = quiet_field(), *gs = game_system();
    u8 *p;
    int i;

    if (fm == NULL) {
        refuse(entree ? "entree" : "floor");
        return;
    }
    p = GFL_HEAP_Alloc(4, 0x140, 1, "live choice", 0);
    if (entree) {
        *(void **)p = gs;               /* MonolithToolSetup.gameCtx */
    } else {
        p[0] = 2;                       /* the floor one is on; a byte a country from 0x2F on */
        for (i = 1; i < 233; i += 3) {
            p[0x2F + i] = 1;
        }
    }
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, entree ? 143 : 311, entree ? PROC_ENTREE : PROC_FLOOR, p,
                                                                    opened_done, NULL));
    printf("live: %s\n", entree ? "entree" : "floor");
}

/* The globe of the Pokemon Centers. */
static void open_globe(void)
{
    void *fm = quiet_field(), *gs = game_system();

    if (fm == NULL) {
        refuse("globe");
        return;
    }
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 312, bw_dsref_ov036_gBeaconDetailMainProcData,
                                                                    GAMESYSTEM_GetGameData(gs), opened_done, NULL));
}

/* The Xtransceiver: `phone 0 ID` a story call, `phone 1` whom to call. */
static void open_phone(const char *s)
{
    struct {
        u32 mode, swap;
        u16 script, pad;
        void *game_data, *gs;
    } *p;                       /* LocalTvtParam (ov012/field_event_types.h), as SCRCMD_PROC_FLD_CallXTransceiver fills it */
    void *fm = quiet_field(), *gs = game_system();
    unsigned mode = 0, id = 1;

    if (fm == NULL) {
        refuse("phone");
        return;
    }
    (void)sscanf(s, "%u %u", &mode, &id);
    p = GFL_HEAP_Alloc(4, sizeof *p, 1, "live phone", 0);
    p->mode = mode;
    p->script = (u16)id;
    p->game_data = GAMESYSTEM_GetGameData(gs);
    p->gs = gs;
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 259, bw_dsref_ov036_gLocalTvtProcData, p,
                                                                    opened_done, NULL));
    printf("live: phone %u %u\n", mode, id);
}

static void open_reminder(const char *s)
{
    u8 *p;                      /* MoveRelearnParam (ov012/scrcmd_proc.c) */
    void *fm = quiet_field(), *gs = game_system(), *gd, *party, *mon;
    const int at = atoi(s);

    if (fm == NULL) {
        refuse("remind");
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    party = GAME_DATA_GetMyParty(gd);
    if (at < 0 || at >= POKEPARTY_GetCount(party)) {
        refuse("remind");
        return;
    }
    mon = POKEPARTY_GetMember(party, (u32)at);
    p = GFL_HEAP_Alloc(4, 0x1C, 1, "live remind", 0);
    *(void **)(p + 0x00) = mon;
    *(void **)(p + 0x04) = GAME_DATA_GetMyStatus(gd);
    *(void **)(p + 0x0C) = gs;
    *(void **)(p + 0x10) = ov012_WAZA_OSHIE_CreateMoveList(mon, 4);
    p[0x19] = 1;
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 258, bw_dsref_ov012_gMoveRelearnProcData, p,
                                                                    opened_done, NULL));
    printf("live: remind %d\n", at);
}

static const char *const k_people[] = { "Anna", "Theo", "Mirelle", "Bo", "Junko", "Nils", "Carmen" };

extern void *MAIL_Create(int heap), MAIL_InitForPlayer(void *mail, u8 design, u32 unused, void *gd), *MAIL_GetBox(void *gd),
             MAIL_SetWriterName(void *mail, const void *name),
             MAIL_SetMessage(void *mail, void *pms, u32 index), MAIL_SetMessageId(void *mail, u16 id),
             MAIL_SetSlot(void *box, u32 kind, int index, const void *mail);
extern void *GAME_DATA_GetDendouSave(void *gd), DENDOU_SAVEDATA_SetRecord(void *rec, void *party, void *date, u32 heap);
extern void *bw_dsref_ov012_gMbSeqProcData, *bw_dsref_ov012_gChihouZukanAwardProcData, *bw_dsref_ov012_gZenkokuZukanAwardProcData,
            *bw_dsref_ov033_gSubProcTable, *bw_dsref_ov033_gManualProcData;

/* Letters from people, one design after the other, each with three sentences. */
static void mails(int n)
{
    void *gd, *mail;
    u16 name[8], pms[4];
    int i, k;

    if (game_system() == NULL) {
        refuse("mails");
        return;
    }
    gd = GAMESYSTEM_GetGameData(game_system());
    for (i = 0; i < n && i < 20; i++) {
        const char *s = k_people[i % 7];

        mail = MAIL_Create(4);
        MAIL_InitForPlayer(mail, (u8)(i % 12), 0, gd);
        memset(name, 0xFF, sizeof name);
        for (k = 0; k < 7 && s[k] != 0; k++) {
            name[k] = (u8)s[k];
        }
        MAIL_SetWriterName(mail, name);
        ((u8 *)mail)[4] = (u8)(i % 7 != 1 && i % 7 != 3 && i % 7 != 5);     /* Mail.gender: no setter in the game */
        for (k = 0; k < 3; k++) {
            pms[0] = 5;                 /* the letters' sentences */
            pms[1] = (u16)((3 * i + k) % 21);
            pms[2] = (u16)(25 * i + 7 * k + 1);
            pms[3] = (u16)(0x801 + (i + k) % 8);
            MAIL_SetMessage(mail, pms, (u32)k);
        }
        MAIL_SetMessageId(mail, (u16)(30 + i));
        MAIL_SetSlot(MAIL_GetBox(gd), 0, i, mail);
        (void)GFL_HEAP_Free(mail);
    }
}

/* A program that takes the game data and a number: the Mailbox, the diplomas, the Hall of Fame record. */
/* A 3D scene, with the record EVENT_FIELD_PROCLINK_SetCommProcParam makes of its number. */
extern void *bw_dsref_ov012_gDemo3dProcData;

static void demo(const char *s)
{
    struct { void *gs; u32 kind, frame; u8 sub, hour, minute, season_sex; u32 end_frame, phase; } *p;
    void *fm = quiet_field(), *gs = game_system();
    unsigned kind = 0, sub = 0, hour = 12, frame = 0;

    if (fm == NULL || sscanf(s, "%u %u %u %u", &kind, &sub, &hour, &frame) < 1 || kind < 1 || kind > 26) {
        refuse("demo");
        return;
    }
    p = GFL_HEAP_Alloc(4, sizeof *p, 1, "live demo", 0);
    p->gs = gs;
    p->kind = kind;
    p->frame = frame;
    p->sub = (u8)sub;
    p->hour = (u8)hour;
    p->season_sex = (u8)(MYSTATUS_GetSex(GAME_DATA_GetMyStatus(GAMESYSTEM_GetGameData(gs))) << 7);
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 293, bw_dsref_ov012_gDemo3dProcData, p, opened_done, NULL));
    printf("live: demo %u\n", kind);
}

/* A program's ProcData in its own overlay, by its address in Black 2: the names are bound only while the overlay that
 * starts the program is loaded. White 2 has them elsewhere. */
static void *proc_at(u32 address)
{
    return (void *)(uintptr_t)address;
}

/* `page NAME [N]`: a page that only a script, a battle or a place of the game opens, with the values its caller gives. */
static void open_page(const char *s)
{
    static const struct { const char *name; u16 overlay; u32 proc; } k_page[] = {
        { "subway", 317, 0x0219D4C8u }, { "board", 318, 0x0219D550u }, { "trial", 313, 0x0219DC6Cu }, { "video", 306, 0x0219ED40u },
        { "wins", 326, 0x021A2F0Cu }, { "recorder", 272, 0x021F82B8u }, { "photo", 209, 0x021C3000u },
    };
    void *fm = quiet_field(), *gs = game_system(), *gd;
    char name[24] = "";
    int n = 0, i;
    u32 *p;

    (void)sscanf(s, "%23s %d", name, &n);
    for (i = 0; i < (int)(sizeof k_page / sizeof k_page[0]) && strcmp(name, k_page[i].name) != 0; i++) {
    }
#ifdef EIDOS_BW2_WHITE2
    i = (int)(sizeof k_page / sizeof k_page[0]);
#endif
    if (fm == NULL || i == (int)(sizeof k_page / sizeof k_page[0])) {
        refuse("page");
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    p = GFL_HEAP_Alloc(4, 0x40, 1, "live page", 0);
    switch (k_page[i].overlay) {
    case 317:                                   /* MyStatus * */
        p[0] = (u32)(uintptr_t)GAME_DATA_GetMyStatus(gd);
        break;
    case 318:                                   /* MarineTubeBoardParam */
        p[0] = (u32)(uintptr_t)gs;
        p[1] = (u32)n;
        break;
    case 313:                                   /* TrialHouseAwardParam */
        p[0] = MYSTATUS_GetSex(GAME_DATA_GetMyStatus(gd));
        {
            /* a made-up result, single or double: the game opens the page only when there is one */
            static const u16 species[4] = { 497, 503, 500, 571 };
            u8 *r = GFL_HEAP_Alloc(4, 0x60, 1, "live trial", 0);
            const u16 points = 3456;

            p[1] = (u32)(uintptr_t)r;
            r[0] = 1;
            r[1] = (u8)(n != 0);
            memcpy(r + 2, &points, sizeof points);
            for (i = 0; i < 4; i++) {
                memcpy(r + 4 + 4 * i, &species[i], sizeof species[i]);
            }
        }
        i = 2;
        break;
    case 306:                                   /* BsubwayBtlRecProcParam */
        p[0] = (u32)(uintptr_t)gd;
        p[1] = p[3] = 1u;
        p[4] = (u32)n;
        p[5] = 21u;
        break;
    case 326:                                   /* WbtOv326Param */
        p[1] = (u32)(uintptr_t)&p[15];
        p[2] = (u32)(uintptr_t)GAME_DATA_GetWorldTournamentSave(gd);
        p[3] = (u32)(uintptr_t)GAME_DATA_GetMyStatus(gd);
        memset(&p[4], 1, 29);
        break;
    case 272:                                   /* BrLaunchParam */
        p[0] = (u32)n;
        p[1] = (u32)(uintptr_t)gd;
        break;
    default:                                    /* MusicalProcArgs */
        p[1] = p[2] = 1u;
        p[3] = (u32)(uintptr_t)MUSICAL_SAVE_NoOp(GAME_DATA_GetSaveBlock2A(gd));
        break;
    }
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, k_page[i].overlay, proc_at(k_page[i].proc), p, opened_done, NULL));
    printf("live: page %s %d\n", name, n);
}

static void open_record(const char *word, int arg)
{
    struct { void *gd; u16 arg, result; } *p;
    void *fm = quiet_field(), *gs = game_system(), *gd, *data;
    u32 date[4] = { 12, 12, 28, 0 };
    int overlay;

    if (fm == NULL) {
        refuse(word);
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    if (strcmp(word, "mailbox") == 0) {
        overlay = 215;
        data = bw_dsref_ov012_gMbSeqProcData;
    } else if (strcmp(word, "award") == 0) {
        overlay = arg != 0 ? 315 : 314;
        data = arg != 0 ? bw_dsref_ov012_gZenkokuZukanAwardProcData : bw_dsref_ov012_gChihouZukanAwardProcData;
    } else if (strcmp(word, "manual") == 0) {
        overlay = 319;
        data = bw_dsref_ov033_gManualProcData;
    } else {
        overlay = 256;
        data = bw_dsref_ov033_gSubProcTable;
        if (arg == 0) {
            DENDOU_SAVEDATA_SetRecord(GAME_DATA_GetDendouSave(gd), GAME_DATA_GetMyParty(gd), date, 4);
        }
    }
    p = GFL_HEAP_Alloc(4, sizeof *p, 1, "live record", 0);
    p->gd = gd;
    p->arg = (u16)arg;
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, overlay, data, p, opened_done, NULL));
    printf("live: %s %d\n", word, arg);
}

/* The Medals (arm9/medal_box.c): their state, and a day for those the player has. */
static void medals(const char *s)
{
    unsigned a = 0, b = 0, status = 4, i;
    void *box;

    if (game_system() == NULL || sscanf(s, "%u %u %u", &a, &b, &status) < 2 || b > 254) {
        refuse("medals");
        return;
    }
    box = MEDAL_BOX_GetFromSave(GAME_DATA_GetSaveControl(GAMESYSTEM_GetGameData(game_system())));
    for (i = a; i <= b; i++) {
        if (status == 4) {
            MEDAL_BOX_AcknowledgeMedal(box, (u16)i, 12, (u8)(1 + i % 12), (u8)(1 + i % 28));
        } else {
            MEDAL_BOX_AcknowledgeMedal(box, (u16)i, 12, (u8)(1 + i % 12), (u8)(1 + i % 28));     /* (its day) */
            MEDAL_INFO_SetStatus(MEDAL_BOX_WriteMedal(box, (u16)i), (u8)status);
        }
    }
    printf("live: medals %u to %u: %u\n", a, b, status);
}

/* The record monitor of Pokestar Studios, the first n films made with records of their own. */
static void film_records(int n)
{
    void *fm = quiet_field(), *gs = game_system(), *gd, *save;
    struct { void *status, *save; } *p;
    int i, k;

    if (fm == NULL || n < 0 || n > 40) {
        refuse("filmrecords");
        return;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    save = POKESTAR_SAVE_GetFromSave(gd);
    for (i = 0; i < n; i++) {
        u8 *r = POKESTAR_SAVE_GetRecord(save, (u32)i);          /* PokestarRecord */
        const s32 gross = 37 * i * (i % 5 == 4 ? -1 : 1);

        memcpy(r, &gross, sizeof gross);
        for (k = 0; k < 6; k++) {
            const u16 species = k < 1 + i % 6 ? (u16)(495 + 7 * i + 11 * k) : 0u;

            memcpy(r + 4 + 2 * k, &species, sizeof species);
        }
        r[0x10] = (u8)(i % 3 != 0);
        POKESTAR_SAVE_SetFlag(save, 5, i);                      /* it was made, and how it ended */
        if (i % 2 == 0) {
            POKESTAR_SAVE_SetFlag(save, 2, i);
        }
        if (i % 3 == 1) {
            POKESTAR_SAVE_SetFlag(save, 6, i);
        }
        if (i % 4 == 2) {
            POKESTAR_SAVE_SetFlag(save, 4, i);
        }
    }
    p = GFL_HEAP_Alloc(4, sizeof *p, 1, "live films", 0);
    p->status = GAME_DATA_GetMyStatus(gd);
    p->save = save;
    GAMESYSTEM_SetEvent(gs, FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 325, proc_at(0x0219F47Cu), p, opened_done, NULL));
    printf("live: filmrecords %d\n", n);
}

/* The first films of Pokestar Studios can be made (arm9/pokestar_save.c). */
static void films(int n)
{
    int i;

    if (game_system() == NULL || n < 1 || n > 40) {
        refuse("films");
        return;
    }
    for (i = 0; i < n; i++) {
        POKESTAR_SAVE_UnlockMovie(POKESTAR_SAVE_GetFromSave(GAMESYSTEM_GetGameData(game_system())), (u32)i);
    }
    printf("live: films %d\n", n);
}

/* "mission 3 0": a Funfest Mission by its number, and its page while it runs (0) or its result (1, not of the kinds
 * that have people of their own on the map); a third number is the score. */
static void mission(void *gs, const char *s)
{
    unsigned index = 0, mode = 0, score = 3;
    u32 config[16] = { 0 }, arg;
    void *festival = GAMESYSTEM_GetFunfestMission(gs);

    (void)sscanf(s, "%u %u %u", &index, &mode, &score);
    FUNFEST_MISSION_Load(FUNFEST_MISSION_GetArchive(festival), (u8)index, 0, config);
    FUNFEST_MISSION_Start(festival, config, 0);
    FUNFEST_MISSION_StartTimer(festival, 0);
    FUNFEST_MISSION_AddMissionScore(gs, ((const u8 *)config)[0x14], score);
    arg = mode;
    GAMESYSTEM_SetEvent(gs, GAME_EVENT_CreateOverlayEvent(gs, 21, EVENT_FESTIVAL_Create, &arg));
    printf("live: mission %u, kind %u\n", index, ((const u8 *)config)[0x14]);
}

/* "passpower 1": the C-Gear's Pass Powers with three to choose from; 1: two others work already. */
static void pass_powers(void *gs, int active)
{
    static const u8 k_have[3] = { 0, 13, 32 };
    void *intrude = INTRUDE_GetFromSave(GAME_DATA_GetSaveControl(GAMESYSTEM_GetGameData(gs)));
    void *table;
    u32 arg = 0;
    int i;

    for (i = 0; i < 3; i++) {
        INTRUDE_SetPassPower(intrude, k_have[i], i);
    }
    if (active) {
        table = GPOWER_LoadPowerTable(4);
        GPOWER_Activate(3, table, 0);
        GPOWER_Activate(16, table, 0);
        GPOWER_FreePowerTable(table);
    }
    GAMESYSTEM_SetEvent(gs, GAME_EVENT_CreateOverlayEvent(gs, 14, EVENT_PASS_POWER_Create, &arg));
    printf("live: Pass Powers\n");
}

/* Trainers in the Tag Log: the player's own GameBeaconInfo (0x60 bytes) with another number (0x10), name
 * (0x12), look and version (0x0C), and the counts at 0x04 and 0x08. */
static void passers(int n)
{
    static const u8 k_version[] = { 22, 23, 20, 21 };
    u32 info[0x18];
    u8 *p = (u8 *)info;
    void *gd, *log;
    int i, j;

    if (game_system() == NULL) {
        refuse("passers");
        return;
    }
    gd = GAMESYSTEM_GetGameData(game_system());
    log = BEACON_STATUS_GetLog(GAME_DATA_GetItemUseWork(gd));
    for (i = 0; i < n && i < 30; i++) {
        const char *name = k_people[i % 7];

        memset(info, 0, sizeof info);
        GAME_BEACON_BuildMyInfo(info, gd);
        p[3] = (u8)((p[3] & 0x7F) | (i & 1) << 7);
        info[1] = (info[1] & ~0x1FFFFu) | (u32)(3 + i * 7);
        info[2] = (info[2] & ~0x1FFFFu) | (u32)(i * 5);
        info[3] = (info[3] & ~0x1FFu) | k_version[i % 4] | (u32)(i / 2 % 8) << 6;
        *(u16 *)(void *)(p + 0x10) = (u16)(4000 + i);
        for (j = 0; j < 7; j++) {
            *(u16 *)(void *)(p + 0x12 + j * 2) = j < (int)strlen(name) ? (u8)name[j] : 0xFFFF;
        }
        (void)GAME_BEACON_ACCESSOR_TableRingAdd(log, info, (u16)((9 + i % 12) << 8 | i * 7 % 60), NULL);
    }
    printf("live: passers: %d\n", i);
}

/* The C-Gear, as its first start leaves it (scrcmd_proc_fld.c).  The lower screen changes to it with the next map.
 * `on`: switched on, so that its pages can be seen.  The radio is not started: there is none, and the game's own
 * start of it would fail half way (stubs/game_app_env.c). */
static void give_gear(int on)
{
    void *gs = game_system();

    if (gs == NULL) {
        refuse("gear");
        return;
    }
    CGEAR_SAVE_SetObtained(CGEAR_SAVE_GetBlockFromGameData(GAMESYSTEM_GetGameData(gs)), 1);
    if (on) {
        GAMESYSTEM_SetCommBlocked(gs, 1);
        GAMESYSTEM_SetAlwaysNetFlag(gs, 1);
    }
    printf("live: gear%s\n", on ? " on" : "");
}

extern void *ov036_FIELDMAP_GetSubscreen(void *fm);
extern void *ov036_FIELD_SUBSCREEN_GetCGear(void *sub);

static void gear_command(int command)
{
    void *gs = game_system(), *fm = gs != NULL ? GAMESYSTEM_GetFieldMap(gs) : NULL;
    void *sub = fm != NULL ? ov036_FIELDMAP_GetSubscreen(fm) : NULL;
    u8 *gear = sub != NULL ? ov036_FIELD_SUBSCREEN_GetCGear(sub) : NULL;

    if (gear == NULL) {
        refuse("gear");
        return;
    }
    *(u32 *)(void *)(gear + 0x108) = (u32)command;      /* CGearWork.command (ov079 c_gear_types.h) */
    printf("live: gear command %d\n", command);
}

static u32 g_clear, g_clear_own;    /* CLEAR_COLOR, or 0: the game's */

int bw2_debug_line(const char *line)
{
    char word[16] = "";
    int at = 0;
    const char *s;
    void *gd, *gs = game_system();
    unsigned a = 0, b = 1, c = 0;

    if (sscanf(line, "%15s%n", word, &at) != 1) {
        return 0;
    }
    s = line + at;
    s += *s == ' ';
    if (strcmp(word, "say") == 0) {
        printf("live: %s\n", s);
    } else if (strcmp(word, "state") == 0) {
        say_state("state");
    } else if (strcmp(word, "heap") == 0) {
        a = (unsigned)strtoul(s, NULL, 0);
        printf("live: heap 0x%X free %lu\n", a, (unsigned long)GFL_HEAP_GetTotalFreeSizeChecked(a));
    } else if (strcmp(word, "quiet") == 0) {
        g_wait = (unsigned)strtoul(s, NULL, 10);
        g_waited = g_still = 0;
    } else if (strcmp(word, "warp") == 0) {
        warp(s);
    } else if (strcmp(word, "spots") == 0) {
        bw2_spots_sweep(s);
    } else if (strcmp(word, "exits") == 0) {
        exits();
    } else if (strcmp(word, "party") == 0) {
        party(s);
    } else if (strcmp(word, "dex") == 0) {
        dex(s);
    } else if (strcmp(word, "habitats") == 0) {
        habitats();
    } else if (strcmp(word, "moves") == 0) {
        moves(s);
    } else if (strcmp(word, "battle") == 0) {
        battle(s);
    } else if (strcmp(word, "difficulty") == 0) {
        difficulty(s);
    } else if (strcmp(word, "globe") == 0) {
        open_globe();
    } else if (strcmp(word, "phone") == 0) {
        open_phone(s);
    } else if (strcmp(word, "script") == 0) {
        script(s);
    } else if (strcmp(word, "clear") == 0) {
        if (g_clear == 0) {
            g_clear_own = bw_io_read32(REG_CLEAR_COLOR);
        }
        if (strcmp(s, "off") == 0) {
            bw_io_write32(REG_CLEAR_COLOR, g_clear_own);
            g_clear = 0;
            return 1;
        }
        a = (unsigned)strtoul(s, NULL, 16);
        g_clear = 0x3F1F0000u | (a >> 19 & 31u) | (a >> 11 & 31u) << 5 | (a >> 3 & 31u) << 10;
    } else if (strcmp(word, "open") == 0) {
        open_program(s);
    } else if (strcmp(word, "box") == 0) {
        open_box(s);
    } else if (strcmp(word, "floor") == 0 || strcmp(word, "entree") == 0) {
        open_choice(word[0] == 'e');
    } else if (strcmp(word, "remind") == 0) {
        open_reminder(s);
    } else if (strcmp(word, "mails") == 0) {
        mails(atoi(s));
    } else if (strcmp(word, "mailbox") == 0 || strcmp(word, "award") == 0 || strcmp(word, "hall") == 0 || strcmp(word, "manual") == 0) {
        open_record(word, atoi(s));
    } else if (strcmp(word, "ending") == 0 && gs != NULL && GAMESYSTEM_GetFieldMap(gs) != NULL) {
        /* the end of the game: Hall of Fame, names, save, The End (ov012/event_gameclear.c) */
        GAMESYSTEM_SetEvent(gs, EVENT_GAMECLEAR_Create(gs, atoi(s)));
    } else if (strcmp(word, "mission") == 0 && gs != NULL && GAMESYSTEM_GetFieldMap(gs) != NULL) {
        mission(gs, s);
    } else if (strcmp(word, "passpower") == 0 && gs != NULL && GAMESYSTEM_GetFieldMap(gs) != NULL) {
        pass_powers(gs, atoi(s));
    } else if (strcmp(word, "demo") == 0) {
        demo(s);
    } else if (strcmp(word, "filmrecords") == 0) {
        film_records(atoi(s));
    } else if (strcmp(word, "page") == 0) {
        open_page(s);
    } else if (strcmp(word, "credits") == 0) {
        g_credits = atoi(s) >= 0 && atoi(s) <= 2 ? atoi(s) : -1;
    } else if (strcmp(word, "films") == 0) {
        films(atoi(s));
    } else if (strcmp(word, "medals") == 0) {
        medals(s);
    } else if (strcmp(word, "passers") == 0) {
        passers(atoi(s));
    } else if (strcmp(word, "gear") == 0) {
        if (atoi(s) > 0) {
            gear_command(atoi(s));
        } else {
            give_gear(strcmp(s, "on") == 0);
        }
    } else if (gs == NULL && (strcmp(word, "item") == 0 || strcmp(word, "flag") == 0 || strcmp(word, "work") == 0)) {
        refuse(word);
    } else if (strcmp(word, "item") == 0) {
        gd = GAMESYSTEM_GetGameData(gs);
        (void)sscanf(s, "%u %u", &a, &b);
        printf("live: item %u: %s\n", a,
               MYITEM_SAVEDATA_AddItem(GAME_DATA_GetMyItem(gd), (u16)a, (u16)b, 4) ? "added" : "no room");
    } else if (gs != NULL && strcmp(word, "money") == 0) {
        (void)sscanf(s, "%u", &a);
        (void)MISC_AddMoney(GAME_DATA_GetMiscSave(GAMESYSTEM_GetGameData(gs)), a);
    } else if (gs != NULL && strcmp(word, "bp") == 0) {
        (void)sscanf(s, "%u", &a);
        BSUBWAY_SCOREDATA_AddBattlePoints(SAVE_CONTROL_GetBlock(GAME_DATA_GetSaveControl(GAMESYSTEM_GetGameData(gs)), 0x39), (s32)a);
    } else if (gs != NULL && strcmp(word, "badge") == 0) {
        (void)sscanf(s, "%u", &a);
        if (a < 8) {
            MISC_SetBadge(GAME_DATA_GetMiscSave(GAMESYSTEM_GetGameData(gs)), a);
        }
    } else if (gs != NULL && strcmp(word, "sign") == 0) {
        /* two strokes: 192 x 64 dots, a bit each, in tiles of 8 x 8 */
        u8 *px = (u8 *)TRCARD_SIGN_GetBitmap(GAME_DATA_GetTrainerCardSign(GAMESYSTEM_GetGameData(gs)));

        for (a = 20; a < 172; a++) {
            const unsigned y = 12 + a % 40, z = 60 - a / 6;

            px[(y / 8 * 24 + a / 8) * 8 + y % 8] |= (u8)(1u << a % 8);
            px[(z / 8 * 24 + a / 8) * 8 + z % 8] |= (u8)(1u << a % 8);
        }
    } else if (strcmp(word, "player") == 0 && gs != NULL && sscanf(s, "%u %u", &a, &c) >= 1) {
        void *me = GAME_DATA_GetMyStatus(GAMESYSTEM_GetGameData(gs));

        MYSTATUS_SetSex(me, a);
        if (c != 0) {
            MYSTATUS_SetRomCode(me, (u8)c);
        }
        printf("live: player: sex %u, game %u\n", MYSTATUS_GetSex(me), MYSTATUS_GetRomCode(me));
    } else if (strcmp(word, "form") == 0 && quiet_field() != NULL) {
        FIELD_PLAYER_StartFormChange(FIELDMAP_GetFieldPlayer(quiet_field()), strtoul(s, NULL, 0));
    } else if (strcmp(word, "camera") == 0 && quiet_field() != NULL) {
        void *cam = ov036_FIELDMAP_GetCamera(quiet_field());
        s32 eye[3], to[3];

        ov036_FIELD_CAMERA_GetEye(cam, eye);
        ov036_FIELD_CAMERA_GetTarget(cam, to);
        printf("live: camera at %.2f %.2f %.2f looks at %.2f %.2f %.2f\n", eye[0] / 4096.0, eye[1] / 4096.0,
               eye[2] / 4096.0, to[0] / 4096.0, to[1] / 4096.0, to[2] / 4096.0);
    } else if (strcmp(word, "season") == 0 && gs != NULL && sscanf(s, "%u", &a) == 1 && a < 4) {
        GAME_DATA_SetSeason(GAMESYSTEM_GetGameData(gs), (u8)a);
        printf("live: season %u\n", a);
    } else if (strcmp(word, "flag") == 0) {
        gd = GAMESYSTEM_GetGameData(gs);
        (void)sscanf(s, "%u %u", &a, &b);
        (b != 0 ? ZONEDATA_SetEventFlag : ZONEDATA_ResetEventFlag)(GAME_DATA_GetEventWork(gd), (int)a);
    } else if (strcmp(word, "member") == 0 && sscanf(s, "%i %i %i", (int *)&a, (int *)&b, (int *)&c) == 3) {
        gd = GAME_DATA_GetMyParty(GAMESYSTEM_GetGameData(gs));
        if ((int)a < POKEPARTY_GetCount(gd)) {
            POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(gd, a), b, c);
        }
    } else if (strcmp(word, "work") == 0 && sscanf(s, "%u %u", &a, &b) == 2) {
        gd = GAMESYSTEM_GetGameData(gs);
        *ZONEDATA_GetEventWorkAddress(GAME_DATA_GetEventWork(gd), a) = (u16)b;
    } else {
        return 0;
    }
    fflush(stdout);
    return 1;
}

/* `credits N`: how the credits of a Pokestar film stand (overlay 324, PkwdBriefingWork: state 0x04, layout 0x3CC), which
 * the game draws by lot a frame before it loads them: 0 words alone, 1 and 2 with the film at one side. */
void bw2_debug_frame(void)
{
    u8 *w = g_credits >= 0 ? (u8 *)ui_game_app(324) : NULL;

    if (w != NULL && *(u16 *)(void *)(w + 0x04) == 1u) {
        *(u32 *)(void *)(w + 0x3CC) = (u32)g_credits;
    }
}

int bw2_debug_waiting(void)
{
    char what[64];
    void *fm;

    if (g_wait == 0) {
        return 0;
    }
    fm = quiet_field();
    g_still = fm != NULL ? g_still + 1u : 0u;
    g_waited++;
    if (g_still < QUIET_FRAMES && g_waited < g_wait) {
        return 1;
    }
    snprintf(what, sizeof what, "%s after %u", g_still >= QUIET_FRAMES ? "quiet" : "not quiet", g_waited);
    say_state(what);
    fflush(stdout);
    g_wait = 0;
    return 0;
}

void bw2_debug_env(void)
{
    static const char *const names[] = { "PARTY", "WARP", "BATTLE" };
    static unsigned at, still;
    char env[32], line[256];
    const char *v;

    if (g_clear != 0) {
        bw_io_write32(REG_CLEAR_COLOR, g_clear);
    }
    if (at >= sizeof names / sizeof names[0]) {
        return;
    }
    snprintf(env, sizeof env, "EIDOS_DEBUG_%s", names[at]);
    v = getenv(env);
    if (v == NULL) {
        at++;
        return;
    }
    still = quiet_field() != NULL ? still + 1u : 0u;
    if (still < 60u) {
        return;
    }
    still = 0;
    snprintf(line, sizeof line, "%s %s", at == 0 ? "party" : at == 1 ? "warp" : "battle", v);
    (void)bw2_debug_line(line);
    if (at == 0 && (v = getenv("EIDOS_DEBUG_MOVES")) != NULL && strchr(v, ':') == NULL) {
        snprintf(line, sizeof line, "moves 0 %s", v);      /* (the party was made again just now) */
        (void)bw2_debug_line(line);
    }
    at++;
}

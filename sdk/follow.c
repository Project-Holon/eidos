/*
 * sdk/follow.c -- the Pokemon that walks behind the player (sdk/follow.h).
 *
 * It is one of the field's own people: a record of the FLDMMDL system with
 * the object code of the Pokemon's walking picture, the port's own object id,
 * no event (nobody can talk to it) and the fellow-hit bit off (it blocks
 * nobody).  The game draws it, gives it its shadow, its grass and its height.
 *
 * It walks the player's own way.  Every step the player starts is noted: the
 * direction, the cell it goes to and whether it is a ledge.  When the player
 * starts the next one, the Pokemon does the one before it, with the game's
 * own walking command and at the player's speed.  So it is always the one
 * cell behind, goes round corners as the player did, jumps the same ledges,
 * and on a rail (the bridges and the round city) it takes the same rail.
 *
 * When the player turns back onto its cell it does not walk through the
 * player: it stays there, turned the player's way, and is behind the player
 * again as soon as the player goes on.  Should the player stop on that cell,
 * it steps out to the cell the player came from.
 *
 * It stands a cell behind, and as much farther back as its own picture needs (gap): a small one stays close, a wide one
 * does not reach into the player.  Only where it is drawn moves, its cell does not.
 *
 * When it is there:
 *   - it comes out from under the player with the first step the player takes
 *     on their own after a map has opened, and is put away by the map change;
 *   - it stays, and stands still, while a menu or a talk is open;
 *   - it is away while the player rides, surfs or dives, in the link rooms,
 *     and from the moment a script moves the player until the player walks on
 *     their own again;
 *   - with a first Pokemon that has no walking picture nobody walks along.
 *
 * symbols:
 *   FIELDMAP_GetFieldPlayer              0x02188CB4  thumb  ov021
 *   FIELDMAP_GetZoneId                   0x02188C9C  thumb  ov021
 *   FIELD_PLAYER_GetFormCode             0x021A3098  thumb  ov021
 *   FLDMMDL_ACMD_ConvertCodeByDir        0x02197E7C  thumb  ov021
 *   FLDMMDL_AddMmdl                      0x0216CE60  thumb  ov010
 *   FLDMMDL_BLACT_GetBbActSys            0x0219C9DC  thumb  ov021
 *   FLDMMDL_ChangeObjCode                0x0216E204  thumb  ov010
 *   FLDMMDL_CheckDrawInitComp            0x0216DB24  thumb  ov010
 *   FLDMMDL_CheckEndAcmd                 0x0216D454  thumb  ov010
 *   FLDMMDL_CheckStatusBit               0x0216D55C  thumb  ov010
 *   FLDMMDL_ClearMoveBit                 0x0216D570  thumb  ov010
 *   FLDMMDL_ClearStatusBit               0x0216D550  thumb  ov010
 *   FLDMMDL_DeleteMmdl                   0x0216CF2C  thumb  ov010
 *   FLDMMDL_GetAcmdCode                  0x0216D7C4  thumb  ov010
 *   FLDMMDL_GetDrawProcWork              0x0216D6F0  thumb  ov010
 *   FLDMMDL_GetDirDisp                   0x0216D5F8  thumb  ov010
 *   FLDMMDL_GetDirMove                   0x0216D608  thumb  ov010
 *   FLDMMDL_GetGridNowX                  0x0216D83C  thumb  ov010
 *   FLDMMDL_GetGridNowZ                  0x0216D86C  thumb  ov010
 *   FLDMMDL_GetObjCode                   0x0216D598  thumb  ov010
 *   FLDMMDL_GetPos                       0x0216D88C  thumb  ov010
 *   FLDMMDL_InitPosition                 0x0216E014  thumb  ov010
 *   FLDMMDL_MOVE_GetMapAttr              0x02163E34  thumb  ov010
 *   FLDMMDL_OnMoveBitMovePause           0x0216DAF8  thumb  ov010
 *   MAP_ATTR_GetTerrainId                0x021AB0F0  thumb  ov021
 *   FLDEFF_SPLASH_AddModel               0x021C4BE0  thumb  ov021
 *   FIELDMAP_GetEffect                   0x02188CD0  thumb  ov021
 *   FLDMMDL_RAIL_GetNextLocation         0x0219E2F4  thumb  ov021
 *   FLDMMDL_RAIL_SetLocation             0x0219E2C0  thumb  ov021
 *   FLDMMDL_SetAcmd                      0x0216D410  thumb  ov010
 *   FLDMMDL_SetDrawOffsetOutside         0x0216D8E0  thumb  ov010
 *   FLDMMDL_SetMoveBit                   0x0216D568  thumb  ov010
 *   FLDMMDL_SetStatusBit                 0x0216D548  thumb  ov010
 *   FLDMMDL_SysGetFreeMmdl               0x0216DEEC  thumb  ov010
 *   FLDMMDL_SysGetBlActCont              0x0216D520  thumb  ov010
 *   FLDMMDL_SysSearchObjId               0x0216DE94  thumb  ov010
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "follow.h"
#include "follow_prints.h"
#include "ow_sprites.h"
#include "../engine/world/sunk/rule.h"

#if defined(__GNUC__) || defined(__clang__)
#define WEAK __attribute__((weak))
#else
#define WEAK
#endif

/* ---- the game's ---- */

struct MmdlSys;
struct Mmdl;
struct MmdlHeader;
struct GameEvent;

struct BwPortVecFx32 {
    fx32 x;
    fx32 y;
    fx32 z;
};

/* A place on a rail (arm9/zonedata_types.h, RailLocation). */
typedef struct BwPortRailPlace {
    u16 rail;
    u8  type;
    u8  key;
    s16 width;
    u16 line;
} BwPortRailPlace;

/* A person of a zone (ov010/fldmmdl_types.h, MmdlHeader). */
typedef struct BwPortMmdlHeader {
    u16 obj_id, obj_code, move_code, event_type, event_flag, event_id, dir_header;
    u16 param0, param1, param2;
    s16 move_limit_x, move_limit_z;
    int pos_type;                   /* 0 a cell, 1 a place on a rail */
    union {
        struct {
            u16 grid_x, grid_z;
            int pos_y;
        } grid;
        u16 raw[4];                 /* the rail, the place along it, the place across it */
    } pos;
} BwPortMmdlHeader;

typedef char bw_follow_header_size[sizeof(BwPortMmdlHeader) == 0x24u ? 1 : -1];
typedef char bw_follow_rail_size[sizeof(BwPortRailPlace) == 8u ? 1 : -1];

void *bw_dsref__GameSystemGlobal WEAK = NULL;
extern void *GAMESYSTEM_GetGameData(const void *gameSystem) WEAK;
extern void *GAMESYSTEM_GetEvent(const void *gameSystem) WEAK;
extern void *GAMESYSTEM_GetFieldMap(const void *gameSystem) WEAK;
extern void *GAME_EVENT_GetParent(void *event) WEAK;
extern void *GAME_DATA_GetOccupyInfo(const void *gameData) WEAK;
extern void *GAME_DATA_GetMyParty(void *gameData) WEAK;
extern u32   POKEPARTY_GetCount(void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern u32   POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) WEAK;
extern u32   POKE_TOOL_IsShiny(void *pp) WEAK;
extern u16   FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern void *FIELDMAP_GetFieldPlayer(void *fieldMap) WEAK;
extern u32   FIELD_PLAYER_GetFormCode(void *player) WEAK;
extern u32   ZONEDATA_IsUnionRoom(u32 id) WEAK;
extern u32   ZONEDATA_IsZone96Pair(u32 id) WEAK;
extern void *SAVE_CONTROL_GetBlock(struct SaveControl *save, u32 block) WEAK;
extern void  FLDMMDL_StoreSaveTable(struct MmdlSys *sys, u8 *records) WEAK;
extern int   BILLBOARD_ACT_GetEntryElemId(void *sys, u16 entry) WEAK;
extern void *BILLBOARD_ACT_GetBoard(void *sys) WEAK;
extern void  BILLBOARD_ACT_SetEntryCursor(void *sys, int entry, u32 cursor) WEAK;
extern u8    GAME_DATA_GetSeason(const void *gameData) WEAK;
extern void  BILLBOARD_SetElemAlpha(void *board, int elem, u8 *alpha) WEAK;
extern int   ov010_SCRIPT_SYS_EventMain(struct GameEvent *event, int *seq, void *work) WEAK;

extern int  FLDMMDL_ACMD_ConvertCodeByDir(int dir, int code) WEAK;
extern struct Mmdl *FLDMMDL_AddMmdl(struct MmdlSys *sys, const struct MmdlHeader *header, int zoneId) WEAK;
extern void FLDMMDL_ChangeObjCode(struct Mmdl *mmdl, u32 objCode) WEAK;
extern void *FLDMMDL_BLACT_GetBbActSys(void *cont) WEAK;
extern void *FLDMMDL_SysGetBlActCont(struct MmdlSys *sys) WEAK;
extern void *FLDMMDL_GetDrawProcWork(struct Mmdl *mmdl) WEAK;
extern int  FLDMMDL_CheckDrawInitComp(const struct Mmdl *mmdl) WEAK;
extern int  FLDMMDL_CheckEndAcmd(struct Mmdl *mmdl) WEAK;
extern int  FLDMMDL_CheckStatusBit(const struct Mmdl *mmdl, u32 bit) WEAK;
extern void FLDMMDL_ClearMoveBit(struct Mmdl *mmdl, u32 bits) WEAK;
extern void FLDMMDL_ClearStatusBit(struct Mmdl *mmdl, u32 bits) WEAK;
extern void FLDMMDL_DeleteMmdl(struct Mmdl *mmdl) WEAK;
extern u16  FLDMMDL_GetAcmdCode(struct Mmdl *mmdl) WEAK;
extern u16  FLDMMDL_GetDirDisp(const struct Mmdl *mmdl) WEAK;
extern u16  FLDMMDL_GetDirMove(const struct Mmdl *mmdl) WEAK;
extern s16  FLDMMDL_GetGridNowX(const struct Mmdl *mmdl) WEAK;
extern s16  FLDMMDL_GetGridNowZ(const struct Mmdl *mmdl) WEAK;
extern u32  FLDMMDL_GetObjCode(const struct Mmdl *mmdl) WEAK;
extern void FLDMMDL_GetPos(const struct Mmdl *mmdl, struct BwPortVecFx32 *out) WEAK;
extern void FLDMMDL_InitPosition(struct Mmdl *mmdl, const struct BwPortVecFx32 *pos, int dir) WEAK;
extern void FLDMMDL_OnMoveBitMovePause(struct Mmdl *mmdl) WEAK;
extern void FLDMMDL_SetDrawOffsetOutside(struct Mmdl *mmdl, const struct BwPortVecFx32 *offset) WEAK;
extern int  FLDMMDL_MOVE_GetMapAttr(struct Mmdl *mmdl, struct BwPortVecFx32 *pos, u32 *outAttr) WEAK;
extern u16  MAP_ATTR_GetTerrainId(u32 attr) WEAK;
extern void FLDEFF_SPLASH_AddModel(void *effects, struct Mmdl *mmdl) WEAK;
extern void *FIELDMAP_GetEffect(void *fieldMap) WEAK;
extern void FLDMMDL_RAIL_GetNextLocation(struct Mmdl *mmdl, BwPortRailPlace *out) WEAK;
extern void FLDMMDL_RAIL_SetLocation(struct Mmdl *mmdl, BwPortRailPlace *place) WEAK;
extern void FLDMMDL_SetAcmd(struct Mmdl *mmdl, u16 code) WEAK;
extern void FLDMMDL_SetMoveBit(struct Mmdl *mmdl, u32 bits) WEAK;
extern void FLDMMDL_SetStatusBit(struct Mmdl *mmdl, u32 bits) WEAK;
extern struct Mmdl *FLDMMDL_SysGetFreeMmdl(struct MmdlSys *sys) WEAK;
extern struct Mmdl *FLDMMDL_SysSearchObjId(struct MmdlSys *sys, u32 objId) WEAK;

#define OBJ_ID          0x8100u     /* past the other players' figures (sdk/mod_avatar.c) */
#define OBJ_ID_PLAYER   0xFFu
#define EVENT_NONE      0xFFFFu
#define MOVE_STAY       0u
#define MOVE_RAIL_STAY  0x45u       /* the player's own on a rail (ov021/field_player_nogrid.c) */
#define STA_VANISH      0x0004u
#define STA_ZONE_KEEP   0x0020u
#define STA_NO_HIT      0x0080u
#define STA_RAIL        0x2000u
#define MOV_START       0x0020u
#define MOV_NO_EFFECTS  0x100000u   /* no shadow and no grass, and not written into a save */
#define BLOCK_PEOPLE    0x29u       /* the save's people (GAME_DATA_WriteToSave) */

/* The game's numbers for a party member's values (POKE_TOOL_GetPartyValue) */
#define MON_SPECIES     5u
#define MON_IS_EGG      76u
#define MON_GENDER      110u
#define MON_FORM        111u
#define MON_HP          160u

/* The walking commands (ov021/field_player_grid.c), each for up; the game
 * gives the one of another direction (FLDMMDL_ACMD_ConvertCodeByDir). */
#define CMD_STAND       0x00        /* it only turns */
#define CMD_WALK        0x0C        /* 8 frames a cell */
#define CMD_RUN         0x10        /* 4 */
#define CMD_DASH        0x14        /* 2: what carries the player along */
#define CMD_LEDGE       0x38        /* 2 cells in 16 */
#define CMD_RUN_UP      0x4C        /* 6: up a slope */
#define CMD_RUN_B       0x58        /* 4, the player's running picture */
#define CMD_RUN_B_UP    0xA3        /* 6, the same */
#define CMD_WALK_UP     0xA7        /* 12: up a slope */

/* ---- the state ---- */

typedef struct Place {
    int on_rail;
    s16 x, z;                       /* the cell */
    BwPortRailPlace rail;
} Place;

typedef struct Step {
    u8 dir;
    u8 ledge;
    Place to;
} Step;

#define STEPS 16
#define FADE  8                     /* frames it takes to go out of sight */

static struct {
    int   field;                    /* a field was there in the last frame */
    int   event;                    /* and an event ran in it */
    u32   tick;
    u32   code;                     /* the picture that is wanted */
    int   out;                      /* it walks; else it waits, unseen */
    int   fade;                     /* the frames left of its going */
    int   have_last;
    Place last;                     /* the cell the player is on or goes to */
    struct BwPortVecFx32 pos;       /* where the player was a frame ago */
    int   in_ledge;                 /* the second cell of a ledge is still to come */
    Step  steps[STEPS];             /* the last one is the player's own */
    u32   nsteps;
    Place at;                       /* where it is or goes to */
    int   under;                    /* the player came back onto its cell: 1 it is to turn, 2 it has */
    int   idle;                     /* frames the player has stood there */
    Step  back;                     /* the step that took the player there */
    Place before;                   /* and where it began */
    u32   sized;                    /* the picture whose size is known: */
    BwOwSize size;
    int   off_x, off_z;             /* how far back it is drawn now, in 1/16 of a map unit */
    const struct Mmdl *mmdl;        /* it, while it is there */
    int   flies;                    /* its picture shows it in the air */
    u32   species, form;            /* whose marks these are: */
    BwMarks marks;
    u8    print[256];
    int   wet;                      /* the place it is drawn at is the sea's edge */
    int   splash, adds;             /* its splash is there; and is being added */
    u32   clock, splash_clock;      /* frames, and the one the splash last moved in */
} g;

/* EIDOS_FOLLOW_LOG=1: what it does and why */
static void note(const char *what, int a, int b)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_FOLLOW_LOG") != NULL;
    }
    if (on) {
        fprintf(stderr, "eidos: following: %s %d %d\n", what, a, b);
    }
}

static struct MmdlSys *pool_of(void *gd)
{
    return gd != NULL && GAME_DATA_GetOccupyInfo != NULL ? (struct MmdlSys *)GAME_DATA_GetOccupyInfo(gd) : NULL;
}

static void *game_system(void)
{
    if (bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_GetGameData == NULL || GAMESYSTEM_GetEvent == NULL ||
        GAMESYSTEM_GetFieldMap == NULL || FLDMMDL_AddMmdl == NULL) {
        return NULL;
    }
    return *(void **)bw_dsref__GameSystemGlobal;
}

/* A script runs: the event itself, or what it called. */
static int script_runs(void *event)
{
    for (; event != NULL && ov010_SCRIPT_SYS_EventMain != NULL; event = GAME_EVENT_GetParent(event)) {
        /* (a GameEvent is the parent, then the function) */
        if (*(void *const *)((const char *)event + sizeof(void *)) == (void *)ov010_SCRIPT_SYS_EventMain) {
            return 1;
        }
    }
    return 0;
}

/* The picture of the first Pokemon that is no egg and has not fainted, 0
 * when it has none: no other member steps in. */
static u32 wanted(void *gd, u32 *species, u32 *form)
{
    void *party = GAME_DATA_GetMyParty != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    u32 n = party != NULL ? POKEPARTY_GetCount(party) : 0, i;

    for (i = 0; i < n; i++) {
        void *mon = POKEPARTY_GetMember(party, i);

        if (mon != NULL && POKE_TOOL_GetPartyValue(mon, MON_IS_EGG, 0) == 0
            && POKE_TOOL_GetPartyValue(mon, MON_HP, 0) != 0) {
            *species = POKE_TOOL_GetPartyValue(mon, MON_SPECIES, 0);
            *form = POKE_TOOL_GetPartyValue(mon, MON_FORM, 0);
            return bw_follow_code(*species,
                                  POKE_TOOL_GetPartyValue(mon, MON_GENDER, 0),
                                  POKE_TOOL_GetPartyValue(mon, MON_FORM, 0),
                                  POKE_TOOL_IsShiny != NULL && POKE_TOOL_IsShiny(mon) != 0);
        }
    }
    return 0;
}

/* The link rooms: the players there are the game's own figures from the radio. */
static int link_room(u32 zone)
{
    return (ZONEDATA_IsUnionRoom != NULL && ZONEDATA_IsUnionRoom(zone) == 1)
        || (ZONEDATA_IsZone96Pair != NULL && ZONEDATA_IsZone96Pair(zone) == 1);
}

static Place place_of(struct Mmdl *m)
{
    Place p;

    memset(&p, 0, sizeof p);
    p.on_rail = FLDMMDL_CheckStatusBit(m, STA_RAIL) != 0;
    if (p.on_rail) {
        FLDMMDL_RAIL_GetNextLocation(m, &p.rail);
    } else {
        p.x = FLDMMDL_GetGridNowX(m);
        p.z = FLDMMDL_GetGridNowZ(m);
    }
    return p;
}

static int same(const Place *a, const Place *b)
{
    if (a->on_rail != b->on_rail) {
        return 0;
    }
    return a->on_rail ? a->rail.rail == b->rail.rail && a->rail.type == b->rail.type && a->rail.width == b->rail.width
                            && a->rail.line == b->rail.line
                      : a->x == b->x && a->z == b->z;
}

/* The command a person carries out, as the one for up; -1: none that walks. */
static int command_of(struct Mmdl *m, int *dir)
{
    static const u8 k[] = { CMD_WALK, CMD_RUN, CMD_DASH, CMD_LEDGE, CMD_RUN_UP, CMD_RUN_B, CMD_RUN_B_UP, CMD_WALK_UP };
    const int code = FLDMMDL_GetAcmdCode(m);
    u32 i;
    int d;

    for (i = 0; i < sizeof k; i++) {
        for (d = 0; d < 4; d++) {
            if (FLDMMDL_ACMD_ConvertCodeByDir(d, k[i]) == code) {
                *dir = d;
                return k[i];
            }
        }
    }
    return -1;
}

static void put(struct Mmdl *m, const Place *at, const struct BwPortVecFx32 *pos, int dir)
{
    BwPortRailPlace rail = at->rail;

    FLDMMDL_InitPosition(m, pos, dir);
    if (at->on_rail) {
        FLDMMDL_RAIL_SetLocation(m, &rail);
    }
}

/* How much of it shows: 31 all, 0 nothing. */
static void show(struct MmdlSys *sys, struct Mmdl *m, int alpha)
{
    void *cont, *act;
    const u16 *entry;           /* (a billboard's draw work starts with its entry) */
    u8 a = (u8)alpha;

    if (FLDMMDL_CheckDrawInitComp(m) != 1 || (cont = FLDMMDL_SysGetBlActCont(sys)) == NULL
        || (act = FLDMMDL_BLACT_GetBbActSys(cont)) == NULL || (entry = (const u16 *)FLDMMDL_GetDrawProcWork(m)) == NULL
        || *entry == 0xFFFFu) {
        return;
    }
    BILLBOARD_SetElemAlpha(BILLBOARD_ACT_GetBoard(act), BILLBOARD_ACT_GetEntryElemId(act, *entry), &a);
}

#define CELL        16              /* map units, and texels of a walking picture */
#define PLAYER_HALF 8               /* the player's body, to each side of the middle */
#define PLAYER_TALL 26
#define CLEAR       3               /* the ground that shows between the two */
#define BEHIND      1               /* it is drawn behind the player while the two pass each other in a row */
#define COVER       5               /* what one hides of the other when they stand in a column */
#define GAP_SPEED   16              /* 1/16 units a frame: one unit, an eighth of a long way, a quarter of one back to the cell */

/* The map units between two in a column for `tall` texels to show (the camera looks down at the ground). */
#define DEPTH(tall) ((tall) * 12 / 11)

static int toward(int v, int to)
{
    const int far = v < to ? to - v : v - to, part = abs(to) < abs(v) ? far / 4 : far / 8;
    const int step = part > GAP_SPEED ? part : GAP_SPEED;

    return far <= step ? to : v < to ? v + step : v - step;
}

/* It is drawn as far back from the player as its picture asks for.  Beside the player: it ends CLEAR before the player's
 * body.  Below the player on the screen it hides no more than the feet, above the player its own feet are all that is
 * hidden.  The picture is the one it shows: it may still face the way it came from. */
static void gap(struct Mmdl *m, struct Mmdl *player)
{
    struct BwPortVecFx32 v;
    int x = 0, z = 0;

    if (FLDMMDL_SetDrawOffsetOutside == NULL) {
        return;
    }
    if (g.sized != g.code) {
        g.sized = g.code;
        if (bw_ow_sprite_size(g.code, &g.size) != 0) {
            memset(&g.size, 0, sizeof g.size);
        }
        note("behind", g.size.top[0], g.size.low[0]);
        note("front", g.size.top[1], g.size.low[1]);
        note("side", g.size.top[2], g.size.low[2]);
        note("wide", g.size.left[2], g.size.right[2]);
    }
    if (g.out && g.under == 0 && !g.last.on_rail) {
        const int dx = g.at.x - g.last.x, dz = g.at.z - g.last.z;
        const int d = FLDMMDL_GetDirDisp(m) & 3;
        const int side = (dx > 0 ? g.size.left[d] : g.size.right[d]) + PLAYER_HALF + CLEAR - CELL;
        const int below = DEPTH(g.size.top[d] - COVER) - CELL;
        const int above = DEPTH(PLAYER_TALL - COVER - g.size.low[d]) - CELL;

        if (g.size.top[d] == 0) {
            /* (no picture to go by) */
        } else if (dz == 0 && dx != 0 && side > 0) {
            x = dx > 0 ? side : -side;
        } else if (dx == 0 && dz > 0 && below > 0) {
            z = below;
        } else if (dx == 0 && dz < 0 && above > 0) {
            z = -above;
        }
    }
    if (z == 0 && g.out) {
        /* (always behind, it would stand in the player's shadow) */
        struct BwPortVecFx32 a, b;
        const int d = FLDMMDL_GetDirDisp(m) & 3;
        int far;

        FLDMMDL_GetPos(m, &a);
        FLDMMDL_GetPos(player, &b);
        far = (a.x - b.x) / 4096 + g.off_x / 16;
        if (far < 0 ? -far < g.size.right[d] + PLAYER_HALF - 2 : far < g.size.left[d] + PLAYER_HALF - 2) {
            z = -BEHIND;
        }
    }
    g.off_z = toward(g.off_z, z * 16);
    if (z <= 0 || g.off_z >= z * 8) {
        g.off_x = toward(g.off_x, x * 16);      /* (below the player: first down, then in, not across the player) */
    }
    v.x = g.off_x * 256;            /* (fx32: 4096 is a unit) */
    v.y = 0;
    v.z = g.off_z * 256;
    FLDMMDL_SetDrawOffsetOutside(m, &v);
}

/* ---- what it does to the ground (the patches of the field's effects ask: stubs/ov/patch_ov021_fldeff_splash.c) ---- */

#define RING   20                   /* the game's splash, in map units: it goes round a person's feet */
#define AROUND 2                    /* and this far past the Pokemon's on each side */
#define UNITS(texels) ((texels) * 7 / 8)        /* of a walking picture: 28 units for 32 (sBlactBoardScale) */

/* Where the splashes round its feet go, fx32 from its cell, and their size (4096: a person's).  One closely round them,
 * or more side by side where one would be drawn too large.  0: none, it flies; -1: this is not the Pokemon that
 * follows. */
int eidos_follow_feet(const void *mmdl, int (*at)[4], int max)
{
    int d, wide, mid, n = 1, each, i;

    if (mmdl == NULL || mmdl != g.mmdl) {
        return -1;
    }
    if (g.flies || !g.out) {
        return 0;
    }
    d = FLDMMDL_GetDirDisp(g.mmdl) & 3;
    /* fx32 */
    wide = g.size.top[d] == 0 ? RING * 4096 : UNITS((g.size.foot_left[d] + g.size.foot_right[d]) * 2048) + 2 * AROUND * 4096;
    mid = UNITS((g.size.foot_right[d] - g.size.foot_left[d]) * 1024);
    /* n of them that overlap by a quarter: 3n + 1 quarters of one */
    while (n < max && wide * 4 / (3 * n + 1) > RING * 4096 * 4 / 3) {
        n++;
    }
    each = wide * 4 / (3 * n + 1);
    for (i = 0; i < n; i++) {
        at[i][0] = g.off_x * 256 + mid + (2 * i - (n - 1)) * (each / 8 * 3);
        at[i][1] = 0;
        at[i][3] = each / RING;
        at[i][2] = g.off_z * 256 + (at[i][3] < 4096 ? (at[i][3] - 4096) * 8 : 0);       /* (a small one lies nearer) */
    }
    return n;
}

/* How a ring or a splash that starts now is moved, and its size. */
static int g_shift[4] = { 0, 0, 0, 4096 };
void eidos_follow_shift(const int *at)
{
    int i;

    for (i = 0; i < 4; i++) {
        g_shift[i] = at != NULL ? at[i] : i == 3 ? 4096 : 0;
    }
}
const int *eidos_follow_shifted(void) { return g_shift; }

/* Its place for its reflection, which the game moves the other way (stubs/ov/patch_ov021_fldeff_reflect.c); then back. */
void eidos_follow_reflected(struct Mmdl *mmdl, int on)
{
    if (mmdl != NULL && mmdl == g.mmdl && FLDMMDL_SetDrawOffsetOutside != NULL) {
        struct BwPortVecFx32 v;

        v.x = g.off_x * 256;
        v.y = 0;
        v.z = (on ? -g.off_z : g.off_z) * 256;
        FLDMMDL_SetDrawOffsetOutside(mmdl, &v);
    }
}

/* The game adds a splash by the cell one stands on: its own goes by where it is drawn.  0: do not add this one. */
int eidos_follow_splash_add(const void *mmdl)
{
    return mmdl == NULL || mmdl != g.mmdl ? -1 : g.adds;
}

/* 1: its splash stays, 0: it ends (as does a second one). */
int eidos_follow_splash_stays(const void *mmdl)
{
    if (mmdl == NULL || mmdl != g.mmdl) {
        return -1;
    }
    if (g.wet && g.splash_clock == g.clock) {
        return 0;
    }
    g.splash_clock = g.clock;
    g.splash = g.wet;
    return g.wet;
}

static void splash(void *fm, struct Mmdl *m)
{
    struct BwPortVecFx32 at;
    u32 attr = 0;

    g.clock++;
    g.wet = 0;
    if (FLDMMDL_MOVE_GetMapAttr == NULL || MAP_ATTR_GetTerrainId == NULL
        || FLDEFF_SPLASH_AddModel == NULL || FIELDMAP_GetEffect == NULL || !g.out || g.flies || g.last.on_rail) {
        return;
    }
    FLDMMDL_GetPos(m, &at);
    at.x += g.off_x * 256;
    at.z += g.off_z * 256;
    if (FLDMMDL_MOVE_GetMapAttr(m, &at, &attr) == 1) {
        /* (a large one is drawn over the next cell, where the sea is deep and nobody walks) */
        const int ground = sunk_ground(MAP_ATTR_GetTerrainId(attr), 0);

        g.wet = ground == SG_SHALLOW || ground == SG_DEEP;
    }
    if (g.wet && !g.splash) {
        g.adds = 1;
        g.splash = 1;
        g.splash_clock = g.clock;
        FLDEFF_SPLASH_AddModel(FIELDMAP_GetEffect(fm), m);
        g.adds = 0;
        note("splash", at.x >> 16, at.z >> 16);
    }
}

/* src/game/ov021/fldmmdl_draw.c's MmdlDrawWork, up to the counter its walk goes by (the same in both games) */
struct BwPortDrawWork {
    u16 entry;
    u8  state, counter;
};

/* Its marks on the ground, and its legs, which step as the marks come. */
static void prints(void *gd, struct MmdlSys *sys, struct Mmdl *m)
{
    struct BwPortVecFx32 at;
    BwPrintsStep s;
    u32 attr = 0;
    int phase, leg;

    if (!g.out || g.last.on_rail || FLDMMDL_MOVE_GetMapAttr == NULL || MAP_ATTR_GetTerrainId == NULL) {
        return;
    }
    FLDMMDL_GetPos(m, &at);
    memset(&s, 0, sizeof s);
    s.x = at.x + g.off_x * 256;
    s.y = at.y;
    s.z = at.z + g.off_z * 256;
    s.way_x = at.x;
    s.way_z = at.z;
    s.dir = FLDMMDL_GetDirDisp(m) & 3;
    s.next = g.nsteps > 0 ? g.steps[0].dir & 3 : -1;
    s.walks = FLDMMDL_CheckEndAcmd(m) != 1;
    s.ground = BW_PRINTS_NOWHERE;
    at.x = s.x;
    at.z = s.z;
    if (FLDMMDL_MOVE_GetMapAttr(m, &at, &attr) == 1) {
        const u32 terrain = MAP_ATTR_GetTerrainId(attr);
        const int season = GAME_DATA_GetSeason != NULL ? (int)GAME_DATA_GetSeason(gd) : 0;

        switch (sunk_ground(terrain, season)) {
        case SG_PUDDLE: case SG_MARSH: s.ground = BW_PRINTS_EARTH; s.kind = BW_MARKS_PUDDLE; break;
        case SG_SNOW: case SG_DEEP_SNOW: s.ground = BW_PRINTS_SNOW; s.kind = BW_MARKS_SNOW; break;
        case SG_SAND: s.ground = BW_PRINTS_EARTH; s.kind = BW_MARKS_SAND; break;
        case SG_QUICKSAND: s.ground = BW_PRINTS_SAND; s.kind = BW_MARKS_SAND; break;
        case SG_MUD: s.ground = BW_PRINTS_EARTH; s.kind = BW_MARKS_MUD; break;
        default: break;
        }
    }
    leg = bw_prints_frame(&g.marks, g.print, &s, &phase);
    if (leg >= 0 && FLDMMDL_GetDrawProcWork != NULL && BILLBOARD_ACT_SetEntryCursor != NULL && FLDMMDL_BLACT_GetBbActSys != NULL) {
        struct BwPortDrawWork *w = (struct BwPortDrawWork *)FLDMMDL_GetDrawProcWork(m);

        if (w != NULL && w->entry != 0xFFFFu) {
            w->counter = (u8)(leg * 10 + phase);
            BILLBOARD_ACT_SetEntryCursor(FLDMMDL_BLACT_GetBbActSys(FLDMMDL_SysGetBlActCont(sys)), w->entry, (u32)leg);
        }
    }
}

/* Unseen, until the player takes a step on their own. */
static void put_away(struct Mmdl *m)
{
    if (g.out) {
        note("away", g.last.x, g.last.z);
    }
    g.out = 0;
    g.under = 0;
    g.fade = 0;
    g.nsteps = 0;
    if (m != NULL) {
        FLDMMDL_SetStatusBit(m, STA_VANISH);
        FLDMMDL_SetMoveBit(m, MOV_NO_EFFECTS);
    }
}

/* It goes: it stands where it is and fades. */
static void leave(void)
{
    if (g.out) {
        note("leaves", g.at.x, g.at.z);
        g.out = 0;
        g.under = 0;
        g.nsteps = 0;
        g.fade = FADE;
    }
}

/* A frame of its going; 1 when it is gone. */
static int fade(struct MmdlSys *sys, struct Mmdl *m)
{
    if (g.fade > 0) {
        g.fade--;
        show(sys, m, g.fade * 31 / FADE);
        if (g.fade == 0) {
            put_away(m);
            show(sys, m, 31);
        }
    }
    return g.fade == 0;
}

static struct Mmdl *make(struct MmdlSys *sys, struct Mmdl *player, u32 zone)
{
    BwPortMmdlHeader h;
    struct Mmdl *m;

    if (FLDMMDL_SysGetFreeMmdl(sys) == NULL) {
        return NULL;
    }
    memset(&h, 0, sizeof h);
    h.obj_id = OBJ_ID;
    h.obj_code = (u16)g.code;
    h.event_id = EVENT_NONE;
    h.dir_header = FLDMMDL_GetDirDisp(player);
    if (g.last.on_rail) {
        h.move_code = MOVE_RAIL_STAY;
        h.pos_type = 1;
        h.pos.raw[0] = g.last.rail.rail;
        h.pos.raw[1] = g.last.rail.line;
        h.pos.raw[2] = (u16)g.last.rail.width;
    } else {
        h.move_code = MOVE_STAY;
        h.pos.grid.grid_x = (u16)g.last.x;
        h.pos.grid.grid_z = (u16)g.last.z;
        h.pos.grid.pos_y = g.pos.y;
    }
    m = FLDMMDL_AddMmdl(sys, (const struct MmdlHeader *)&h, (int)zone);
    if (m != NULL) {
        FLDMMDL_SetStatusBit(m, STA_NO_HIT | STA_ZONE_KEEP);
        FLDMMDL_OnMoveBitMovePause(m);
        put_away(m);
    }
    return m;
}

/* It comes out where the player stood: the player's step uncovers it. */
static void come_out(struct MmdlSys *sys, struct Mmdl *m, const Place *from, int dir)
{
    if (g.fade > 0) {
        put_away(m);
        show(sys, m, 31);
    }
    put(m, from, &g.pos, dir);
    FLDMMDL_ClearMoveBit(m, MOV_NO_EFFECTS);
    FLDMMDL_ClearStatusBit(m, STA_VANISH);
    FLDMMDL_SetMoveBit(m, MOV_START);
    g.at = *from;
    g.under = 0;
    g.nsteps = 0;
    g.out = 1;
    note("out", from->x, from->z);
}

/* Its next step: the oldest of the player's that the player has left. */
static void walk(struct Mmdl *m, struct Mmdl *player)
{
    Step s;
    Place now;
    int dir, cmd;

    if (g.nsteps < 2u || FLDMMDL_CheckEndAcmd(m) != 1) {
        return;
    }
    now = place_of(m);
    if (!same(&now, &g.at)) {
        note("lost", now.x, now.z);
        put_away(m);                /* (never seen: it is not where its steps led) */
        return;
    }
    s = g.steps[0];
    note("walks", s.to.x, s.to.z);
    memmove(g.steps, g.steps + 1, (g.nsteps - 1u) * sizeof g.steps[0]);
    g.nsteps--;
    if (s.ledge) {
        cmd = CMD_LEDGE;
    } else {
        cmd = command_of(player, &dir);
        if (cmd == CMD_RUN_B) {
            cmd = CMD_RUN;          /* (the player alone has a running picture) */
        } else if (cmd == CMD_RUN_B_UP) {
            cmd = CMD_RUN_UP;
        } else if (cmd < 0 || cmd == CMD_LEDGE) {
            cmd = CMD_WALK;
        }
        if (g.nsteps >= 2u) {       /* a ledge took it longer: it catches up */
            cmd = cmd == CMD_WALK || cmd == CMD_WALK_UP ? CMD_RUN : CMD_DASH;
        }
    }
    FLDMMDL_SetAcmd(m, (u16)FLDMMDL_ACMD_ConvertCodeByDir(s.dir, cmd));
    g.at = s.to;
}

/* The player is on its cell: it turns the player's way, and steps out when the
 * player stays. */
static void under(struct Mmdl *m, struct Mmdl *player)
{
    static const u8 opposite[4] = { 1, 0, 3, 2 };       /* up, down, left, right */
    int dir;

    if (FLDMMDL_CheckEndAcmd(m) != 1) {
        return;
    }
    if (g.under == 1) {
        FLDMMDL_SetAcmd(m, (u16)FLDMMDL_ACMD_ConvertCodeByDir(g.back.dir, CMD_STAND));
        g.under = 2;
    }
    g.idle = command_of(player, &dir) < 0 || FLDMMDL_CheckEndAcmd(player) == 1 ? g.idle + 1 : 0;
    if (g.idle > 2) {
        note("steps out", g.before.x, g.before.z);
        FLDMMDL_SetAcmd(m, (u16)FLDMMDL_ACMD_ConvertCodeByDir(opposite[g.back.dir & 3u], CMD_WALK));
        g.at = g.before;
        g.steps[0] = g.back;
        g.nsteps = 1;
        g.under = 0;
    }
}

/* What the player did since the last frame: a step (1), nothing (0), or a
 * move that is no step (-1). */
static int player_step(struct Mmdl *player, Place *from, Step *s)
{
    const Place now = place_of(player);
    int cmd, dir = 0;

    if (!g.have_last) {
        g.have_last = 1;
        g.last = now;
        return 0;
    }
    if (same(&now, &g.last)) {
        return 0;
    }
    *from = g.last;
    g.last = now;
    cmd = command_of(player, &dir);
    if (g.in_ledge) {
        g.in_ledge = 0;
        if (cmd == CMD_LEDGE && g.nsteps > 0) {
            g.steps[g.nsteps - 1u].to = now;    /* where the jump lands */
            return 0;
        }
    }
    if (cmd < 0 || now.on_rail != from->on_rail
        || (!now.on_rail && abs(now.x - from->x) + abs(now.z - from->z) != 1)) {
        return -1;
    }
    memset(s, 0, sizeof *s);
    s->dir = (u8)dir;
    s->ledge = cmd == CMD_LEDGE;
    s->to = now;
    g.in_ledge = s->ledge;
    return 1;
}

void bw_follow_frame(void)
{
    void *gs, *gd, *fm, *ev, *fp;
    struct MmdlSys *sys;
    struct Mmdl *player, *m;
    Place from;
    Step s;
    u32 zone;
    int did, opened;

    if (!bw_follow_on() || (gs = game_system()) == NULL) {
        return;
    }
    fm = GAMESYSTEM_GetFieldMap(gs);
    gd = GAMESYSTEM_GetGameData(gs);
    if (fm == NULL || (sys = pool_of(gd)) == NULL || (fp = FIELDMAP_GetFieldPlayer(fm)) == NULL
        || (player = FLDMMDL_SysSearchObjId(sys, OBJ_ID_PLAYER)) == NULL) {
        g.field = 0;
        return;
    }
    ev = GAMESYSTEM_GetEvent(gs);
    zone = FIELDMAP_GetZoneId(fm);
    m = FLDMMDL_SysSearchObjId(sys, OBJ_ID);
    opened = !g.field;
    if (opened || (ev == NULL && (g.event || g.tick++ % 16u == 0))) {
        u32 species = 0, form = 0;
        const u32 code = wanted(gd, &species, &form);

        if (code != g.code || species != g.species || form != g.form) {
            g.flies = code != 0 && bw_follow_flies(species, code);
            g.species = species;
            g.form = form;
            bw_prints_changed();
            if (code != 0) {
                bw_prints_of(species, form, code, &g.marks, g.print);
                note("marks", g.marks.style, g.marks.feet);
            }
            note("picture", (int)code, FIELD_PLAYER_GetFormCode(fp));
        }
        g.code = code;
    }
    g.field = 1;
    g.event = ev != NULL;
    if (m == NULL || opened || m != g.mmdl) {
        g.splash = 0;               /* (it went with the field or the person) */
    }
    g.mmdl = m;
    if (m == NULL) {                /* (the map changed: the game empties its people) */
        g.out = 0;
        g.fade = 0;
        g.nsteps = 0;
    }
    did = player_step(player, &from, &s);
    if (did != 0) {
        note(did > 0 ? "step" : "moved", g.last.x, g.last.z);
    }
    if (g.code == 0 || FIELD_PLAYER_GetFormCode(fp) != 0 || link_room(zone)) {
        leave();
        if (m != NULL && (g.code == 0 || fade(sys, m))) {
            put_away(m);
            FLDMMDL_DeleteMmdl(m);
        }
        FLDMMDL_GetPos(player, &g.pos);
        return;
    }
    if (m != NULL && (FLDMMDL_CheckStatusBit(m, STA_RAIL) != 0) != g.last.on_rail) {
        put_away(m);
        FLDMMDL_DeleteMmdl(m);
        m = NULL;
    }
    if (m == NULL) {
        m = make(sys, player, zone);
        note("made", m != NULL, (int)zone);
    } else if (FLDMMDL_GetObjCode(m) != g.code) {
        FLDMMDL_ChangeObjCode(m, g.code);
    }
    if (m != g.mmdl) {
        g.splash = 0;
        g.mmdl = m;
    }
    if (m == NULL) {
        FLDMMDL_GetPos(player, &g.pos);
        return;
    }
    if (did < 0 || (did > 0 && script_runs(ev))) {
        leave();
    } else if (did > 0) {
        if (!g.out && ev == NULL && FLDMMDL_CheckDrawInitComp(m) == 1) {
            come_out(sys, m, &from, s.dir);
        }
        if (g.out) {
            if (same(&s.to, &g.at) && !s.ledge) {
                g.under = 1;
                g.idle = 0;
                g.back = s;
                g.before = from;
                g.nsteps = 0;
                note("under", g.at.x, g.at.z);
            } else if (g.nsteps == STEPS) {
                put_away(m);
            } else {
                g.under = 0;
                g.steps[g.nsteps++] = s;
            }
        }
    }
    if (g.out && g.under != 0) {
        under(m, player);
    } else if (g.out) {
        walk(m, player);
    } else {
        (void)fade(sys, m);
    }
    gap(m, player);
    splash(fm, m);
    prints(gd, sys, m);
    FLDMMDL_GetPos(player, &g.pos);
}

void bw_follow_save(struct SaveControl *save)
{
    void *gs = bw_follow_on() ? game_system() : NULL;
    struct MmdlSys *sys = gs != NULL ? pool_of(GAMESYSTEM_GetGameData(gs)) : NULL;
    struct Mmdl *m = sys != NULL ? FLDMMDL_SysSearchObjId(sys, OBJ_ID) : NULL;

    if (m == NULL || save == NULL || SAVE_CONTROL_GetBlock == NULL || FLDMMDL_StoreSaveTable == NULL) {
        return;
    }
    /* the game has just written its people; it writes them again without this one */
    FLDMMDL_SetMoveBit(m, MOV_NO_EFFECTS);
    FLDMMDL_StoreSaveTable(sys, (u8 *)SAVE_CONTROL_GetBlock(save, BLOCK_PEOPLE));
    if (g.out) {
        FLDMMDL_ClearMoveBit(m, MOV_NO_EFFECTS);
    }
}

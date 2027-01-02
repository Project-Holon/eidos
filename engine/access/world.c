/*
 * engine/access/world.c -- the world for the navigation (nav.h): the player and
 * where a step leads.  What is there to go to: world_things.c.
 *
 * A step follows the game's own walking code, function by function
 * (src/game/ov021/field_player_grid.c, ov010/fldmmdl_move.c and
 * ov021/field_event_check.c are named beside each rule), on the ground
 * world_map.c gives for the whole map.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "world_int.h"

#define WEAK __attribute__((weak))

extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern u32   ov021_FIELDMAP_GetMoveKind(void *fieldMap) WEAK;
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) WEAK;
extern void *ov021_FIELDMAP_GetFieldPlayer(void *fieldMap) WEAK;
extern u32   ov021_FIELD_PLAYER_GetFormCode(void *player) WEAK;
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) WEAK;
extern int   ov010_FLDMMDL_CheckPossibleAcmd(void *mmdl) WEAK;
extern u32   ov010_FLDMMDL_GetEventWorkObjCode(void *eventWork, u32 objCode) WEAK;
extern u32   ov010_FLDMMDL_CheckEventFlagBit(void *eventWork, int flag) WEAK;
extern int   ov010_FLDMMDL_CheckMovedPosAtMapPos(void *sys, const void *pos) WEAK;
extern void *GAMESYSTEM_GetEvent(const void *gameSystem) WEAK;
extern u32   WIPE_SYS_EndCheck(void) WEAK;
extern int   ov051_FIELD_GIMMICK_D06_GetStoneCount(int zoneId) WEAK;
extern const s32 *ov051_FIELD_GIMMICK_D06_GetStonePositions(int zoneId) WEAK;
extern u32   bw_input_frame_number(void);

const int wt_dx[4] = { 0, 0, -1, 1 };     /* FLDMMDL_MOVE_GetDirAddGridX, ..Z */
const int wt_dz[4] = { -1, 1, 0, 0 };

/* ---- who stands where ------------------------------------------------ */

typedef struct Body {
    const u8 *m;                    /* the game's Mmdl */
    s16 x0, x1, z0, z1, y;          /* where it is (FLDMMDL_MOVE_GetGridRect) */
    s16 ox0, ox1, oz0, oz1, oy;     /* and where it comes from                */
} Body;
static Body g_body[80];
int wt_nbody;
const u8 *wt_me;
u32 wt_change = 1, wt_frame = ~0u;
static u32 g_sum, g_machines;
static int g_ok;

const u8 *wt_mmdl_buffer(int *count)
{
    void *sys = wm_field() != NULL && ov021_FIELDMAP_GetMmdlSys != NULL ? ov021_FIELDMAP_GetMmdlSys(wm_field()) : NULL;

    *count = sys != NULL ? (int)rd16(sys, MS_MAX) : 0;
    return sys != NULL ? rdp(sys, MS_BUF) : NULL;
}

/* Once a frame: the map, the player's figure, everybody else's place. */
int wt_refresh(void)
{
    const u32 frame = bw_input_frame_number();
    const u8 *buf;
    u32 sum = 0;
    int n, i;

    if (frame == wt_frame) {
        return g_ok;
    }
    wt_frame = frame;
    g_ok = 0;
    wt_me = NULL;
    wt_nbody = 0;
    if (!wm_refresh() || ov010_FLDMMDL_SysSearchPlayer == NULL || ov021_FIELDMAP_GetZoneId == NULL
        || (buf = wt_mmdl_buffer(&n)) == NULL
        || (wt_me = ov010_FLDMMDL_SysSearchPlayer(ov021_FIELDMAP_GetMmdlSys(wm_field()))) == NULL) {
        return 0;
    }
    /* In a scene the player's own figure can be hidden and a double act for it
     * (a wagon of the Battle Subway): the double is where the player is seen. */
    for (i = 0; (rd32(wt_me, MM_STATUS) & ST_VANISH) != 0u && i < n; i++) {
        const u8 *m = buf + (u32)i * MM_SIZE;

        if ((rd32(m, MM_STATUS) & (ST_USE | ST_VANISH)) == ST_USE && rd16(m, MM_CODE) == rd16(wt_me, MM_CODE) && !wo_is_avatar(rd16(m, MM_OBJID))) {
            wt_me = m;
        }
    }
    for (i = 0; i < n; i++) {
        const u8 *m = buf + (u32)i * MM_SIZE;
        const u32 st = rd32(m, MM_STATUS);
        Body *b = &g_body[wt_nbody];
        int w, d;

        if ((st & ST_USE) == 0u || m == wt_me) {
            continue;
        }
        sum = sum * 31u + (st & (ST_VANISH | ST_NO_HIT)) + rd32(m, MM_NOWX) * 7u + rd16(m, MM_NOWX + 4u) + rd16(m, MM_OBJID) * 13u
            + ((st & ST_RAIL) != 0u ? (rd32(m, MM_POS) >> 15) * 3u + (rd32(m, MM_POS + 8u) >> 15) : 0u);
        if ((st & ST_NO_HIT) != 0u || wt_nbody >= (int)(sizeof g_body / sizeof g_body[0])) {
            continue;               /* FLDMMDL_MOVE_HitCheckObjectRect's first test */
        }
        w = (int)rd8(m, MM_WIDE) > 1 ? (int)rd8(m, MM_WIDE) : 1;
        d = (int)rd8(m, MM_DEEP) > 1 ? (int)rd8(m, MM_DEEP) : 1;
        b->m = m;
        b->x0 = (s16)rds16(m, MM_NOWX);
        b->y = (s16)rds16(m, MM_NOWX + 2u);
        b->z1 = (s16)rds16(m, MM_NOWX + 4u);
        b->x1 = (s16)(b->x0 + w - 1);
        b->z0 = (s16)(b->z1 - d + 1);
        b->ox0 = (s16)rds16(m, MM_OLDX);
        b->oy = (s16)rds16(m, MM_OLDX + 2u);
        b->oz1 = (s16)rds16(m, MM_OLDX + 4u);
        b->ox1 = (s16)(b->ox0 + w - 1);
        b->oz0 = (s16)(b->oz1 - d + 1);
        wt_nbody++;
    }
    {
        const WzZone *z = wz_get(ov021_FIELDMAP_GetZoneId(wm_field()));

        for (i = 0; z != NULL && i < z->ncon * WZ_CON; i += WZ_CON) {
            sum = sum * 31u + rd32(z->con + i, 0);
        }
        for (i = 0; z != NULL && i < z->nbg * WZ_BG; i += WZ_BG) {
            sum = sum * 31u + rd32(z->bg + i, 0) + rd32(z->bg + i, 8) * 3u + rd32(z->bg + i, 12);
        }
    }
    sum = sum * 31u + wm_change();
    sum = sum * 31u + wo_sum();
    sum = sum * 31u + wd_sum();
    sum = sum * 31u + st_sum((int)ov021_FIELDMAP_GetZoneId(wm_field()));
    g_machines = wg_sum((int)ov021_FIELDMAP_GetZoneId(wm_field()), (s16)rds16((const void *)(uintptr_t)wt_me, MM_NOWX + 4u));
    sum = sum * 31u + g_machines;
    if (sum != g_sum) {
        g_sum = sum;
        wt_change++;
    }
    g_ok = 1;
    return 1;
}

u32 acc_world_change(void)
{
    wt_refresh();
    return wt_change;
}

u32 acc_world_machines(void)
{
    wt_refresh();
    return g_machines;
}

s16 wt_height(s32 fx)
{
    return (s16)((fx + 0x800) >> 12);
}

/* On a line there is no tile's middle to compare with, and the command that
 * makes a step also runs on the spot against a wall: moving is both, the
 * command and another place than three frames ago or later. */
static int moves_on_line(s32 x, s32 y, s32 z)
{
    static s32 at[3];
    static u32 since;

    if (at[0] != x || at[1] != y || at[2] != z) {
        at[0] = x;
        at[1] = y;
        at[2] = z;
        since = wt_frame;
    }
    return wt_frame - since < 4u && ov010_FLDMMDL_CheckPossibleAcmd != NULL && ov010_FLDMMDL_CheckPossibleAcmd((void *)(uintptr_t)wt_me) == 0;
}

int acc_world_player(AccPlayer *out)
{
    void *gs, *player;
    WmHit hit;
    s32 px, py, pz;
    u32 form;
    int curved = 0;

    memset(out, 0, sizeof *out);
    if (!wt_refresh()) {
        return 0;
    }
    gs = ui_game_system();
    player = ov021_FIELDMAP_GetFieldPlayer != NULL ? ov021_FIELDMAP_GetFieldPlayer(wm_field()) : NULL;
    px = rds32(wt_me, MM_POS);
    py = rds32(wt_me, MM_POS + 4u);
    pz = rds32(wt_me, MM_POS + 8u);
    out->grid = ov021_FIELDMAP_GetMoveKind == NULL || ov021_FIELDMAP_GetMoveKind(wm_field()) == 0u;
    out->at.map = wm_map_id();
    out->at.x = (s16)rds16(wt_me, MM_NOWX);
    out->at.z = (s16)rds16(wt_me, MM_NOWX + 4u);
    out->at.h = wt_height(out->grid && wm_near(out->at.x, out->at.z, py, &hit) ? hit.height : py);
    if (!out->grid && wr_figure(wt_me, &out->at)) {
        out->grid = 1;                  /* lines instead of a grid, and steps all the same */
        curved = 1;
    } else if (!out->grid) {
        out->at.x = (s16)(px >> 16);    /* the place is all there is */
        out->at.z = (s16)(pz >> 16);
    }
    out->dir = (int)rd16(wt_me, MM_DIR) & 3;
    out->zone = (int)ov021_FIELDMAP_GetZoneId(wm_field());
    /* (a scene that carries the player can let them down a hair beside the middle; no step's first frame is that short) */
    out->moving = out->grid && !curved ? abs(px - (out->at.x * 0x10000 + 0x8000)) >= 0x800 || abs(pz - (out->at.z * 0x10000 + 0x8000)) >= 0x800
                            : moves_on_line(px, py, pz);
    form = player != NULL && ov021_FIELD_PLAYER_GetFormCode != NULL ? ov021_FIELD_PLAYER_GetFormCode(player) : 0u;
    out->how = form == 1u ? ACC_ON_BIKE : form == 2u || form == 3u ? ACC_ON_WATER : ACC_ON_FOOT;
    if (out->how == ACC_ON_WATER && out->grid && !curved && !out->moving && wm_near(out->at.x, out->at.z, py, &hit) && (hit.attr & WM_WATER) == 0u) {
        out->how = ACC_ON_FOOT;         /* put ashore by a scene: what is underfoot counts */
    }
    out->free = GAMESYSTEM_GetEvent != NULL && GAMESYSTEM_GetEvent(gs) == NULL && ui_game_proc() != NULL
                && (WIPE_SYS_EndCheck == NULL || WIPE_SYS_EndCheck() != 0u);
    return 1;
}

/* ---- a step ----------------------------------------------------------- */

static int is_grass(u32 t)
{
    return (t >= T_GRASS_A && t <= T_TALL_D) || t == T_GRASS_C || t == T_DARK_C;
}

static int is_dark(u32 t)       /* MAP_ATTR_IsAnyDoubleGrass */
{
    return t == T_DARK_A || t == T_DARK_B || t == T_DARK_C || t == T_TALL_D;
}

static int ledge_dir(u32 t)     /* GetWalkResultOnFoot */
{
    return t == T_LEDGE_N ? ACC_UP : t == T_LEDGE_S ? ACC_DOWN : t == T_LEDGE_W ? ACC_LEFT : t == T_LEDGE_E ? ACC_RIGHT : -1;
}

static int spin_dir(u32 t)      /* sFieldTileMoveSpinTable */
{
    return t == 0x78u ? ACC_UP : t == 0x79u ? ACC_DOWN : t == 0x77u ? ACC_LEFT : t == 0x76u ? ACC_RIGHT : -1;
}

static int slide_dir(u32 t)     /* sFieldTileMoveSlideTable: currents */
{
    return t == 0x96u ? ACC_UP : t == 0x97u ? ACC_DOWN : t == 0x95u ? ACC_LEFT : t == 0x94u ? ACC_RIGHT : -1;
}

/* Is there a wall on the side `dir` of a tile of this terrain?  Terrains
 * 0x51..0x58 are floors with a wall along one or two edges: 53 55 56 the
 * upper one, 54 57 58 the lower, 52 56 58 the left, 51 55 57 the right
 * (MAP_ATTR_IsSlopeYA .. IsSlopeXA, through the two tables of
 * FLDMMDL_MOVE_HitCheckAttr). */
static int edge_wall(u32 t, int dir)
{
    switch (dir) {
    case ACC_UP: return t == 0x53u || t == 0x55u || t == 0x56u;
    case ACC_DOWN: return t == 0x54u || t == 0x57u || t == 0x58u;
    case ACC_LEFT: return t == 0x52u || t == 0x56u || t == 0x58u;
    default: return t == 0x51u || t == 0x55u || t == 0x57u;
    }
}

u32 wm_terrain_bits(u32 attr)
{
    const u32 t = WM_TERRAIN(attr);
    u32 bits = 0;

    if (!wm_present(attr)) {
        return 0;
    }
    /* who can meet a Pokemon where: FIELD_ENCOUNT_GetEncountType */
    if ((attr & WM_WATER) != 0u) {
        bits |= ACC_T_WATER;
    } else if ((attr & WM_ENCOUNTER) != 0u) {
        bits |= is_grass(t) ? ACC_T_GRASS : ACC_T_CAVE;
        if (is_dark(t)) {
            bits |= ACC_T_DARK;
        }
    }
    if (ledge_dir(t) >= 0) {
        bits |= ACC_T_LEDGE;
    }
    if (t == T_ICE || t == T_ICE_B) {
        bits |= ACC_T_ICE;
    }
    if (t == T_DEEP || t == T_DEEP_B || t == T_MUD || t == T_SNOW) {
        bits |= ACC_T_SAND;
    }
    return bits;
}

static u32 zone_event_hidden(const u8 *header, void *work)
{
    const u32 flag = rd16(header, MH_FLAG);

    /* FLDMMDL_AddMmdlHeaderList: a set flag keeps a person out */
    return flag != 0u && work != NULL && ov010_FLDMMDL_CheckEventFlagBit != NULL ? ov010_FLDMMDL_CheckEventFlagBit(work, (int)flag) : 0u;
}

/* A person of a zone that is not here yet: where its zone's file puts it. */
static int far_person(int x, int z)
{
    const int zone = wm_zone_at(x, z);
    const WzZone *zz;
    void *work;
    int i;

    if (zone < 0 || zone == (int)ov021_FIELDMAP_GetZoneId(wm_field()) || wm_loaded(x, z) || (zz = wz_get(zone)) == NULL) {
        return 0;
    }
    work = wz_event_work();
    for (i = 0; i < zz->nnpc; i++) {
        const u8 *h = zz->npc + i * WZ_NPC;

        if (rd32(h, MH_POSTYPE) == 0u && (int)rd16(h, MH_X) == x && (int)rd16(h, MH_Z) == z && !zone_event_hidden(h, work)) {
            return 1;
        }
    }
    return 0;
}

/* FLDMMDL_MOVE_HitCheckOtherObjects; `gy` is the floor in whole tiles. */
static const Body *body_at(int x, int z, int gy)
{
    int i;

    for (i = 0; i < wt_nbody; i++) {
        const Body *b = &g_body[i];

        if ((x >= b->x0 && x <= b->x1 && z >= b->z0 && z <= b->z1 && gy == b->y)
            || (x >= b->ox0 && x <= b->ox1 && z >= b->oz0 && z <= b->oz1 && gy == b->oy)) {
            return b;
        }
    }
    return NULL;
}


/*
 * For the search over other floors (world_ways.c), on the map of `zone` as
 * wm_offline has it: who stands there.  On the player's own map (`home`) the
 * people of now, elsewhere nobody; and Chargestone Cave's stones, which are
 * back at their first places whenever one comes in.  zone < 0: all as it was.
 */
void acc_world_bodies(int zone, int home)
{
    static Body kept[sizeof g_body / sizeof g_body[0]];
    static int nkept = -1;
    static u8 figure[MM_SIZE];
    const s32 *at;
    int i, n;

    if (nkept < 0 && zone >= 0) {
        memcpy(kept, g_body, sizeof kept);
        nkept = wt_nbody;
    }
    if (zone < 0) {
        if (nkept >= 0) {
            memcpy(g_body, kept, sizeof kept);
            wt_nbody = nkept;
        }
        nkept = -1;
        return;
    }
    wt_nbody = 0;
    for (i = 0; home && i < nkept; i++) {
        if (!wt_is_stone(kept[i].m)) {
            g_body[wt_nbody++] = kept[i];
        }
    }
    if (zone < 0xC3 || zone > 0xC5 || !bw_overlay_is_loaded(OVERLAY_STONES) || ov051_FIELD_GIMMICK_D06_GetStoneCount == NULL
        || ov051_FIELD_GIMMICK_D06_GetStonePositions == NULL) {
        return;
    }
    n = ov051_FIELD_GIMMICK_D06_GetStoneCount(zone);
    at = ov051_FIELD_GIMMICK_D06_GetStonePositions(zone);           /* x, height, z */
    memset(figure, 0, sizeof figure);
    figure[MM_OBJID] = STONE_ID;
    for (i = 0; at != NULL && i < n && wt_nbody < (int)(sizeof g_body / sizeof g_body[0]); i++, at += 3) {
        Body *b = &g_body[wt_nbody];
        WmHit h;

        if (!wm_near(at[0], at[2], at[1] * 0x10000, &h)) {
            continue;
        }
        b->m = figure;
        b->x0 = b->x1 = b->ox0 = b->ox1 = (s16)at[0];
        b->z0 = b->z1 = b->oz0 = b->oz1 = (s16)at[2];
        b->y = b->oy = (s16)((h.height >> 4) / 0x1000);
        wt_nbody++;
    }
}

static int thing_of(u32 key)
{
    int i;

    for (i = 0; i < wt_nthing; i++) {
        if (wt_thing[i].key == key) {
            return i;
        }
    }
    return -1;
}

u32 wt_figure_key(const u8 *m)
{
    int n;
    const u8 *buf = wt_mmdl_buffer(&n);

    /* the stones of a cave have one number: their places in the game's list tell them apart */
    return KEY(KEY_PERSON, rd16(m, MM_ZONE), wt_is_stone(m) && buf != NULL ? 0xFD00u + (u32)(m - buf) / MM_SIZE : rd16(m, MM_OBJID));
}

static int person_thing(const u8 *m)
{
    const int i = thing_of(wt_figure_key(m));
    static u32 told;

    if (i < 0 && told != wt_figure_key(m)) {
        told = wt_figure_key(m);
        nav_trace("a figure that is not in the list: code %u (looks like %u), number %u, status %x, at %d %d, zone %u, event %u", (unsigned)rd16(m, MM_CODE),
                  ov010_FLDMMDL_GetEventWorkObjCode != NULL && wz_event_work() != NULL ? (unsigned)ov010_FLDMMDL_GetEventWorkObjCode(wz_event_work(), rd16(m, MM_CODE)) : 0u,
                  (unsigned)rd16(m, MM_OBJID), (unsigned)rd32(m, MM_STATUS), rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u), (unsigned)rd16(m, MM_ZONE),
                  (unsigned)rd16(m, MM_EVENT));
    }
    return i;
}

/* A curtain or a wall of a Gym is a figure nobody sees, with a model over it. */
static int machine_at(int x, int z, int h)
{
    int i;

    for (i = 0; i < wt_nthing; i++) {
        const AccThing *t = &wt_thing[i];

        if (t->machine != 0 && !t->step_on && x >= t->at.x && x < t->at.x + t->w && z >= t->at.z && z < t->at.z + t->d
            && abs(t->at.h - h) < 24) {
            return i;
        }
    }
    return -1;
}

/* What stops a step into (x, z) from a floor at y with terrain `now`:
 * FLDMMDL_MOVE_HitCheckMove. */
#define HIT_GROUND 2u
#define HIT_BODY   4u
#define HIT_HEIGHT 8u
#define HIT_EDGE   16u
typedef struct Way { u32 hit, attr; s32 y; const Body *body; } Way;

static void way(int x, int z, s32 y, u32 now, int dir, Way *out)
{
    WmHit h;

    out->hit = 0;
    out->body = NULL;
    out->attr = WM_NO_ATTR;
    out->y = y;
    if (wm_outside(x, z)) {
        out->hit = HIT_EDGE | HIT_GROUND | HIT_HEIGHT;
        return;
    }
    if (!wm_near(x, z, y, &h)) {
        out->hit = HIT_GROUND | HIT_HEIGHT;
        return;
    }
    out->attr = h.attr;
    out->y = h.height;
    /* FLDMMDL_MOVE_HitCheckAttr */
    if (wm_blocked(h.attr) || edge_wall(WM_TERRAIN(now), dir) || edge_wall(WM_TERRAIN(h.attr), dir ^ 1)) {
        out->hit |= HIT_GROUND;
        /* a hole is floor once a boulder fills it (FIELD_PLAYER_GRID_GetStepHitFlags) */
        if (WM_TERRAIN(h.attr) == T_HOLE && ov010_FLDMMDL_CheckMovedPosAtMapPos != NULL) {
            s32 pos[3];

            pos[0] = x * 0x10000 + 0x8000;
            pos[1] = y;
            pos[2] = z * 0x10000 + 0x8000;
            if (ov010_FLDMMDL_CheckMovedPosAtMapPos(ov021_FIELDMAP_GetMmdlSys(wm_field()), pos) == 1) {
                out->hit &= ~HIT_GROUND;
            }
        }
    }
    if (h.height - y >= HEIGHT_MAX || y - h.height >= HEIGHT_MAX) {
        out->hit |= HIT_HEIGHT;
    }
    out->body = body_at(x, z, (h.height >> 4) / 0x1000);
    if (out->body != NULL || far_person(x, z)) {
        out->hit |= HIT_BODY;
    }
}

static int go_on(int *x, int *z, s32 *y, u32 *attr, int dir, int tiles)
{
    WmHit h;

    while (tiles-- > 0) {
        if (!wm_near(*x + wt_dx[dir], *z + wt_dz[dir], *y, &h)) {
            return 0;
        }
        *x += wt_dx[dir];
        *z += wt_dz[dir];
        *y = h.height;
        *attr = h.attr;
    }
    return 1;
}

/* Where the ground carries a player who has stepped onto (x, z) toward `dir`:
 * the tiles gone over, 0 where it leaves the player alone. */
static int slide(int *x, int *z, s32 *y, u32 *attr, int dir, int how)
{
    int n = 0, spin;
    Way w;

    if (how == ACC_ON_WATER) {
        /* Currents: each tile gives the way, and nothing is asked about what
         * is ahead; a rock's edge is jumped, three tiles (acmd 0x75..0x78),
         * FIELD_TILE_MOVE_SlideTaskMain.  Only a current starts it. */
        if (slide_dir(WM_TERRAIN(*attr)) < 0) {
            return 0;
        }
        while (n < SLIDE_MAX) {
            const u32 t = WM_TERRAIN(*attr);
            const int jump = ledge_dir(t), d = jump >= 0 ? jump : slide_dir(t);

            if (d < 0 || !go_on(x, z, y, attr, d, jump >= 0 ? 3 : 1)) {
                break;
            }
            n += jump >= 0 ? 3 : 1;
        }
        return n;
    }
    spin = spin_dir(WM_TERRAIN(*attr));
    while (n < SLIDE_MAX) {
        const u32 t = WM_TERRAIN(*attr);

        if (spin >= 0) {
            /* a spinner turns the player on, over any floor, until something
             * stops it (FIELD_TILE_MOVE_SpinTaskMain) */
            spin = spin_dir(t) >= 0 ? spin_dir(t) : spin;
            dir = spin;
        } else if (t != T_ICE && t != T_ICE_B) {
            break;                  /* FIELD_PLAYER_GRID_StartForcedMove */
        }
        way(*x + wt_dx[dir], *z + wt_dz[dir], *y, *attr, dir, &w);
        if (w.hit != 0u) {
            break;
        }
        *x += wt_dx[dir];
        *z += wt_dz[dir];
        *y = w.y;
        *attr = w.attr;
        n++;
        if (wg_ramp((int)ov021_FIELDMAP_GetZoneId(wm_field()), *x, *z, dir)) {
            break;                  /* the foot of a ramp: the next step is on it */
        }
    }
    return n;
}

static void warp(AccStep *out, const WzExit *e)
{
    int i;

    out->kind = ACC_STEP_WARP;
    out->cost = 1;
    out->thing = thing_of(KEY(KEY_EXIT, e->zone, e->index));
    for (i = 0; out->thing < 0 && i < wt_nthing; i++) {
        const AccThing *t = &wt_thing[i];    /* the other half of a wide door */

        if ((t->key & 0xF0000000u) == KEY_EXIT && t->to_zone == e->to_zone && e->x >= t->at.x && e->x < t->at.x + t->w
            && e->z >= t->at.z && e->z < t->at.z + t->d && e->rail == ((t->at.map & ACC_MAP_CURVED) != 0)) {
            out->thing = i;
        }
    }
    for (i = 0; out->thing < 0 && e->rail && i < wt_nthing; i++) {
        if ((wt_thing[i].key & 0xF0000000u) == KEY_EXIT && wt_thing[i].to_zone == e->to_zone) {
            out->thing = i;             /* one mouth over two lines */
        }
    }
}

/* The exit of the player's zone a place on a line is in
 * (EVENTDATA_SYSTEM_SearchConnectIdByRailLocation). */
static int curved_exit(const AccTile *t, WzExit *e)
{
    const WzZone *z = wz_get(wm_off_zone() >= 0 ? wm_off_zone() : (int)ov021_FIELDMAP_GetZoneId(wm_field()));
    int i;

    for (i = 0; wz_index(z, i) >= 0; i++) {
        if (wz_exit(z, wz_index(z, i), e) && e->rail && e->line == t->h && t->x >= e->x && t->x < e->x + e->w && t->z >= e->z && t->z < e->z + e->d) {
            return 1;
        }
    }
    return 0;
}

/* Who stands there: FLDMMDL_RAIL_SearchMmdlByLocation, near enough. */
static const u8 *curved_body(const AccTile *t)
{
    static struct { const u8 *m; s32 pos[3]; } who[64];
    static int n;
    static u32 at_frame = ~0u;
    s32 pos[3];
    int i, count;

    if (at_frame != wt_frame) {
        const u8 *buf = wt_mmdl_buffer(&count);

        at_frame = wt_frame;
        n = 0;
        for (i = 0; buf != NULL && i < count && n < 64; i++) {
            const u8 *m = buf + (u32)i * MM_SIZE;
            AccTile at;

            if (m != wt_me && (rd32(m, MM_STATUS) & (ST_USE | ST_RAIL)) == (ST_USE | ST_RAIL) && (rd32(m, MM_STATUS) & ST_NO_HIT) == 0u
                && wr_figure(m, &at) && wr_pos(&at, who[n].pos)) {
                who[n++].m = m;
            }
        }
    }
    if (n == 0 || wm_off_zone() >= 0 || !wr_pos(t, pos)) {
        return NULL;
    }
    for (i = 0; i < n; i++) {
        if (abs(who[i].pos[0] - pos[0]) < 0x4000 && abs(who[i].pos[1] - pos[1]) < 0x4000 && abs(who[i].pos[2] - pos[2]) < 0x4000) {
            return who[i].m;
        }
    }
    return NULL;
}

/* A step on a line: FIELD_PLAYER_NOGRID_CheckWalkStep, and the exits of
 * FIELD_EVENT_CHECK_CheckRailConnect and .._CheckRailConnectFront. */
static int off_the_line(const AccTile *from, int dir, AccStep *out);
static void curved_step(const AccTile *from, int dir, AccStep *out)
{
    AccTile to = *from;
    WzExit e;
    u32 attr, hit = wr_step(from, dir, &to, &attr);
    const u8 *m;

    out->to = to;
    if (hit != 0u) {
        if (ledge_dir(WM_TERRAIN(attr)) == dir && attr != WM_NO_ATTR) {
            AccTile land;

            if ((wr_step(&to, dir, &land, &attr) & 1u) == 0u) {
                out->kind = ACC_STEP_LEDGE;
                out->to = land;
                out->cost = 2;
            }
            return;
        }
        if ((curved_exit(from, &e) && e.type == 1 && e.dir == dir) || (curved_exit(&to, &e) && e.dir == dir)) {
            warp(out, &e);
        } else if (dir == ACC_DOWN && wr_slide_down(from, &to)) {
            out->kind = ACC_STEP_SLIDE;
            out->to = to;
            out->cost = 3;
            out->terrain = ACC_T_LEDGE;
        } else if (wm_blocked(attr)) {
            (void)off_the_line(from, dir, out);
        }
        return;
    }
    m = curved_body(&to);
    if (m != NULL) {
        out->kind = ACC_STEP_BLOCKED;
        out->thing = person_thing(m);
        return;
    }
    if (curved_exit(&to, &e) && (e.type == 0 || e.type == 5 || e.type == 6)) {
        warp(out, &e);
        return;
    }
    out->kind = ACC_STEP_OK;
    out->cost = 1;
}

/*
 * Village Bridge is square ground at both ends and lines between.  Where they
 * meet, a tile and the end of a line lie on each other, both of terrain A3: a
 * push toward what is a wall for the one goes on on the other
 * (FIELDMAP_CTRL_HYBRID_UpdateGrid, .._UpdateNogrid).
 */
static int off_the_line(const AccTile *from, int dir, AccStep *out)
{
    AccTile to;
    s32 pos[3];
    WmHit h;
    const Body *b;

    if (WM_TERRAIN(wr_attr(from)) != T_SEAM || !wr_pos(from, pos)) {
        return 0;
    }
    to.map = wm_map_id();
    to.x = (s16)((pos[0] >> 16) + wt_dx[dir]);
    to.z = (s16)((pos[2] >> 16) + wt_dz[dir]);
    if (wm_outside(to.x, to.z) || !wm_near(to.x, to.z, pos[1], &h) || wm_blocked(h.attr) || h.height - pos[1] >= HEIGHT_MAX
        || pos[1] - h.height >= HEIGHT_MAX) {
        return 0;
    }
    to.h = wt_height(h.height);
    out->to = to;
    out->terrain = wm_terrain_bits(h.attr);
    out->cost = 1;
    b = body_at(to.x, to.z, (h.height >> 4) / 0x1000);
    out->kind = b != NULL ? ACC_STEP_BLOCKED : ACC_STEP_OK;
    out->thing = b != NULL ? person_thing(b->m) : -1;
    if (b == NULL && (out->terrain & ACC_T_ICE) != 0u) {
        int x = to.x, z = to.z;         /* off a ramp and on over the ice */
        s32 y = h.height;
        const int n = slide(&x, &z, &y, &h.attr, dir, ACC_ON_FOOT);

        if (n > 0) {
            out->kind = ACC_STEP_SLIDE;
            out->to.x = (s16)x;
            out->to.z = (s16)z;
            out->to.h = wt_height(y);
            out->terrain = wm_terrain_bits(h.attr);
            out->cost = 1 + n;
        }
    }
    return 1;
}

static int onto_the_line(const AccTile *from, s32 y, int dir, AccStep *out)
{
    AccTile on;
    s32 pos[3];

    pos[0] = from->x * 0x10000 + 0x8000;
    pos[1] = y;
    pos[2] = from->z * 0x10000 + 0x8000;
    if (!wr_at(pos, &on)) {
        return 0;
    }
    curved_step(&on, dir, out);
    if (out->kind == ACC_STEP_NO) {
        out->to = *from;
        return 0;
    }
    return 1;
}

void acc_world_offset(const AccTile *from, const AccTile *to, int *dx, int *dz)
{
    s32 a[3], b[3], up[2], right[2];

    a[0] = from->x * 0x10000 + 0x8000;
    a[2] = from->z * 0x10000 + 0x8000;
    b[0] = to->x * 0x10000 + 0x8000;
    b[2] = to->z * 0x10000 + 0x8000;
    *dx = *dz = 0;
    if (((from->map & ACC_MAP_CURVED) != 0 && !wr_pos(from, a)) || ((to->map & ACC_MAP_CURVED) != 0 && !wr_pos(to, b))) {
        return;
    }
    if ((from->map & ACC_MAP_CURVED) != 0 && wr_axes(from, up, right)) {
        /* as the keys lead and the camera looks here, not as the map lies */
        const s32 x = (b[0] - a[0]) >> 4, z = (b[2] - a[2]) >> 4;       /* 0x1000 a tile */
        const s32 r = (s32)(((s64)x * right[0] + (s64)z * right[1]) >> 12), u = (s32)(((s64)x * up[0] + (s64)z * up[1]) >> 12);

        *dx = (r + (r < 0 ? -0x800 : 0x800)) / 0x1000;
        *dz = -((u + (u < 0 ? -0x800 : 0x800)) / 0x1000);
        return;
    }
    *dx = (b[0] - a[0] + (b[0] < a[0] ? -0x8000 : 0x8000)) / 0x10000;
    *dz = (b[2] - a[2] + (b[2] < a[2] ? -0x8000 : 0x8000)) / 0x10000;
}

/*
 * The floating stones of Chargestone Cave (ov051/field_gimmick_d06.c).  Walked
 * into, a stone flies on until a panel stops it, and stays there for good; with
 * no panel in its line it does not move.  1: this push moves it.
 */
int wt_is_stone(const u8 *m)
{
    return rd16(m, MM_OBJID) == STONE_ID && rd16(m, MM_CODE) == 0u;
}

static int stone_flies(int x, int z, s32 y, u32 attr, int dir)
{
    int d, n, steps = 0;

    for (d = 0; d < 4; d++) {
        int sx = x, sz = z;
        s32 sy = y;
        u32 sa = attr;

        for (n = 0; n < 64; n++) {
            Way w;

            way(sx + wt_dx[d], sz + wt_dz[d], sy, sa, d, &w);
            if (w.hit != 0u) {
                if ((w.hit & HIT_GROUND) != 0u && w.attr != WM_NO_ATTR && WM_TERRAIN(w.attr) == T_PANEL) {
                    if (n == 0) {
                        return 0;           /* it hangs on a panel already */
                    }
                    steps = d == dir ? n : steps;
                }
                break;
            }
            sx += wt_dx[d];
            sz += wt_dz[d];
            sy = w.y;
            sa = w.attr;
        }
    }
    return steps > 0;
}

void acc_world_step(const AccTile *from, int dir, int how, AccStep *out)
{
    WmHit here;
    Way w;
    WzExit e;
    s32 y;
    u32 t;
    int x, z, on_foot_type;

    memset(out, 0, sizeof *out);
    out->to = *from;
    out->thing = -1;
    if (dir >= 0 && dir <= 3 && (from->map & ACC_MAP_CURVED) != 0 && wt_refresh() && from->map == (wm_map_id() | ACC_MAP_CURVED)) {
        curved_step(from, dir, out);
        return;
    }
    if (dir < 0 || dir > 3 || !wt_refresh() || from->map != wm_map_id() || !wm_near(from->x, from->z, from->h * 0x1000, &here)) {
        return;
    }
    y = here.height;
    x = from->x + wt_dx[dir];
    z = from->z + wt_dz[dir];
    /* the nav asks for one way of moving for a whole path; a swimmer who has
     * landed goes on on foot */
    if (how == ACC_ON_WATER && (here.attr & WM_WATER) == 0u) {
        how = ACC_ON_FOOT;
    }
    way(x, z, y, here.attr, dir, &w);
    t = WM_TERRAIN(w.attr);

    /* the foot of a turning ramp, which is a line */
    if (wg_ramp((int)ov021_FIELDMAP_GetZoneId(wm_field()), from->x, from->z, dir) && onto_the_line(from, y, dir, out)) {
        return;
    }
    /* a machine that carries whoever steps into it, always to the same place */
    if (how == ACC_ON_FOOT && wg_carry((int)ov021_FIELDMAP_GetZoneId(wm_field()), from, dir, &out->to)) {
        out->kind = ACC_STEP_PUSH;
        out->cost = 6;
        return;
    }
    /* A soft wall gives way while the player pushes on: two tiles further. */
    if (how == ACC_ON_FOOT && wg_push_through((int)ov021_FIELDMAP_GetZoneId(wm_field()), x, z, dir)) {
        out->kind = ACC_STEP_PUSH;
        out->to.x = (s16)(x + wt_dx[dir]);
        out->to.z = (s16)(z + wt_dz[dir]);
        out->cost = 2;
        return;
    }
    /* A push against something solid: the mat under the player, then a door
     * in front (FIELD_EVENT_CHECK_CheckGridConnectFront). */
    if ((w.attr & WM_BLOCKED) != 0u) {
        if (wz_exit_at(from->x, from->z, y, &e) && e.type == 1 && e.dir == dir) {
            warp(out, &e);
            return;
        }
        if (wz_exit_at(x, z, y, &e) && (e.type == 0 || e.type == 5 || e.type == 6 || e.dir == dir)) {
            warp(out, &e);
            out->to.x = (s16)x;
            out->to.z = (s16)z;
            return;
        }
    }
    if (how == ACC_ON_WATER && w.attr != WM_NO_ATTR) {
        /* landing: FIELD_EVENT_CHECK_CheckLedgeJump.  Two tiles over a bank's
         * edge; where no land follows, the swimmer's own rules below hold. */
        Way land = w;
        int over = 1, i;

        if (t == T_HOP || t == T_HOP_B) {
            over = 2;
            way(x + wt_dx[dir], z + wt_dz[dir], y, here.attr, dir, &land);
        }
        if (land.attr != WM_NO_ATTR && (land.attr & (WM_BLOCKED | WM_WATER)) == 0u) {
            /* IsLedgePathClear: nobody on the next two tiles, at any height */
            for (i = 0; i < wt_nbody; i++) {
                const Body *b = &g_body[i];
                const int x2 = x + wt_dx[dir], z2 = z + wt_dz[dir];

                if ((b->x0 <= x && x <= b->x1 && b->z0 <= z && z <= b->z1) || (b->x0 <= x2 && x2 <= b->x1 && b->z0 <= z2 && z2 <= b->z1)) {
                    out->kind = ACC_STEP_BLOCKED;
                    out->thing = person_thing(b->m);
                    return;
                }
            }
            out->kind = ACC_STEP_OK;
            out->to.x = (s16)(x + (over - 1) * wt_dx[dir]);
            out->to.z = (s16)(z + (over - 1) * wt_dz[dir]);
            out->to.h = wt_height(land.y);
            out->cost = over + 1;
            out->terrain = wm_terrain_bits(land.attr);
            return;
        }
    }
    /* Narrow beams (terrain BE, its ends BF; Route 7): off one the player hops
     * down to whatever floor is beside it (GetWalkResultOnFootHop). */
    if (how == ACC_ON_FOOT && WM_TERRAIN(here.attr) == T_DEEP && t != T_DEEP && t != T_DEEP_B) {
        if (w.attr == WM_NO_ATTR || wm_blocked(w.attr)) {
            return;
        }
        out->kind = ACC_STEP_LEDGE;
        out->to.x = (s16)x;
        out->to.z = (s16)z;
        out->to.h = wt_height(w.y);
        out->cost = 2;
        out->terrain = wm_terrain_bits(w.attr);
        return;
    }
    /* A ledge from above: two tiles in one hop (GetWalkResultOnFoot,
     * ACMD_LEDGE_JUMP); only on foot or on the bike. */
    if (how != ACC_ON_WATER && (w.hit & HIT_GROUND) != 0u && ledge_dir(t) == dir) {
        WmHit land;

        x += wt_dx[dir];
        z += wt_dz[dir];
        if (!wm_near(x, z, w.y, &land)) {
            return;
        }
        out->kind = ACC_STEP_LEDGE;
        out->to.x = (s16)x;
        out->to.z = (s16)z;
        out->to.h = wt_height(land.height);
        out->cost = 2;
        out->terrain = wm_terrain_bits(land.attr);
        return;
    }
    if (WM_TERRAIN(here.attr) == T_SEAM && wm_blocked(w.attr) && onto_the_line(from, y, dir, out)) {
        return;
    }
    if ((w.hit & ~HIT_BODY) != 0u) {
        /* refused, but the player hears what it is, and speaks over a counter
         * (FIELD_EVENT_CHECK_SearchGridFrontMmdl) */
        if (t == T_COUNTER) {
            out->terrain = ACC_T_COUNTER;
        } else if (t == T_HOLE && (w.hit & HIT_HEIGHT) == 0u) {
            out->to.x = (s16)x;
            out->to.z = (s16)z;
            out->to.h = wt_height(w.y);
            out->terrain = ACC_T_HOLE;
        } else if (how == ACC_ON_WATER && t == T_FALL) {
            /* climbed with A, gone down by swimming on, both with the move Waterfall */
            s32 fy = w.y;
            u32 fa = w.attr;
            int n;

            for (n = 0; n < 40 && WM_TERRAIN(fa) == T_FALL && go_on(&x, &z, &fy, &fa, dir, 1); n++) {
            }
            if (WM_TERRAIN(fa) != T_FALL && wm_present(fa) && (fa & (WM_WATER | WM_BLOCKED)) == WM_WATER) {
                out->to.x = (s16)x;
                out->to.z = (s16)z;
                out->to.h = wt_height(fy);
                out->terrain = ACC_T_FALL | ACC_T_WATER;
            }
        } else if (how != ACC_ON_WATER && (t == T_HOP || t == T_HOP_B)) {
            /* a bank: the water is behind it (MAP_ATTR_IsHopTransition) */
            Way over;

            way(x + wt_dx[dir], z + wt_dz[dir], y, here.attr, dir, &over);
            if (over.attr != WM_NO_ATTR && (over.attr & (WM_WATER | WM_BLOCKED)) == WM_WATER) {
                out->to.x = (s16)(x + wt_dx[dir]);
                out->to.z = (s16)(z + wt_dz[dir]);
                out->to.h = wt_height(over.y);
                out->terrain = ACC_T_WATER;
            }
        }
        return;
    }
    if (how == ACC_ON_WATER && (w.attr & WM_WATER) == 0u) {
        return;                     /* GetWalkResultOnSurf */
    }
    if (how != ACC_ON_WATER && (w.attr & WM_WATER) != 0u) {
        /* refused, but the walker hears what it is */
        out->to.x = (s16)x;
        out->to.z = (s16)z;
        out->to.h = wt_height(w.y);
        out->terrain = ACC_T_WATER;
        return;
    }
    /* FIELD_PLAYER_GRID_IsTileBlockingCycle */
    if (how == ACC_ON_BIKE && (t == T_TALL || t == T_TALL_D || t == T_DEEP || t == T_DEEP_B || t == T_SNOW)) {
        return;
    }
    out->to.x = (s16)x;
    out->to.z = (s16)z;
    out->to.h = wt_height(w.y);
    out->terrain = wm_terrain_bits(w.attr);
    if (w.body != NULL && wt_is_stone(w.body->m) && stone_flies(x, z, w.y, w.attr, dir)) {
        out->kind = ACC_STEP_OK;
        out->cost = 8;
        out->terrain |= ACC_T_PUSH;
        out->thing = person_thing(w.body->m);
        return;
    }
    if ((w.hit & HIT_BODY) != 0u) {
        out->kind = ACC_STEP_BLOCKED;
        out->thing = w.body != NULL ? person_thing(w.body->m) : -1;
        out->thing = out->thing < 0 ? machine_at(x, z, out->to.h) : out->thing;
        return;
    }
    out->cost = (out->terrain & ACC_T_DARK) != 0u ? 6 : (out->terrain & ACC_T_GRASS) != 0u ? 4 : (out->terrain & ACC_T_SAND) != 0u ? 2 : 1;
    if (wg_switch((int)ov021_FIELDMAP_GetZoneId(wm_field()), x, z)) {
        out->cost += 8;             /* round one that is not where the player is going */
    }
    /* the exits that take whoever steps on them (FIELD_EVENT_CHECK_CheckGridConnect) */
    on_foot_type = wz_exit_at(x, z, w.y, &e) && (e.type == 0 || e.type == 5 || e.type == 6);
    if (on_foot_type) {
        warp(out, &e);
        return;
    }
    if (t == T_QUICK) {
        const int sand = wz_sand_at(x, z, &e);

        if (sand == 2 || (sand == 1 && how == ACC_ON_BIKE)) {
            warp(out, &e);
            return;
        }
        if (sand == 1) {
            out->terrain |= ACC_T_QUICK;
            out->cost = 3;
        }
    }
    out->kind = ACC_STEP_OK;
    if (t == T_ICE || t == T_ICE_B || spin_dir(t) >= 0 || (how == ACC_ON_WATER && slide_dir(t) >= 0)) {
        s32 sy = w.y;
        u32 sa = w.attr;
        const int n = slide(&x, &z, &sy, &sa, dir, how);

        if (n > 0) {
            out->kind = ACC_STEP_SLIDE;
            out->to.x = (s16)x;
            out->to.z = (s16)z;
            out->to.h = wt_height(sy);
            out->terrain = wm_terrain_bits(sa) | (t == T_ICE || t == T_ICE_B ? ACC_T_OVER_ICE : 0u);
            out->cost = 1 + n;
        }
    }
}

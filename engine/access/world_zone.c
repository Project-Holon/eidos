/*
 * engine/access/world_zone.c -- a zone's own records: its exits, its people
 * and its signs, as its event file lists them (the names are world_places.c's).
 *
 * The game keeps the event file of the player's zone only.  A path over a
 * zone border needs the doors of the next zone too: those are read from the
 * archive the game reads them from (a/1/2/5, EVENTDATA_SYSTEM_ReadEventFile).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "port.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern void *GAME_DATA_GetEventWork(const void *gameData) WEAK;
extern void *GAME_DATA_GetEventData(const void *gameData) WEAK;
extern u32   ZONEDATA_GetEventDataId(u32 zone) WEAK;
extern u32   ZONEDATA_GetMatrixId(u32 zone) WEAK;
extern u32   ZONEDATA_GetScriptArcId(u32 zone) WEAK;
extern u16  *ZONEDATA_GetEventWorkAddress(void *eventWork, u32 workId) WEAK;
extern u16   ZONEDATA_GetChangedZoneId(u32 key) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;

/* EventDataSystem (ov010/eventdata_system.c) */
#define ED_ZONE   0x10u
#define ED_NBG    0x12u
#define ED_NNPC   0x14u
#define ED_NCON   0x16u
#define ED_BG     0x1Cu
#define ED_NPC    0x20u
#define ED_CON    0x24u
#define ED_NPOS   0x18u
#define ED_POS    0x28u

#define ZONES 12
static WzZone g_zone[ZONES];
static u32 g_clock, g_gen;

void *wz_event_work(void)
{
    void *gd = acc_game_data();

    return gd != NULL && GAME_DATA_GetEventWork != NULL ? GAME_DATA_GetEventWork(gd) : NULL;
}

static WzZone *slot_for(int zone)
{
    WzZone *z = &g_zone[0];
    int i;

    if (g_gen != bw_data_generation()) {
        g_gen = bw_data_generation();
        for (i = 0; i < ZONES; i++) {
            free(g_zone[i].data);
            memset(&g_zone[i], 0, sizeof g_zone[i]);
            g_zone[i].zone = -1;
        }
    }
    for (i = 0; i < ZONES; i++) {
        if (g_zone[i].zone == zone) {
            return &g_zone[i];
        }
        if (g_zone[i].used < z->used) {
            z = &g_zone[i];
        }
    }
    free(z->data);
    memset(z, 0, sizeof *z);
    z->zone = zone;
    return z;
}

static void read_file(WzZone *z)
{
    static const u8 none[4];
    BwArcFile arc;
    long n;
    u32 id = ZONEDATA_GetEventDataId((u32)z->zone);

    if (bw_arc_open(&arc, "a/1/2/5") != 0) {
        return;
    }
    n = bw_arc_member_size(&arc, id);
    z->data = n >= 8 ? malloc((size_t)n) : NULL;
    if (z->data != NULL && bw_arc_read_member(&arc, id, z->data, (u32)n) == n) {
        const u8 *c = z->data + 4;

        if (8 + c[0] * WZ_BG + c[1] * WZ_NPC + c[2] * WZ_CON <= n) {
            z->nbg = c[0];
            z->nnpc = c[1];
            z->ncon = c[2];
            z->bg = z->data + 8;
            z->npc = z->bg + z->nbg * WZ_BG;
            z->con = z->npc + z->nnpc * WZ_NPC;
            z->pos = z->con + z->ncon * WZ_CON;
            z->npos = z->pos + c[3] * WZ_POS <= z->data + n ? c[3] : 0;
        }
    }
    if (z->bg == NULL) {
        z->bg = none;                   /* read, and nothing in it */
    }
    bw_arc_close(&arc);
}

const WzZone *wz_get(int zone)
{
    static WzZone now;
    void *gd = acc_game_data();
    const u8 *ed;

    if (zone < 0 || gd == NULL || ZONEDATA_GetEventDataId == NULL || GAME_DATA_GetEventData == NULL) {
        return NULL;
    }
    ed = GAME_DATA_GetEventData(gd);
    if (ed != NULL && (int)rd16(ed, ED_ZONE) == zone && wm_field() != NULL && ov021_FIELDMAP_GetZoneId(wm_field()) == zone) {
        now.zone = zone;
        now.bg = rdp(ed, ED_BG);
        now.npc = rdp(ed, ED_NPC);
        now.con = rdp(ed, ED_CON);
        now.nbg = now.bg != NULL ? (int)rd16(ed, ED_NBG) : 0;
        now.nnpc = now.npc != NULL ? (int)rd16(ed, ED_NNPC) : 0;
        now.pos = rdp(ed, ED_POS);
        now.npos = now.pos != NULL ? (int)rd16(ed, ED_NPOS) : 0;
        now.ncon = now.con != NULL ? (int)rd16(ed, ED_NCON) : 0;
        return &now;
    }
    {
        WzZone *z = slot_for(zone);

        z->used = ++g_clock;
        if (z->bg == NULL) {
            read_file(z);
        }
        return z;
    }
}

/*
 * Doors that are scripts.  Some ways out have no exit record: a place that runs
 * a script when it is stepped on, and the script takes the player elsewhere.
 * The way out of Gear Station, the eight Badge Check Gates, the top of Victory
 * Road; and Relic Castle's quicksand, whose script is nothing but the falling
 * warp (0xC1).  Read from the zone's scripts (a/0/5/7): a table of offsets, each
 * from its own end, then 0xFD13.  The warps: 0xBE, 0xBF, 0xC2 (zone, x, z, way),
 * 0xC4 (zone, x, y, z, way), 0xC1 (zone, x, z); the numbers must make sense.
 */
#define DOORS 8
static int leads_to(const u8 *d, u32 at, u32 end, s16 to[5])
{
    u32 p;

    if (at + 14u <= end && rd16(d, at) == 0x2Eu && rd16(d, at + 2u) == 0xC1u && rd16(d, at + 10u) == 0x30u) {
        to[0] = (s16)rd16(d, at + 4u);
        to[1] = (s16)rd16(d, at + 6u);
        to[2] = 0;
        to[3] = (s16)rd16(d, at + 8u);
        to[4] = 1;                      /* a fall */
        return 1;
    }
    for (p = at; p + 12u <= end && p < at + 400u; p += 2u) {
        const u32 cmd = rd16(d, p), zone = rd16(d, p + 2u);
        const u32 y = cmd == 0xC4u ? rd16(d, p + 6u) : 0u, z = rd16(d, p + (cmd == 0xC4u ? 8u : 6u)), way = rd16(d, p + (cmd == 0xC4u ? 10u : 8u));

        if ((cmd == 0xC4u || cmd == 0xBEu || cmd == 0xBFu || cmd == 0xC2u) && (int)zone < wp_zones() && zone > 0u && rd16(d, p + 4u) > 0u
            && rd16(d, p + 4u) < 1000u && y < 100u && z > 0u && z < 1000u && way < 4u) {
            to[0] = (s16)zone;
            to[1] = (s16)rd16(d, p + 4u);
            to[2] = (s16)y;
            to[3] = (s16)z;
            to[4] = 0;
            return 1;
        }
    }
    return 0;
}

static int script_door(const WzZone *z, int i, WzExit *out)
{
    static struct { int zone; u32 gen, used; s16 to[DOORS][5]; } keep[8];
    static u32 clock;
    const u8 *r;
    int k, slot = 0;

    if (i < 0 || i >= z->npos || i >= DOORS) {
        return 0;
    }
    for (k = 0; k < 8 && !(keep[k].used != 0u && keep[k].zone == z->zone && keep[k].gen == bw_data_generation()); k++) {
        slot = keep[k].used < keep[slot].used ? k : slot;
    }
    if (k < 8) {
        slot = k;
    } else {
        BwArcFile arc;
        const u32 id = ZONEDATA_GetScriptArcId != NULL ? ZONEDATA_GetScriptArcId((u32)z->zone) : 0u;
        u8 *d = NULL;
        long n = 0;
        u32 scripts = 0, m;

        keep[slot].zone = z->zone;
        keep[slot].gen = bw_data_generation();
        for (k = 0; k < DOORS; k++) {
            keep[slot].to[k][0] = -1;
        }
        if (id != 0u && bw_arc_open(&arc, "a/0/5/7") == 0) {
            n = bw_arc_member_size(&arc, id);
            d = n > 8 ? malloc((size_t)n) : NULL;
            if (d != NULL && bw_arc_read_member(&arc, id, d, (u32)n) != n) {
                n = 0;
            }
            bw_arc_close(&arc);
        }
        while (d != NULL && 4u * scripts + 4u <= (u32)n && rd16(d, 4u * scripts) != 0xFD13u) {
            scripts++;
        }
        for (k = 0; k < z->npos && k < DOORS; k++) {
            const u32 script = rd16(z->pos + k * WZ_POS, 0);
            u32 at, end = (u32)n;

            if (script == 0u || script > scripts) {
                continue;
            }
            at = 4u * script + rd32(d, 4u * (script - 1u));
            for (m = 0; m < scripts; m++) {
                const u32 other = 4u * (m + 1u) + rd32(d, 4u * m);

                end = other > at && other < end ? other : end;
            }
            if (!leads_to(d, at, end, keep[slot].to[k])) {
                keep[slot].to[k][0] = -1;
            }
        }
        free(d);
    }
    keep[slot].used = ++clock;
    r = z->pos + i * WZ_POS;
    if (keep[slot].to[i][0] < 0 || rd16(r, 6) != 0u) {
        return 0;
    }
    if (rd16(r, 4) != 0u) {
        /* only while a number of the story is what the record asks for */
        void *work = wz_event_work();
        const int live = wm_field() != NULL && wm_off_zone() < 0 && (int)ov021_FIELDMAP_GetZoneId(wm_field()) == z->zone;
        const u16 *now = live && work != NULL && ZONEDATA_GetEventWorkAddress != NULL ? ZONEDATA_GetEventWorkAddress(work, rd16(r, 4)) : NULL;

        if (now != NULL ? *now != rd16(r, 2) : rd16(r, 2) != 0u) {
            return 0;
        }
    }
    memset(out, 0, sizeof *out);
    out->zone = z->zone;
    out->index = WZ_FALL + i;
    out->to_zone = keep[slot].to[i][0];
    out->to_exit = -1;
    out->dir = -1;
    out->line = -1;
    out->rail = rd16(r, 8) == 1u;
    out->x = rds16(r, out->rail ? 12 : 10);
    out->z = rds16(r, out->rail ? 14 : 12);
    out->w = rds16(r, out->rail ? 16 : 14);
    out->d = rds16(r, out->rail ? 18 : 16);
    out->y = out->rail ? 0 : rds16(r, 18);
    out->line = out->rail ? rds16(r, 10) : -1;
    out->fall_x = keep[slot].to[i][1];
    out->fall_y = keep[slot].to[i][2] * 16;
    out->fall_z = keep[slot].to[i][3];
    if (keep[slot].to[i][4] != 0) {
        out->sand = 1;
        out->reach = out->w / 2;
        out->x += out->w / 2;           /* its middle */
        out->z += out->d / 2;
        out->w = out->d = 1;
    }
    return 1;
}

int wz_index(const WzZone *z, int i)
{
    return z == NULL || i < 0 || i >= z->ncon + z->npos ? -1 : i < z->ncon ? i : WZ_FALL + i - z->ncon;
}

/* Where one comes out: an exit's record, open or only to arrive at. */
int wz_arrival(const WzZone *z, int i, WzExit *out)
{
    const u8 *c;

    if (z != NULL && i >= WZ_FALL) {
        return script_door(z, i - WZ_FALL, out);
    }
    if (z == NULL || i < 0 || i >= z->ncon) {
        return 0;
    }
    memset(out, 0, sizeof *out);
    c = z->con + i * WZ_CON;
    out->zone = z->zone;
    out->index = i;
    out->to_zone = (int)rd16(c, 0);
    if (out->to_zone != 0xFFFF && ZONEDATA_GetChangedZoneId != NULL) {
        out->to_zone = (int)ZONEDATA_GetChangedZoneId((u32)out->to_zone);   /* White Forest for Black City, a season's zone */
    }
    out->to_exit = (int)rd16(c, 2);
    /* EVENTDATA_SYSTEM_IsConnectExitDir */
    out->dir = rd8(c, 4) == 2u ? ACC_UP : rd8(c, 4) == 1u ? ACC_DOWN : rd8(c, 4) == 4u ? ACC_LEFT : rd8(c, 4) == 3u ? ACC_RIGHT : -1;
    out->type = (int)rd8(c, 5);
    out->rail = rd16(c, 6) == 1u;       /* EVENTDATA_SYSTEM_IsConnectRailHit */
    if (out->rail) {
        out->line = (int)rd16(c, 8);
        out->x = (int)rd16(c, 10);
        out->z = rds16(c, 12);
        out->w = rd16(c, 14) > 0u ? (int)rd16(c, 14) : 1;
        out->d = rd16(c, 16) > 0u ? (int)rd16(c, 16) : 1;
        out->y = 0;
        return 1;
    }
    out->line = -1;
    out->x = rds16(c, 8) >> 4;
    out->y = rds16(c, 10);
    out->z = rds16(c, 12) >> 4;
    out->w = rd16(c, 14) > 0u ? (int)rd16(c, 14) : 1;
    out->d = rd16(c, 16) > 0u ? (int)rd16(c, 16) : 1;
    return 1;
}

int wz_exit(const WzZone *z, int i, WzExit *out)
{
    /* EVENTDATA_SYSTEM_IsConnectDisabled */
    return wz_arrival(z, i, out) && out->to_zone != 0xFFFF && out->to_exit != 0xFFFF;
}

/* EVENTDATA_SYSTEM_SearchConnectIdByGridPos: the first that holds the place. */
int wz_exit_at(int x, int z, s32 y, WzExit *out)
{
    const WzZone *zone = wz_get(wm_zone_at(x, z));
    const int gy = y >> 12;
    int i;

    for (i = 0; zone != NULL && i < zone->ncon; i++) {
        if (wz_exit(zone, i, out) && !out->rail && out->x <= x && x < out->x + out->w && out->z <= z && z < out->z + out->d
            && out->y - 2 <= gy && gy <= out->y + 2) {
            return 1;
        }
    }
    for (i = 0; zone != NULL && i < zone->npos; i++) {
        /* EVENTDATA_SYSTEM_IsPosEventGridHit */
        if (script_door(zone, i, out) && !out->sand && !out->rail && out->x <= x && x < out->x + out->w && out->z <= z && z < out->z + out->d
            && out->y - 2 <= gy && gy < out->y + 2) {
            return 1;
        }
    }
    return 0;
}

/* The quicksand a tile is in: 2 where a walker falls, 1 where only somebody
 * who runs or rides does (FIELD_EVENT_CHECK_CheckPosEventCenterTile), 0 none. */
int wz_sand_at(int x, int z, WzExit *out)
{
    const WzZone *zone = wz_get(wm_zone_at(x, z));
    int i;

    for (i = 0; zone != NULL && i < zone->npos; i++) {
        if (script_door(zone, i, out) && out->sand && abs(x - out->x) <= out->reach && abs(z - out->z) <= out->reach) {
            return x == out->x && z == out->z ? 2 : 1;
        }
    }
    return 0;
}

/* The number wm_map_id will have once the player is in `zone`. */
s32 wz_map_of(int zone)
{
    const u32 id = ZONEDATA_GetMatrixId((u32)zone);
    BwArcFile arc;
    u8 head[4] = { 0, 0, 0, 0 };
    static u32 last = ~0u;
    static int zoned;

    if (id != last && bw_arc_open(&arc, "a/0/0/9") == 0) {
        const long n = bw_arc_member_size(&arc, id);
        u8 *d = n >= 4 ? malloc((size_t)n) : NULL;

        if (d != NULL && bw_arc_read_member(&arc, id, d, (u32)n) == n) {
            memcpy(head, d, sizeof head);
            last = id;
            zoned = rd16(head, 0) == 1u;    /* MatrixFile.mode */
        }
        free(d);
        bw_arc_close(&arc);
    }
    return last == id && !zoned ? (s32)(id | (u32)(zone + 1) << 16) : (s32)id;
}

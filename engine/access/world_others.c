/*
 * engine/access/world_others.c -- the other players of a multiplayer game on
 * the map: things of the list with their own names.
 *
 * Every game sends every other the place of its player (docs/multiplayer.md,
 * "Positions"), and shows those in the player's own zone as figures (sdk/mod_avatar.h)
 * that nobody can bump into or talk to.  sdk/mp.h keeps the places; nothing
 * is asked or sent for this.  In the Union Room and its battle rooms the game
 * itself draws the others and they can be talked to: there the figure stays
 * and only gets its name.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "link.h"
#include "mp.h"
#include "nav_int.h"
#include "ui_lang.h"
#include "world_map.h"

/* 1: players in another place are told too, with that place.  Every game gets it
 * from the others, but no screen of the game shows it; 0 leaves only what is seen. */
#define TELL_ELSEWHERE 1

#define KEY_PLAYER    0x70000000u
#define AVATAR_FIRST  0x8000u       /* BW_MOD_AVATAR_OBJ_ID_BASE: the port's own figures */
#define AVATAR_END    0x8100u

extern u32 ZONEDATA_IsUnionRoom(u32 id) __attribute__((weak));
extern u32 ZONEDATA_IsZone96Pair(u32 id) __attribute__((weak));

extern void *GAMESYSTEM_GetGameComm(const void *gameSystem) __attribute__((weak));
extern void *GAME_COMM_GetWork(const void *comm) __attribute__((weak));

/* UnionRoomWork, UnionBeaconPc (ov012/union_comm_types.h) */
#define UR_BEACON      0x2910u
#define UR_BEACON_SIZE 0x8Cu
#define UR_BEACONS     10u
#define UR_MEMBERS     5u
#define UB_MAC         0x64u
#define UB_NAME        0x0Cu        /* u16[8] */
#define UB_GROUP       0x28u        /* a member: its MAC, 8 bytes each */

int wo_is_avatar(u32 object_id)
{
    return object_id >= AVATAR_FIRST && object_id < AVATAR_END;
}

static int union_room(int zone)
{
    return ZONEDATA_IsUnionRoom != NULL && ZONEDATA_IsUnionRoom((u32)zone) == 1u;
}

static int link_room(int zone)
{
    return union_room(zone)
           || (ZONEDATA_IsZone96Pair != NULL && ZONEDATA_IsZone96Pair((u32)zone) == 1u);
}

/* Player `i` of the session and where they are; 0: this game's own, not here now or not heard of yet. */
static int other(u32 i, BwMpPlayer *p, BwMpPlace *at)
{
    return bw_mp_player_at(i, p) == 0 && bw_mp_player_place(p->peer, at) != 0;
}

static u32 count(void)
{
    const u32 n = bw_mp_state() == BW_MP_OFF ? 0u : bw_mp_player_count();

    return n < BW_MP_PLAYERS_MAX ? n : BW_MP_PLAYERS_MAX;
}

/* Their name; two players may have the same one. */
static void name_of(const BwMpPlayer *p, char *out, int cap)
{
    BwMpPlayer q;
    int before = 0, same = 0;
    u32 i;

    for (i = 0; i < count(); i++) {
        if (bw_mp_player_at(i, &q) == 0 && strcmp(q.name, p->name) == 0) {
            same++;
            before += q.peer < p->peer;
        }
    }
    snprintf(out, (size_t)cap, "%.60s", p->name[0] != '\0' ? p->name : ui_tr("Player"));
    if (same > 1) {
        const size_t at = strlen(out);

        snprintf(out + at, (size_t)cap - at, " %d", before + 1);
    }
}

u32 wo_sum(void)
{
    BwMpPlayer p;
    BwMpPlace at;
    u32 i, k, sum = 0;

    for (i = 0; i < count(); i++) {
        if (other(i, &p, &at)) {
            sum = sum * 31u + p.peer;
            sum = sum * 31u + (u32)at.zone * 7u + (u32)at.x;
            sum = sum * 31u + (u32)at.z * 13u + (u32)at.y;
            for (k = 0; p.name[k] != '\0'; k++) {
                sum = sum * 31u + (u8)p.name[k];
            }
        }
    }
    return sum;
}

/* The place on a line of a curved zone.  A cell is 16 units, and the line's
 * height there is not known better: tried around it and around the player's. */
static int on_line(const BwMpPlace *at, s32 player_y, AccTile *out)
{
    s32 pos[3];
    int k;

    pos[0] = (at->x * 16 + 8) * 0x1000;
    pos[2] = (at->z * 16 + 8) * 0x1000;
    for (k = 0; k < 5; k++) {
        pos[1] = k == 0 ? player_y : (at->y * 16 + (k - 1) * 6) * 0x1000;
        if (wr_at(pos, out)) {
            return 1;
        }
    }
    return 0;
}

/* "Bianca's House, Nuvema Town", "Route 1" */
static void place_of(int zone, char *out, int cap)
{
    const char *place = acc_world_place(zone), *town = acc_world_zone_name(zone);

    if (town[0] != '\0' && strstr(place, town) == NULL) {
        snprintf(out, (size_t)cap, "%s, %s", place, town);
    } else {
        snprintf(out, (size_t)cap, "%s", place);
    }
}

int wo_fill(int zone, int curved, s32 player_y, AccThing *out, int cap)
{
    static char where[BW_MP_PLAYERS_MAX][112];
    BwMpPlayer p;
    BwMpPlace at;
    int n = 0;
    u32 i;

    for (i = 0; i < count() && n < cap; i++) {
        AccThing *t = &out[n];
        WmHit h;

        /* (the Union Room keeps the figure of somebody who has gone on to a battle: it is how one joins them) */
        if (!other(i, &p, &at) || (link_room(at.zone) && union_room(zone)) || (!TELL_ELSEWHERE && at.zone != zone)) {
            continue;
        }
        memset(t, 0, sizeof *t);
        t->category = ACC_C_PERSON;
        t->key = KEY_PLAYER | p.peer;
        t->player = ACC_PLAYER_AWAY;
        t->w = t->d = 1;
        t->faces = t->to_zone = -1;
        name_of(&p, t->name, (int)sizeof t->name);
        if (at.zone != zone) {
            char place[96];

            place_of(at.zone, place, (int)sizeof place);
            snprintf(where[p.peer - 1u], sizeof where[0], ui_trf("in %s"), place);
            t->state = where[p.peer - 1u];
            t->to_zone = at.zone;
        }
        n++;
        if (at.zone != zone && (wz_map_of(at.zone) != wm_map_id() || link_room(at.zone))) {
            continue;
        }
        if (curved && on_line(&at, player_y, &t->at)) {
            t->player = ACC_PLAYER_HERE;
            continue;
        }
        t->at.map = wm_map_id();
        t->at.x = (s16)at.x;
        t->at.z = (s16)at.z;
        t->at.h = (s16)(wm_near(at.x, at.z, at.y * 0x10000, &h) ? h.height / 0x1000 : at.y * 16);
        t->far = !wm_loaded(at.x, at.z);
        t->player = ACC_PLAYER_HERE;
    }
    return n;
}

/* Who a figure of the Union Room is: the game gives each player a spot of its
 * own, wherever they really are, and the figure's number says whose radio
 * message it stands for (ov019/union_chara.c, UNION_CHARA_MakeObjId). */
static int figure_of(u32 object_id, char *out, int cap)
{
    const void *gs = ui_game_system();
    const u8 *w = gs != NULL && GAMESYSTEM_GetGameComm != NULL && GAME_COMM_GetWork != NULL
                      ? (const u8 *)GAME_COMM_GetWork(GAMESYSTEM_GetGameComm(gs)) : NULL;
    const u32 index = object_id >> 8, member = (object_id & 0xFFu) - 0x20u;
    const u8 *pc, *mac;
    BwMpPlayer p;
    u32 i, peer;

    if (w == NULL || index >= UR_BEACONS || member >= UR_MEMBERS) {
        return 0;
    }
    pc = w + UR_BEACON + index * UR_BEACON_SIZE;
    mac = member == 0u ? pc + UB_MAC : pc + UB_GROUP + member * 8u;
    peer = bw_link_peer_of_mac(mac);
    for (i = 0; peer != 0u && i < count(); i++) {
        if (bw_mp_player_at(i, &p) == 0 && p.peer == peer) {
            name_of(&p, out, cap);
            return 1;
        }
    }
    if (member == 0u) {
        (void)ui_utf8((const u16 *)(const void *)(pc + UB_NAME), 8, out, cap, 0);       /* the trainer's name in the game */
    }
    return out[0] != '\0';
}

const char *wo_name_at(int zone, u32 object_id, int x, int z)
{
    static char name[96];
    BwMpPlayer p;
    BwMpPlace at;
    u32 i;

    name[0] = '\0';
    if (union_room(zone)) {
        (void)figure_of(object_id, name, (int)sizeof name);
    }
    if (name[0] != '\0' || !link_room(zone) || union_room(zone)) {
        return name;
    }
    for (i = 0; i < count(); i++) {
        /* (the radio and the place message are not of the same moment) */
        if (other(i, &p, &at) && at.zone == zone && abs(at.x - x) + abs(at.z - z) <= 1) {
            name_of(&p, name, (int)sizeof name);
            break;
        }
    }
    return name;
}

/* ---- who comes and goes ------------------------------------------------ */

#define SETTLED_MS  1500.0      /* in a place this long before it is news      */
#define OFTEN_MS    10000.0     /* news about the same player closer than this ... */
#define PACING_MS   5000.0      /* ... waits until they have stayed this long  */

static struct {
    int known, zone;            /* where they were when it was last told       */
    int my_zone;                /* and where this player was                   */
    int now, my_now;            /* where both are, and since when              */
    double since, told;
    int at_once;
} g_news[BW_MP_PLAYERS_MAX];

void wo_gone(u32 key)
{
    if ((key & 0xF0000000u) == KEY_PLAYER && (key & 0xFFFFu) - 1u < BW_MP_PLAYERS_MAX) {
        g_news[(key & 0xFFFFu) - 1u].at_once = 1;
    }
}

void wo_forget(void)
{
    memset(g_news, 0, sizeof g_news);
}

void wo_tick(void)
{
    const AccPlayer *me = nav_player();
    const double ms = nav_ms();
    BwMpPlayer p;
    BwMpPlace at;
    char here_now[200] = "";
    int nhere = 0;
    u32 i;

    if (me == NULL || !me->free) {
        return;                         /* a battle, a menu, a door: told when the walk goes on */
    }
    for (i = 0; i < count(); i++) {
        char name[96], place[96];
        const int here = me->zone;
        int was_here;

        if (bw_mp_player_at(i, &p) != 0 || p.peer < 1u || p.peer > BW_MP_PLAYERS_MAX) {
            continue;
        }
        if (bw_mp_player_place(p.peer, &at) == 0) {
            memset(&g_news[p.peer - 1u], 0, sizeof g_news[0]);     /* left, which is told; or not on a map yet */
            continue;
        }
#define N g_news[p.peer - 1u]
        if (N.now != at.zone + 1 || N.my_now != here + 1) {
            N.now = at.zone + 1;
            N.my_now = here + 1;
            N.since = ms;
        }
        if (N.known && N.zone == at.zone && N.my_zone == here) {
            N.at_once = 0;
            continue;
        }
        if (!N.at_once && (ms - N.since < SETTLED_MS || (N.known && ms - N.told < OFTEN_MS && ms - N.since < PACING_MS))) {
            continue;
        }
        name_of(&p, name, (int)sizeof name);
        place_of(at.zone, place, (int)sizeof place);
        was_here = N.known && N.zone == N.my_zone;
        if (N.known && nav_route_mode() == NAV_WALK && wz_map_of(at.zone) == wm_map_id()) {
            N.at_once = 0;              /* on the way, after them perhaps: a border between is no news */
            N.zone = at.zone;
            N.my_zone = here;
            continue;
        }
        if (at.zone == here) {
            /* (together over the border of two open places: no news) */
            if (!(was_here && wz_map_of(N.my_zone) == wz_map_of(here))) {
                const size_t len = strlen(here_now);

                snprintf(here_now + len, sizeof here_now - len, "%s%s", nhere++ > 0 ? ", " : "", name);
                N.told = ms;
            }
        } else if (was_here && N.my_zone == here) {
            if (TELL_ELSEWHERE) {
                acc_sayf(ACC_QUEUE, ui_trf("%s went to %s"), name, place);
            } else {
                acc_sayf(ACC_QUEUE, ui_trf("%s went away"), name);
            }
            N.told = ms;
        } else if (TELL_ELSEWHERE && !N.known) {
            acc_sayf(ACC_QUEUE, ui_trf("%s is in %s"), name, place);
            N.told = ms;
        }
        N.known = 1;
        N.zone = at.zone;
        N.my_zone = here;
        N.at_once = 0;
#undef N
    }
    if (nhere > 0) {
        acc_sayf(ACC_QUEUE, nhere == 1 ? ui_trf("%s is here") : ui_trf("Here: %s"), here_now);
    }
}

/*
 * engine/access/world_things.c -- what is there to go to (nav.h): exits,
 * people, items, signs, furniture, patches of wild Pokemon, and the ground.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_text.h"
#include "input.h"
#include "world_int.h"

#define WEAK __attribute__((weak))

extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern void *bw_dsref_ov021_gZoneAreaTable WEAK;     /* zone, x, z of a patch of 3 by 3 tiles, the zone under it (field_area_zone.c) */
extern u32   ov010_FLDMMDL_GetEventWorkObjCode(void *eventWork, u32 objCode) WEAK;

AccThing wt_thing[THINGS];
int wt_nthing;

static const char *needs(int move);

static AccThing *add(int category, u32 key, int x, int z, s32 y)
{
    AccThing *t;
    WmHit h;

    if (wt_nthing >= THINGS) {
        return NULL;
    }
    t = &wt_thing[wt_nthing++];
    memset(t, 0, sizeof *t);
    t->category = category;
    t->key = key;
    t->at.map = wm_map_id();
    t->at.x = (s16)x;
    t->at.z = (s16)z;
    /* (the game puts a figure on its floor once that ground is loaded; until then its height can be anything) */
    t->at.h = wt_height(wm_near(x, z, y, &h) && (!wm_loaded(x, z) || (h.height - y < HEIGHT_MAX && y - h.height < HEIGHT_MAX)) ? h.height : y);
    t->w = t->d = 1;
    t->faces = -1;
    t->to_zone = -1;
    t->far = !wm_loaded(x, z);
    return t;
}

static AccThing *add_curved(int category, u32 key, int line, int along, int across)
{
    AccThing *t;

    if (wt_nthing >= THINGS) {
        return NULL;
    }
    t = &wt_thing[wt_nthing++];
    memset(t, 0, sizeof *t);
    t->category = category;
    t->key = key;
    t->at.map = wm_map_id() | ACC_MAP_CURVED;
    t->at.x = (s16)along;
    t->at.z = (s16)across;
    t->at.h = (s16)line;
    t->w = t->d = 1;
    t->faces = -1;
    t->to_zone = -1;
    return t;
}

/* Can anybody stand where this exit is taken from?  The game asks for the
 * player's height (EVENTDATA_SYSTEM_SearchConnectIdByGridPos), and some records
 * lie in the air or in rock until the story moves them: no exit for now. */
static int exit_has_floor(const WzExit *e)
{
    static const int dx[5] = { 0, 0, 0, -1, 1 }, dz[5] = { 0, -1, 1, 0, 0 };
    int x, z, k, i;

    for (z = e->z; z < e->z + e->d; z++) {
        for (x = e->x; x < e->x + e->w; x++) {
            for (k = 0; k < 5; k++) {
                WmHit h[16];
                const int n = wm_hits(x + dx[k], z + dz[k], h);

                for (i = 0; i < n; i++) {
                    if (!wm_blocked(h[i].attr) && abs((h[i].height >> 12) - e->y) <= 2) {
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

static void add_exits(const WzZone *zone)
{
    int i;

    for (i = 0; wz_index(zone, i) >= 0; i++) {
        WzExit e;
        AccThing *t;

        if (!wz_exit(zone, wz_index(zone, i), &e) || wg_exit_hidden(e.zone, e.index) || (!e.rail && !e.sand && !exit_has_floor(&e))) {
            continue;
        }
        if (e.rail) {
            t = add_curved(wp_exit_kind(e.zone, e.to_zone), KEY(KEY_EXIT, e.zone, e.index), e.line, e.x, e.z);
        } else {
            t = add(wp_exit_kind(e.zone, e.to_zone), KEY(KEY_EXIT, e.zone, e.index), e.x, e.z, e.y * 0x1000);
        }
        if (t == NULL) {
            return;
        }
        t->w = e.w;
        t->d = e.d;
        t->to_zone = e.to_zone;
        t->state = wg_exit_state(e.zone, e.to_zone);
        t->step_on = e.type == 0 || e.type == 5 || e.type == 6 || e.type == 1;
        /* pushed toward `dir`, so used from the other side */
        t->faces = e.type == 0 || e.type == 5 || e.type == 6 || e.dir < 0 ? -1 : e.dir ^ 1;
        wz_exit_name(e.zone, &e, t->name, (int)sizeof t->name);
    }
}

/* Is `b` the other half of `a`: the same door, its tiles side by side? */
static int same_door(const AccThing *a, const AccThing *b)
{
    if (a->to_zone == b->to_zone && (a->at.map & b->at.map & ACC_MAP_CURVED) != 0 && a->faces == b->faces) {
        s32 p[3], q[3];

        /* the mouth of a street lies over the ends of two lines */
        return wr_pos(&a->at, p) && wr_pos(&b->at, q) && abs(p[0] - q[0]) + abs(p[2] - q[2]) < 12 * 0x10000 ? 2 : 0;
    }
    if (a->to_zone != b->to_zone || a->faces != b->faces || a->step_on != b->step_on || abs(a->at.h - b->at.h) > 20) {
        return 0;
    }
    return (a->at.z == b->at.z && a->d == b->d && (a->at.x + a->w == b->at.x || b->at.x + b->w == a->at.x))
        || (a->at.x == b->at.x && a->w == b->w && (a->at.z + a->d == b->at.z || b->at.z + b->d == a->at.z));
}

/* Two warps that make one wide door are one exit. */
static void join_doors(void)
{
    int i, k;

    for (i = 0; i < wt_nthing; i++) {
        for (k = i + 1; k < wt_nthing; k++) {
            AccThing *a = &wt_thing[i];
            const AccThing b = wt_thing[k];

            if (!acc_is_exit(a) || !acc_is_exit(&b) || (a->key & 0xF0000000u) != KEY_EXIT
                || (b.key & 0xF0000000u) != KEY_EXIT || !same_door(a, &b)) {
                continue;
            }
            if ((a->at.map & ACC_MAP_CURVED) != 0) {
                /* no one rectangle holds both: the wider half stands for it */
                if (b.w > a->w) {
                    *a = b;
                }
            } else if (a->at.z == b.at.z) {
                a->w += b.w;
            } else {
                a->d += b.d;
            }
            if ((a->at.map & ACC_MAP_CURVED) == 0) {
                a->at.x = a->at.x < b.at.x ? a->at.x : b.at.x;
                a->at.z = a->at.z < b.at.z ? a->at.z : b.at.z;
            }
            memmove(&wt_thing[k], &wt_thing[k + 1], (size_t)(wt_nthing - k - 1) * sizeof wt_thing[0]);
            wt_nthing--;
            k = i;                          /* a third part may touch it now */
        }
    }
}

static AccTile seen_at(const AccThing *t)
{
    AccTile at = t->at;
    s32 pos[3];

    if ((at.map & ACC_MAP_CURVED) != 0 && wr_pos(&t->at, pos)) {
        at.x = (s16)(pos[0] >> 16);         /* to the eye, not along the line */
        at.z = (s16)(pos[2] >> 16);
    }
    return at;
}

/* Exits of one place that read the same get what tells them apart: where
 * they are to each other, or a number from left to right. */
static void tell_apart(void)
{
    static const char *const words[3][3] = {
        { "the upper left one", "the upper one", "the upper right one" },
        { "the left one", "the middle one", "the right one" },
        { "the lower left one", "the lower one", "the lower right one" },
    };
    int i, k, m;

    for (i = 0; i < wt_nthing; i++) {
        int same[THINGS], n = 0, x0, x1, z0, z1, unlike = 1, place[THINGS];
        char base[96];
        static AccTile at[THINGS];

        if (!acc_is_exit(&wt_thing[i])) {
            continue;
        }
        for (k = i; k < wt_nthing; k++) {
            if (acc_is_exit(&wt_thing[k]) && strcmp(wt_thing[k].name, wt_thing[i].name) == 0) {
                same[n++] = k;
            }
        }
        for (k = 0; k < i; k++) {
            if (acc_is_exit(&wt_thing[k]) && strcmp(wt_thing[k].name, wt_thing[i].name) == 0) {
                n = 0;                      /* (a name that is told apart already) */
            }
        }
        if (n < 2) {
            continue;
        }
        for (k = 0; k < n; k++) {
            at[k] = seen_at(&wt_thing[same[k]]);
        }
        x0 = x1 = at[0].x;
        z0 = z1 = at[0].z;
        for (k = 1; k < n; k++) {
            const AccTile *t = &at[k];

            x0 = t->x < x0 ? t->x : x0;
            x1 = t->x > x1 ? t->x : x1;
            z0 = t->z < z0 ? t->z : z0;
            z1 = t->z > z1 ? t->z : z1;
        }
        for (k = 0; k < n; k++) {
            const AccTile *t = &at[k];
            const int wide = x1 - x0, deep = z1 - z0;
            /* thirds; an axis on which they hardly differ says nothing */
            const int px = wide < 3 && deep > wide ? 1 : wide == 0 ? 1 : (t->x - x0) * 3 < wide ? 0 : (t->x - x0) * 3 > 2 * wide ? 2 : 1;
            const int pz = deep < 3 && wide > deep ? 1 : deep == 0 ? 1 : (t->z - z0) * 3 < deep ? 0 : (t->z - z0) * 3 > 2 * deep ? 2 : 1;

            place[k] = pz * 3 + px;
            for (m = 0; m < k; m++) {
                unlike &= place[m] != place[k];
            }
        }
        snprintf(base, sizeof base, "%s", wt_thing[i].name);
        for (k = 0; k < n; k++) {
            AccThing *t = &wt_thing[same[k]];
            int rank = 1;

            for (m = 0; m < n; m++) {
                const AccTile *o = &at[m];

                rank += o->x < at[k].x || (o->x == at[k].x && (o->z < at[k].z || (o->z == at[k].z && m < k)));
            }
            if (unlike) {
                snprintf(t->name, sizeof t->name, "%.60s, %s", base, ui_tr(words[place[k] / 3][place[k] % 3]));
            } else {
                snprintf(t->name, sizeof t->name, "%.60s, %s %d", base, ui_tr("number"), rank);
            }
        }
    }
}

/* Castelia's streets fill up with people who walk through and are gone at the
 * far end.  The zone's own people are in its file; these are not. */
static int walks_through(const WzZone *zone, const u8 *m)
{
    int i;

    for (i = 0; zone != NULL && i < zone->nnpc; i++) {
        if (rd16(zone->npc + i * WZ_NPC, MH_ID) == rd16(m, MM_OBJID)) {
            return 0;
        }
    }
    return zone != NULL && zone->zone >= 28 && zone->zone <= 40;
}

/* The three desks at the back of every Pokemon Center, by the
 * script their receptionists run: the same figure stands at each.  (Text 2 of
 * bank 23 is "Union Room", in every language.) */
static const char *desk_word(u32 script)
{
    return script == 2101u ? ui_game_line(2, 23, 2) : script == 10100u ? ui_tr("Wi-Fi Club") : script == 10105u ? ui_tr("Global Terminal") : NULL;
}

u32 wl_figure_key(int zone, int number)
{
    return KEY(KEY_PERSON, zone, number);
}

static void add_people(int zone)
{
    void *work = wz_event_work();
    const u8 *buf;
    int n, i, home, seen = 0, hides = 0;
    const int leader = wl_figure(zone, &home);
    AccTile hidden;

    buf = wt_mmdl_buffer(&n);
    for (i = 0; buf != NULL && i < n; i++) {
        const u8 *m = buf + (u32)i * MM_SIZE;
        const u32 st = rd32(m, MM_STATUS), event = rd16(m, MM_EVENT);
        u32 code = rd16(m, MM_CODE);
        char name[96];
        AccThing *t;
        int kind, player = ACC_NO_PLAYER, trainer = 0;

        if (leader >= 0 && home == zone && (st & ST_USE) != 0u && (int)rd16(m, MM_ZONE) == zone && rd16(m, MM_OBJID) == (u32)leader) {
            /* the Leader, whom a dragon can hide */
            hidden.map = wm_map_id();
            hidden.x = (s16)rds16(m, MM_NOWX);
            hidden.z = (s16)rds16(m, MM_NOWX + 4u);
            hidden.h = wt_height(rds32(m, MM_POS + 4u));
            hides = 1;
        }
        /* (a floating stone is drawn by the cave's own code, and its figure is not) */
        if ((st & ST_USE) == 0u || ((st & ST_VANISH) != 0u && !wt_is_stone(m)) || m == wt_me || (int)rd16(m, MM_ZONE) != zone) {
            continue;
        }
        if (wo_is_avatar(rd16(m, MM_OBJID))) {
            continue;               /* another player: wo_fill, by name */
        }
        if (ov010_FLDMMDL_GetEventWorkObjCode != NULL && work != NULL) {
            code = ov010_FLDMMDL_GetEventWorkObjCode(work, code);
        }
        kind = wn_object(code, name, (int)sizeof name);
        if (wt_is_stone(m)) {
            kind = WN_BOULDER;
            snprintf(name, sizeof name, "%s", ui_tr("floating stone"));
        }
        if (kind == WN_NOTHING) {
            nav_trace("not told: a figure of look %u at %d %d", (unsigned)code, rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u));
            continue;
        }
        if (kind == WN_PERSON && rd16(m, MM_TYPE) != 0u) {
            char cls[96];

            if (wn_trainer(event, cls, (int)sizeof cls)) {
                snprintf(name, sizeof name, "%s", cls);
                trainer = 1;
            }
        }
        if (kind == WN_PERSON) {
            char who[64];

            if (wn_character(zone, (int)rd16(m, MM_OBJID), code, who, (int)sizeof who)) {
                snprintf(name, sizeof name, "%s", who);
            }
        }
        if (kind == WN_PERSON && wo_name_at(zone, rd16(m, MM_OBJID), rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u))[0] != '\0') {
            snprintf(name, sizeof name, "%s", wo_name_at(zone, rd16(m, MM_OBJID), rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u)));
            player = ACC_PLAYER_FIGURE;
        }
        if (kind == WN_PERSON && desk_word(event) != NULL) {
            const size_t at = strlen(name);

            snprintf(name + at, sizeof name - at, ", %s", desk_word(event));
        }
        t = add(kind == WN_ITEM ? ACC_C_ITEM : kind == WN_TREE || kind == WN_BOULDER ? ACC_C_OBSTACLE : kind == WN_THING ? ACC_C_SIGN : ACC_C_PERSON,
                wt_figure_key(m), rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u), rds32(m, MM_POS + 4u));
        if (t == NULL) {
            return;
        }
        if (t->category == ACC_C_OBSTACLE && !wt_is_stone(m)) {
            t->state = kind == WN_TREE ? needs(ACC_MOVE_CUT) : code == 0x2003u || code == 0x2005u ? needs(ACC_MOVE_STRENGTH) : NULL;
        }
        t->player = player;
        t->creature = kind == WN_POKEMON;
        t->passing = kind == WN_PERSON && walks_through(wz_get(zone), m);
        if ((st & ST_RAIL) != 0u && wr_figure(m, &t->at)) {
            t->far = 0;
            snprintf(t->name, sizeof t->name, "%s", name);
            continue;                   /* on a line: no tile of the grid */
        }
        if (leader >= 0 && t->key == KEY(KEY_PERSON, home, leader)) {
            wl_name(zone, name, (int)sizeof name);
            t->leader = wl_away(zone) ? ACC_LEADER_GONE : ACC_LEADER_HERE;
            t->state = wl_away(zone) ? ui_tr("not here now") : NULL;
            seen = 1;
        }
        snprintf(t->name, sizeof t->name, "%s", name);
        t->turned = trainer && t->leader == ACC_NOT_LEADER ? (int)(rd16(m, MM_DIR) & 3u) + 1 : 0;
        t->w = (int)rd8(m, MM_WIDE) > 1 ? (int)rd8(m, MM_WIDE) : 1;
        t->d = (int)rd8(m, MM_DEEP) > 1 ? (int)rd8(m, MM_DEEP) : 1;
        t->at.z = (s16)(t->at.z - t->d + 1);
        if (kind == WN_BOULDER && t->w == 2 && t->d == 2 && wb_in_hole(t)) {
            t->state = ui_tr("in the hole");
        }
    }
    if (leader >= 0 && !seen && wt_nthing < THINGS && wl_thing(zone, KEY(KEY_PERSON, home, leader), hides ? &hidden : NULL, &wt_thing[wt_nthing])) {
        wt_nthing++;
    }
}

/* "needs Cut", while nobody in the party knows it. */
static const char *needs(int move)
{
    static char word[ACC_MOVE_DIVE + 1][80];
    char *w = word[move];
    int known;
    const char *name = acc_world_field_move(move, &known);

    if (known || name[0] == '\0') {
        return NULL;
    }
    snprintf(w, sizeof word[0], ui_trf("needs %s"), name);
    return w;
}

/* What the Dowsing Machine points at: a side, and a place once it has marked it. */
static void add_hidden(const AccPlayer *me)
{
    const int rods = acc_world_rods();
    AccTile spot = me->at;
    AccThing *t;

    if (rods < ACC_RODS_POINT) {
        return;
    }
    if (rods == ACC_RODS_MARKED) {
        (void)acc_world_rods_maybe(0, &spot);
    }
    t = add(ACC_C_ITEM, ACC_KEY_HIDDEN, spot.x, spot.z, me->at.h * 0x1000);
    if (t != NULL) {
        snprintf(t->name, sizeof t->name, "%s", ui_tr("hidden item"));
        t->nowhere = rods == ACC_RODS_POINT || (me->at.map & ACC_MAP_CURVED) != 0;
        t->state = rods == ACC_RODS_POINT ? acc_world_rods_word(-1) : t->nowhere ? ui_tr("here") : NULL;
    }
}

/* The dark patches in Undella Bay: on them A dives to the ruins below. */
static void add_dives(const AccPlayer *me)
{
    const u8 *table = &bw_dsref_ov021_gZoneAreaTable != NULL ? (const u8 *)bw_dsref_ov021_gZoneAreaTable : NULL;
    int i;

    for (i = 0; table != NULL && i < 4 && (me->at.map & ACC_MAP_CURVED) == 0; i++) {
        const u8 *row = table + 8 * i;
        AccThing *t = rd16(row, 0) == (u32)me->zone ? add(ACC_C_CONNECTION, ACC_KEY_DIVE + (u32)i, (int)rd16(row, 2), (int)rd16(row, 4), me->at.h * 0x1000) : NULL;

        if (t != NULL) {
            snprintf(t->name, sizeof t->name, "%s", ui_tr("dark water"));
            t->w = t->d = 3;
            t->step_on = 1;
            t->state = needs(ACC_MOVE_DIVE);
        }
    }
}

/* The story events of this map: marks the people and things that one waits
 * for, and adds the places where the player's step starts one. */
static void add_story(const WzZone *zone)
{
    StPlace place[16];
    const int people = wt_nthing;
    int i, k, n;

    for (i = 0; zone != NULL && i < people; i++) {
        AccThing *t = &wt_thing[i];
        const u32 kind = t->key & 0xFFFF0000u, number = t->key & 0xFFFFu;

        if (t->leader != ACC_NOT_LEADER) {
            t->story = t->leader != ACC_LEADER_GONE ? st_waits(zone->zone, 0, 1) : 0;
        } else if (kind == KEY(KEY_SIGN, zone->zone, 0) && (int)number < zone->nbg) {
            t->story = st_waits(zone->zone, rd16(zone->bg + number * WZ_BG, BG_SCRIPT), 0);
        } else if (kind == KEY(KEY_PERSON, zone->zone, 0)) {
            for (k = 0; k < zone->nnpc && rd16(zone->npc + k * WZ_NPC, MH_ID) != number; k++) {
            }
            t->story = k < zone->nnpc ? st_waits(zone->zone, rd16(zone->npc + k * WZ_NPC, MH_EVENT), 0) : 0;
        }
    }
    n = zone != NULL ? st_places(zone->zone, place, 16) : 0;
    for (i = 0; i < n; i++) {
        const StPlace *s = &place[i];
        AccThing *t = s->line >= 0 ? add_curved(ACC_C_STORY, KEY(KEY_STORY, zone->zone, s->number), s->line, s->x, s->z)
                                   : add(ACC_C_STORY, KEY(KEY_STORY, zone->zone, s->number), s->x, s->z, s->y * 0x1000);

        if (t == NULL) {
            return;
        }
        t->w = s->w > 0 ? s->w : 1;
        t->d = s->d > 0 ? s->d : 1;
        t->step_on = 1;
        t->story = s->group;
        snprintf(t->name, sizeof t->name, "%s", ui_tr("story event"));
        for (k = 0; s->who >= 0 && k < people; k++) {
            /* named by whom it is about, when they stand there for all to see */
            const AccThing *p = &wt_thing[k];
            const int near = s->line >= 0 ? 0 : 10;

            if (p->key == KEY(KEY_PERSON, zone->zone, s->who) && !p->far && p->at.x >= t->at.x - near && p->at.x < t->at.x + t->w + near
                && p->at.z >= t->at.z - near && p->at.z < t->at.z + t->d + near) {
                snprintf(t->name, sizeof t->name, "%s, %.70s", ui_tr("story event"), p->name);
            }
        }
    }
}

static int walkable(int x, int z, s32 y)
{
    WmHit h;

    return wm_near(x, z, y, &h) && !wm_blocked(h.attr) && h.height - y < HEIGHT_MAX && y - h.height < HEIGHT_MAX;
}

/* One thing often has a record on each of its tiles.  1: tile (x, z), the
 * record `b`, belongs to a sign that is listed already. */
static int same_sign(const WzZone *zone, const u8 *b, int along, int across, int line)
{
    int i;

    for (i = 0; i < wt_nthing; i++) {
        AccThing *t = &wt_thing[i];
        const u8 *o;
        const int curved = (t->at.map & ACC_MAP_CURVED) != 0;

        if ((t->key & 0xFFFF0000u) != KEY(KEY_SIGN, zone->zone, 0) || curved != (line >= 0) || (curved && t->at.h != line)) {
            continue;
        }
        o = zone->bg + (t->key & 0xFFFFu) * WZ_BG;
        if (rd16(o, BG_SCRIPT) != rd16(b, BG_SCRIPT) || rd16(o, BG_DIR) != rd16(b, BG_DIR) || (!curved && rd32(o, BG_Y) != rd32(b, BG_Y))
            || along < t->at.x - 1 || along > t->at.x + t->w || across < t->at.z - 1 || across > t->at.z + t->d) {
            continue;
        }
        if (across == t->at.z && t->d == 1 && (along == t->at.x - 1 || along == t->at.x + t->w)) {
            t->at.x = (s16)(along < t->at.x ? along : t->at.x);
            t->w++;
        } else if (along == t->at.x && t->w == 1 && (across == t->at.z - 1 || across == t->at.z + t->d)) {
            t->at.z = (s16)(across < t->at.z ? across : t->at.z);
            t->d++;
        }
        return 1;                       /* (a corner of it that no rectangle takes in) */
    }
    return 0;
}

static void add_signs(const WzZone *zone)
{
    int i;

    for (i = 0; zone != NULL && i < zone->nbg; i++) {
        const u8 *b = zone->bg + i * WZ_BG;
        const int x = rds32(b, BG_X), z = rds32(b, BG_Z);
        const s32 y = rds32(b, BG_Y) * 0x1000;
        AccThing *t, own;
        int known;

        if (rd16(b, BG_TYPE) == BG_HIDDEN) {
            continue;
        }
        if (rd16(b, BG_POSTYPE) == 1u ? same_sign(zone, b, (int)rd16(b, 10), rds16(b, 12), (int)rd16(b, 8)) : same_sign(zone, b, x, z, -1)) {
            continue;
        }
        if (rd16(b, BG_POSTYPE) == 1u) {
            t = add_curved(ACC_C_SIGN, KEY(KEY_SIGN, zone->zone, i), (int)rd16(b, 8), (int)rd16(b, 10), rds16(b, 12));
            if (t == NULL) {
                return;
            }
            wp_sign(zone->zone, rd16(b, BG_SCRIPT), rd16(b, BG_TYPE), t->name, (int)sizeof t->name);
            continue;
        }
        known = wg_sign(zone->zone, rd16(b, BG_SCRIPT), x, z, rds32(b, BG_Y), &own);
        if (known < 0) {
            continue;
        }
        t = add(ACC_C_SIGN, KEY(KEY_SIGN, zone->zone, i), x, z, y);
        if (t == NULL) {
            return;
        }
        t->state = wg_sign_state(zone->zone, rd16(b, BG_SCRIPT));
        /* the sides it answers to: EVENTDATA_SYSTEM_SearchBgEventScriptId */
        switch (rd16(b, BG_DIR)) {
        case 0: t->faces = ACC_DOWN; break;
        case 1: t->faces = ACC_LEFT; break;
        case 2: t->faces = ACC_RIGHT; break;
        case 3: t->faces = ACC_UP; break;
        case 5: t->faces = walkable(x - 1, z, y) ? ACC_LEFT : ACC_RIGHT; break;
        case 6: t->faces = walkable(x, z + 1, y) ? ACC_DOWN : ACC_UP; break;
        default: break;
        }
        if (known > 0) {
            snprintf(t->name, sizeof t->name, "%s", own.name);
            t->w = own.w;
            t->state = own.state;
            t->later = own.later;
            t->machine = own.machine;
            t->to_zone = own.machine == ACC_MACHINE_LEVER ? own.to_zone : -1;
            continue;
        }
        {
            /* a record on a shelf or a machine: that is what it looks like */
            WmHit h;
            int below;
            const char *what = wm_near(x, z, y, &h) ? wn_furniture(WM_TERRAIN(h.attr), &below) : NULL;

            if (what != NULL) {
                snprintf(t->name, sizeof t->name, "%s", what);
                continue;
            }
        }
        wp_sign(zone->zone, rd16(b, BG_SCRIPT), rd16(b, BG_TYPE), t->name, (int)sizeof t->name);
    }
}

/* A trainer stands within a few tiles of this one and faces it.  Only what is seen: how far
 * each of them really looks (their param0, 1 to 7) and who has fought already is not. */
#define LOOKS_FAR 5

static int watched(const AccTile *t)
{
    static struct { s16 x, z, h, dir; } eye[80];
    static int n;
    static u32 at_frame = ~0u;
    int i, count;

    if (at_frame != wt_frame) {
        const u8 *buf = wt_mmdl_buffer(&count);

        at_frame = wt_frame;
        n = 0;
        for (i = 0; buf != NULL && i < count && n < 80; i++) {
            const u8 *m = buf + (u32)i * MM_SIZE;
            const u32 event = rd16(m, MM_EVENT);

            if ((rd32(m, MM_STATUS) & ST_USE) == 0u || (rd32(m, MM_STATUS) & ST_VANISH) != 0u || rd16(m, MM_TYPE) == 0u || event < 3000u || event >= 7000u) {
                continue;
            }
            eye[n].x = (s16)rds16(m, MM_NOWX);
            eye[n].z = (s16)rds16(m, MM_NOWX + 4u);
            eye[n].h = wt_height(rds32(m, MM_POS + 4u));
            eye[n++].dir = (s16)(rd16(m, MM_DIR) & 3u);
        }
    }
    for (i = 0; i < n; i++) {
        const int dx = t->x - eye[i].x, dz = t->z - eye[i].z;
        const int ahead = dx * wt_dx[eye[i].dir] + dz * wt_dz[eye[i].dir], beside = dx * wt_dz[eye[i].dir] + dz * wt_dx[eye[i].dir];

        if (abs(eye[i].h - t->h) < 16 && beside == 0 && ahead > 0 && ahead <= LOOKS_FAR) {
            return 1;
        }
    }
    return 0;
}

u32 acc_world_risk(const AccTile *t)
{
    u32 risk = 0;

    if (!wt_refresh() || t->map != wm_map_id()) {
        return 0;
    }
    if (acc_world_patch_at(t) >= 0) {
        risk |= ACC_RISK_WILD;
    }
    if (watched(t)) {
        risk |= ACC_RISK_TRAINER;
    }
    if (wm_zone_at(t->x, t->z) != (int)ov021_FIELDMAP_GetZoneId(wm_field())) {
        risk |= ACC_RISK_ZONE;
    }
    return risk;
}

/* The lines where the player walks into the next zone: a run of tiles that
 * can be crossed is one exit, at its middle, on the far side. */
#define BORDERS 48
static AccThing g_border[BORDERS];
static struct { int dir, water, n; AccTile first, last; } g_run[BORDERS];
static int g_nborder;

static int crosses(int x, int z, int dir, AccTile *to)
{
    WmHit h[16];
    const int n = wm_hits(x, z, h);
    int i;

    for (i = 0; i < n; i++) {
        AccTile at;
        AccStep s;

        if (wm_blocked(h[i].attr)) {
            continue;
        }
        at.map = wm_map_id();
        at.x = (s16)x;
        at.z = (s16)z;
        at.h = wt_height(h[i].height);
        acc_world_step(&at, dir, (h[i].attr & WM_WATER) != 0u ? ACC_ON_WATER : ACC_ON_FOOT, &s);
        if (s.kind == ACC_STEP_OK || s.kind == ACC_STEP_BLOCKED || s.kind == ACC_STEP_LEDGE) {
            *to = s.to;
            return (h[i].attr & WM_WATER) != 0u ? 2 : 1;
        }
    }
    return 0;
}

static void add_run(int zone, int next, int dir, const AccTile *run, int n, int water)
{
    AccThing *t;
    const char *name = acc_world_zone_name(next);

    int i;

    if (n <= 0 || name[0] == 0) {
        return;
    }
    for (i = 0; i < g_nborder; i++) {
        /* the same line, cut by the edge of a map block */
        if (g_border[i].to_zone == next && g_run[i].dir == dir && g_run[i].water == water
            && abs(g_run[i].last.x - run[0].x) + abs(g_run[i].last.z - run[0].z) <= 3) {
            g_run[i].last = run[n - 1];
            if (n > g_run[i].n) {
                g_run[i].n = n;
                g_border[i].at = run[n / 2];
            }
            return;
        }
    }
    if (g_nborder >= BORDERS) {
        return;
    }
    g_run[g_nborder].dir = dir;
    g_run[g_nborder].water = water;
    g_run[g_nborder].n = n;
    g_run[g_nborder].first = run[0];
    g_run[g_nborder].last = run[n - 1];
    t = &g_border[g_nborder];
    memset(t, 0, sizeof *t);
    t->category = wp_exit_kind(zone, next);
    t->at = run[n / 2];
    t->w = t->d = 1;
    t->faces = -1;
    t->step_on = 1;
    t->to_zone = next;
    t->key = KEY(KEY_BORDER, zone, (run[0].x + run[0].z * 7 + dir * 4001) & 0xFFFF);
    snprintf(t->name, sizeof t->name, water ? "%s, %s" : "%s", name, ui_tr("by water"));
    g_nborder++;
}

static void find_borders(int zone)
{
    static AccTile run[32];
    int w, d, bx, bz, dir, i;

    g_nborder = 0;
    if (!wm_zoned()) {
        return;
    }
    wm_size(&w, &d);
    for (bz = 0; bz < d; bz += 32) {
        for (bx = 0; bx < w; bx += 32) {
            if (wm_zone_at(bx, bz) != zone) {
                continue;
            }
            for (dir = 0; dir < 4; dir++) {
                const int next = wm_zone_at(bx + 32 * wt_dx[dir], bz + 32 * wt_dz[dir]);
                int n = 0, gap = 0, was = 0;

                if (next < 0 || next == zone) {
                    continue;
                }
                for (i = 0; i <= 32; i++) {
                    const int x = dir == ACC_LEFT ? bx : dir == ACC_RIGHT ? bx + 31 : bx + i;
                    const int z = dir == ACC_UP ? bz : dir == ACC_DOWN ? bz + 31 : bz + i;
                    AccTile to;
                    const int c = i < 32 ? crosses(x, z, dir, &to) : 0;

                    if (c != 0 && (n == 0 || c == was)) {
                        run[n++] = to;
                        was = c;
                        gap = 0;
                    } else if (n > 0 && (++gap > 2 || i == 32 || c != 0)) {
                        add_run(zone, next, dir, run, n, was == 2);
                        n = gap = 0;
                        if (c != 0) {
                            run[n++] = to;
                            was = c;
                        }
                    }
                }
            }
        }
    }
}

/* PCs, televisions, shelves: tiles of the ground that answer to A.  Tiles
 * side by side with one word are one thing. */
#define FURNITURE 48
static AccThing g_piece[FURNITURE];
static int g_npiece;

/* Can anybody use the tile: is there floor on a side it answers to, and no
 * sign record on it, which the game asks first? */
static int usable(int x, int z, s32 y, int below, const WzZone *zone)
{
    int i;

    for (i = 0; zone != NULL && i < zone->nbg; i++) {
        const u8 *b = zone->bg + i * WZ_BG;

        if (rd16(b, BG_TYPE) != BG_HIDDEN && rd16(b, BG_POSTYPE) != 1u && rds32(b, BG_X) == x && rds32(b, BG_Z) == z) {
            return 0;
        }
    }
    return walkable(x, z + 1, y) || (!below && (walkable(x, z - 1, y) || walkable(x - 1, z, y) || walkable(x + 1, z, y)));
}

static void find_furniture(int zone)
{
    const WzZone *records = wz_get(zone);
    int w, d, x, z, i;

    g_npiece = 0;
    wm_size(&w, &d);
    for (z = 0; z < d; z++) {
        for (x = 0; x < w; x++) {
            WmHit h[16];
            int n, below;
            const char *name = NULL;
            AccThing *t;

            if (x % 32 == 0 && wm_zone_at(x, z) != zone) {
                x += 31;
                continue;
            }
            n = wm_hits(x, z, h);
            for (i = 0; i < n && name == NULL; i++) {
                name = wn_furniture(WM_TERRAIN(h[i].attr), &below);
            }
            if (name == NULL || g_npiece >= FURNITURE || !usable(x, z, h[i - 1].height, below, records)) {
                continue;
            }
            t = g_npiece > 0 ? &g_piece[g_npiece - 1] : NULL;
            if (t != NULL && t->at.z == z && t->at.x + t->w == x && strcmp(t->name, name) == 0) {
                t->w++;
                continue;
            }
            t = &g_piece[g_npiece++];
            memset(t, 0, sizeof *t);
            t->category = ACC_C_SIGN;
            t->at.map = wm_map_id();
            t->at.x = (s16)x;
            t->at.z = (s16)z;
            t->at.h = wt_height(h[i - 1].height);
            t->w = t->d = 1;
            t->faces = below ? ACC_DOWN : -1;
            t->to_zone = -1;
            t->key = KEY(KEY_PIECE, zone, x + z * 251);
            snprintf(t->name, sizeof t->name, "%s", name);
        }
    }
}

#define REACH 24
#define SPAN  (2 * REACH + 1)
#define NODES 1500
static AccThing g_place[4];
static int g_nplace;

static void place(int kind, const char *name, const AccTile *at, int faces, int step_on)
{
    AccThing *t = &g_place[g_nplace++];

    memset(t, 0, sizeof *t);
    t->category = ACC_C_PLACE;
    snprintf(t->name, sizeof t->name, "%s", name);
    t->at = *at;
    t->w = t->d = 1;
    t->faces = faces;
    t->step_on = step_on;
    t->to_zone = -1;
    t->key = KEY(KEY_PLACE, 0, kind);
}

static void find_places(const AccPlayer *me)
{
    static AccTile queue[NODES];
    static s16 seen[SPAN * SPAN][2];
    int head = 0, tail = 0, found = 0, i, dir;

    g_nplace = 0;
    for (i = 0; i < SPAN * SPAN; i++) {
        seen[i][0] = seen[i][1] = 0x7FFF;
    }
    seen[REACH * SPAN + REACH][0] = me->at.h;
    queue[tail++] = me->at;
    while (head < tail && found != 13) {
        const AccTile at = queue[head++];
        WmHit h;

        if (!wm_near(at.x, at.z, at.h * 0x1000, &h)) {
            continue;
        }
        if (head > 1) {
            const u32 bits = wm_terrain_bits(h.attr);

            if ((bits & (ACC_T_GRASS | ACC_T_DARK)) != 0u && (found & 1) == 0 && acc_world_patch_at(&at) < 0) {
                found |= 1;
                place(1, (bits & ACC_T_DARK) != 0u ? ui_tr("dark grass") : ui_tr("tall grass"), &at, -1, 1);
            }
        }
        for (dir = 0; dir < 4; dir++) {
            AccStep s;
            s16 *was;

            acc_world_step(&at, dir, me->how, &s);
            if (s.kind == ACC_STEP_NO) {
                WmHit n;

                if (me->how != ACC_ON_WATER && (found & 4) == 0 && wm_near(at.x + wt_dx[dir], at.z + wt_dz[dir], h.height, &n)
                    && !wm_blocked(n.attr) && (n.attr & WM_WATER) != 0u) {
                    AccTile w = at;

                    w.x = (s16)(w.x + wt_dx[dir]);
                    w.z = (s16)(w.z + wt_dz[dir]);
                    w.h = wt_height(n.height);
                    if (acc_world_patch_at(&w) < 0) {
                        found |= 4;
                        place(3, ui_tr("water"), &w, dir ^ 1, 0);
                    }
                }
                continue;
            }
            if (s.kind == ACC_STEP_LEDGE && s.cost > 1 && abs(s.to.x - at.x) + abs(s.to.z - at.z) == 2 && (found & 8) == 0) {
                AccTile l = at;

                l.x = (s16)(l.x + wt_dx[dir]);
                l.z = (s16)(l.z + wt_dz[dir]);
                found |= 8;
                place(4, ui_tr("ledge"), &l, dir ^ 1, 0);
            }
            if (s.kind == ACC_STEP_WARP || s.kind == ACC_STEP_BLOCKED || tail >= NODES || abs(s.to.x - me->at.x) > REACH
                || abs(s.to.z - me->at.z) > REACH) {
                continue;
            }
            was = seen[(s.to.z - me->at.z + REACH) * SPAN + s.to.x - me->at.x + REACH];
            if (was[0] == s.to.h || was[1] == s.to.h) {
                continue;
            }
            was[was[0] != 0x7FFF] = s.to.h;
            queue[tail++] = s.to;
        }
    }
}

void acc_world_find_places(void)    /* test/world_trace.c times it */
{
    AccPlayer me;

    if (acc_world_player(&me)) {
        find_places(&me);
    }
}

/* A trainer turns without a step, and no list is made anew for that: the way
 * they face now goes into the one there is. */
static void turn_people(void)
{
    static u32 frame;
    const u8 *buf;
    int n, i, k;

    if (frame == bw_input_frame_number() || (buf = wt_mmdl_buffer(&n)) == NULL) {
        return;
    }
    frame = bw_input_frame_number();
    for (k = 0; k < wt_nthing; k++) {
        for (i = 0; wt_thing[k].turned > 0 && i < n; i++) {
            const u8 *m = buf + (u32)i * MM_SIZE;

            if (wt_figure_key(m) == wt_thing[k].key) {
                wt_thing[k].turned = (int)(rd16(m, MM_DIR) & 3u) + 1;
                break;
            }
        }
    }
}

int acc_world_things(void)
{
    static u32 at_frame = ~0u, at_change, border_change;
    static int border_zone = -1;
    static AccTile place_at;
    static u32 place_change, had_spot;
    AccThing wonder;
    u32 spot;
    AccPlayer me;
    const WzZone *zone;
    int i;

    if (!acc_world_player(&me)) {
        wt_nthing = 0;
        return 0;
    }
    if (at_frame == wt_frame && wt_nthing > 0) {
        return wt_nthing;
    }
    at_frame = wt_frame;
    if (border_zone != me.zone || border_change != wm_change()) {
        border_zone = me.zone;
        find_borders(me.zone);
        find_furniture(me.zone);
        ww_build(me.zone);
        wy_build(me.zone);
        border_change = wm_change();
        at_change = 0;
    }
    if (me.grid && (me.at.map & ACC_MAP_CURVED) == 0 && !me.moving && (memcmp(&place_at, &me.at, sizeof place_at) != 0 || place_change != wm_change())) {
        place_at = me.at;
        find_places(&me);
        place_change = wm_change();
        at_change = 0;
    }
    spot = acc_world_phenomenon(&wonder) ? wonder.key : 0u;
    if (at_change == wt_change && spot == had_spot && wt_nthing > 0) {
        turn_people();
        return wt_nthing;
    }
    had_spot = spot;
    at_change = wt_change;
    wt_nthing = 0;
    zone = wz_get(me.zone);
    add_exits(zone);
    for (i = 0; i < g_nborder && wt_nthing < THINGS; i++) {
        g_border[i].far = !wm_loaded(g_border[i].at.x, g_border[i].at.z);
        wt_thing[wt_nthing++] = g_border[i];
    }
    join_doors();
    tell_apart();
    for (i = 0; i < wy_count() && wt_nthing < THINGS; i++) {
        wy_thing(i, &wt_thing[wt_nthing++]);
    }
    if (spot != 0u && wt_nthing < THINGS) {
        wt_thing[wt_nthing++] = wonder;
    }
    for (i = 0; (me.at.map & ACC_MAP_CURVED) == 0 && i < ww_count() && wt_nthing < THINGS; i++) {
        ww_patch(i, me.at.x, me.at.z, &wt_thing[wt_nthing++]);
    }
    wt_nthing += wo_fill(me.zone, (me.at.map & ACC_MAP_CURVED) != 0, rds32(wt_me, MM_POS + 4u), &wt_thing[wt_nthing], THINGS - wt_nthing);
    add_people(me.zone);
    add_signs(zone);
    add_story(zone);
    add_hidden(&me);
    add_dives(&me);
    wt_nthing += wg_fill(me.zone, &wt_thing[wt_nthing], THINGS - wt_nthing);
    for (i = 0; i < g_npiece && wt_nthing < THINGS; i++) {
        g_piece[i].far = !wm_loaded(g_piece[i].at.x, g_piece[i].at.z);
        wt_thing[wt_nthing++] = g_piece[i];
    }
    for (i = 0; (me.at.map & ACC_MAP_CURVED) == 0 && i < g_nplace && wt_nthing < THINGS; i++) {
        wt_thing[wt_nthing++] = g_place[i];
    }
    return wt_nthing;
}

const AccThing *acc_world_thing(int i)
{
    return i >= 0 && i < wt_nthing ? &wt_thing[i] : NULL;
}

void acc_world_was_read(u32 key)
{
    const WzZone *zone = (key & 0xF0000000u) == KEY_SIGN ? wz_get((int)(key >> 16 & 0xFFFu)) : NULL;

    if (zone != NULL && (int)(key & 0xFFFFu) < zone->nbg) {
        wg_was_read(zone->zone, rd16(zone->bg + (key & 0xFFFFu) * WZ_BG, BG_SCRIPT));
    }
}

int wl_shelf(const AccThing *t, unsigned script)
{
    const WzZone *zone = (t->key & 0xF0000000u) == KEY_SIGN ? wz_get((int)(t->key >> 16 & 0xFFFu)) : NULL;

    return zone != NULL && (int)(t->key & 0xFFFFu) < zone->nbg && rd16(zone->bg + (t->key & 0xFFFFu) * WZ_BG, BG_SCRIPT) == script;
}

/* Where the exit's number leads: the same number's exit of the other zone
 * (its file; EVENTDATA_SYSTEM_GetConnectExitGridPos). */
int acc_world_exit_to(int i, AccTile *out)
{
    const AccThing *t = acc_world_thing(i);
    const WzZone *z;
    WzExit e, to;

    if (t == NULL || !acc_is_exit(t) || (t->key & 0xF0000000u) != KEY_EXIT) {
        return 0;
    }
    z = wz_get((int)(t->key >> 16 & 0xFFFu));
    if (!wz_exit(z, (int)(t->key & 0xFFFFu), &e)) {
        return 0;
    }
    if (e.index >= WZ_FALL) {
        out->map = wz_map_of(e.to_zone);
        out->x = (s16)e.fall_x;
        out->z = (s16)e.fall_z;
        out->h = (s16)e.fall_y;
        return 1;
    }
    if ((z = wz_get(e.to_zone)) == NULL || !wz_arrival(z, e.to_exit, &to)) {
        return 0;
    }
    out->map = wz_map_of(e.to_zone);
    if (to.rail) {
        out->map |= ACC_MAP_CURVED;
        out->x = (s16)(to.x + to.w / 2);
        out->z = (s16)(to.z + to.d / 2);
        out->h = (s16)to.line;
        return 1;
    }
    out->x = (s16)(to.x + (to.w > 1 ? to.w / 2 : 0));
    out->z = (s16)(to.z + (to.w <= 1 && to.d > 1 ? to.d / 2 : 0));
    out->h = (s16)to.y;
    return 1;
}

/* EIDOS_ACCESS_WORLD=zones: the exits, signs and patches of a zone from the
 * files (wm_offline), as acc_world_things would list them there. */
int acc_world_zone_list(int zone)
{
    const WzZone *z = wz_get(zone);
    int i, bodies = wt_nbody;

    wt_nbody = 0;                    /* the people here are not there */
    wt_nthing = 0;
    add_exits(z);
    find_borders(zone);
    for (i = 0; i < g_nborder && wt_nthing < THINGS; i++) {
        wt_thing[wt_nthing++] = g_border[i];
    }
    join_doors();
    tell_apart();
    add_signs(z);
    ww_build(zone);
    for (i = 0; i < ww_count() && wt_nthing < THINGS; i++) {
        ww_patch(i, 0, 0, &wt_thing[wt_nthing++]);
    }
    wt_nbody = bodies;
    return wt_nthing;
}

/* EIDOS_ACCESS_WORLD=2: every figure the game has, told of or not. */
void acc_world_figures(void)
{
    int n, i;
    const u8 *buf = wt_mmdl_buffer(&n);

    for (i = 0; buf != NULL && i < n; i++) {
        const u8 *m = buf + (u32)i * MM_SIZE;

        if ((rd32(m, MM_STATUS) & ST_USE) != 0u) {
            fprintf(stderr, "world: figure %d status %08x id %u zone %u code %u type %u event %u at (%d, %d) place (%d, %d) h %d%s\n", i,
                    (unsigned)rd32(m, MM_STATUS), (unsigned)rd16(m, MM_OBJID), (unsigned)rd16(m, MM_ZONE), (unsigned)rd16(m, MM_CODE),
                    (unsigned)rd16(m, MM_TYPE), (unsigned)rd16(m, MM_EVENT), rds16(m, MM_NOWX), rds16(m, MM_NOWX + 4u),
                    (int)(rds32(m, MM_POS) >> 16), (int)(rds32(m, MM_POS + 8u) >> 16), (int)(rds32(m, MM_POS + 4u) >> 12), m == wt_me ? " the player" : "");
        }
    }
}

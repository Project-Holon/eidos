/*
 * engine/access/test/world_trace.c -- EIDOS_ACCESS_WORLD=1: what world.c knows, on
 * stderr, and a check of it: each real step of the player is held against the
 * step world.c foretold.
 *
 *   world: at ...      the player, on every new map or zone, with the list of
 *                      things and a small map ('.' reachable floor, ',' other
 *                      floor, '"' grass, '~' water, '#' solid, '=' ledge,
 *                      'E' exit, 'P' person, 'o' item, 'S' sign, '@' the player)
 *   world: step ok     the player did what was foretold
 *   world: MISMATCH    it did not
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../access.h"
#include "game_mem.h"
#include "game_state.h"
#include "input.h"
#include "port.h"
#include "../offsets.h"
#include "../world_map.h"

#define WEAK __attribute__((weak))

extern void *ov021_FIELDMAP_GetFieldPlayer(void *fieldMap) WEAK;
extern void *GAME_DATA_GetEventData(const void *gameData) WEAK;
extern void *ov021_FIELDMAP_GetEncount(void *fieldMap) WEAK;
extern void  ov021_EFFECT_ENCOUNT_CollectCandidates(void *encount, void *effectEncount) WEAK;
extern void  ov021_EFFECT_ENCOUNT_PickSpot(void *encount, void *effectEncount) WEAK;
extern u64   OS_GetTick(void) WEAK;
extern void *GAME_DATA_GetMyStatus(const void *gameData) WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) WEAK;
void acc_world_find_places(void);
void nav_tour_tick(void);
void nav_sweep_tick(void);
extern void *ov021_FIELDMAP_GetCamera(void *fieldMap) WEAK;
extern u16  *ov021_FIELD_CAMERA_GetViewYawPtr(void *camera) WEAK;
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) WEAK;
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) WEAK;
extern void  ov010_EVENT_TRAINER_SetDefeatedFlag(char *flagSet, unsigned flagOffset) WEAK;
extern const char *ui_getenv(const char *name) WEAK;
extern void  eidos_ui_press(u32 keys, u32 frames) WEAK;

static const char *const k_dir[4] = { "up", "down", "left", "right" };
static const char *const k_step[6] = { "no", "ok", "ledge", "slide", "warp", "blocked" };
static const char *const k_cat[ACC_CATEGORIES] = { "door", "connection", "person", "item", "sign", "wild", "obstacle", "place", "story" };

#define RX 24
#define RZ 14

static void dump(const AccPlayer *p)
{
    static char pic[2 * RZ + 1][2 * RX + 2];
    static s16 seen[2 * RZ + 1][2 * RX + 1];
    static AccTile queue[(2 * RZ + 1) * (2 * RX + 1)];
    int head = 0, tail = 0, x, z, i, dir, n = acc_world_things();
    const int curved = (p->at.map & ACC_MAP_CURVED) != 0;

    fprintf(stderr, "world: at map %d tile (%d, %d) height %d facing %s zone %d \"%s\" grid %d free %d how %d; %d things\n",
            (int)p->at.map, p->at.x, p->at.z, p->at.h, k_dir[p->dir], p->zone, acc_world_zone_name(p->zone), p->grid, p->free,
            p->how, n);
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        AccTile to;

        fprintf(stderr, "world:  %2d %-8s \"%s\" (%d, %d) h %d size %dx%d side %s%s%s key %08x", i, k_cat[t->category], t->name, t->at.x,
                t->at.z, t->at.h, t->w, t->d, t->faces >= 0 ? k_dir[t->faces] : "any", t->step_on ? " step on" : "",
                t->far ? " far" : "", (unsigned)t->key);
        if (acc_world_exit_to(i, &to)) {
            fprintf(stderr, " -> zone %d map %d (%d, %d) h %d", t->to_zone, (int)to.map, to.x, to.z, to.h);
        }
        fprintf(stderr, "\n");
    }
    if (curved) {
        return;                     /* no grid to draw */
    }
    for (z = 0; z <= 2 * RZ; z++) {
        for (x = 0; x <= 2 * RX; x++) {
            const int tx = p->at.x - RX + x, tz = p->at.z - RZ + z;
            WmHit h;
            u32 bits;

            seen[z][x] = 0x7FFF;
            if (!wm_near(tx, tz, p->at.h * 0x1000, &h)) {
                pic[z][x] = ' ';
                continue;
            }
            bits = wm_terrain_bits(h.attr);
            pic[z][x] = (bits & ACC_T_LEDGE) != 0u ? '=' : wm_blocked(h.attr) ? '#' : (bits & ACC_T_WATER) != 0u ? '~'
                      : (bits & ACC_T_GRASS) != 0u ? '"' : ',';
        }
        pic[z][2 * RX + 1] = 0;
    }
    queue[tail++] = p->at;
    seen[RZ][RX] = p->at.h;
    while (head < tail) {
        const AccTile at = queue[head++];

        for (dir = 0; dir < 4; dir++) {
            AccStep s;

            acc_world_step(&at, dir, p->how, &s);
            x = s.to.x - p->at.x + RX;
            z = s.to.z - p->at.z + RZ;
            if (s.kind == ACC_STEP_NO || s.kind == ACC_STEP_WARP || x < 0 || z < 0 || x > 2 * RX || z > 2 * RZ || seen[z][x] != 0x7FFF) {
                continue;
            }
            if (s.kind != ACC_STEP_BLOCKED) {
                seen[z][x] = s.to.h;
                queue[tail++] = s.to;
                if (pic[z][x] == ',' || pic[z][x] == '#') {
                    pic[z][x] = '.';
                }
            }
        }
    }
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        int a, b;

        for (a = 0; a < t->w; a++) {
            for (b = 0; b < t->d; b++) {
                x = t->at.x + a - p->at.x + RX;
                z = t->at.z + b - p->at.z + RZ;
                if (x >= 0 && z >= 0 && x <= 2 * RX && z <= 2 * RZ && t->category < ACC_C_PLACE && (t->category != ACC_C_WILD || t->special)) {
                    pic[z][x] = "EPoS!X"[t->category];
                }
            }
        }
    }
    pic[RZ][RX] = '@';
    for (z = 0; z <= 2 * RZ; z++) {
        fprintf(stderr, "world: %4d |%s|\n", p->at.z - RZ + z, pic[z]);
    }
}

/*
 * EIDOS_ACCESS_WORLD_GO="X:Z,E0,P2,R40": a test's walk, on this file's own
 * search over acc_world_step: to a tile; through exit 0 of the list; up to
 * thing 2 and against it; 40 pushes in random directions; S waits until the
 * player swims; Z319 until the player is in zone 319.
 */
#define GO_NODES 60000
#define GO_HASH  262144
static int go_way(const AccPlayer *p, const AccTile *want, int thing)
{
    static AccTile *q;
    static int *from, *hash;
    static u8 *by;
    int head = 0, tail = 0, dir, i;

    if (q == NULL) {
        q = malloc(GO_NODES * sizeof *q);
        from = malloc(GO_NODES * sizeof *from);
        by = malloc(GO_NODES);
        hash = malloc(GO_HASH * sizeof *hash);
    }
    if (q == NULL || from == NULL || by == NULL || hash == NULL) {
        return -1;
    }
    memset(hash, 0, GO_HASH * sizeof *hash);
    q[tail] = p->at;
    from[tail++] = -1;
    while (head < tail) {
        const AccTile at = q[head];

        for (dir = 0; dir < 4; dir++) {
            AccStep s;
            u32 h;

            acc_world_step(&at, dir, p->how, &s);
            if (s.kind == ACC_STEP_NO) {
                continue;
            }
            if (thing >= 0 ? s.thing == thing : s.kind != ACC_STEP_WARP && s.kind != ACC_STEP_BLOCKED && s.to.x == want->x && s.to.z == want->z) {
                int d = dir;

                for (i = head; from[i] >= 0; i = from[i]) {
                    d = by[i];
                }
                return d;
            }
            if (s.kind == ACC_STEP_WARP || s.kind == ACC_STEP_BLOCKED || tail >= GO_NODES) {
                continue;
            }
            h = ((u32)s.to.x * 73856093u ^ (u32)s.to.z * 19349663u ^ (u32)s.to.h * 83492791u) % GO_HASH;
            while (hash[h] != 0 && memcmp(&q[hash[h] - 1], &s.to, sizeof s.to) != 0) {
                h = (h + 1u) % GO_HASH;
            }
            if (hash[h] == 0) {
                hash[h] = tail + 1;
                q[tail] = s.to;
                from[tail] = head;
                by[tail++] = (u8)dir;
            }
        }
        head++;
    }
    return -1;
}

/* A test's walk meets no wild Pokemon (EncountData.enabled; the list of
 * patches is made before), with `trainers` nobody who wants to battle, and with
 * `light` no dark cave. */
static void quiet(int trainers, int light)
{
    void *gs = ui_game_system(), *gd = gs != NULL ? rdp(gs, GAMESYS_GAMEDATA) : NULL;
    u8 *ed = gd != NULL && GAME_DATA_GetEventData != NULL ? GAME_DATA_GetEventData(gd) : NULL;
    static int done;
    unsigned i;

    (void)acc_world_things();
    if (ed != NULL) {
        ed[0x3F] &= 0x7Fu;
    }
    if (light && acc_world_dark()) {
        u8 *flash = rdp(rdp(ui_game_field(), FIELD_MAPEFF), 0);     /* as after Flash */

        flash[FLASH_STATE] = 3;
    }
    for (i = 1; trainers && !done && wz_event_work() != NULL && ov010_EVENT_TRAINER_SetDefeatedFlag != NULL && i < 700u; i++) {
        ov010_EVENT_TRAINER_SetDefeatedFlag(wz_event_work(), i);
    }
    done |= trainers;
}

static void go(const AccPlayer *p)
{
    static const u32 key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    static const char *s;
    static int done = -1, begun, waited, left, rdir, stuck;
    static u32 seed = 12345u;
    static AccTile was;
    AccTile want;
    int dir = -1, x, z, n;

    if (done < 0) {
        s = ui_getenv("EIDOS_ACCESS_WORLD_GO");
        done = s == NULL;
    }
    if (done || eidos_ui_press == NULL || !p->free || p->moving) {
        return;
    }
    quiet(0, 0);
    if (++waited < 40) {
        return;                     /* the fade and the place's name */
    }
    if (memcmp(&was, &p->at, sizeof was) != 0) {
        was = p->at;
        stuck = 0;
    } else {
        stuck++;
    }
    if (*s == 0) {
        fprintf(stderr, "world: go: done at (%d, %d)\n", p->at.x, p->at.z);
        done = 1;
        return;
    }
    want = p->at;
    if (*s == 'R') {
        if (!begun) {
            left = atoi(s + 1);
            begun = 1;
            stuck = 0;
            rdir = -1;
        }
        if (rdir < 0 || stuck == 0 || stuck > 14) {
            left--;
            seed = seed * 1103515245u + 12345u;
            if (rdir < 0 || stuck > 14 || (seed >> 16) % 5u == 0u) {
                rdir = (int)(seed >> 18) & 3;
            }
            stuck = 1;
        }
        dir = left > 0 ? rdir : -1;
    } else if (*s == 'Z') {
        if (p->zone != atoi(s + 1)) {
            return;                 /* a test's warp is still to come */
        }
    } else if (*s == 'S') {
        /* until the player swims: the steps file presses A at the water */
        if (p->how != ACC_ON_WATER) {
            return;
        }
    } else if (*s == 'E' || *s == 'P') {
        n = atoi(s + 1);
        if (!begun) {
            begun = 1;
            want.map = p->at.map;
            left = p->at.map;
            acc_world_things();
            fprintf(stderr, "world: go: to %s\n", acc_world_thing(n) != NULL ? acc_world_thing(n)->name : "nothing");
        }
        if (left == p->at.map && !(*s == 'P' && stuck > 40)) {
            acc_world_things();
            if (acc_world_thing(n) != NULL && acc_world_thing(n)->step_on && acc_world_thing(n)->faces < 0) {
                want = acc_world_thing(n)->at;
                n = -1;
            }
            if (n >= 0 || want.x != p->at.x || want.z != p->at.z) {
                dir = go_way(p, &want, n);
            }
            if (dir < 0) {
                fprintf(stderr, "world: go: no way to thing %d\n", n);
            }
        }
    } else if (sscanf(s, "%d:%d", &x, &z) == 2) {
        want.x = (s16)x;
        want.z = (s16)z;
        if (x != p->at.x || z != p->at.z) {
            dir = go_way(p, &want, -1);
            if (dir < 0) {
                fprintf(stderr, "world: go: no way to (%d, %d)\n", x, z);
            }
        }
    }
    if (dir < 0 || stuck > 300) {
        fprintf(stderr, "world: go: %.8s ends at (%d, %d)\n", s, p->at.x, p->at.z);
        while (*s != 0 && *s != ',') {
            s++;
        }
        s += *s == ',';
        begun = stuck = 0;
        return;
    }
    eidos_ui_press(key[dir], 2);
}

/*
 * EIDOS_DEBUG_PHENOMENON=N: when the player can walk and there is none, the
 * game makes one of its phenomena near by, as after enough steps and a lucky
 * roll (EFFECT_ENCOUNT_OnPlayerStep), up to N times.
 */
static void phenomenon(const AccPlayer *p)
{
    static int left = -1, wait;
    AccThing t;
    u8 *enc, *effect;

    if (left < 0) {
        const char *v = ui_getenv("EIDOS_DEBUG_PHENOMENON");

        left = v != NULL ? atoi(v) : 0;
    }
    if (left <= 0 || !p->free || p->moving || ov021_FIELDMAP_GetEncount == NULL || ov021_EFFECT_ENCOUNT_CollectCandidates == NULL
        || ov021_EFFECT_ENCOUNT_PickSpot == NULL || acc_world_phenomenon(&t)) {
        wait = 0;
        return;
    }
    if (++wait % 60 != 0) {
        return;
    }
    enc = ov021_FIELDMAP_GetEncount(wm_field());
    effect = enc != NULL ? rdp(enc, 16) : NULL;     /* FieldEncount.effectEncount */
    if (effect == NULL || rdp(enc, 12) == NULL) {
        return;
    }
    ov021_EFFECT_ENCOUNT_CollectCandidates(enc, effect);
    if (rd16(effect, 4) != 0u) {
        ov021_EFFECT_ENCOUNT_PickSpot(enc, effect);
    }
    if (acc_world_phenomenon(&t)) {
        left--;
        fprintf(stderr, "world: debug: %s at (%d, %d) h %d\n", t.name, t.at.x, t.at.z, t.at.h);
    }
}

/* EIDOS_DEBUG_NAME=text: the player is called that (up to 7 letters), to hear
 * the names of houses with a name that is not the save's. */
static void rename_player(void)
{
    static int done;
    const char *v = done ? NULL : ui_getenv("EIDOS_DEBUG_NAME");
    void *gd = acc_game_data();
    const void *status = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;
    u16 *name = status != NULL && MYSTATUS_GetName != NULL ? (u16 *)(uintptr_t)MYSTATUS_GetName(status) : NULL;
    int n = 0;

    if (name == NULL) {
        return;
    }
    done = 1;
    while (v != NULL && *v != 0 && n < 7) {
        const u8 c = (u8)*v++;

        name[n++] = c < 0x80u ? c : c < 0xE0u ? (u16)((c & 0x1Fu) << 6 | ((u8)*v & 0x3Fu)) : (u16)((c & 0x0Fu) << 12 | ((u8)v[0] & 0x3Fu) << 6 | ((u8)v[1] & 0x3Fu));
        v += c < 0x80u ? 0 : c < 0xE0u ? 1 : 2;
    }
    if (n > 0) {
        name[n] = 0xFFFFu;
    }
}

/*
 * EIDOS_ACCESS_WORLD=zones: every zone of the game from its files, without
 * walking: its exits with their names and where they come out, its signs and
 * its patches of wild Pokemon; then what is wrong or vague, counted.
 */
static void all_zones(void)
{
    int zone, i, k, exits = 0, unnamed = 0, nowhere = 0, twins = 0, vague = 0, patches = 0, signs = 0, dumb = 0;

    wp_tell = 1;
    for (zone = 0; zone < wp_zones(); zone++) {
        const int ground = wm_offline(zone), n = ground ? acc_world_zone_list(zone) : 0;

        fprintf(stderr, "zones: == %d \"%s\" place \"%s\" depth %d%s\n", zone, acc_world_zone_name(zone), acc_world_place(zone),
                wp_depth(zone), ground ? "" : " NO MAP");
        for (i = 0; wz_get(zone) != NULL && i < wz_get(zone)->nnpc; i++) {
            const u8 *npc = wz_get(zone)->npc + i * WZ_NPC;     /* MmdlHeader: the look at 2, the place at 0x1C */
            char look[96];

            if (wn_object(rd16(npc, 2), look, (int)sizeof look) == WN_NOTHING) {
                fprintf(stderr, "zones: no word for look %x (%d, %d) script %u\n", (unsigned)rd16(npc, 2), rd16(npc, 0x1C), rd16(npc, 0x1E), (unsigned)rd16(npc, 0x0A));
            }
        }
        for (i = 0; i < n; i++) {
            const AccThing *t = acc_world_thing(i);
            AccTile to = { 0, 0, 0, 0 };
            int real = 1;

            if (acc_is_exit(t)) {
                const int border = (t->key & 0xF0000000u) == 0x40000000u;

                exits++;
                real = border || acc_world_exit_to(i, &to);
                unnamed += t->name[0] == 0;
                nowhere += !real;
                vague += strncmp(t->name, "house", 5) == 0 || strncmp(t->name, "building", 8) == 0 || strncmp(t->name, "passage", 7) == 0
                      || strncmp(t->name, "door", 4) == 0 || strncmp(t->name, "side street", 11) == 0 || strncmp(t->name, "plaza", 5) == 0;
                for (k = 0; k < i; k++) {
                    if (acc_is_exit(acc_world_thing(k)) && strcmp(acc_world_thing(k)->name, t->name) == 0) {
                        twins++;
                        fprintf(stderr, "zones: TWIN %s\n", t->name);
                        break;
                    }
                }
            }
            patches += t->category == ACC_C_WILD;
            if (t->category == ACC_C_SIGN) {
                signs++;
                dumb += strcmp(t->name, "something to look at") == 0;
            }
            fprintf(stderr, "zones: %-10s \"%s\" (%d, %d) %dx%d%s", k_cat[t->category], t->name, t->at.x, t->at.z, t->w, t->d, real ? "" : " NOWHERE");
            if (t->to_zone >= 0) {
                fprintf(stderr, " -> %d \"%s\"", t->to_zone, acc_world_zone_name(t->to_zone));
            }
            fprintf(stderr, "\n");
        }
    }
    wp_tell = 0;
    wm_online();
    fprintf(stderr, "zones: %d zones, %d exits: %d without a name, %d leading nowhere, %d alike, %d plain words; %d signs, %d without words; %d patches\n",
            wp_zones(), exits, unnamed, nowhere, twins, vague, signs, dumb, patches);
}

/* Does the picture's "up" agree with the Up key?  The angle between where the
 * camera looks and where the player goes, turned by the key's direction; told
 * when it changes by 15 degrees or more. */
static void camera(const AccPlayer *p)
{
    static s32 was[3];
    static int zone = -1, told;
    static const float turn[4] = { 0.0f, 180.0f, -90.0f, 90.0f };
    void *cam = ov021_FIELDMAP_GetCamera != NULL ? ov021_FIELDMAP_GetCamera(wm_field()) : NULL;
    const u8 *me = ov010_FLDMMDL_SysSearchPlayer != NULL ? ov010_FLDMMDL_SysSearchPlayer(ov021_FIELDMAP_GetMmdlSys(wm_field())) : NULL;
    s32 now[3];
    float dx, dz, yaw, way, off;
    int k;

    if (cam == NULL || me == NULL || ov021_FIELD_CAMERA_GetViewYawPtr == NULL) {
        return;
    }
    for (k = 0; k < 3; k++) {
        now[k] = rds32(me, 0x44u + 4u * (u32)k);
    }
    dx = (float)(now[0] - was[0]);
    dz = (float)(now[2] - was[2]);
    memcpy(was, now, sizeof was);
    if (zone != p->zone) {
        zone = p->zone;
        told = 999;
        return;
    }
    if (!p->free || dx * dx + dz * dz < 1e6f || dx * dx + dz * dz > 1e10f) {
        return;
    }
    yaw = (float)*ov021_FIELD_CAMERA_GetViewYawPtr(cam) * 360.0f / 65536.0f;
    way = atan2f(-dx, -dz) * 57.29578f;             /* 0: up on the map; the camera's own sense */
    off = way + turn[p->dir] - yaw;
    off -= 360.0f * floorf(off / 360.0f + 0.5f);
    if (abs((int)off - told) >= 15) {
        told = (int)off;
        fprintf(stderr, "world: camera zone %d (%d, %d)%s yaw %d: the %s key leads %d degrees beside what the picture calls %s\n", p->zone, p->at.x,
                p->at.z, (p->at.map & ACC_MAP_CURVED) != 0 ? " curved" : "", (int)yaw, k_dir[p->dir], told, k_dir[p->dir]);
    }
}

static int trace_more(void)      /* EIDOS_ACCESS_WORLD=2: more */
{
    const char *v = ui_getenv("EIDOS_ACCESS_WORLD");

    return v != NULL && v[0] == '2';
}

void acc_world_trace(void)
{
    static int on = -1, still, dumped_zone = -1, checked;
    static s32 dumped_map = -2;
    static AccPlayer last;
    static AccStep told[4];
    static int have, held = -1, good, bad;
    static AccTile goal;            /* where a hop or a slide must end */
    static int to_goal;
    static AccTile dest;            /* where the exit must lead */
    static int have_dest;
    AccPlayer p;
    void *fp, *grid;
    static int was_free = -1, was_moving = -1;
    int dir;

    if (on < 0) {
        on = ui_getenv != NULL && ui_getenv("EIDOS_ACCESS_WORLD") != NULL;
    }
    if (!acc_world_player(&p)) {
        if (ui_getenv != NULL && ui_getenv("EIDOS_ACCESS_SWEEP") != NULL) {
            nav_sweep_tick();           /* another program came up: it leads back out */
        }
        return;
    }
    rename_player();
    phenomenon(&p);
    if (ui_getenv != NULL && ui_getenv("EIDOS_ACCESS_QUIET") != NULL) {
        const char how = ui_getenv("EIDOS_ACCESS_QUIET")[0];

        quiet(how >= '2', how == '2');
    }
    if (ui_getenv != NULL && ui_getenv("EIDOS_ACCESS_TOUR") != NULL) {
        quiet(1, 1);
        nav_tour_tick();
    }
    if (ui_getenv != NULL && ui_getenv("EIDOS_ACCESS_SWEEP") != NULL) {
        quiet(1, 1);
        nav_sweep_tick();
    }
    if (!on) {
        return;
    }
    camera(&p);
    {
        const char *v = ui_getenv("EIDOS_ACCESS_WORLD");
        static int told;

        if (v[0] == 'a' && p.free && !told) {
            told = 1;
            if (strcmp(v, "auditout") == 0) {
                acc_world_audit_out();
            } else {
                acc_world_audit(strcmp(v, "auditmap") == 0);
            }
        }
        if (strncmp(v, "map", 3) == 0 && p.free && !told) {
            const char *n = v + 3;

            told = 1;
            while (*n != 0) {                   /* map161,162 */
                acc_world_map(atoi(n));
                n += strcspn(n, ",");
                n += *n == ',';
            }
            wm_online();
        }
        if (v[0] == 'z' && p.free && !told) {
            told = 1;
            all_zones();
        }
    }
    if (trace_more()) {
        /* also where the player is never free, in a wagon of the Battle Subway */
        static int figures_zone = -1, frames;

        frames = figures_zone == p.zone ? frames + 1 : 0;
        figures_zone = p.zone;
        if (frames == 200) {
            acc_world_figures();
        }
    }
    if (!p.grid) {
        static int railed = -1;

        if (railed != p.zone) {
            railed = p.zone;
            fprintf(stderr, "world: a curved place: cell %x layout %u, zone %d \"%s\" (%d, %d) h %d, %d things\n", (unsigned)rd32(wm_mapper(), 4), (unsigned)rd32(wm_mapper(), 12), p.zone, acc_world_zone_name(p.zone),
                    p.at.x, p.at.z, p.at.h, acc_world_things());
        }
        have = 0;
        return;
    }
    if (have && p.at.map != last.at.map) {
        /* through an exit */
        const AccStep *s = &told[last.dir];

        if (s->kind == ACC_STEP_WARP) {
            good++;
            fprintf(stderr, "world: step ok %d: (%d, %d) %s takes the exit\n", good, last.at.x, last.at.z, k_dir[last.dir]);
        } else {
            bad++;
            fprintf(stderr, "world: MISMATCH %d: left the map from (%d, %d) %s, foretold %s\n", bad, last.at.x, last.at.z,
                    k_dir[last.dir], k_step[s->kind]);
        }
        fprintf(stderr, "world: arrived at map %d (%d, %d) h %d; the exit said %s map %d (%d, %d) h %d\n", (int)p.at.map, p.at.x, p.at.z,
                p.at.h, have_dest ? "" : "nothing,", (int)dest.map, dest.x, dest.z, dest.h);
        have = to_goal = 0;
    } else if (have && (p.at.x != last.at.x || p.at.z != last.at.z || ((p.at.map & ACC_MAP_CURVED) != 0 && p.at.h != last.at.h))) {
        const int dx = p.at.x - last.at.x, dz = p.at.z - last.at.z;

        dir = dz < 0 ? ACC_UP : dz > 0 ? ACC_DOWN : dx < 0 ? ACC_LEFT : ACC_RIGHT;
        dir = (p.at.map & ACC_MAP_CURVED) != 0 ? p.dir : dir;
        if (to_goal) {
            if (p.at.x == goal.x && p.at.z == goal.z) {
                good++;
                to_goal = 0;
                fprintf(stderr, "world: step ok %d: came to rest at (%d, %d) h %d (foretold h %d)\n", good, p.at.x, p.at.z, p.at.h, goal.h);
            }
        } else {
            const AccStep *s = &told[dir];

            if ((s->kind == ACC_STEP_LEDGE || s->kind == ACC_STEP_SLIDE) && (s->to.x != p.at.x || s->to.z != p.at.z)) {
                goal = s->to;
                to_goal = 1;
                fprintf(stderr, "world: %s from (%d, %d) %s to (%d, %d)\n", k_step[s->kind], last.at.x, last.at.z, k_dir[dir], goal.x, goal.z);
            } else if (s->kind == ACC_STEP_WARP && !p.free) {
                /* carried through a door or onto stairs: held against the arrival below */
            } else if (s->kind != ACC_STEP_NO && s->to.x == p.at.x && s->to.z == p.at.z && s->to.h == p.at.h) {
                good++;
                fprintf(stderr, "world: step ok %d: (%d, %d, %d) %s %s cost %d terrain %x\n", good, last.at.x, last.at.z, last.at.h,
                        k_dir[dir], k_step[s->kind], s->cost, (unsigned)s->terrain);
            } else {
                bad++;
                fprintf(stderr, "world: MISMATCH %d: (%d, %d, %d) %s: foretold %s (%d, %d, %d), came to (%d, %d, %d), event %d\n", bad, last.at.x,
                        last.at.z, last.at.h, k_dir[dir], k_step[s->kind], s->to.x, s->to.z, s->to.h, p.at.x, p.at.z, p.at.h, !p.free);
            }
        }
        held = -1;
    }
    /* the game's own word for a push against a wall: FieldPlayerGrid.state BLOCKED */
    fp = ov021_FIELDMAP_GetFieldPlayer != NULL ? ov021_FIELDMAP_GetFieldPlayer(wm_field()) : NULL;
    grid = fp != NULL ? rdp(fp, 8) : NULL;
    if (have && grid != NULL && rd32(grid, 0) == 3u && held != p.dir && !p.moving && p.free) {
        const AccStep *s = &told[p.dir];

        held = p.dir;
        if (s->kind == ACC_STEP_WARP) {
            /* the push against a door shows before the door opens */
        } else if (s->kind == ACC_STEP_NO || s->kind == ACC_STEP_BLOCKED || (s->terrain & ACC_T_PUSH) != 0u) {
            good++;
            fprintf(stderr, "world: step ok %d: (%d, %d) %s %s\n", good, p.at.x, p.at.z, k_dir[p.dir], k_step[s->kind]);
        } else {
            bad++;
            fprintf(stderr, "world: MISMATCH %d: (%d, %d) %s: foretold %s, blocked\n", bad, p.at.x, p.at.z, k_dir[p.dir], k_step[s->kind]);
        }
    }
    if (p.free || !have) {
        for (dir = 0; dir < 4; dir++) {
            acc_world_step(&p.at, dir, p.how, &told[dir]);
        }
        have_dest = 0;
        if (told[p.dir].kind == ACC_STEP_WARP && told[p.dir].thing >= 0) {
            have_dest = acc_world_exit_to(told[p.dir].thing, &dest);
        }
    }
    last = p;
    have = 1;
    if (p.free != was_free || p.moving != was_moving) {
        was_free = p.free;
        was_moving = p.moving;
        if (trace_more()) {
            fprintf(stderr, "world: free %d moving %d at (%d, %d)\n", p.free, p.moving, p.at.x, p.at.z);
        }
    }
    still = p.free && !p.moving ? still + 1 : 0;
    if (still == 5 && (p.at.map != dumped_map || p.zone != dumped_zone)) {
        dumped_map = p.at.map;
        dumped_zone = p.zone;
        checked = 0;
        dump(&p);
        if (trace_more()) {
            wr_dump();
        }
    }
    if (still == 7 && !checked && trace_more() && OS_GetTick != NULL) {
        /* what the list and the search for grass and water cost */
        const u64 t0 = OS_GetTick();
        AccStep s;
        int i;

        for (i = 0; i < 100; i++) {
            acc_world_find_places();
        }
        const u64 t1 = OS_GetTick();

        for (i = 0; i < 100000; i++) {
            acc_world_step(&p.at, i & 3, p.how, &s);
        }
        fprintf(stderr, "world: 100 searches %u us, 100000 steps %u us\n", (unsigned)((t1 - t0) * 64u * 1000u / 33514u),
                (unsigned)((OS_GetTick() - t1) * 64u * 1000u / 33514u));
    }
    if (still == 7 && !checked) {
        checked = 1;
        wm_check();
    }
    go(&p);
}

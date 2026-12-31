/*
 * games/bw2/ui/sets/access/lead.c -- the way to a Gym's Leader, through its puzzle,
 * and out again, in the place of Black's world_lead.c: the next thing to do, worked
 * out afresh each time from the state the machines are in now.
 *
 * Castelia and Driftveil have machines that always go to the same place: the pathfinder
 * rides them (wg_carry), and only the last step to another room is left to say here.
 * Mistralton's wind blows back whoever only walks on: its way is worked out with it.  Opelucid is a row of rules.  Humilau is searched: each ride moves a
 * pad, and may push another on.  In the other Gyms the Leader is walked to.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gyms.h"
#include "nav_path.h"

/* ---- who the Leader is -------------------------------------------------- */

typedef struct Leader { s16 zone; u8 figure; u16 trainer; s16 x, z, h; } Leader;

static const Leader *leader_of(int zone)
{
    static const Leader all[] = {
        { Z_ASPERTIA, 0, 0x9C, 15, 2, 0 },   { Z_VIRBANK, 4, 0x9D, 8, 3, 0 },         { Z_CASTELIA_LEADER, 0, 0x9A, 15, 10, 0 },
        { Z_NIMBASA, 4, 0x99, 15, 4, 0 },    { Z_DRIFTVEIL, 7, 0x9E, 46, 17, 0 },     { Z_MISTRALTON, 3, 0x9B, 11, 2, 0 },
        { Z_OPELUCID, 6, 0x9F, 15, 13, 912 }, { Z_HUMILAU, 0, 0xA0, 16, 5, 0 }
    };
    static const Leader roxie = { Z_VIRBANK, 0, 0x9D, 8, 3, 0 };         /* on the stage: another figure until the battle is won */
    unsigned i;

    if (zone == Z_VIRBANK && !wg_flag(0x2FB)) {
        return &roxie;
    }
    zone = zone == Z_CASTELIA ? Z_CASTELIA_LEADER : zone == Z_DRIFTVEIL_TOP ? Z_DRIFTVEIL : zone;
    for (i = 0; i < sizeof all / sizeof all[0]; i++) {
        if (all[i].zone == zone) {
            return &all[i];
        }
    }
    return NULL;
}

void wl_name(int zone, char *out, int cap)
{
    const Leader *l = leader_of(zone);

    if (l != NULL) {
        wn_trainer_name(l->trainer, out, cap);
    }
}

int wl_away(int zone)
{
    (void)zone;
    return 0;
}

int wl_thing(int zone, u32 key, const AccTile *hidden, AccThing *t)
{
    const Leader *l = leader_of(zone);

    if (l == NULL) {
        return 0;
    }
    memset(t, 0, sizeof *t);
    t->category = ACC_C_PERSON;
    t->key = key;
    t->at.map = wm_map_id();
    t->at.x = l->x;
    t->at.z = l->z;
    t->at.h = l->h;
    if (hidden != NULL) {
        t->at = *hidden;
    }
    t->w = t->d = 1;
    t->faces = t->to_zone = -1;
    t->leader = l->zone != zone ? ACC_LEADER_FAR : hidden != NULL ? ACC_LEADER_HERE : ACC_LEADER_GONE;
    if (t->leader == ACC_LEADER_FAR) {
        /* the way out of this room toward them: a cocoon, the elevator */
        t->at.x = zone == Z_CASTELIA ? 5 : 8;
        t->at.z = zone == Z_CASTELIA ? 14 : 3;
        t->at.h = zone == Z_CASTELIA ? 320 : 0;
        t->state = ui_tr("on another floor");
    } else if (t->leader == ACC_LEADER_GONE) {
        t->state = ui_tr("not here now");
    }
    wl_name(zone, t->name, (int)sizeof t->name);
    return 1;
}

int wl_figure(int zone, int *home)
{
    const Leader *l = leader_of(zone);

    *home = l != NULL ? l->zone : -1;
    return l != NULL ? l->figure : -1;
}

/* ---- things of the list --------------------------------------------------- */

static int zone_now(void)
{
    AccPlayer p;

    return acc_world_player(&p) ? p.zone : -1;
}

static int in_reach(const AccSearch *reach, const AccThing *t)
{
    const AccGoal goal = { t->at, t->w, t->d, t->faces, t->step_on, acc_is_exit(t) };

    return acc_path_reach(reach, &goal);
}

static const AccThing *by_key(u32 key)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n && acc_world_thing(i)->key != key; i++) {
    }
    return i < n ? acc_world_thing(i) : NULL;
}

static const AccThing *machine(int number)
{
    return by_key(0x80000000u | (u32)number);
}

/* The nearer of two that can be walked to. */
static const AccThing *nearer(const AccSearch *reach, const AccThing *a, const AccThing *b)
{
    const int far_a = a != NULL ? in_reach(reach, a) : -1, far_b = b != NULL ? in_reach(reach, b) : -1;

    return far_b >= 0 && (far_a < 0 || far_b < far_a) ? b : far_a >= 0 ? a : NULL;
}

/* The elevator's lever; the lifts' four in the great hall are all above row 80. */
static const AccThing *lever(const AccSearch *reach, int zone)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->machine == ACC_MACHINE_LEVER && (zone != Z_DRIFTVEIL || t->at.z > 80) && in_reach(reach, t) >= 0) {
            return t;
        }
    }
    return NULL;
}

/* ---- Opelucid --------------------------------------------------------------- */

/*
 * A tier has one trainer to beat (of two, on the tiers with a left and a right side),
 * and the switch then pressed frees the statue's way up.  Works 0x40CF to 0x40D1:
 * 0, 1 the switch is about to be pressed, 2 done.
 */
static const AccThing *opelucid(int end)
{
    enum { UP, DOWN, LEFT, RIGHT, SWITCH };
    static const u8 trainer[3][3] = { { 1, 1, 1 }, { 2, 3, 0 }, { 5, 4, 0 } };      /* left, right, middle: their figures */
    int tier, column, progress;
    const AccThing *way, *side;
    At m;

    if (!wg_statue(&tier, &column, &m) || (tier > 2 && end == ACC_END_LEADER)) {
        return NULL;                    /* on the Leader's own tier */
    }
    side = column == 0 ? machine(WG_STATUE + RIGHT) : column == 1 ? machine(WG_STATUE + LEFT) : NULL;      /* back to the middle */
    if (end == ACC_END_OUT) {
        way = machine(WG_STATUE + DOWN);
        return way != NULL ? way : side;
    }
    progress = wg_event_work(0x40CFu + (u32)tier);
    if (progress == 0 && trainer[tier][column] != 0) {
        return by_key(wl_figure_key(Z_OPELUCID, trainer[tier][column]));
    }
    if (progress == 0) {
        way = machine(WG_STATUE + RIGHT);
        return way != NULL ? way : machine(WG_STATUE + LEFT);
    }
    way = tier == 0 && progress == 1 ? machine(WG_STATUE + SWITCH) : machine(WG_STATUE + UP);
    return way != NULL ? way : side;
}

/* ---- Mistralton ---------------------------------------------------------------- */

/* sMistraltonGrid (ov094): '.' a gust carries the player down from there, to before the
 * next tile that is not '.' or somebody; '#' it does not; 'S' from here on its clock runs, 'P' not here; 'C' the cannon. */
static const char k_hall[51][24] = {
    ".#####################.", "........#######........", "........#PPPPP#........", "........#PPPPP#........",
    ".########PPPPP########.", ".#PPPPPPPPPPPPPPPPPPP#.", ".#PPPPPPPPPPPPPPPPPPP#.", ".##########P########P#.",
    "..........#C#..........", ".###...................", ".###...................", ".###...................",
    ".###...................", ".#.....................", ".......................", ".......................",
    ".......................", "............#..........", ".....................#.", ".#####........########.",
    ".#####.#......########.", ".#####........########.", ".#.....................", ".......................",
    ".......................", "...........#.......#...", "......######...........", ".......####.#####......",
    "....#..####.####.......", "............####.......", ".......................", ".......................",
    ".......................", ".....................#.", "...#.....#........####.", "...####..#.#......####.",
    "...####..#####....####.", "...####..#####.........", ".........#####.........", ".........#####.........",
    ".........#####.........", ".#.......#####.......#.", ".#########SSS#########.", ".........#####.........",
    ".........#####.........", ".........#####.........", ".........#####.........", ".........#####.........",
    ".........#####.........", "..........###..........", "..........###.........."
};
enum { HALL_W = 23, HALL_D = 51, TILES = HALL_W * HALL_D, GUST = 120 };

static AccThing g_shelter;

/* The floor of the hall for one search. */
typedef struct Hall { s16 to[TILES][4], far[TILES], high[TILES], tile[TILES], queue[TILES + 1], first[TILES]; u8 taken[TILES]; } Hall;

/* Every tile within `most` steps of `start`, the nearest first; their count. */
static int hall_near(Hall *h, int start, int most)
{
    int at, n = 1, dir;

    memset(h->far, 0xFF, sizeof h->far);
    h->far[start] = 0;
    h->tile[0] = (s16)start;
    for (at = 0; at < n && h->far[h->tile[at]] < most; at++) {
        for (dir = 0; dir < 4; dir++) {
            const int to = h->to[h->tile[at]][dir];

            if (to >= 0 && h->far[to] < 0) {
                h->far[to] = (s16)(h->far[h->tile[at]] + 1);
                h->tile[n++] = (s16)to;
            }
        }
    }
    return n;
}

/* The steps there is time for before the next gust: a tile takes four ticks of its clock,
 * and some are lost at corners. */
static int hall_steps(int clock)
{
    const int left = (GUST - 8 - clock) * 2 / 9;

    return left > 0 ? left : 0;
}

/*
 * A gust comes every four seconds, whether the player walks or stands.  So the way is a
 * row of places to stand in when it comes, each in time from where the one before leaves
 * the player: the shortest such row.  NULL: the Leader is in time, or no such row.
 */
static const AccThing *mistralton(const AccSearch *reach)
{
    const AccTile from = reach->from;
    const int start = from.z * HALL_W + from.x, n_thing = acc_world_things();
    AccThing *t = NULL;
    Hall *h;
    int i, k, at, n, dir, clock = wg_wind_steps(), goal = -1;

    if (from.x < 0 || from.x >= HALL_W || from.z < 0 || from.z >= HALL_D || k_hall[from.z][from.x] == 'P' || (h = malloc(sizeof *h)) == NULL) {
        return NULL;
    }
    memset(h->to, 0xFF, sizeof h->to);
    memset(h->taken, 0, sizeof h->taken);
    for (i = 0; i < n_thing; i++) {
        const AccThing *p = acc_world_thing(i);

        if (p->category == ACC_C_PERSON && p->at.x >= 0 && p->at.x < HALL_W && p->at.z >= 0 && p->at.z < HALL_D) {
            h->taken[p->at.z * HALL_W + p->at.x] = 1;
        }
    }
    /* the steps from every tile there is a way to; the floor's height goes along */
    memset(h->far, 0xFF, sizeof h->far);
    h->far[start] = 0;
    h->tile[0] = (s16)start;
    h->high[start] = from.h;
    for (at = 0, n = 1; at < n; at++) {
        AccTile tile = from;

        tile.x = (s16)(h->tile[at] % HALL_W);
        tile.z = (s16)(h->tile[at] / HALL_W);
        tile.h = h->high[h->tile[at]];
        for (dir = 0; dir < 4; dir++) {
            AccStep st;
            int to;

            acc_world_step(&tile, dir, reach->how, &st);
            if (st.kind != ACC_STEP_OK || st.to.x < 0 || st.to.x >= HALL_W || st.to.z < 0 || st.to.z >= HALL_D) {
                continue;
            }
            to = st.to.z * HALL_W + st.to.x;
            h->to[h->tile[at]][dir] = (s16)to;
            if (h->far[to] < 0) {
                h->far[to] = 0;
                h->high[to] = st.to.h;
                h->tile[n++] = (s16)to;
            }
        }
    }
    if (clock < 0) {                    /* it starts at the gate */
        n = hall_near(h, start, TILES);
        for (i = 0; i < n && k_hall[h->tile[i] / HALL_W][h->tile[i] % HALL_W] != 'S'; i++) {
        }
        clock = i < n ? -4 * h->far[h->tile[i]] : 0;
    }
    memset(h->first, 0xFF, sizeof h->first);        /* of a tile a gust leaves the player on: the first place of the row */
    h->queue[0] = (s16)start;
    for (at = 0, k = 1; at < k && goal < 0; at++) {
        n = hall_near(h, h->queue[at], hall_steps(at == 0 ? clock : 8));
        for (i = 0; i < n; i++) {
            const int tile = h->tile[i], first = at == 0 ? tile : h->first[h->queue[at]];
            int x = tile % HALL_W, z = tile / HALL_W;

            if (k_hall[z][x] == 'P') {
                goal = at == 0 ? start : first;     /* the Leader's side: the wind does not come there */
                break;
            }
            while (k_hall[z][x] == '.' && z + 1 < HALL_D && k_hall[z + 1][x] == '.' && !h->taken[(z + 1) * HALL_W + x]) {
                z++;
            }
            if (h->first[z * HALL_W + x] < 0) {
                h->first[z * HALL_W + x] = (s16)first;
                h->queue[k++] = (s16)(z * HALL_W + x);
            }
        }
        if (at == 0 && goal == start) {
            free(h);
            return NULL;
        }
    }
    nav_trace("mistralton: clock %d, %d places looked at, the first %d %d", clock, at, goal % HALL_W, goal / HALL_W);
    if (goal >= 0) {
        t = &g_shelter;
        memset(t, 0, sizeof *t);
        t->category = ACC_C_PLACE;
        t->at = from;
        t->at.x = (s16)(goal % HALL_W);
        t->at.z = (s16)(goal / HALL_W);
        t->w = t->d = t->step_on = 1;
        t->faces = t->to_zone = -1;
        t->key = 0xF0000100u + (u32)goal;
        snprintf(t->name, sizeof t->name, "%s", ui_tr("shelter from the wind, wait for the gust there"));
    }
    free(h);
    return t;
}

/* ---- Humilau ------------------------------------------------------------------ */

enum { SEA_W = 40, SEA_D = 80, STATES = 1024, GROUNDS = 64, WATER = -1, NEW = -2 };
static const s8 k_dx[4] = { 0, 0, -1, 1 }, k_dz[4] = { -1, 1, 0, 0 };

/* A state: where the pads are, and what the player who rode pad `on` can walk to: the
 * ground beside it, and the pads that lie against it (GYM_HUMILAU_AddNextAreas). */
typedef struct Sea { At pad[WG_PADS]; u64 grounds; s8 on, first; } Sea;

/* What a search needs, taken for it and given back. */
static struct Search {
    s8 ground[SEA_D][SEA_W];            /* the walkways: a number for each piece that hangs together */
    s32 height[SEA_D][SEA_W];
    s16 stack[SEA_W * SEA_D];
    Sea sea[STATES];
    s16 chain[STATES], hash[1024];
} *g_s;

static int on_a_pad(const At pad[WG_PADS], int x, int z)
{
    int i;

    for (i = 0; i < WG_PADS && abs(pad[i].x - x) + abs(pad[i].z - z) > 1; i++) {
    }
    return i < WG_PADS;
}

static void find_grounds(const At pad[WG_PADS])
{
    s32 (*const height)[SEA_W] = g_s->height;
    s16 *const stack = g_s->stack;
    int x, z, n, i, dir, next = 0;

    for (z = 0; z < SEA_D; z++) {
        for (x = 0; x < SEA_W; x++) {
            WmHit h[16];

            g_s->ground[z][x] = WATER;
            n = on_a_pad(pad, x, z) ? 0 : wm_hits(x, z, h);
            for (i = 0; i < n; i++) {
                if (wm_present(h[i].attr) && !wm_blocked(h[i].attr) && (h[i].attr & WM_WATER) == 0u) {
                    g_s->ground[z][x] = NEW;
                    height[z][x] = h[i].height;
                }
            }
        }
    }
    for (z = 0; z < SEA_D; z++) {
        for (x = 0; x < SEA_W; x++) {
            int top = 0;

            if (g_s->ground[z][x] != NEW || next >= GROUNDS) {
                continue;
            }
            g_s->ground[z][x] = (s8)next;
            stack[top++] = (s16)(z * SEA_W + x);
            while (top > 0) {
                const int at = stack[--top], x1 = at % SEA_W, z1 = at / SEA_W;

                for (dir = 0; dir < 4; dir++) {
                    const int x2 = x1 + k_dx[dir], z2 = z1 + k_dz[dir];

                    if (x2 >= 0 && x2 < SEA_W && z2 >= 0 && z2 < SEA_D && g_s->ground[z2][x2] == NEW
                        && abs(height[z2][x2] - height[z1][x1]) <= ACC_SAME_FLOOR * 0x1000) {
                        g_s->ground[z2][x2] = (s8)next;
                        stack[top++] = (s16)(z2 * SEA_W + x2);
                    }
                }
            }
            next++;
        }
    }
}

static u64 ground_at(int x, int z)
{
    return x >= 0 && x < SEA_W && z >= 0 && z < SEA_D && g_s->ground[z][x] >= 0 ? (u64)1 << g_s->ground[z][x] : 0u;
}

/* The pieces of ground that touch a pad: a cross of five tiles. */
static u64 beside_pad(const At *p)
{
    u64 out = 0;
    int i, k;

    for (i = 0; i < 4; i++) {
        for (k = 0; k < 4; k++) {
            out |= ground_at(p->x + k_dx[i] + k_dx[k], p->z + k_dz[i] + k_dz[k]);
        }
    }
    return out;
}

static int stands(const Sea *s, int x, int z)
{
    int i;

    if ((ground_at(x, z) & s->grounds) != 0u) {
        return 1;
    }
    for (i = 0; i < WG_PADS; i++) {
        const int far_x = abs(s->pad[i].x - s->pad[s->on].x), far_z = abs(s->pad[i].z - s->pad[s->on].z);

        if ((i == s->on || (far_x + far_z == 3 && (far_x == 0 || far_z == 0))) && abs(s->pad[i].x - x) + abs(s->pad[i].z - z) <= 1) {
            return 1;
        }
    }
    return 0;
}

/* Ride `r`, done: 0 when there is no pad for it. */
static int ride(const Sea *s, const WgPadRide *r, Sea *out)
{
    const int dx = k_dx[r->dir], dz = k_dz[r->dir], x = r->x + 2 * dx, z = r->z + 2 * dz, on = wg_pad_at(s->pad, x, z);
    int i, k, hit = -1;

    if (on < 0) {
        return 0;
    }
    *out = *s;
    for (i = 1; i < r->length && (hit = wg_pad_at(s->pad, x + i * dx, z + i * dz)) < 0; i++) {
    }
    if (hit >= 0 && r->length - i > 3) {
        out->pad[hit].x = (s16)(out->pad[hit].x + (r->length - i - 3) * dx);
        out->pad[hit].z = (s16)(out->pad[hit].z + (r->length - i - 3) * dz);
    }
    out->pad[on].x = (s16)(x + (i - 3) * dx);
    out->pad[on].z = (s16)(z + (i - 3) * dz);
    out->on = (s8)on;
    out->grounds = beside_pad(&out->pad[on]);
    for (k = 0; k < 4; k++) {
        const int next = wg_pad_at(out->pad, out->pad[on].x + 3 * k_dx[k], out->pad[on].z + 3 * k_dz[k]);

        if (next >= 0) {
            out->grounds |= beside_pad(&out->pad[next]);
        }
    }
    return 1;
}

/* The first ride of the shortest row of them after which `end` can be walked to; -1 none. */
static int first_ride(const AccSearch *reach, u64 end)
{
    Sea *const sea = g_s->sea;
    s16 *const chain = g_s->chain, *const hash = g_s->hash;
    int count = 1, at, i, k;

    memset(&sea[0], 0, sizeof sea[0]);
    if (!wg_pads(sea[0].pad)) {
        return -1;
    }
    memset(hash, 0xFF, sizeof g_s->hash);
    for (at = 0; at < count; at++) {
        for (i = 0; i < WG_PAD_RIDES && count < STATES; i++) {
            const WgPadRide *r = &wg_pad_ride[i];
            const AccThing *t = at == 0 ? machine(WG_LILY + i) : NULL;
            Sea *next = &sea[count];
            u32 h = 0;

            if ((at == 0 ? t == NULL || in_reach(reach, t) < 0 : !stands(&sea[at], r->x, r->z)) || !ride(&sea[at], r, next)) {
                continue;
            }
            next->first = (s8)(at == 0 ? i : sea[at].first);
            if ((next->grounds & end) != 0u) {
                nav_trace("humilau: %d states looked at, ride %d first", count, next->first);
                return next->first;
            }
            for (k = 0; k < WG_PADS; k++) {
                h = h * 31u + (u32)(next->pad[k].x * 128 + next->pad[k].z);
            }
            h = (h ^ (u32)next->grounds ^ (u32)(next->grounds >> 32)) & 1023u;
            for (k = hash[h]; k >= 0 && (sea[k].on != next->on || sea[k].grounds != next->grounds || memcmp(sea[k].pad, next->pad, sizeof next->pad) != 0); k = chain[k]) {
            }
            if (k < 0) {
                chain[count] = hash[h];
                hash[h] = (s16)count++;
            }
        }
    }
    nav_trace("humilau: %d states, no way", count);
    return -1;
}

static const AccThing *humilau(const AccSearch *reach, int end)
{
    const Leader *l = leader_of(Z_HUMILAU);
    At pad[WG_PADS];
    u64 goal = 0;
    int k, use;

    if (!wg_pads(pad) || (g_s = malloc(sizeof *g_s)) == NULL) {
        return NULL;
    }
    find_grounds(pad);
    for (k = 0; end == ACC_END_LEADER && k < 4; k++) {
        goal |= ground_at(l->x + k_dx[k], l->z + k_dz[k]);
    }
    for (k = 13; end == ACC_END_OUT && k <= 19; k++) {
        goal |= ground_at(k, 73);               /* inside the door */
    }
    use = first_ride(reach, goal);
    free(g_s);
    g_s = NULL;
    return use >= 0 ? machine(WG_LILY + use) : NULL;
}

/* ---- the next step ----------------------------------------------------------- */

/* How many gusts there were: the wind's clock has started again. */
static u32 gusts(void)
{
    static int clock;
    static u32 n;
    const int now = wg_wind_steps();

    n += now < clock;
    clock = now;
    return n;
}

u32 acc_world_lead_state(void)
{
    const int zone = zone_now();

    return (zone == Z_MISTRALTON ? gusts() : wg_sum(zone, 0)) * 64u + (u32)(zone & 63);
}

int acc_world_leads_out(const AccThing *t)
{
    return acc_is_exit(t) && t->to_zone >= 0 && leader_of(zone_now()) != NULL && leader_of(t->to_zone) == NULL;
}

static int at_the_door(const AccSearch *reach)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->hops == 0 && acc_world_leads_out(t) && in_reach(reach, t) >= 0) {
            return 1;
        }
    }
    return 0;
}

int acc_world_lead(const AccSearch *reach, int end, AccLead *out)
{
    const int zone = zone_now();
    const AccThing *t = NULL;
    int dir;

    memset(out, 0, sizeof *out);
    out->ride_to = -1;
    if (reach == NULL || leader_of(zone) == NULL || (end == ACC_END_OUT && at_the_door(reach))) {
        return 0;
    }
    switch (zone) {
    case Z_CASTELIA:        t = end == ACC_END_LEADER ? nearer(reach, machine(WG_COCOON + 8), machine(WG_COCOON + 13)) : NULL; break;
    case Z_CASTELIA_LEADER: t = end == ACC_END_OUT ? nearer(reach, machine(WG_COCOON), machine(WG_COCOON + 1)) : NULL; break;
    case Z_DRIFTVEIL_TOP:   t = end == ACC_END_LEADER ? lever(reach, zone) : NULL; break;
    case Z_DRIFTVEIL:       t = end == ACC_END_OUT ? lever(reach, zone) : NULL; break;
    case Z_OPELUCID:        t = opelucid(end); break;
    case Z_MISTRALTON:      t = end == ACC_END_LEADER ? mistralton(reach) : NULL; break;
    case Z_HUMILAU:         t = humilau(reach, end); break;
    default:                break;
    }
    if (t == NULL) {
        return 0;
    }
    out->to = *t;
    out->state = acc_world_lead_state();
    out->act = t->machine >= ACC_MACHINE_HOP ? ACC_ACT_PUSH : t->step_on ? ACC_ACT_STEP : t->category == ACC_C_PERSON ? ACC_ACT_TALK : ACC_ACT_PULL;
    if (t == &g_shelter) {
        out->act = ACC_ACT_WAIT;
    }
    /* on the tile already: it works for who steps onto it */
    for (dir = 3; dir >= 0 && out->act == ACC_ACT_STEP && t->at.x == reach->from.x && t->at.z == reach->from.z; dir--) {
        AccStep st;

        acc_world_step(&reach->from, dir, reach->how, &st);
        if (st.kind == ACC_STEP_OK && st.to.map == reach->from.map) {
            memset(&out->to, 0, sizeof out->to);
            out->to.category = ACC_C_PLACE;
            out->to.at = st.to;
            out->to.w = out->to.d = out->to.step_on = 1;
            out->to.faces = out->to.to_zone = -1;
            out->to.key = 0xF0000002u;
            snprintf(out->to.name, sizeof out->to.name, "%s", ui_tr("off the switch, and onto it again"));
            out->act = ACC_ACT_NONE;
        }
    }
    return 1;
}

int acc_world_lead_first(void)
{
    return zone_now() == Z_MISTRALTON;
}

int acc_world_ride_at(void)
{
    return -1;
}

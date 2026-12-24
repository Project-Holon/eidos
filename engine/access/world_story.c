/*
 * engine/access/world_story.c -- the story events that wait on the player's map.
 *
 * The game keeps its story in event works: numbers that a script sets for good
 * and another script asks for.  A zone's event file has places that start a
 * script when the player steps on them while a work has a certain value, and
 * people and things whose script does more than talk while it has.
 *
 * Which of them are story cannot be read from a record: guards who only turn
 * the player back, a Gym's machines, presents and daily events look the same.
 * So each was judged by what its script does (docs/accessibility.md, "Story"),
 * and the table holds the numbers of those that are.  Where they are comes from
 * the zone's own file, and a row counts only while that file still has its
 * script and the script still sets the work: a mod's other story has no entry
 * here rather than a wrong one.  Black and White have the same numbers.
 *
 * Only this map and only now.  Where the story goes on is for the player to
 * find out.
 */
#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "nav_int.h"
#include "port.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flagId) WEAK;

enum {
    AT,         /* a place: the player steps on it                             */
    WITH,       /* a person or thing: the player talks to it                   */
    LEADER      /* the Gym's Leader (world_lead.c knows who and where)         */
};
#define ELSEWHERE 1             /* another file's script sets the work         */
#define NOBODY    0xFFu

typedef struct Row {
    s16 zone;
    u8 kind;
    u16 script, work;
    u8 low, high;               /* live while the work is from low to high; of a place, its record's value */
    u8 who;                     /* the figure the event is about, named when it stands there; NOBODY */
    u8 how;                     /* ELSEWHERE                                   */
    u16 need;                   /* a second work ..                            */
    u8 at_least;                /* .. that must have come this far             */
    u16 done;                   /* a flag that is set once this one is over    */
} Row;

static const Row k_row[] = {
    /* Nuvema Town, Route 1, Accumula Town, Route 2 */
    { 391, WITH, 9, 0x4081, 1, 1, NOBODY, 0, 0, 0, 0 },
    { 389, AT, 14, 0x4080, 2, 2, NOBODY, 0, 0, 0, 0 },
    { 317, WITH, 1, 0x407C, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 317, AT, 5, 0x407C, 1, 1, 4, 0, 0, 0, 0 },
    { 397, WITH, 8, 0x407A, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 398, WITH, 2100, 0x407B, 1, 1, NOBODY, ELSEWHERE, 0, 0, 0 },          /* the nurse */
    { 397, AT, 10, 0x407A, 2, 2, 10, 0, 0, 0, 0 },
    { 397, AT, 14, 0x407A, 2, 2, 10, 0, 0, 0, 0 },
    { 319, AT, 1, 0x407D, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 319, AT, 2, 0x407D, 1, 1, NOBODY, 0, 0, 0, 0 },
    /* Striaton City, the Dreamyard, Route 3, Wellspring Cave */
    { 7, LEADER, 0, 0x4088, 0, 0, NOBODY, ELSEWHERE, 0, 0, 0 },
    { 152, AT, 2, 0x4094, 1, 1, 1, 0, 0, 0, 0 },
    { 152, AT, 4, 0x4094, 2, 2, 1, 0, 0, 0, 0 },
    { 152, AT, 5, 0x4094, 3, 3, 1, 0, 0, 0, 0 },
    { 10, WITH, 2, 0x4094, 4, 4, NOBODY, 0, 0, 0, 0 },
    { 321, AT, 5, 0x4095, 0, 0, 21, 0, 0, 0, 0 },
    { 321, AT, 7, 0x4095, 1, 2, 22, 0, 0, 0, 0 },
    { 324, AT, 1, 0x4095, 3, 3, 0, 0, 0, 0, 0 },
    { 321, AT, 11, 0x4095, 4, 4, 6, 0, 0, 0, 0 },
    { 321, AT, 20, 0x4095, 4, 4, 6, 0, 0, 0, 0 },
    { 321, AT, 6, 0x407E, 1, 1, 8, 0, 0, 0, 0 },
    /* Nacrene City, Pinwheel Forest */
    { 16, AT, 10, 0x4092, 0, 0, 7, 0, 0, 0, 0 },
    { 16, AT, 11, 0x4092, 1, 1, 10, 0, 0, 0, 0 },
    { 18, LEADER, 0, 0x4084, 0, 1, NOBODY, ELSEWHERE, 0, 0, 0 },
    { 19, LEADER, 0, 0x4084, 0, 1, NOBODY, 0, 0, 0, 0 },
    { 17, AT, 17, 0x4084, 2, 2, 2, 0, 0, 0, 0 },
    { 154, AT, 2, 0x408C, 1, 1, 1, 0, 0, 0, 0 },
    { 155, AT, 10, 0x408D, 1, 1, 3, 0, 0, 0, 0 },
    { 155, AT, 13, 0x40AA, 0, 0, 24, 0, 0x408D, 2, 0 },
    { 155, AT, 17, 0x40AA, 1, 1, 25, 0, 0, 0, 0 },
    { 155, AT, 19, 0x40AA, 2, 2, 5, 0, 0, 0, 0 },
    { 155, AT, 21, 0x40AA, 3, 3, 26, 0, 0, 0, 0 },
    /* Castelia City, Route 4 */
    { 31, AT, 4, 0x40AF, 0, 0, 4, 0, 0, 0, 0 },
    { 28, AT, 19, 0x40AD, 1, 1, 10, 0, 0, 0, 0 },
    { 30, AT, 7, 0x40AD, 1, 1, 4, 0, 0, 0, 0 },
    { 31, AT, 8, 0x40AF, 2, 2, 5, 0, 0, 0, 0 },
    { 56, AT, 1, 0x40D9, 1, 1, 6, 0, 0, 0, 0 },
    { 29, LEADER, 0, 0x409C, 0, 0, NOBODY, 0, 0x40D7, 1, 0 },
    { 51, AT, 4, 0x40AC, 1, 1, 1, 0, 0, 0, 0 },
    { 326, AT, 6, 0x409C, 1, 1, 11, 0, 0, 0, 0 },
    /* Nimbasa City, Route 5 */
    { 90, AT, 4, 0x40C2, 0, 0, 2, 0, 0, 0, 0 },
    { 62, AT, 1, 0x4089, 0, 0, 8, 0, 0, 0, 0 },
    { 62, AT, 2, 0x4089, 1, 1, 11, ELSEWHERE, 0, 0, 0 },
    { 64, AT, 5, 0x408E, 0, 0, 4, 0, 0, 0, 0 },
    { 63, LEADER, 0, 0x4093, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 329, AT, 1, 0x4093, 1, 1, 10, 0, 0, 0, 0 },
    { 329, AT, 5, 0x4093, 2, 2, 14, 0, 0, 0, 0 },
    /* Driftveil City, the Cold Storage */
    { 96, AT, 8, 0x408F, 0, 0, 12, 0, 0, 0, 0 },
    { 191, AT, 1, 0x4090, 0, 0, 0, 0, 0x408F, 1, 0 },
    { 192, AT, 2, 0x408B, 1, 1, 1, 0, 0, 0, 0 },
    { 193, WITH, 6, 0x408B, 3, 7, NOBODY, 0, 0, 0, 282 },
    { 193, WITH, 8, 0x408B, 3, 7, NOBODY, 0, 0, 0, 283 },
    { 193, WITH, 10, 0x408B, 3, 7, NOBODY, 0, 0, 0, 284 },
    { 193, WITH, 11, 0x408B, 3, 7, NOBODY, 0, 0, 0, 285 },
    { 96, AT, 9, 0x408F, 2, 2, 9, 0, 0, 0, 0 },
    { 97, LEADER, 0, 0x408F, 3, 3, NOBODY, 0, 0, 0, 0 },
    { 98, LEADER, 0, 0x408F, 3, 3, NOBODY, ELSEWHERE, 0, 0, 0 },
    { 96, AT, 16, 0x408F, 4, 4, NOBODY, 0, 0, 0, 0 },
    /* Chargestone Cave, Mistralton City, Celestial Tower */
    { 194, WITH, 1, 0x409A, 1, 1, NOBODY, 0, 0, 0, 0 },
    { 195, AT, 7, 0x409B, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 195, AT, 1, 0x409B, 1, 1, 0, 0, 0, 0, 0 },
    { 195, AT, 2, 0x409B, 2, 2, 1, 0, 0, 0, 0 },
    { 195, AT, 3, 0x409B, 3, 3, NOBODY, 0, 0, 0, 0 },
    { 195, AT, 4, 0x409B, 4, 4, 4, 0, 0, 0, 0 },
    { 107, AT, 8, 0x4099, 0, 0, 6, 0, 0, 0, 0 },
    { 342, AT, 1, 0x40BA, 0, 0, 0, 0, 0x4099, 1, 0 },
    { 342, WITH, 3, 0x40BA, 1, 1, NOBODY, 0, 0, 0, 0 },
    { 108, LEADER, 0, 0x4099, 1, 1, NOBODY, 0, 0x40BA, 2, 0 },
    /* Twist Mountain, Icirrus City, Dragonspiral Tower */
    { 198, AT, 2, 0x40B4, 1, 1, 2, 0, 0, 0, 0 },
    { 200, AT, 1, 0x4096, 0, 0, 5, 0, 0, 0, 0 },
    { 202, AT, 1, 0x40BB, 0, 0, 2, 0, 0, 0, 0 },
    { 114, LEADER, 0, 0x4097, 0, 2, NOBODY, 0, 0, 0, 0 },
    { 205, AT, 1, 0x40A7, 1, 1, 0, 0, 0, 0, 0 },
    { 207, AT, 1, 0x40A7, 2, 2, NOBODY, 0, 0, 0, 0 },
    { 208, AT, 1, 0x40A7, 3, 3, NOBODY, 0, 0, 0, 0 },
    { 210, AT, 1, 0x40A7, 4, 4, 1, 0, 0, 0, 0 },
    { 210, AT, 2, 0x40A7, 5, 5, 0, 0, 0, 0, 0 },
    { 212, AT, 8, 0x40A7, 6, 6, NOBODY, 0, 0, 0, 0 },
    { 212, AT, 1, 0x40A7, 7, 7, 1, 0, 0, 0, 0 },
    { 213, AT, 1, 0x40A7, 8, 8, 2, 0, 0, 0, 0 },
    /* the Desert Resort, the Relic Castle, Nacrene City again */
    { 158, AT, 3, 0x409D, 1, 1, 2, 0, 0, 0, 0 },
    { 161, AT, 3, 0x40BD, 0, 0, 1, 0, 0x409E, 1, 0 },
    { 16, AT, 12, 0x4092, 6, 6, 9, 0, 0, 0, 0 },
    /* Route 8, Tubeline Bridge, Opelucid City, Route 10 */
    { 345, AT, 8, 0x40CB, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 254, AT, 12, 0x40A4, 0, 0, 6, 0, 0, 0, 0 },
    { 120, AT, 1, 0x40A8, 0, 0, 8, 0, 0, 0, 0 },
    { 120, AT, 14, 0x40A8, 1, 1, 7, 0, 0, 0, 0 },
    { 120, AT, 15, 0x40A8, 2, 2, 7, 0, 0, 0, 0 },
    { 121, LEADER, 0, 0x40B8, 0, 0, NOBODY, 0, 0x40A8, 4, 0 },
    { 132, AT, 3, 0x40B8, 2, 2, 0, 0, 0, 0, 0 },
    { 355, AT, 1, 0x40B8, 3, 3, 0, 0, 0, 0, 0 },
    /* the League and N's Castle; the flags of the Elite Four are cleared for another try */
    { 136, AT, 3, 0x40A1, 0, 0, 0, 0, 0, 0, 0 },
    { 140, WITH, 1, 0x40A2, 0, 0, NOBODY, ELSEWHERE, 0, 0, 2409 },
    { 141, WITH, 1, 0x40A2, 0, 0, NOBODY, ELSEWHERE, 0, 0, 2410 },
    { 142, WITH, 1, 0x40A2, 0, 0, NOBODY, ELSEWHERE, 0, 0, 2411 },
    { 143, WITH, 1, 0x40A2, 0, 0, NOBODY, ELSEWHERE, 0, 0, 2412 },
    { 144, AT, 1, 0x40A2, 0, 0, 1, 0, 0, 0, 0 },
    { 265, AT, 1, 0x40A6, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 269, AT, 1, 0x40D4, 0, 0, NOBODY, 0, 0, 0, 0 },
    { 277, AT, 1, 0x40DC, 0, 0, 0, 0, 0, 0, 0 },
    { 278, AT, 2, 0x40B6, 0, 0, 2, 0, 0, 0, 0 },
    { 278, AT, 3, 0x40B6, 1, 1, 0, 0, 0, 0, 0 },
    { 278, WITH, 8, 0x40B6, 2, 2, NOBODY, 0, 0, 0, 0 },
    { 278, AT, 4, 0x40B6, 3, 3, 0, 0, 0, 0, 0 },
    { 278, AT, 16, 0x40B6, 5, 5, 1, 0, 0, 0, 0 },
};
#define ROWS ((int)(sizeof k_row / sizeof k_row[0]))

/* The zone's script file has a command that sets this work: SCRIPT_WORK_CmdLoadWorkConst
 * (0x28) or CmdAddWork (0x26), whose first word is the work's number. */
static int file_sets(int zone, u16 work)
{
    static struct { int zone; u32 gen; u16 work; u8 yes; } kept[8];
    static int next;
    const u8 *f;
    long n = 0, p;
    int i;

    for (i = 0; i < 8; i++) {
        if (kept[i].zone == zone && kept[i].work == work && kept[i].gen == bw_data_generation()) {
            return kept[i].yes;
        }
    }
    i = next;
    next = (next + 1) % 8;
    kept[i].zone = zone;
    kept[i].work = work;
    kept[i].gen = bw_data_generation();
    kept[i].yes = 0;
    f = wp_script_file(zone, &n);
    for (p = 0; f != NULL && p + 6 <= n; p++) {         /* (some commands have an odd length) */
        const u32 cmd = (u32)f[p] | (u32)f[p + 1] << 8;

        if ((cmd == 0x28u || cmd == 0x26u) && ((u32)f[p + 2] | (u32)f[p + 3] << 8) == work) {
            kept[i].yes = 1;
            break;
        }
    }
    return kept[i].yes;
}

static int live(const Row *r)
{
    const int now = wg_event_work(r->work);
    void *ev = wz_event_work();

    if (ev == NULL || now < r->low || now > r->high || (r->need != 0u && wg_event_work(r->need) < r->at_least)
        || (r->done != 0u && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, r->done) != 0u)) {
        return 0;
    }
    return r->how == ELSEWHERE || file_sets(r->zone, r->work);
}

/* One event can have two places with a script each, on two sides of the same people. */
static int group_of(int row)
{
    int i = 0;

    while (k_row[i].zone != k_row[row].zone || k_row[i].kind != k_row[row].kind || k_row[i].work != k_row[row].work || k_row[i].low != k_row[row].low) {
        i++;
    }
    return i + 1;
}

int st_places(int zone, StPlace *out, int cap)
{
    const WzZone *z = wz_get(zone);
    int i, k, n = 0;

    for (i = 0; i < ROWS && z != NULL; i++) {
        const Row *r = &k_row[i];

        if (r->zone != zone || r->kind != AT || !live(r)) {
            continue;
        }
        for (k = 0; k < z->npos && n < cap; k++) {
            const u8 *p = z->pos + k * WZ_POS;          /* EventRec (ov010/eventdata_system.c) */
            StPlace *s = &out[n];

            if (rd16(p, 0) != r->script || rd16(p, 4) != r->work || (int)rd16(p, 2) != wg_event_work(r->work)) {
                continue;
            }
            s->group = group_of(i);
            s->number = k;
            s->who = r->who == NOBODY ? -1 : r->who;
            s->line = rd16(p, 8) == 1u ? rds16(p, 10) : -1;
            s->x = rds16(p, s->line >= 0 ? 12 : 10);
            s->z = rds16(p, s->line >= 0 ? 14 : 12);
            s->w = rds16(p, s->line >= 0 ? 16 : 14);
            s->d = rds16(p, s->line >= 0 ? 18 : 16);
            s->y = s->line >= 0 ? 0 : rds16(p, 18);
            n++;
        }
    }
    return n;
}

int st_waits(int zone, unsigned script, int leader)
{
    int i;

    for (i = 0; i < ROWS; i++) {
        const Row *r = &k_row[i];

        if (r->zone == zone && (leader ? r->kind == LEADER : r->kind == WITH && r->script == script) && live(r)) {
            return i + 1;
        }
    }
    return 0;
}

u32 st_sum(int zone)
{
    static u32 told;
    u32 sum = (u32)zone;
    char text[160] = "";
    size_t n = 0;
    int i;

    for (i = 0; i < ROWS; i++) {
        if (k_row[i].zone == zone) {
            const int on = live(&k_row[i]);

            sum = sum * 31u + (u32)wg_event_work(k_row[i].work) + (on ? 1000u : 0u);
            if (on && n + 8u < sizeof text) {
                n += (size_t)snprintf(text + n, sizeof text - n, " %d", k_row[i].script);
            }
        }
    }
    if (sum != told) {
        told = sum;
        nav_trace("story in zone %d:%s", zone, text);       /* the scripts that wait */
    }
    return sum;
}

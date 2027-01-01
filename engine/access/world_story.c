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
#include "world_story_rows.inc"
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

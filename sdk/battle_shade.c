/*
 * sdk/battle_shade.c -- light and shade on the battle's sprites, game side (docs/sprite-shading.md).
 *
 * engine/world/shade makes a sheet's shading and draws it.  This file knows which sheets a battle has, has them made on
 * the crew's threads (sdk/plat_crew.h), keeps them in the store's folder, and answers the 3D hardware when it decodes one
 * of the battle's textures (engine/g3d/hw3d.c, eidos_shade_look).
 *
 * A sheet's way: wanted (the encounter tells both sides' Pokemon and the trainers; the field, the player's own) -> at work
 * (read from the store, else made for all directions of the light and stored) -> ready.  One that nothing foretold (a
 * new form, Transform) is made for the battle's own direction alone, which takes a sixth of the time, and whole later.
 *
 * A sprite never changes in view: when its sheet is not ready the first time it is seen, it keeps the game's own drawing
 * until it is loaded again.
 *
 * While a sprite moves, the light stays where it is and the shade goes over the body.  The poses of its animations are made
 * in the battle, one sheet after the other at the low priority (engine/world/shade/poses.c).  Until they
 * are there the sprite has the shade of its resting pose, and it goes over to them in a pose where both look the same.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_shade.h"
#include "dsmem.h"
#include "g2d.h"
#include "g3d.h"
#include "input.h"
#include "mcss_pages.h"
#include "plat_crew.h"
#include "plat_thread.h"
#include "port.h"
#include "settings.h"
#include "shade.h"
#include "sun_data.h"
#include "sun_sheet.h"

#define WEAK __attribute__((weak))

/* src/game/arm9/mcss_types.h */
typedef struct ShadeAddWork {
    u32 arc, texture, palette, cell, cell_anim, multi_cell, multi_anim, header, heap;
} ShadeAddWork;
extern void MCSS_TOOL_MakeAddWorkFromPPP(void *pokemon, ShadeAddWork *out, u32 back) WEAK;
extern void MCSS_TOOL_MakeAddWorkFromParam(u32 species, u32 form, u32 sex, u32 shiny, u32 egg, ShadeAddWork *out, u32 back) WEAK;
extern u32 POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) WEAK;
extern void MCSS_TOOL_MakeAddWorkFromTrainer(u32 type, ShadeAddWork *out, u32 back) WEAK;
extern u32 POKEPARTY_GetCount(void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern void *GAME_DATA_GetMyParty(void *gd) WEAK;
extern void *GAME_DATA_GetMyStatus(void *gd) WEAK;
extern void *GAME_DATA_GetEventData(const void *gd) WEAK;
extern u32 MYSTATUS_GetSex(const void *status) WEAK;
extern void *ov010_EVENTDATA_SYSTEM_GetEncountData(void *system) WEAK;
/* engine/avatar/avatar.h */
extern int avatar_rows(const u8 *idx, int w, int h, const u16 *pal, u16 *rows, u8 *row) WEAK;

/* BattleSetupParam (src/game/arm9/btl_setup_types.h) */
#define SETUP_RULE    0x04u
#define SETUP_PARTY   0x24u
#define SETUP_TRAINER 0x48u
#define TRAINER_TYPE  0x04u         /* BattleTrainerData.trainerType */
/* McssSys, McssWork (src/game/arm9/mcss.c) */
#define SYS_TEX       0x30u         /* texTransAdrs */
#define WORK_FLAGS    0x140u
#define WORK_INDEX    0x148u
#define FLAG_MOSAIC(f) ((f) >> 24 & 15u)

#define ARC_POKE      4u            /* a/0/0/4, a/0/7/2, a/0/7/3 */
#define ARC_FRONT     72u
#define ARC_BACK      73u

static int g_log = -1;              /* EIDOS_SHADE_LOG=1 */

/* ------------------------------------------------------------------ */
/* The sheets                                                          */
/* ------------------------------------------------------------------ */

enum { S_FREE, S_WANTED, S_AT_WORK, S_READY, S_NONE };

typedef struct Sheet {
    int state;
    ShadeWho who;
    int soon;                       /* 0 made ahead, 1 the battle may need it, 2 it is seen as the battle opens */
    int one;                        /* the record is for this direction alone; -1: for all */
    int whole;                      /* ... and the whole one is on its way to the store */
    unsigned by;                    /* S_AT_WORK: the thread that makes it */
    u32 used;                       /* when it was last asked for */
    u8 *rec, *own, *head;           /* the record; the sprite's texels and its header, for the mosaic */
    u32 n, n_head;
    u64 key;
    ShadeSun *sun;                  /* a Pokemon's numbers for any light; rec is then only for its flame, NULL when it has none */
    u64 sun_pose;                   /* ... the pose it is lit for */
    int sun_lit;
    ShadeSheet *open;               /* unpacked for a direction */
    ShadeMoves *moves;              /* its poses under the light from moves_at */
    int moves_at, moves_none;       /* moves_none: there are none to be had */
} Sheet;

/* (src/game/arm9/poke_tool_param.h) */
#define PARAM_SPECIES 0x05u
#define PARAM_ABILITY 0x0Au
#define PARAM_MOVE1   0x36u
#define MOVE_TRANSFORM   144u
#define ABILITY_IMPOSTER 150u
#define DARMANITAN 555u
#define MELOETTA   648u
#define SHEETS 40u                  /* (two sides of two parties, their trainers, and what a battle adds) */
static Sheet g_sheet[SHEETS];
static u32 g_clock;

typedef struct Work {
    BwCrewJob job;
    int busy, ahead;                /* ahead: 1 for the store alone, 2 the poses of a sheet that is there */
    int soon;                       /* for a battle: not at the low priority */
    ShadeWho who;
    int dir;                        /* -1: all of them */
    u32 space;
    volatile int stop;
    int rc, stored, one;
    u8 *rec, *own, *head;
    u32 n, n_head;
    u64 key;
    ShadeSun *sun;
    ShadeMoves *moves;
} Work;
static Work g_work[BW_CREW_MAX];

static char g_dir_path[600];
static int g_at = -1;               /* the battle's direction, -1: not known yet */
static float g_dir[3];              /* ... to the light itself */
static int g_battle;                /* from the encounter to the battle's end (the summary's and the Pokedex's sprites have no light) */

/* The sprites on show, by where their texels are. */
typedef struct Slot {
    int have, had;                  /* who, was are set */
    u32 addr;                       /* its texture in the video memory */
    uintptr_t work;                 /* its McssWork */
    ShadeWho who, was;              /* was: whose texels are still there until the new ones are sent */
    int plain, was_plain;           /* ... keeps the game's drawing for this stay */
    int seen;
    u32 level;                      /* the mosaic last seen */
    u32 when;                       /* its place among all that were loaded */
    int fresh;                      /* its first picture is being drawn */
    u32 since;                      /* (the log: the frame of it) */
    int moving, pose;               /* it shows its poses; the last one */
    u64 far_key;                    /* the last way to stand that is none of the known ones, and the pose nearest to it */
    int far;
} Slot;
#define SLOTS 16u
static Slot g_slot[SLOTS];
static u32 g_loads;

static ShadeLight g_light;
static int g_shown;
static u32 g_frame;
static int g_plain_view;            /* (tests) */
static float g_hour_power = 1.0f;   /* the setting Light colour: 1 all of the hour's colour, 0.5 half */

/* The mosaic's work space, made when the first one is seen. */
typedef struct Mosaic {
    u8 out[SHADE_TEXELS / 2];
    u16 from[SHADE_TEXELS];
    ShadeSheet sheet;
} Mosaic;
static Mosaic *g_mosaic;

/* What happened to the sheets, for the log and the tests. */
static struct { u32 made, read, changed, late, shown, poses, near, unknown, drawn; double paint_ms; } g_count;

static int same(const ShadeWho *a, const ShadeWho *b)
{
    return a->kind == b->kind && a->back == b->back && a->female == b->female && a->num == b->num;
}

static int logs(void)
{
    if (g_log < 0) {
        g_log = getenv("EIDOS_SHADE_LOG") != NULL;
    }
    return g_log;
}

static int g_still;                 /* (tests: no poses) */
static int g_glow_test = -1;        /* (tests: in place of the setting Glow) */

/* Tests: the sprites as the game draws them, or the settings one after the other, to compare.  EIDOS_SHADE=0: no light
 * and shade at all; =still: the shade of the resting pose while they move; =select: SELECT goes round Light colour full,
 * half and the game's own drawing, START round Glow off, gentle and stronger. */
static int plain_view(void)
{
    static const char *const k_light[3] = { "full", "half", "original" };
    static const char *const k_glow[3] = { "off", "gentle", "stronger" };
    static int way = -1, at;            /* at: 0 full, 1 half, 2 the game's own */
    static u32 held;
    u32 now, new_keys;

    if (way < 0) {
        const char *e = getenv("EIDOS_SHADE");

        way = e != NULL && strcmp(e, "select") == 0;
        g_still = e != NULL && strcmp(e, "still") == 0;
        at = e != NULL && strcmp(e, "0") == 0 ? 2 : 0;
        held = ~0u;
        g_glow_test = way ? 2 : -1;
    }
    if (way) {
        now = bw_input_player_buttons() & (BW_KEY_SELECT | BW_KEY_START);
        new_keys = now & ~held;
        if (held == ~0u || (g_battle && new_keys != 0u)) {
            if (held != ~0u) {
                at = (new_keys & BW_KEY_SELECT) != 0u ? (at + 1) % 3 : at;
                g_glow_test = (new_keys & BW_KEY_START) != 0u ? (g_glow_test + 1) % 3 : g_glow_test;
            }
            if (logs()) {
                fprintf(stderr, "shade: Light colour %s, Glow %s\n", k_light[at], k_glow[g_glow_test]);
            }
        }
        held = now;
    }
    g_hour_power = (way ? at : eidos_settings_get(EIDOS_OPT_LIGHT_COLOUR)) == 1 ? 0.5f : 1.0f;
    return at == 2;
}

/* The game's request for a sprite as one of ours; 0: no sheet of a battler. */
static int who_of(const ShadeAddWork *a, ShadeWho *w)
{
    memset(w, 0, sizeof *w);
    if (a->arc == ARC_POKE) {
        const u32 at = a->texture % 20u;

        w->back = at >= 9u;
        w->num = (u16)(a->texture / 20u);
        w->female = (u8)(at - (w->back ? 11u : 2u));
        return at == 2u || at == 3u || at == 11u || at == 12u;
    }
    w->kind = 1;
    w->back = a->arc == ARC_BACK;
    w->num = (u16)(a->texture / 8u);
    return (a->arc == ARC_FRONT || a->arc == ARC_BACK) && a->texture % 8u == 1u;
}

static Sheet *find(const ShadeWho *w)
{
    u32 i;

    for (i = 0; i < SHEETS; i++) {
        if (g_sheet[i].state != S_FREE && same(&g_sheet[i].who, w)) {
            return &g_sheet[i];
        }
    }
    return NULL;
}

static void sheet_free(Sheet *s)
{
    free(s->rec);
    free(s->own);
    free(s->head);
    shade_sun_free(s->sun);
    free(s->open);
    free(s->moves);
    memset(s, 0, sizeof *s);
}

static void want(const ShadeWho *w, int soon)
{
    Sheet *s = find(w);
    u32 i;

    if (s == NULL) {
        if (!shade_has_recipe(w)) {
            return;
        }
        for (i = 0; i < SHEETS; i++) {
            Sheet *q = &g_sheet[i];

            if (q->state == S_FREE) {
                s = q;
                break;
            }
            if (q->state != S_AT_WORK && (s == NULL || q->used < s->used)) {
                s = q;
            }
        }
        if (s == NULL) {
            return;
        }
        sheet_free(s);
        s->who = *w;
        s->state = S_WANTED;
        s->one = -1;
    } else if (s->state == S_READY && s->one >= 0 && s->one != g_at) {
        /* (made for another battle's light alone) */
        const ShadeWho who = *w;

        sheet_free(s);
        s->who = who;
        s->state = S_WANTED;
        s->one = -1;
    }
    s->used = ++g_clock;
    s->soon = soon > s->soon ? soon : s->soon;
}

/* ------------------------------------------------------------------ */
/* The work, on the crew's threads                                     */
/* ------------------------------------------------------------------ */

void eidos_shade_slow(unsigned long long since)
{
    static int times = -1;
    unsigned long long end;

    if (times < 0) {
        times = getenv("EIDOS_SHADE_SLOW") != NULL ? atoi(getenv("EIDOS_SHADE_SLOW")) : 1;
    }
    if (times <= 1) {
        return;
    }
    end = bw_clock_ns();
    end += (end - since) * (unsigned long long)(times - 1);
    while (bw_clock_ns() < end) {
    }
}

static int read_files(const ShadeWho *w, ShadeFiles *f)
{
    static const u8 poke[SHADE_FILES] = { 2, 5, 6, 7, 8, 18 }, people[SHADE_FILES] = { 1, 3, 4, 5, 6, 0 };
    const u32 base = w->num * (w->kind != 0 ? 8u : 20u);
    BwArcFile arc;
    int i, rc = 0;

    memset(f, 0, sizeof *f);
    if (bw_arc_open(&arc, w->kind == 0 ? "a/0/0/4" : w->back ? "a/0/7/3" : "a/0/7/2") != 0) {
        return -1;
    }
    for (i = 0; i < SHADE_FILES && rc == 0; i++) {
        const u32 m = base + (w->kind != 0 ? people[i] : poke[i] + (i == SHADE_SHEET ? w->female : 0u) + (w->back && i < SHADE_FIGURE ? 9u : 0u));
        const long n = m < arc.count ? bw_arc_member_size(&arc, m) : -1;

        f->f[i].p = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
        f->f[i].n = n > 0 ? (u32)n : 0u;
        rc = f->f[i].p != NULL && bw_arc_read_member(&arc, m, f->f[i].p, (u32)n) == n ? 0 : -1;
    }
    bw_arc_close(&arc);
    return rc;
}

static void path_of(const ShadeWho *w, char *path, size_t n, const char *end)
{
    snprintf(path, n, "%s/shade_%c%u%s%s.bin%s", g_dir_path, w->kind != 0 ? 't' : 'p', w->num, w->back ? "b" : "f", w->female ? "f" : "", end);
}

static u8 *load(const ShadeWho *w, u64 sum, u32 *n)
{
    char path[700];
    FILE *f;
    u8 *p = NULL;
    long size;

    if (g_dir_path[0] == '\0') {
        return NULL;
    }
    path_of(w, path, sizeof path, "");
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size < 1 << 22 && fseek(f, 0, SEEK_SET) == 0
        && (p = (u8 *)malloc((size_t)size)) != NULL) {
        if (fread(p, 1, (size_t)size, f) != (size_t)size || !shade_current(p, (u32)size, sum)) {
            free(p);
            p = NULL;
        }
        *n = (u32)size;
    }
    fclose(f);
    return p;
}

/* As the models' store writes: whole, under another name first, so a stop half way leaves nothing half written. */
static void save(const ShadeWho *w, const u8 *rec, u32 n)
{
    char path[700], part[700];
    FILE *f;
    int ok;

    if (g_dir_path[0] == '\0') {
        return;
    }
    path_of(w, path, sizeof path, "");
    path_of(w, part, sizeof part, ".part");
    f = fopen(part, "wb");
    if (f == NULL) {
        return;
    }
    ok = fwrite(rec, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);
        ok = rename(part, path) == 0;
    }
    if (!ok) {
        remove(part);
    }
}

static void work_main(void *arg)
{
    Work *w = (Work *)arg;
    const unsigned long long t0 = bw_clock_ns();
    ShadeFiles files;
    u64 sum;
    int i, flat = 0;                /* flat: a Pokemon with no flame needs no record */

    w->rc = SHADE_NO_MEMORY;
    w->one = -1;
    if (read_files(&w->who, &files) != 0) {
        w->rc = SHADE_CHANGED;
        goto out;
    }
    sum = shade_files_sum(&files);
    if (!w->ahead) {
        w->own = (u8 *)malloc(SHADE_TEXELS / 2);
        if (w->own == NULL || shade_texels(&files, w->own) != 0) {
            goto out;
        }
        w->sun = w->who.kind == 0 ? shade_sun_new(&files, w->own) : NULL;
    }
    flat = w->who.kind == 0 && !shade_glows(&w->who, &files);
    if (w->who.kind != 0 ? shade_fits(&w->who, &files) == SHADE_FITS_NOT : !w->ahead && w->sun == NULL) {
        w->rc = w->who.num < SHADE_FORMS || w->who.kind != 0 ? SHADE_CHANGED : SHADE_NO_RECIPE;
        goto out;
    }
    if (w->ahead == 2) {
        w->rc = shade_moves(&w->who, &files, w->dir, &w->stop, &w->moves);
        goto out;
    }
    w->rec = flat ? NULL : load(&w->who, sum, &w->n);
    w->stored = w->rec != NULL;
    if (w->rec == NULL && !flat) {
        w->rc = w->who.kind == 0 ? shade_make_flame(&w->who, &files, &w->stop, &w->rec, &w->n)
                                 : shade_make(&w->who, &files, w->dir, &w->stop, &w->rec, &w->n);
        if (w->rc != 0) {
            goto out;
        }
        w->one = w->who.kind == 0 ? -1 : w->dir;
        if (w->one < 0) {
            save(&w->who, w->rec, w->n);
        }
    }
    w->rc = 0;
    if (!w->ahead) {
        w->key = shade_key(w->own);
        w->head = files.f[SHADE_HEADER].p;
        w->n_head = files.f[SHADE_HEADER].n;
        files.f[SHADE_HEADER].p = NULL;
    }
out:
    for (i = 0; i < SHADE_FILES; i++) {
        free(files.f[i].p);
    }
    eidos_shade_slow(t0);
    if (w->rc == 0 && logs()) {
        fprintf(stderr, "shade: %c%u%s%s %s in %.1f ms\n", w->who.kind != 0 ? 't' : 'p', w->who.num, w->who.back ? " back" : "", w->who.female ? " female" : "",
                w->ahead == 2 ? "poses made" : flat ? "ready" : w->stored ? "read" : w->dir < 0 ? "made" : "made for one light", (double)(bw_clock_ns() - t0) / 1e6);
    } else if (w->rc != 0 && logs()) {
        fprintf(stderr, "shade: %c%u%s: %s: %s\n", w->who.kind != 0 ? 't' : 'p', w->who.num, w->who.back ? " back" : "", w->ahead == 2 ? "no poses" : "not made",
                w->rc == SHADE_STOPPED ? "stopped" : w->rc == SHADE_NO_MEMORY ? "no memory" : w->rc == SHADE_NO_RECIPE ? "no recipe" : "not the sprite of its recipe");
    }
}

/* Work for the sheet `who` on a free thread from `from` to before `to`; the thread, or -1 when all of them are taken.  In
 * the game thread 0 is for what is made ahead: at its low priority it may stand still for long on a busy machine, and a
 * battle's sheets never wait for it. */
static int give(const ShadeWho *who, int dir, int ahead, int soon, unsigned from, unsigned to)
{
    unsigned i;

    for (i = from; i < to && i < BW_CREW_MAX; i++) {
        Work *w = &g_work[i];

        if (w->busy) {
            continue;
        }
        memset(w, 0, sizeof *w);
        w->who = *who;
        w->dir = dir;
        w->ahead = ahead;
        w->soon = soon;
        w->space = shade_recipe_space(who);
        w->job.fn = work_main;
        w->job.arg = w;
        if (!bw_crew_give(i, &w->job, soon)) {
            continue;
        }
        w->busy = 1;
        return (int)i;
    }
    return -1;
}

void eidos_shade_stop(void)
{
    unsigned i;

    for (i = 0; i < BW_CREW_MAX; i++) {
        g_work[i].stop = 1;
    }
}

/* What the crew has finished. */
static void collect(void)
{
    unsigned i;

    for (i = 0; i < BW_CREW_MAX; i++) {
        Work *w = &g_work[i];
        Sheet *s;

        if (!w->busy || !bw_crew_done(&w->job)) {
            continue;
        }
        w->busy = 0;
        if (w->ahead == 2) {
            s = find(&w->who);
            if (s != NULL && s->state == S_READY && w->rc != SHADE_STOPPED) {
                free(s->moves);
                s->moves = w->moves;
                s->moves_at = w->dir;
                s->moves_none = w->rc != 0;
                w->moves = NULL;
                g_count.poses += s->moves != NULL ? s->moves->n : 0u;
            }
            free(w->moves);
            w->moves = NULL;
            continue;
        }
        if (w->rc == 0) {
            g_count.made += !w->stored;
            g_count.read += w->stored != 0;
        }
        s = w->ahead ? NULL : find(&w->who);
        if (s != NULL && s->state == S_AT_WORK && s->by == i) {
            if (w->rc == 0) {
                s->rec = w->rec;
                s->n = w->n;
                s->own = w->own;
                s->head = w->head;
                s->n_head = w->n_head;
                s->key = w->key;
                s->one = w->one;
                s->sun = w->sun;
                s->sun_lit = 0;
                s->state = S_READY;
                w->rec = w->own = w->head = NULL;
                w->sun = NULL;
            } else {
                s->state = w->rc == SHADE_STOPPED ? S_WANTED : S_NONE;
                if (w->rc == SHADE_CHANGED) {
                    g_count.changed++;
                    fprintf(stderr, "shade: %s %u%s is not the sprite its shading was drawn for: it keeps its own drawing (%u so far)\n",
                            s->who.kind != 0 ? "trainer" : "Pokemon", s->who.num, s->who.back ? ", from behind," : "", g_count.changed);
                }
            }
        }
        free(w->rec);
        free(w->own);
        free(w->head);
        shade_sun_free(w->sun);
        w->rec = w->own = w->head = NULL;
        w->sun = NULL;
    }
}

/* The work space in use; soon: by a battle's sheets alone (the others were told to stop). */
static u32 space_taken(int soon)
{
    u32 n = 0;
    unsigned i;

    for (i = 0; i < BW_CREW_MAX; i++) {
        n += g_work[i].busy && g_work[i].soon >= soon ? g_work[i].space : 0u;
    }
    return n;
}

#if UINTPTR_MAX > 0xFFFFFFFFu || defined(__wasm__)
#define SPACE_MOST (96u * 1024u * 1024u)
#else
#define SPACE_MOST (48u * 1024u * 1024u)
#endif

static int fits(const ShadeWho *w, int soon)
{
    const u32 taken = space_taken(soon);

    return taken == 0u || taken + shade_recipe_space(w) <= SPACE_MOST;
}

/* The sheets that are wanted, those of a battle first. */
static void give_wanted(int least)
{
    for (;;) {
        const unsigned urgent = bw_crew_size() >= 4u ? 3u : 2u;
        Sheet *best = NULL;
        int by, soon;
        u32 i;

        for (i = 0; i < SHEETS; i++) {
            Sheet *s = &g_sheet[i];

            /* (of two alike, the one that was asked for first) */
            if (s->state == S_WANTED && s->soon >= least
                && (best == NULL || s->soon > best->soon || (s->soon == best->soon && s->used < best->used))) {
                best = s;
            }
        }
        if (best == NULL) {
            return;
        }
        soon = best->soon != 0;
        by = !fits(&best->who, soon) ? -1 : soon ? give(&best->who, g_at, 0, 1, 1, urgent) : give(&best->who, -1, 0, 0, 0, 1);
        if (by < 0) {
            return;
        }
        best->state = S_AT_WORK;
        best->by = (unsigned)by;
    }
}

/* ------------------------------------------------------------------ */
/* The whole run                                                       */
/* ------------------------------------------------------------------ */

static unsigned g_next;             /* the next recipe of the run */
static int g_whole = -1;            /* every sheet is in the store: -1 not looked yet */

static void whole_path(char *path, size_t n)
{
    snprintf(path, n, "%s/shade.txt", g_dir_path);
}

static int whole(void)
{
    if (g_whole < 0) {
        unsigned long long stamp = 0;
        char path[700];
        FILE *f;

        g_whole = 0;
        whole_path(path, sizeof path);
        f = g_dir_path[0] != '\0' ? fopen(path, "rb") : NULL;
        if (f != NULL) {
            g_whole = fscanf(f, "%llx", &stamp) == 1 && stamp == shade_stamp();
            fclose(f);
        }
    }
    return g_whole;
}

static int working(void)
{
    unsigned i;

    for (i = 0; i < BW_CREW_MAX; i++) {
        if (g_work[i].busy) {
            return 1;
        }
    }
    return 0;
}

/* The next sheets of the run, on `hands` threads.  0 when it is through. */
static int run_on(unsigned threads)
{
    ShadeWho who;

    if (whole() || g_dir_path[0] == '\0') {
        return 0;
    }
    while (shade_recipe_at(g_next, &who)) {
        if (!fits(&who, 0) || give(&who, -1, 1, 0, 0, threads) < 0) {
            return 1;
        }
        g_next++;
    }
    if (working()) {
        return 1;
    }
    {
        char path[700];
        FILE *f;

        whole_path(path, sizeof path);
        f = fopen(path, "wb");
        if (f != NULL) {
            fprintf(f, "%016llx\n", (unsigned long long)shade_stamp());
            fclose(f);
        }
    }
    g_whole = 1;
    if (logs()) {
        fprintf(stderr, "shade: every sheet is stored (%u made, %u were there)\n", g_count.made, g_count.read);
    }
    return 0;
}

/* A battle: what is made at the low priority stops, and its turn comes again. */
static void stop_ahead(void)
{
    unsigned i;

    for (i = 0; i < BW_CREW_MAX; i++) {
        if (g_work[i].busy && !g_work[i].soon && !g_work[i].stop) {
            Sheet *s = find(&g_work[i].who);
            unsigned k;
            ShadeWho who;

            g_work[i].stop = 1;
            if (g_work[i].ahead == 2) {
                continue;
            }
            if (!g_work[i].ahead) {
                if (s != NULL && s->state == S_AT_WORK && s->by == i) {
                    s->state = S_WANTED;
                }
                continue;
            }
            if (s != NULL) {
                s->whole = 0;
            }
            for (k = 0; shade_recipe_at(k, &who); k++) {
                if (same(&who, &g_work[i].who)) {
                    g_next = k < g_next ? k : g_next;
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* What will be wanted                                                 */
/* ------------------------------------------------------------------ */

void eidos_shade_store(const char *dir)
{
    shade_sun_source(bw_sun_data);
    snprintf(g_dir_path, sizeof g_dir_path, "%s", dir);
}

static int ptr_ok(uintptr_t a)
{
    return bw_ds_game_ptr((const void *)a) && (a & 3u) == 0;
}

static uintptr_t rd32(uintptr_t base, u32 off)
{
    u32 v;

    memcpy(&v, (const void *)(base + off), 4);
    return v;
}

static void want_party(uintptr_t party, int back, u32 first, int soon)
{
    u32 i, n;

    if (!ptr_ok(party) || POKEPARTY_GetCount == NULL || POKEPARTY_GetMember == NULL || MCSS_TOOL_MakeAddWorkFromPPP == NULL) {
        return;
    }
    n = POKEPARTY_GetCount((void *)party);
    for (i = 0; i < n && i < 6u && i < first; i++) {
        ShadeAddWork a;
        ShadeWho w;

        MCSS_TOOL_MakeAddWorkFromPPP(POKEPARTY_GetMember((void *)party, i), &a, (u32)back);
        if (who_of(&a, &w)) {
            want(&w, soon);
        }
    }
}

/* What a Pokemon of the party may turn into in the battle: the two forms of Darmanitan and Meloetta.  1 when one of them
 * may take a foe's shape (the move Transform, the ability Imposter). */
static int want_changes(uintptr_t party, int back)
{
    u32 i, k, n;
    int copies = 0;

    if (!ptr_ok(party) || POKEPARTY_GetCount == NULL || POKEPARTY_GetMember == NULL || POKE_TOOL_GetPartyValue == NULL
        || MCSS_TOOL_MakeAddWorkFromParam == NULL) {
        return 0;
    }
    n = POKEPARTY_GetCount((void *)party);
    for (i = 0; i < n && i < 6u; i++) {
        void *const pp = POKEPARTY_GetMember((void *)party, i);
        const u32 species = POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0);

        for (k = 0; k < 4u; k++) {
            copies |= POKE_TOOL_GetPartyValue(pp, PARAM_MOVE1 + k, 0) == MOVE_TRANSFORM;
        }
        copies |= POKE_TOOL_GetPartyValue(pp, PARAM_ABILITY, 0) == ABILITY_IMPOSTER;
        for (k = 0; k < 2u && (species == DARMANITAN || species == MELOETTA); k++) {
            ShadeAddWork a;
            ShadeWho w;

            MCSS_TOOL_MakeAddWorkFromParam(species, k, 0, 0, 0, &a, (u32)back);
            if (who_of(&a, &w)) {
                want(&w, 1);
            }
        }
    }
    return copies;
}

static void want_trainer(u32 type, int back, int soon)
{
    ShadeAddWork a;
    ShadeWho w;

    if (MCSS_TOOL_MakeAddWorkFromTrainer != NULL) {
        MCSS_TOOL_MakeAddWorkFromTrainer(type, &a, (u32)back);
        if (who_of(&a, &w)) {
            want(&w, soon);
        }
    }
}

static u32 g_me;                    /* the player's trainer class (the setup names none for them) */
static int g_me_have;

void eidos_shade_battle(uintptr_t setup)
{
    static const u32 first[4] = { 1, 2, 3, 3 };     /* single, double, triple, rotation: how many are out */
    static const u32 k_order[4] = { 1, 3, 0, 2 };
    u32 i, out;

    g_at = -1;
    g_battle = 1;
    stop_ahead();
    for (i = 0; i < SLOTS; i++) {       /* (a battle with no encounter in the field: some are loaded already) */
        if (g_slot[i].have) {
            want(&g_slot[i].who, 2);
        }
    }
    if (!ptr_ok(setup)) {
        return;
    }
    out = first[rd32(setup, SETUP_RULE) & 3u];
    /* what the battle opens with: the other side, then the player and their first Pokemon */
    /* parties and trainers: 0 the player, 1 the foe, 2 the player's partner, 3 the foe's */
    for (i = 0; i < 4u; i++) {
        const uintptr_t t = rd32(setup, SETUP_TRAINER + 4u * k_order[i]);

        if (ptr_ok(t)) {
            want_trainer((u32)rd32(t, TRAINER_TYPE), (k_order[i] & 1u) == 0u, 2);
        } else if (k_order[i] == 0u && g_me_have) {
            want_trainer(g_me, 1, 2);
        }
        want_party(rd32(setup, SETUP_PARTY + 4u * k_order[i]), (k_order[i] & 1u) == 0u, out, 2);
    }
    for (i = 0; i < 4u; i++) {
        want_party(rd32(setup, SETUP_PARTY + 4u * i), (i & 1u) == 0u, 6u, 1);
    }
    for (i = 0; i < 4u; i++) {
        const int back = (i & 1u) == 0u;

        if (want_changes(rd32(setup, SETUP_PARTY + 4u * i), back)) {
            want_party(rd32(setup, SETUP_PARTY + 4u * ((i + 1u) & 1u)), back, 6u, 1);
            want_party(rd32(setup, SETUP_PARTY + 4u * (((i + 1u) & 1u) + 2u)), back, 6u, 1);
        }
    }
}

/* One Pokemon that is about to stand there (--preview-serve, sdk/preview.h). */
void eidos_shade_mon(void *pp, int back)
{
    ShadeAddWork a;
    ShadeWho w;

    if (pp == NULL || MCSS_TOOL_MakeAddWorkFromPPP == NULL) {
        return;
    }
    MCSS_TOOL_MakeAddWorkFromPPP(pp, &a, (u32)back);
    if (who_of(&a, &w)) {
        want(&w, 2);
    }
}

/* The wild Pokemon of the zone (EncountData, src/game/ov021/field_encount_types.h: 56 slots from +8, the species in the
 * low 11 bits and the form in the 5 above, 31 for a form drawn by lot). */
static void want_wild(uintptr_t gd)
{
    uintptr_t event, data;
    u32 i;

    if (GAME_DATA_GetEventData == NULL || ov010_EVENTDATA_SYSTEM_GetEncountData == NULL || MCSS_TOOL_MakeAddWorkFromParam == NULL) {
        return;
    }
    event = (uintptr_t)GAME_DATA_GetEventData((const void *)gd);
    data = ptr_ok(event) ? (uintptr_t)ov010_EVENTDATA_SYSTEM_GetEncountData((void *)event) : 0;
    if (!ptr_ok(data)) {
        return;
    }
    for (i = 0; i < 56u; i++) {
        const u32 v = (u32)rd32(data, 8u + 4u * i) & 0xFFFFu, species = v & 0x7FFu, form = v >> 11;
        ShadeAddWork a;
        ShadeWho w;
        u32 sex;

        if (species < 494u || species > 649u) {
            continue;                   /* (the recipes are for the Pokemon of Unova; 0: an empty slot) */
        }
        for (sex = 0; sex < 2u; sex++) {
            MCSS_TOOL_MakeAddWorkFromParam(species, form == 31u ? 0u : form, sex, 0, 0, &a, 0);
            if (who_of(&a, &w)) {
                want(&w, 0);
            }
        }
    }
}

void eidos_shade_field(uintptr_t gd, unsigned zone)
{
    static unsigned last = 0xFFFFFFFFu, frame;

    if (!ptr_ok(gd) || (frame++ % 64u != 0u && zone == last)) {
        return;
    }
    if (GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetSex != NULL) {
        const uintptr_t me = (uintptr_t)GAME_DATA_GetMyStatus((void *)gd);

        if (ptr_ok(me)) {
            g_me = MYSTATUS_GetSex((const void *)me);
            g_me_have = 1;
            want_trainer(g_me, 1, 0);
        }
    }
    if (GAME_DATA_GetMyParty != NULL) {
        want_party((uintptr_t)GAME_DATA_GetMyParty((void *)gd), 1, 6u, 0);
    }
    if (zone != last) {
        last = zone;
        if (!bw_crew_carried()) {       /* (a phone makes only what a battle needs, and the player's own) */
            want_wild(gd);
        }
    }
}

/* Whether a sheet's poses are still to be made. */
static int no_poses(const Sheet *of)
{
    return of != NULL && of->state == S_READY && !of->moves_none && !shade_is_still(&of->who) && (of->moves == NULL || of->moves_at != g_at);
}

/* The poses, one sheet after the other: of the sprites on show, of those that are loaded, of those the battle opens with,
 * so that most are there before their sprite comes into view, and then of the others it may need.  Only those of a
 * sprite that is loaded are not made at the low priority: on a busy machine that thread may get no turn in a whole battle. */
static void give_poses(void)
{
    const ShadeWho *who = NULL;
    u32 i, first = 0xFFFFFFFFu;
    int soon, low = 0;

    if (g_at < 0 || g_still) {
        return;
    }
    for (i = 0; i < BW_CREW_MAX; i++) {
        if (g_work[i].busy && g_work[i].ahead == 2) {
            if (g_work[i].soon) {
                return;
            }
            low = 1;
        }
    }
    for (i = 0; i < SLOTS; i++) {
        const Slot *const s = &g_slot[i];
        const u32 at = s->seen ? s->when : 0x80000000u + s->when;

        if (s->have && !s->plain && at < first && no_poses(find(&s->who))) {
            first = at;
            who = &s->who;
        }
    }
    for (i = 0; i < SHEETS && first == 0xFFFFFFFFu; i++) {
        const int least = bw_crew_carried() ? 2 : 1;

        if (g_sheet[i].soon >= least && (who == NULL || g_sheet[i].soon > find(who)->soon) && no_poses(&g_sheet[i])) {
            who = &g_sheet[i].who;
        }
    }
    soon = first != 0xFFFFFFFFu;
    if (who == NULL || (low && !soon)) {
        return;
    }
    for (i = 0; i < BW_CREW_MAX && soon; i++) {     /* (it comes into view while the low thread is still at it) */
        g_work[i].stop |= g_work[i].busy && g_work[i].ahead == 2 && same(&g_work[i].who, who);
    }
    if (fits(who, soon)) {
        (void)(soon ? give(who, g_at, 2, 1, 1, bw_crew_size() >= 4u ? 3u : 2u) : give(who, g_at, 2, 0, 0, 1));
    }
}

void eidos_shade_frame(int wanted, int battle, int busy)
{
    static int was;
    u32 i;

    g_frame++;
    collect();
    g_plain_view = plain_view();
    if (was && !battle) {
        /* the battle is over: what is unpacked goes, the packed records stay for the next one, and the poses in case it
         * has the same light */
        for (i = 0; i < BW_CREW_MAX; i++) {
            g_work[i].stop |= g_work[i].busy && g_work[i].ahead == 2;
        }
        for (i = 0; i < SHEETS; i++) {
            free(g_sheet[i].open);
            g_sheet[i].open = NULL;
            g_sheet[i].soon = 0;
        }
        free(g_mosaic);
        g_mosaic = NULL;
        memset(g_slot, 0, sizeof g_slot);
        g_light.on = 0;
        g_battle = 0;
        g_at = -1;
        if (logs()) {
            fprintf(stderr, "shade: battle over: %u sprites shaded, %u came too late, %u changed; %u sheets made, %u read\n",
                    g_count.shown, g_count.late, g_count.changed, g_count.made, g_count.read);
            fprintf(stderr, "shade: %u poses made; %u pictures drawn, %.3f ms each; %u poses nearest to an unknown one, %u unknown\n",
                    g_count.poses, g_count.drawn, g_count.drawn != 0u ? g_count.paint_ms / g_count.drawn : 0.0, g_count.near, g_count.unknown);
        }
    }
    was = battle;
    if (!wanted) {
        return;
    }
    give_wanted(1);
    if (battle) {
        give_poses();
    }
    if (busy) {
        return;
    }
    give_wanted(0);
    for (i = 0; i < SHEETS && !battle; i++) {
        Sheet *s = &g_sheet[i];

        if (s->state == S_READY && s->one >= 0 && !s->whole && fits(&s->who, 0)) {
            s->whole = give(&s->who, -1, 1, 0, 0, 1) >= 0;
        }
    }
    if (!bw_crew_carried()) {
        (void)run_on(1u);
    }
}

/* ---- the Prepare Battle Assets screen ---- */

static unsigned long long g_prep_over;

void eidos_shade_prepare_begin(void)
{
    g_prep_over = 0;
}

int eidos_shade_prepare_frame(int over)
{
    collect();
    if (bw_crew_carried()) {
        return 0;
    }
    if (over && g_prep_over == 0) {
        g_prep_over = bw_clock_ns();
        if (logs()) {
            fprintf(stderr, "shade: the models are done, %u sheets given so far\n", g_next);
        }
    }
    if (over && bw_clock_ns() - g_prep_over > 3000000000ull) {
        return 0;
    }
    return run_on(bw_crew_size() < 6u ? bw_crew_size() : 6u);
}

void eidos_shade_prepare_end(void)
{
    if (logs()) {
        fprintf(stderr, "shade: the screen closes, %u sheets given\n", g_next);
    }
}

/* ------------------------------------------------------------------ */
/* The sprites on show                                                 */
/* ------------------------------------------------------------------ */

static void loaded(uintptr_t sys, uintptr_t work, const ShadeAddWork *a)
{
    const u32 addr = (u32)rd32(sys, SYS_TEX) + ((u32)rd32(work, WORK_INDEX) << 14);
    Slot *s = NULL;
    ShadeWho w;
    u32 i;

    for (i = 0; i < SLOTS && s == NULL; i++) {
        s = g_slot[i].have && g_slot[i].addr == addr ? &g_slot[i] : NULL;
    }
    for (i = 0; i < SLOTS && s == NULL; i++) {
        s = !g_slot[i].have ? &g_slot[i] : NULL;
    }
    if (s == NULL) {                    /* (else the one that was loaded first) */
        s = &g_slot[0];
        for (i = 1; i < SLOTS; i++) {
            s = g_slot[i].when < s->when ? &g_slot[i] : s;
        }
    }
    s->when = ++g_loads;
    s->had = s->have;
    s->was = s->who;
    s->was_plain = s->plain;
    memset(&w, 0, sizeof w);
    s->have = !bw_mcss_pages_has((const void *)work) && who_of(a, &w);     /* (a sheet of many pages is a mod's own) */
    s->who = w;
    s->addr = addr;
    s->work = work;
    s->plain = s->seen = 0;
    s->moving = 0;
    s->pose = -1;
    s->far_key = 0;
    if (s->have && g_battle) {
        want(&w, 2);
    }
}

void bw_mcss_loaded(void *sys, void *work, const void *add)
{
    if (ptr_ok((uintptr_t)sys) && ptr_ok((uintptr_t)work)) {
        loaded((uintptr_t)sys, (uintptr_t)work, (const ShadeAddWork *)add);
    }
}

/* ---- the light ---- */

/* power: the setting Light colour (g_hour_power). */
static void light_of(ShadeLight *l, float strength, float hour[2][3], int glow, float power)
{
    static const float k_glow[3] = { 0.0f, 1.0f, 1.8f };
    float top;
    int f, c;

    /* (in steps: the light of a change of weather comes over some seconds, and each step is a picture to draw) */
    l->strength = floorf(strength * 50.0f + 0.5f) / 50.0f;
    l->glow = k_glow[glow < 0 || glow > 2 ? 2 : glow];
    /* The hour's own colour as the map has it, to the setting's power, and no darkening of what stands in the light (its strongest channel stays). */
    top = fmaxf(hour[0][0], fmaxf(hour[0][1], hour[0][2]));
    for (f = 0; f < 2; f++) {
        for (c = 0; c < 3; c++) {
            l->hour[f][c] = top > 0.0f ? powf(fmaxf(0.0f, hour[f][c]) / top, power) : 1.0f;
        }
    }
    l->dark = fmaxf(0.0f, 1.0f - (0.299f * hour[0][0] + 0.587f * hour[0][1] + 0.114f * hour[0][2]));
}

void eidos_shade_light(const float *dir, float strength, float hour[2][3], int shown)
{
    g_shown = shown;
    g_light.on = dir != NULL;
    if (dir == NULL) {
        return;
    }
    if (g_at < 0) {
        g_at = shade_dir(dir);
        memcpy(g_dir, dir, sizeof g_dir);
        if (logs()) {
            fprintf(stderr, "shade: the light of the battle: %.3f %.3f %.3f, direction %d, strength %.2f, hour %.3f %.3f %.3f and %.3f %.3f %.3f\n",
                    (double)dir[0], (double)dir[1], (double)dir[2], g_at, (double)strength, (double)hour[0][0], (double)hour[0][1],
                    (double)hour[0][2], (double)hour[1][0], (double)hour[1][1], (double)hour[1][2]);
        }
    }
    light_of(&g_light, strength, hour, g_glow_test >= 0 ? g_glow_test : eidos_settings_get(EIDOS_OPT_GLOW), g_hour_power);
    if (logs()) {
        static float was[2][3];

        if (memcmp(was, g_light.hour, sizeof was) != 0) {
            memcpy(was, g_light.hour, sizeof was);
            fprintf(stderr, "shade: factors: light %.3f %.3f %.3f shade %.3f %.3f %.3f, power %.1f, strength %.2f\n",
                    (double)g_light.hour[0][0], (double)g_light.hour[0][1], (double)g_light.hour[0][2], (double)g_light.hour[1][0],
                    (double)g_light.hour[1][1], (double)g_light.hour[1][2], (double)g_hour_power, (double)g_light.strength);
        }
    }
}

/* ---- the 3D hardware's questions (engine/g3d/hw3d.c) ---- */

int eidos_shade_wants(void);
u64 eidos_shade_look(u32 key_tex, u32 key_pal, const u8 *texel, const G3dGeom *geom);
void eidos_shade_paint(const u8 *texel, const u8 *pal, u8 *rgba);

static struct { const ShadeSheet *sheet; const Sheet *of; u32 flame; int pose; } g_now;

/* pose: the key of the pose it is drawn in, where shade_sun_poses asks for it. */
static const ShadeSheet *opened(Sheet *s, u64 pose)
{
    if (s->open == NULL || s->open->dir != g_at) {
        if (s->open == NULL) {
            s->open = (ShadeSheet *)malloc(sizeof *s->open);
        }
        if (s->open != NULL && s->rec == NULL && s->sun != NULL) {
            shade_blank(s->open, g_at);
        } else if (s->open == NULL || shade_open(s->rec, s->n, g_at, s->open) != 0) {
            free(s->open);
            s->open = NULL;
        }
        s->sun_lit = 0;
    }
    if (s->open != NULL && s->sun != NULL && (!s->sun_lit || pose != s->sun_pose)) {
        shade_sun_light(s->sun, g_dir, pose, s->open);
        s->sun_lit = 1;
        s->sun_pose = pose;
    }
    return s->open;
}

/* The sheet's shading when `texel` is its picture, plain or in the mosaic of `level`; else NULL. */
static const ShadeSheet *match(Sheet *s, const u8 *texel, u64 key, u32 level, u64 pose)
{
    const ShadeSheet *o;
    u32 i;

    if (level == 0u) {
        return s->key == key ? opened(s, pose) : NULL;
    }
    if (g_mosaic == NULL) {
        g_mosaic = (Mosaic *)malloc(sizeof *g_mosaic);
        if (g_mosaic == NULL) {
            return NULL;
        }
    }
    shade_mosaic(s->own, s->head, s->n_head, (int)level, g_mosaic->out, g_mosaic->from);
    if (memcmp(g_mosaic->out, texel, sizeof g_mosaic->out) != 0 || (o = opened(s, pose)) == NULL) {
        return NULL;
    }
    g_mosaic->sheet = *o;
    for (i = 0; i < SHADE_TEXELS; i++) {
        g_mosaic->sheet.at[i] = o->at[g_mosaic->from[i]];
        g_mosaic->sheet.glow[i] = o->glow[g_mosaic->from[i]];
        g_mosaic->sheet.sun[i] = o->sun[g_mosaic->from[i]];
    }
    return &g_mosaic->sheet;
}

/* Texels of its flame in the parts of the sheet that are drawn now. */
static u32 flame_drawn(const ShadeSheet *s, u32 key_tex, u32 key_pal, const G3dGeom *geom)
{
    u32 i, j, n = 0;
    int x, y;

    if (s->glow_most == 0u) {
        return 0;
    }
    for (i = 0; i < geom->n_polys; i++) {
        const G3dPoly *q = &geom->polys[i];
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;

        if ((q->teximage & 0x3FF0FFFFu) != key_tex || (q->pltt_base & 0x1FFFu) != key_pal) {
            continue;
        }
        for (j = 0; j < q->count; j++) {
            const G3dVertex *v = &geom->verts[geom->idx[q->first + j]];
            const float a = (float)v->s / 16.0f, b = (float)v->t / 16.0f;

            x0 = fminf(x0, a);
            x1 = fmaxf(x1, a);
            y0 = fminf(y0, b);
            y1 = fmaxf(y1, b);
        }
        for (y = (int)fmaxf(y0, 0.0f); y < (int)(y1 + 0.5f) && y < SHADE_H; y++) {
            for (x = (int)fmaxf(x0, 0.0f); x < (int)(x1 + 0.5f) && x < SHADE_W; x++) {
                n += s->glow[y * SHADE_W + x] == 255u;
            }
        }
    }
    return n;
}

/* ---- the pose of a sprite ---- */

/* Where a sequence stands (src/game/arm9/mcss.c, McssAnimCtrl): the frame's number; its number among those of `bank` in
 * *seq.  -1: nothing set. */
static int stands(uintptr_t ctrl, uintptr_t bank, u32 *seq)
{
    const uintptr_t cur = rd32(ctrl, 0u), q = rd32(ctrl, 0x1Cu);
    uintptr_t frames;

    if (!ptr_ok(cur) || !ptr_ok(q) || !ptr_ok(frames = rd32(q, 0xCu)) || cur < frames) {
        return -1;
    }
    if (seq != NULL) {
        *seq = (u32)((q - rd32(bank, 4u)) / 16u);
    }
    return (int)((cur - frames) / 8u);
}

/* How the sprite with this McssWork stands: its sequence, that one's frame (the result, -1: nothing set) and the frame of
 * each of its *n nodes. */
static int standing(uintptr_t work, u32 *seq, u16 node[256], u32 *count)
{
    const uintptr_t bank = rd32(work, 0x28u), nodes = rd32(work, 0x68u + 0xCu), all = rd32(work, 0x68u + 0x10u);
    uintptr_t content, shown, cell;
    u32 i, n;
    int top;

    if (!ptr_ok(bank) || !ptr_ok(nodes) || !ptr_ok(all) || (top = stands(work + 0x34u, bank, seq)) < 0) {
        return -1;
    }
    content = rd32(rd32(work, 0x34u), 0u);
    shown = rd32(all, 4u);
    if (!bw_ds_game_ptr((const void *)content) || !ptr_ok(shown)) {
        return -1;
    }
    shown += 8u * (rd32(content & ~(uintptr_t)3u, 0u) >> ((content & 2u) * 8u) & 0xFFFFu);
    n = (u32)rd32(shown, 0u) & 0xFFFFu;
    cell = rd32(shown, 4u);
    if (!ptr_ok(cell) || n > 256u) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        const int at = stands(nodes + 0x5Cu * ((u32)rd32(cell, 8u * i + 4u) >> 24), 0, NULL);

        if (at < 0) {
            return -1;
        }
        node[i] = (u16)at;
    }
    *count = n;
    return top;
}

/* The number of the pose the sprite of `s` is drawn in, or of the nearest one; -1: there is none. */
static int pose_of(Slot *s, const ShadeMoves *m)
{
    u16 node[256];
    u32 seq = 0, n = 0;
    const int top = standing(s->work, &seq, node, &n);
    int k;
    u64 key;

    if (top < 0) {
        return -1;
    }
    key = shade_pose_key(seq, (u32)top, node, n);
    k = shade_moves_find(m, key);
    if (k >= 0) {
        return k;
    }
    if (key != s->far_key) {
        s->far_key = key;
        s->far = shade_moves_near(m, seq, (u32)top, node, n);
        g_count.near += s->far >= 0;
    }
    return s->far;
}

/* The key of its pose for a sheet some of whose dots have other numbers in some poses, else 0. */
static u64 sun_pose_of(const Slot *s, const Sheet *of)
{
    u16 node[256];
    u32 seq = 0, n = 0;
    int top;

    if (of->sun == NULL || !shade_sun_poses(of->sun) || (top = standing(s->work, &seq, node, &n)) < 0) {
        return 0;
    }
    return shade_pose_key(seq, (u32)top, node, n);
}

/* The pose to draw the sprite in, -1: as at rest. */
static int moving(Slot *s, const Sheet *of, u32 level)
{
    const ShadeMoves *const m = of->moves;
    int k;

    if (m == NULL || of->moves_at != g_at) {
        s->moving = 0;
        return -1;
    }
    k = pose_of(s, m);
    if (k < 0) {
        g_count.unknown++;
        k = s->pose;
    }
    s->pose = k;
    if (k < 0 || level != 0u) {         /* (the mosaic has the light of the resting pose) */
        return -1;
    }
    if (!s->moving && (s->fresh || m->at[k + 1] - m->at[k] <= m->least)) {
        s->moving = 1;
        if (logs()) {
            fprintf(stderr, "shade: %c%u%s: moves, %u poses, %u left out, %u texels change at the first, %u frames after it came into view\n", s->who.kind != 0 ? 't' : 'p',
                    s->who.num, s->who.back ? " back" : "", m->n, m->left_out, m->at[k + 1] - m->at[k], g_frame - s->since);
        }
    }
    return s->moving && m->at[k + 1] != m->at[k] ? (int)m->like[k] : -1;
}

static u64 mix(u64 h, const void *p, u32 n)
{
    const u8 *b = (const u8 *)p;

    while (n-- > 0u) {
        h = (h ^ *b++) * 0x100000001B3ull;
    }
    return h;
}

/* 0 where _look would answer 0 for every sheet. */
int eidos_shade_wants(void)
{
    return !g_plain_view && g_battle && g_light.on && g_at >= 0;
}

u64 eidos_shade_look(u32 key_tex, u32 key_pal, const u8 *texel, const G3dGeom *geom)
{
    const u32 addr = (key_tex & 0xFFFFu) << 3;
    const ShadeSheet *got = NULL;
    Slot *s = NULL;
    Sheet *of = NULL;
    u32 i, level, levels[3], k;
    int pose = -1;
    u64 key, h, stand = 0;

    g_now.sheet = NULL;
    if (!eidos_shade_wants()) {
        return 0;
    }
    for (i = 0; i < SLOTS && s == NULL; i++) {
        s = g_slot[i].have && g_slot[i].addr == addr ? &g_slot[i] : NULL;
    }
    if (s == NULL) {
        return 0;
    }
    of = find(&s->who);
    if (!s->seen && of != NULL && g_shown) {
        /* its first picture in view says how it is drawn for its stay */
        s->seen = s->fresh = 1;
        s->since = g_frame;
        s->plain = of->state == S_WANTED || of->state == S_AT_WORK;
        g_count.late += s->plain != 0;
        g_count.shown += of->state == S_READY;
        if (logs()) {
            fprintf(stderr, "shade: %c%u%s: %s\n", s->who.kind != 0 ? 't' : 'p', s->who.num, s->who.back ? " back" : "",
                    s->plain ? "too late, it keeps its own drawing for this stay" : of->state == S_READY ? "shaded" : "its own drawing");
        }
    }
    level = FLAG_MOSAIC(rd32(s->work, WORK_FLAGS));
    levels[0] = level;
    levels[1] = s->level;               /* (the texels are sent a frame after the game asks for them) */
    levels[2] = 0u;
    s->level = level;
    key = shade_key(texel);
    for (i = 0; i < 2u && got == NULL; i++) {
        const int plain = i == 0u ? s->plain : s->was_plain;

        of = i == 0u ? of : s->had ? find(&s->was) : NULL;
        if (of == NULL || of->state != S_READY || plain) {
            continue;
        }
        stand = i == 0u ? sun_pose_of(s, of) : 0;
        for (k = 0; k < 3u && got == NULL; k++) {
            if (k == 0u || levels[k] != levels[k - 1u]) {
                got = match(of, texel, key, levels[k], stand);
                pose = got != NULL && i == 0u ? moving(s, of, levels[k]) : -1;
            }
        }
    }
    s->fresh = 0;
    if (got == NULL) {
        return 0;
    }
    g_now.sheet = got;
    g_now.of = of;
    g_now.pose = pose;
    g_now.flame = g_light.glow > 0.0f && g_light.dark > 0.0f ? flame_drawn(got, key_tex, key_pal, geom) : 0u;
    h = mix(0xCBF29CE484222325ull, &g_light, sizeof g_light);
    h = mix(h, &of->key, sizeof of->key);
    h = mix(h, &g_dir, sizeof g_dir);
    h = mix(h, &stand, sizeof stand);
    k = shade_flame_level(got, g_now.flame);
    h = mix(h, &k, sizeof k);
    if (pose >= 0) {
        h = mix(h, &pose, sizeof pose);
    }
    return h | 1u;
}

void eidos_shade_paint(const u8 *texel, const u8 *pal, u8 *rgba)
{
    u16 own[16], rows[16 * SHADE_ROWS];
    const unsigned long long t0 = bw_clock_ns();
    const ShadeSheet *sheet = g_now.sheet;
    ShadeSheet *posed = NULL;
    u8 *idx = NULL, *row = NULL;
    u32 i;
    int looks = 0;

    if (g_now.sheet == NULL || rgba == NULL || pal == NULL) {
        return;
    }
    memcpy(own, pal, sizeof own);
    if (g_now.of->who.kind != 0 && avatar_rows != NULL) {
        /* (the player in their own look: other palettes over the same picture) */
        idx = (u8 *)malloc(SHADE_TEXELS);
        row = (u8 *)malloc(SHADE_TEXELS);
        if (idx != NULL && row != NULL) {
            for (i = 0; i < SHADE_TEXELS; i++) {
                idx[i] = texel[i >> 1] >> ((i & 1u) * 4u) & 15u;
            }
            memset(rows, 0, sizeof rows);
            looks = avatar_rows(idx, SHADE_W, SHADE_H, own, rows, row);
        }
    }
    if (g_now.pose >= 0 && (posed = (ShadeSheet *)malloc(sizeof *posed)) != NULL) {
        shade_moves_put(g_now.of->moves, g_now.pose, sheet, posed);
        sheet = posed;
    }
    shade_paint(sheet, &g_light, texel, looks ? rows : own, looks ? row : NULL, g_now.flame, rgba);
    free(posed);
    free(idx);
    free(row);
    g_count.drawn++;
    g_count.paint_ms += (double)(bw_clock_ns() - t0) / 1e6;
}

/* ---- a picture of its own ---- */

/* For each dot of a Pokemon's figure, `tick` frames into its idle animation, the texel of its sheet it shows, -1: none; *pal: its colours.  The figure is
 * put together as always (engine/g2d/rig.c), from a sheet whose texels tell their own number: 200 is as many as a colour's
 * number can hold, so it takes two. */
#define PARTS 200u
static int *texels_of(const ShadeWho *who, u32 tick, int w, int h, u16 pal[16])
{
    const u32 block = who->num * 20u, dots = (u32)w * (u32)h;
    BwArcFile arc;
    G2dRig rig;
    G2dRigPlay *play = (G2dRigPlay *)calloc(1, sizeof *play);
    int *at = (int *)calloc(dots, sizeof *at);
    u8 *sheet = NULL;
    u32 i, pass, k;
    int ok = play != NULL && at != NULL && bw_arc_open(&arc, "a/0/0/4") == 0;

    memset(&rig, 0, sizeof rig);
    if (ok) {
        ok = g2d_rig_load(&rig, &arc, block + (who->back ? 9u : 0u), 9u) == 0;
        if (ok && who->female) {
            (void)g2d_rig_load_sheet(&rig, &arc, block + (who->back ? 9u : 0u) + 3u);
        }
        ok = ok && g2d_rig_load_palette(&rig, &arc, block + 18u) == 0 && rig.ncgr.pixels != NULL && rig.ncgr.width == SHADE_W
             && rig.ncgr.height >= SHADE_H && (sheet = (u8 *)malloc((size_t)rig.ncgr.width * rig.ncgr.height)) != NULL;
        bw_arc_close(&arc);
    }
    if (ok) {
        memcpy(sheet, rig.ncgr.pixels, (size_t)rig.ncgr.width * rig.ncgr.height);
        for (i = 0; i < 16u; i++) {
            pal[i] = i < rig.palette.count ? (u16)(rig.palette.colors[i].r >> 3 | (rig.palette.colors[i].g >> 3) << 5 | (rig.palette.colors[i].b >> 3) << 10) : 0u;
        }
        rig.palette.count = 16u;        /* (one row of colours: what the sheet tells stays as it is) */
    }
    for (pass = 0; ok && pass < 2u; pass++) {
        G2dPose pose;

        for (i = 0; i < rig.ncgr.width * rig.ncgr.height; i++) {
            rig.ncgr.pixels[i] = sheet[i] == 0u || i >= SHADE_TEXELS ? 0u : (u8)(1u + (pass == 0u ? i / PARTS : i % PARTS));
        }
        g2d_rig_play_start(play, &rig, 0);
        for (k = 0; k < tick; k++) {
            g2d_rig_play_tick(play);
        }
        ok = g2d_rig_play_pose(play, &pose) == 0;
        if (ok && ((int)pose.width != w || (int)pose.height != h)) {
            ok = 0;                     /* (another picture than the one that was given) */
        }
        for (i = 0; ok && i < dots; i++) {
            at[i] = pose.indices[i] == 0u ? -1 : pass == 0u ? (int)((pose.indices[i] - 1u) * PARTS) : at[i] + (int)pose.indices[i] - 1;
        }
        g2d_pose_free(&pose);
    }
    g2d_rig_free(&rig);
    free(sheet);
    free(play);
    if (!ok) {
        free(at);
        return NULL;
    }
    return at;
}

int eidos_shade_picture(unsigned species, int back, int female, unsigned tick, const float dir[3], float strength, float hour[2][3], int glow,
                        const volatile int *stop, int w, int h, u8 *rgba)
{
    const int to = shade_dir(dir);
    const u32 dots = (u32)w * (u32)h;
    ShadeSheet *sheet = (ShadeSheet *)malloc(sizeof *sheet);
    u8 *texel = (u8 *)malloc(SHADE_TEXELS / 2), *lit = (u8 *)calloc(SHADE_TEXELS, 4u), *rec = NULL;
    ShadeFiles files;
    ShadeLight light;
    ShadeWho who;
    u16 pal[16];
    ShadeSun *sun = NULL;
    int *at = NULL, rc = -1, glows;
    u32 i, n = 0, flame = 0;

    shade_sun_source(bw_sun_data);      /* (the first launch's page comes before eidos_shade_store) */
    memset(&files, 0, sizeof files);
    memset(&light, 0, sizeof light);
    memset(&who, 0, sizeof who);
    who.back = (u8)(back != 0);
    who.female = (u8)(female != 0);
    who.num = (u16)species;
    if (sheet == NULL || texel == NULL || lit == NULL || !shade_has_recipe(&who) || read_files(&who, &files) != 0
        || shade_texels(&files, texel) != 0 || (sun = shade_sun_new(&files, texel)) == NULL) {
        goto out;
    }
    glows = shade_glows(&who, &files);
    rec = glows ? load(&who, shade_files_sum(&files), &n) : NULL;
    shade_blank(sheet, to);
    if ((glows && ((rec == NULL && shade_make_flame(&who, &files, stop, &rec, &n) != 0) || shade_open(rec, n, to, sheet) != 0))
        || (at = texels_of(&who, tick, w, h, pal)) == NULL) {
        goto out;
    }
    shade_sun_light(sun, dir, 0, sheet);
    for (i = 0; i < dots; i++) {
        flame += at[i] >= 0 && sheet->glow[at[i]] == 255u;
    }
    light.on = 1;
    light_of(&light, strength, hour, glow < 0 ? eidos_settings_get(EIDOS_OPT_GLOW) : glow,
             eidos_settings_get(EIDOS_OPT_LIGHT_COLOUR) == 1 ? 0.5f : 1.0f);
    shade_paint(sheet, &light, texel, pal, NULL, light.glow > 0.0f && light.dark > 0.0f ? flame : 0u, lit);
    for (i = 0; i < dots; i++) {
        if (at[i] >= 0) {
            memcpy(&rgba[4u * i], &lit[4 * at[i]], lit[4 * at[i] + 3] >= 248u ? 4 : 3);
        }
    }
    rc = 0;
out:
    for (i = 0; i < SHADE_FILES; i++) {
        free(files.f[i].p);
    }
    shade_sun_free(sun);
    free(at);
    free(rec);
    free(lit);
    free(texel);
    free(sheet);
    return rc;
}

/* The switch of the page after the style chooser (engine/ui/title/light_page.c): on is Stronger, unless Gentle was chosen. */
int eidos_shade_glow(void)
{
    return eidos_settings_get(EIDOS_OPT_GLOW) != 0;
}

void eidos_shade_glow_set(int on)
{
    if (on != eidos_shade_glow()) {
        (void)eidos_settings_set(EIDOS_OPT_GLOW, on ? 2 : 0);
    }
}

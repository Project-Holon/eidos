/*
 * engine/world/shade/make.c -- the shading of one sheet, from its recipe and the sprite's own files.
 *
 * The recipes are text (recipes.txt, people.txt), packed into the program by tools/shade_recipes.py with the sum of the
 * files each was drawn for (sums.txt).  Another game or a mod may have another picture there: then what a recipe says of
 * places on the sheet means nothing.  A Pokemon in the same colours gets the plain rule, which goes by the colours and the
 * drawing alone, and everyone else keeps their own drawing.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "figure.h"
#include "inflate.h"
#include "record.h"
#include "soft.h"
#define SHADE_RECIPES
#include "shade_recipes.inc"

#define PI 3.14159265358979323846
#define UNKNOWN_SPACE (24u << 20)   /* for a sheet that may get a recipe: about the middle */


static u64 fnv(u64 h, const void *p, size_t n)
{
    const u8 *b = (const u8 *)p;
    size_t i;

    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 0x100000001B3ull;
    }
    return h;
}

u64 shade_key(const u8 *texels)
{
    u64 h = 0xCBF29CE484222325ull, v;
    u32 i;

    for (i = 0; i < SHADE_TEXELS / 2u; i += 8u) {
        memcpy(&v, texels + i, 8);
        h = (h ^ v) * 0x9E3779B97F4A7C15ull;
        h ^= h >> 29;
    }
    return h;
}

u64 shade_files_sum(const ShadeFiles *f)
{
    u64 h = 0xCBF29CE484222325ull;
    int i;

    /* (not the palette: a sprite with other colours is still the same drawing) */
    for (i = 0; i < SHADE_FIGURE; i++) {
        h = fnv(h, &f->f[i].n, sizeof f->f[i].n);
        h = fnv(h, f->f[i].p, f->f[i].n);
    }
    return h;
}

u32 shade_colours_sum(const ShadeFiles *f)
{
    const u64 h = fnv(0xCBF29CE484222325ull, f->f[SHADE_PALETTE].p, f->f[SHADE_PALETTE].n);

    return (u32)(h ^ h >> 32);
}

static const ShadeRecipe *find(const ShadeWho *w)
{
    u32 i;

    for (i = 0; i < SHADE_RECIPE_COUNT; i++) {
        const ShadeRecipe *r = &k_shade_recipes[i];

        if (r->kind == w->kind && r->num == w->num && r->back == w->back && r->female == w->female) {
            return r;
        }
    }
    return NULL;
}

/* The recipe for these very files, there may be one for each game; *plain: it was drawn for another picture of the same
 * colours, and only its colours count.  NULL: none fits. */
static const ShadeRecipe *find_for(const ShadeWho *w, const ShadeFiles *f, int *plain)
{
    const u64 sum = shade_files_sum(f);
    const u32 colours = shade_colours_sum(f);
    const ShadeRecipe *r, *like = NULL;

    *plain = 0;
    for (r = k_shade_recipes; r < k_shade_recipes + SHADE_RECIPE_COUNT; r++) {
        const int own = r->num == w->num && r->female == w->female;

        /* (the forms stand under other numbers in Black 2: there the files alone say which one it is) */
        if (r->kind != w->kind || r->back != w->back || (!own && (w->kind != 0 || w->num < SHADE_FORMS))) {
            continue;
        }
        if (r->sum == sum) {
            *plain = 0;
            return r;
        }
        if (r->still && r->colours == colours && (like == NULL || own)) {
            like = r;
        }
    }
    *plain = like != NULL;
    return like;
}

int shade_fits(const ShadeWho *who, const ShadeFiles *files)
{
    int plain;

    return find_for(who, files, &plain) == NULL ? SHADE_FITS_NOT : plain ? SHADE_FITS_COLOURS : SHADE_FITS;
}

int shade_has_recipe(const ShadeWho *who)
{
    return find(who) != NULL || (who->kind == 0 && who->num >= SHADE_FORMS);
}

int shade_recipe_at(unsigned i, ShadeWho *who)
{
    if (i >= SHADE_RECIPE_COUNT) {
        return 0;
    }
    who->kind = k_shade_recipes[i].kind;
    who->back = k_shade_recipes[i].back;
    who->female = k_shade_recipes[i].female;
    who->num = k_shade_recipes[i].num;
    return 1;
}

int shade_is_still(const ShadeWho *who)
{
    const ShadeRecipe *r = find(who);

    return r != NULL ? r->still : who->kind == 0;
}

u32 shade_recipe_space(const ShadeWho *who)
{
    const ShadeRecipe *r = find(who);

    return r != NULL ? r->space * 65536u : UNKNOWN_SPACE;
}

/* The 64 directions: four heights, sixteen turns.  In the battle's space (x right, y up, z towards the camera's side). */
static const double k_height[SHADE_DIRS / 16] = { 30, 42, 55, 70 };

static void direction(int k, double d[3])
{
    const double e = k_height[k / 16] * (PI / 180), a = 2 * PI * (k % 16) / 16;

    d[0] = shade_cos(e) * shade_sin(a);
    d[1] = shade_sin(e);
    d[2] = shade_cos(e) * shade_cos(a);
}

int shade_dir(const float d[3])
{
    double most = -2.0;
    int k, best = 0;

    for (k = 0; k < SHADE_DIRS; k++) {
        double v[3], dot;

        direction(k, v);
        dot = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
        if (dot > most) {
            most = dot;
            best = k;
        }
    }
    return best;
}

/* The direction as the sprite has it: it stands square to the battle's camera (the camera at rest, from its target). */
void shade_seen(int k, double out[3])
{
    static const double at[3] = { 0x6b33 / 4096., 0x6b33 / 4096. - 0x299a / 4096., 0x114cd / 4096. };
    double view[3][3], d[3], l = sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]);
    int i;

    for (i = 0; i < 3; i++) {
        view[2][i] = at[i] / l;
    }
    l = sqrt(view[2][2] * view[2][2] + view[2][0] * view[2][0]);
    view[0][0] = view[2][2] / l;
    view[0][1] = 0;
    view[0][2] = -view[2][0] / l;
    for (i = 0; i < 3; i++) {
        view[1][i] = view[2][(i + 1) % 3] * view[0][(i + 2) % 3] - view[2][(i + 2) % 3] * view[0][(i + 1) % 3];
    }
    direction(k, d);
    for (i = 0; i < 3; i++) {
        out[i] = view[i][0] * d[0] + view[i][1] * d[1] + view[i][2] * d[2];
    }
}

static void packed(const u8 *one, u8 *half)
{
    u32 k;

    for (k = 0; k < SHADE_TEXELS / 2u; k++) {
        half[k] = (u8)(one[2u * k] | one[2u * k + 1u] << 4);
    }
}

int shade_texels(const ShadeFiles *files, u8 *out)
{
    Arena *a = shade_arena_new(512u * 1024u, NULL);

    if (a == NULL) {
        return -1;
    }
    {
        Side *side = (Side *)shade_arena_get(&a, sizeof *side);

        shade_side_read(side, files, &a);
        packed(side->atlas, out);
    }
    shade_arena_free(a);
    return 0;
}

/* The recipe's line, ending in 0, out of the packed text. */
static char *recipe_line(const ShadeRecipe *r)
{
    u8 *all = (u8 *)malloc(SHADE_TEXT_SIZE);
    char *line = (char *)malloc(r->size + 1u);
    const ShadeRecipe *q;
    u32 at = 0;

    if (all == NULL || line == NULL || bw_inflate(k_shade_text, sizeof k_shade_text, all, SHADE_TEXT_SIZE, NULL) != 0) {
        free(all);
        free(line);
        return NULL;
    }
    for (q = k_shade_recipes; q < r; q++) {     /* (a line each, with its end) */
        at += q->size + 1u;
    }
    memcpy(line, all + at, r->size);
    line[r->size] = '\0';
    free(all);
    return line;
}

int shade_glows(const ShadeWho *who, const ShadeFiles *files)
{
    int plain, n = 0;
    const ShadeRecipe *r = find_for(who, files, &plain);
    char *line = r != NULL && !plain ? recipe_line(r) : NULL;
    Arena *a = line != NULL ? shade_arena_new(256u * 1024u, NULL) : NULL;

    if (a != NULL) {
        Recipe *q = (Recipe *)shade_arena_get(&a, sizeof *q);
        const char *at = line;

        n = shade_recipe_read(&at, q, &a) ? q->nglow : 0;
        shade_arena_free(a);
    }
    free(line);
    return n != 0;
}

void shade_blank(ShadeSheet *s, int dir)
{
    memset(s, 0, sizeof *s);
    s->dir = dir;
    s->n_pens = 1;
    s->pen[0].how = SHADE_LIT;
    s->pen[0].light = SHADE_IN_LIGHT;
}

int shade_begin(Made *o, const ShadeWho *who, const ShadeFiles *files, const volatile int *stop, u32 space)
{
    int plain = 0;
    const ShadeRecipe *r = find_for(who, files, &plain);
    const char *at;

    memset(o, 0, sizeof *o);
    r = r != NULL ? r : find(who); /* (shade_make has refused it already; the tests may want it all the same) */
    if (r == NULL) {
        return SHADE_NO_RECIPE;
    }
    o->line = recipe_line(r);
    o->a = shade_arena_new(space, stop);
    if (o->line == NULL || o->a == NULL) {
        return SHADE_NO_MEMORY;
    }
    at = o->line;
    o->side = (Side *)shade_arena_get(&o->a, sizeof *o->side);
    shade_side_read(o->side, files, &o->a);
    o->sheet = o->side;
    if (who->kind == 0) {
        (void)shade_recipe_read(&at, &o->recipe, &o->a);
        if (plain) {
            shade_recipe_plain(&o->recipe);
        }
    } else {
        Side *parts = (Side *)shade_arena_get(&o->a, sizeof *parts);
        People *p = (People *)shade_arena_get(&o->a, sizeof *p);

        (void)shade_people_read(&at, p, &o->a);
        shade_people_apart(p, o->side, parts, &o->recipe, &o->a);
        o->sheet = parts;
    }
    o->m = shade_maps_new(&o->recipe, o->sheet, o->a);
    if (o->m != NULL && o->recipe.engine >= 7) {
        double pal[16][3];

        memset(pal, 0, sizeof pal);
        if (files->f[SHADE_PALETTE].p != NULL) {
            shade_side_colours(files, pal, &o->a);
        }
        o->soft = shade_soft_new(o->m, o->recipe.notes, (const double (*)[3])pal);
    }
    return o->m == NULL ? SHADE_STOPPED : 0;
}

void shade_made_light(Made *o, const double *L, u16 *pen)
{
    if (o->soft != NULL) {
        shade_soft_light(o->soft, L, pen);
    } else {
        shade_maps_light(o->m, L, pen);
    }
}

void shade_end(Made *o)
{
    shade_arena_free(o->a);
    free(o->line);
}

/* half[i]: where the light falls on the texel, it is still half dark (the drawing's own shade).  Four lights tell; a texel
   that none of them reaches is like one beside it in the same colours. */
static void half_lit(Made *o, u8 *half)
{
    static const double k_from[4][2] = { { 1, 1 }, { 1, -1 }, { -1, -1 }, { -1, 1 } };
    enum { NOT_KNOWN = 2 };
    u16 *pen = (u16 *)shade_arena_get(&o->a, sizeof(u16) * NTEX);
    int k, i, d, left = 1;

    memset(half, NOT_KNOWN, NTEX);
    for (k = 0; k < 4; k++) {
        /* 60 and 120 degrees from the front, to both sides, 42 high */
        const double l[3] = { k_from[k][0] * .6437, .6690, k_from[k][1] * .3716 };

        shade_made_light(o, l, pen);
        for (i = 0; i < (int)SHADE_TEXELS; i++) {
            if ((pen[i] >> 12 & 3) == SHADE_IN_LIGHT && half[i] != 1) {
                half[i] = (pen[i] >> 8 & 15) == SHADE_HALF;
            }
        }
    }
    while (left) {
        left = 0;
        for (i = AW; i < (int)SHADE_TEXELS - AW; i++) {
            for (d = 0; d < 4 && half[i] == NOT_KNOWN && o->side->atlas[i] != 0; d++) {
                const int u = i + k_shade_dy[d] * AW + k_shade_dx[d];

                if (half[u] != NOT_KNOWN && o->side->atlas[u] != 0 && (pen[u] & 255) == (pen[i] & 255)) {
                    half[i] = half[u];
                    left = 1;
                }
            }
        }
    }
    for (i = 0; i < NTEX; i++) {
        half[i] &= 1;
    }
}

int shade_make_in(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u32 space, u32 *used,
                  u8 **rec, u32 *n)
{
    const int dirs = dir < 0 ? SHADE_DIRS : 1;
    Made o;
    ShadeDraft d;
    u16 *pens = NULL;
    u8 *one, *half;
    int rc = shade_begin(&o, who, files, stop, space), k;

    if (rc != 0) {
        goto out;
    }
    pens = (u16 *)malloc(sizeof(u16) * SHADE_TEXELS * (size_t)dirs);
    if (pens == NULL) {
        rc = SHADE_NO_MEMORY;
        goto out;
    }
    for (k = 0; k < dirs; k++) {
        double l[3];

        shade_seen(dir < 0 ? k : dir, l);
        shade_made_light(&o, l, pens + (size_t)k * SHADE_TEXELS);
        if (stop != NULL && *stop) {
            rc = SHADE_STOPPED;
            goto out;
        }
    }
    memset(&d, 0, sizeof d);
    one = o.side->atlas;
    half = (u8 *)shade_arena_get(&o.a, SHADE_TEXELS / 2u);
    packed(one, half);
    d.files_sum = shade_files_sum(files);
    d.key = shade_key(half);
    d.dir = dir < 0 ? -1 : dir;
    d.dirs = dirs;
    d.texels = one;
    d.pens = pens;
    if (o.recipe.nglow != 0 && who->kind == 0 && files->f[SHADE_PALETTE].p != NULL) {
        People *q = (People *)shade_arena_get(&o.a, sizeof *q);
        u8 *glow = (u8 *)shade_arena_get(&o.a, NTEX), *dim = (u8 *)shade_arena_get(&o.a, NTEX);
        double pal[16][3], hue[3];

        q->faced = 1;
        shade_people_pictures(q, o.sheet, &o.a);
        if (stop != NULL && *stop) {
            rc = SHADE_STOPPED;
            goto out;
        }
        shade_side_colours(files, pal, &o.a);
        half_lit(&o, dim);
        d.glow_most = (u32)shade_maps_glow(o.m, q->pic, q->npic, (const double (*)[3])pal, dim, glow, hue);
        for (k = 0; k < 3; k++) {
            d.hue[k] = (float)hue[k];
        }
        d.glow = glow;
    }
    rc = shade_record(&d, rec, n) == 0 ? 0 : SHADE_NO_MEMORY;
out:
    if (used != NULL && o.a != NULL) {
        *used = (u32)(o.a->most + o.a->over);
    }
    shade_end(&o);
    free(pens);
    return rc;
}

int shade_make(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u8 **rec, u32 *n)
{
    int plain;
    const ShadeRecipe *r = find_for(who, files, &plain);

    if (r == NULL) {
        return find(who) == NULL ? SHADE_NO_RECIPE : SHADE_CHANGED;
    }
    return shade_make_in(who, files, dir, stop, r->space * 65536u, NULL, rec, n);
}

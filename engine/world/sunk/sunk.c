/*
 * engine/world/sunk/sunk.c -- a battle's Pokemon on the real map stands a little under the water, the snow or the sand it
 * is on (docs/sunk-sprites.md).
 *
 * What it stands on is the map's own terrain id at its place, how it stands (walks, swims, flies, floats) and how deep
 * come from the game's data of the species and of its sprite (rule.h).  The sprite is drawn that much lower and the
 * renderer ends it at the surface (engine/platform/plat_gl3d.c); its place, its depth and everything that hangs on them stay.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../bmap.h"
#include "../bmap_place.h"
#include "effects.h"
#include "rule.h"
#include "sunk.h"

typedef struct {
    int have, species, form, doll;
    const void *header, *priv;
    SunkMon mon;
    int terrain, ground, kind, seen, tile[2];
    float top[3];                               /* the light tone of the heap */
    float colour[3], light[3], shade[3];        /* the ground's own colour there, the light on it, its dark tone */
    float texels, gap, mid, half;
    float wide0, wide1;                 /* where the body meets the surface, texels from its place (sunk_width) */
    float eye;                          /* the mean height of its eyes */
    int measured, n_span;
    float span[SUNK_SPANS][2];
    float was[3], stir, most_up;        /* on the last frame; how much it stirs the water or the sand now, 0..1 */
    float home[2], view_low;            /* where it stands (x, z); how much lower the camera that looks at it goes */
    float grown, up, low;               /* (low: how much lower it was drawn last, the battle's units) */
    int was_shown, landed, still, eye_sure, gone;
    float there;                /* how much of it is there, 0..1: its rings on quicksand go with it */
    int alpha;
    int n_foot;                 /* in the shallows: where each foot stands */
    struct { float x0, x1, y; int gone; } foot[SUNK_FEET];      /* (columns; the height of its sole, texels over the place) */
    int deep;                   /* how far forward its parts lie is known */
    unsigned char cell[SUNK_CELLS];
    float slope;
    signed char edge[256];      /* SunkLine.edge */
    int seen_line;              /* its picture in the water was measured on this frame: over[], at, unit */
    float at[3], unit;
    unsigned over[SUNK_ROWS][8];                /* the texels of it over the water, a bit each, rows as in sunk_cut */
} Mon;
static Mon g_mon[8];
static SunkFrame g_frame[2];
static int g_at;
static unsigned g_clock;
/* What this frame's sprites do to what they stand in waits until their pictures are measured (sunk_ready). */
typedef struct { FxBody b; SunkIn in; int line, foam, moves; float n; } Wait;
static Wait g_wait[8];
static int g_n_wait, g_owed;
static const struct BmapScene *g_scene;     /* the one of this frame */

static void take_mon(Mon *m, const SunkIn *in)
{
    const unsigned char *h = (const unsigned char *)in->header;
    unsigned short size[2];
    short ofs[2];
    unsigned cells;

    memset(m, 0, sizeof *m);
    m->have = 1;
    m->species = in->species;
    m->form = in->form;
    m->doll = in->doll;
    m->header = in->header;
    m->terrain = -1;
    memcpy(&cells, h, 4);
    memcpy(size, h + 4, 4);
    memcpy(ofs, h + 8, 4);
    m->mon.species = in->species;
    m->mon.size_y = (float)size[1];
    m->mon.ofs_y = (float)ofs[1];
    m->half = 0.35f * (float)size[0];
    m->mid = (float)ofs[0] * 0.5f;
    m->mon.hovers = h[((0x30u * cells + 0xCu) & ~3u) + 1u] != 0;        /* (the table after the cells: 1, it is in the air) */
    m->mon.eye = in->eye;
    m->mon.height = 1.0f;
    m->mon.weight = 22.0f;
    if (!in->doll && in->species > 0) {
        m->mon.body = sunk_body(in->species);
        in->about(in->species, in->form, &m->mon);
    }
    m->gap = sunk_gap(&m->mon);
    m->deep = !in->doll && sunk_deep(in->species, in->form, (in->pos & 1) == 0, in->header, m->cell);
    m->mon.known = m->deep ? 1 : 0;
}

/* A point of the battle on the map. */
static void to_map(const struct BmapScene *s, float bx, float bz, float *x, float *z)
{
    const float k = s->place_k > 0.0f ? s->place_k : 1.0f, ca = cosf(s->place_a), sa = sinf(s->place_a);

    bx /= k;
    bz = (bz - BMAP_SLOT_Z) / k;
    *x = s->place_x + ca * bx + sa * bz;
    *z = s->place_z - sa * bx + ca * bz;
}

/* The surface drawn at battle point (x, z), the highest that is not over `top`: its draw, its colour as it is lit there
 * (the vertices' light and the picture's own middle colour), or -1. */
static int surface(const struct BmapScene *s, float x, float z, float top, float *y, float colour[3])
{
    float best = top - 6.0f;
    int found = -1;
    unsigned i, j, e;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->painted != 0 || d->grass || d->leafy || d->billboard != 0 || d->mount || d->alpha == 0u || d->first + d->count > s->nv) {
            continue;
        }
        if (s->bound != NULL && i < s->n_bound) {
            const float *b = s->bound[i], dx = x - b[0], dz = z - b[2];

            if (b[3] < 1e29f && dx * dx + dz * dz > b[3] * b[3]) {
                continue;
            }
        }
        for (j = 0; j + 2u < d->count; j += 3u) {
            const BmapVertex *v = &s->v[d->first + j];
            float side[3], area, h;

            for (e = 0; e < 3u; e++) {
                const BmapVertex *a = &v[e], *b = &v[(e + 1u) % 3u];

                side[e] = (b->x - a->x) * (z - a->z) - (b->z - a->z) * (x - a->x);
            }
            if (!((side[0] >= 0.0f && side[1] >= 0.0f && side[2] >= 0.0f) || (side[0] <= 0.0f && side[1] <= 0.0f && side[2] <= 0.0f))) {
                continue;
            }
            area = side[0] + side[1] + side[2];
            if (area == 0.0f) {
                continue;
            }
            h = (side[1] * v[0].y + side[2] * v[1].y + side[0] * v[2].y) / area;
            if (h > best && h <= top) {
                best = h;
                found = (int)i;
                colour[0] = (side[1] * v[0].r + side[2] * v[1].r + side[0] * v[2].r) / area / 255.0f;
                colour[1] = (side[1] * v[0].g + side[2] * v[1].g + side[0] * v[2].g) / area / 255.0f;
                colour[2] = (side[1] * v[0].b + side[2] * v[1].b + side[0] * v[2].b) / area / 255.0f;
            }
        }
    }
    *y = best;
    return found;
}

/* The middle colour of a picture's opaque pixels. */
static void picture_colour(const struct BmapScene *s, int tex, float c[3])
{
    double sum[3] = { 0.0, 0.0, 0.0 }, n = 0.0;
    int i, k;

    if (tex < 0 || (unsigned)tex >= s->nt || s->t[tex].rgba == NULL) {
        return;
    }
    for (i = 0; i < s->t[tex].w * s->t[tex].h; i++) {
        const unsigned char *q = &s->t[tex].rgba[4 * i];

        for (k = 0; q[3] >= 128u && k < 3; k++) {
            sum[k] += q[k];
        }
        n += q[3] >= 128u;
    }
    for (k = 0; n > 0.0 && k < 3; k++) {
        c[k] *= (float)(sum[k] / n / 255.0);
    }
}

/* Where nobody can walk the map says nothing of the ground (the open sea beyond the swimmers' reach is 0x01 like any
 * wall).  The surface there is drawn with the same picture as the tiles people reach: what those say goes for it. */
static int same_picture(const struct BmapScene *s, int draw)
{
    const float k = s->place_k > 0.0f ? s->place_k : 1.0f;
    unsigned votes[256], i, j, best = 0;
    int b = -1;

    memset(votes, 0, sizeof votes);
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->tex != s->d[draw].tex || d->painted != 0 || d->billboard != 0 || d->first + d->count > s->nv) {
            continue;
        }
        for (j = 0; j + 2u < d->count; j += 3u) {
            const BmapVertex *v = &s->v[d->first + j];
            float x, z;
            int t;

            to_map(s, (v[0].x + v[1].x + v[2].x) / 3.0f, (v[0].z + v[1].z + v[2].z) / 3.0f, &x, &z);
            if (bmap_tile(s, x, z) == BMAP_TILE_BLOCKED) {
                continue;
            }
            t = bmap_terrain_at(s, x, z, s->place_g[0] + (v[0].y + v[1].y + v[2].y) / 3.0f / k);
            if (t >= 0 && t < 256) {
                votes[t]++;
            }
        }
    }
    for (i = 0; i < 256u; i++) {
        if (votes[i] > best) {
            best = votes[i];
            b = (int)i;
        }
    }
    return b;
}

/* The mean of the darkest tenth of a picture's opaque pixels, 0..1; 0 if it has none. */
static int end_tone(const struct BmapScene *s, int tex, int light, float c[3])
{
    unsigned count[766];
    double sum[3] = { 0.0, 0.0, 0.0 }, n = 0.0;
    int i, k, all = 0, seen = 0, most = 0;

    if (tex < 0 || (unsigned)tex >= s->nt || s->t[tex].rgba == NULL) {
        return 0;
    }
    memset(count, 0, sizeof count);
    for (i = 0; i < s->t[tex].w * s->t[tex].h; i++) {
        const unsigned char *q = &s->t[tex].rgba[4 * i];

        if (q[3] >= 128u) {
            count[q[0] + q[1] + q[2]]++;
            all++;
        }
    }
    for (most = 0; most < 765 && (seen += (int)count[light ? 765 - most : most]) * 10 < all; most++) {
    }
    most = light ? 765 - most : most;
    for (i = 0; i < s->t[tex].w * s->t[tex].h; i++) {
        const unsigned char *q = &s->t[tex].rgba[4 * i];

        if (q[3] >= 128u && (light ? q[0] + q[1] + q[2] >= most : q[0] + q[1] + q[2] <= most)) {
            for (k = 0; k < 3; k++) {
                sum[k] += q[k];
            }
            n += 1.0;
        }
    }
    for (k = 0; n > 0.0 && k < 3; k++) {
        c[k] = (float)(sum[k] / n / 255.0);
    }
    return n > 0.0;
}

/* The dark tone of the ground: of its own picture.  Flat snow is one white, or has no picture: its shade is the one the
 * map's artists gave the snow that lies on the trees (ki03dx), or on the slopes (yamagrs01). */
static void shade_of(Mon *m, const struct BmapScene *s, int draw)
{
    static const char *const k_snow[2] = { "ki03dx", "yamagrs01" };
    float c[3] = { 1.0f, 1.0f, 1.0f }, sum = 0.0f, own = 0.0f;
    int k, have = 0;
    unsigned i, j;

    if (sunk_is_snow(m->ground)) {
        for (j = 0; j < 2u && !have; j++) {
            for (i = 0; i < s->nt && !have; i++) {
                have = strcmp(s->t[i].name, k_snow[j]) == 0 && end_tone(s, (int)i, 0, c);
            }
        }
    }
    if (!have && draw >= 0) {
        have = end_tone(s, s->d[draw].tex, 0, c);
    }
    for (k = 0; k < 3; k++) {
        m->shade[k] = c[k] * m->light[k];
        sum += m->shade[k];
        own += m->colour[k];
    }
    memcpy(m->top, m->colour, sizeof m->top);
    if (sunk_is_sand(m->ground) && draw >= 0 && end_tone(s, s->d[draw].tex, 1, c)) {
        for (k = 0; k < 3; k++) {
            m->top[k] = c[k] * m->light[k];
        }
    }
    if (sunk_is_sand(m->ground) ? sum > 0.70f * own : sum > 0.84f * own) {            /* (a ground of one tone: enough darker to be seen) */
        for (k = 0; k < 3; k++) {
            m->shade[k] *= (sunk_is_sand(m->ground) ? 0.70f : 0.84f) * own / sum;
        }
    }
}

#define SUNK_LEVEL 4.5f          /* texels */

/* How far the ground of its place is from level, in texels: under its middle, 18 texels to both sides and 8 before it.
 * On a slope the ground itself cuts the picture at a slant, as it does today: nothing is sunk there. */
static float unlevel(const struct BmapScene *s, const SunkIn *in)
{
    static const float k_at[4][2] = { { 0.0f, 0.0f }, { -18.0f, 0.0f }, { 18.0f, 0.0f }, { 0.0f, 8.0f } };
    const float unit = in->unit / in->grown;            /* (of its full size: it may be coming out of its Ball) */
    float most = 0.0f, y, c[3];
    int i;

    for (i = 0; i < 4; i++) {
        if (surface(s, in->place[0] + k_at[i][0] * unit, in->place[2] + k_at[i][1] * unit, in->rest + 12.0f * unit, &y, c) >= 0) {
            most = fmaxf(most, fabsf(y - in->rest) / unit);
        }
    }
    return most;
}

static void ground_of(Mon *m, const struct BmapScene *s, const SunkIn *in)
{
    const float k = s->place_k > 0.0f ? s->place_k : 1.0f;
    float x, z, y;
    int t, draw;

    to_map(s, in->place[0], in->place[2], &x, &z);
    if (in->grown < 0.001f || ((int)floorf(x / 16.0f) == m->tile[0] && (int)floorf(z / 16.0f) == m->tile[1] && m->priv == s->priv)) {
        return;                         /* (nothing of it is out of its Ball yet; or judged already) */
    }
    m->tile[0] = (int)floorf(x / 16.0f);
    m->tile[1] = (int)floorf(z / 16.0f);
    t = bmap_terrain_at(s, x, z, s->place_g[0] + in->rest / k);
    m->colour[0] = m->colour[1] = m->colour[2] = 1.0f;
    m->light[0] = m->light[1] = m->light[2] = 1.0f;
    draw = surface(s, in->place[0], in->place[2], in->rest + 0.5f, &y, m->colour);
    if (draw >= 0) {
        memcpy(m->light, m->colour, sizeof m->light);
        picture_colour(s, s->d[draw].tex, m->colour);
    }
    if (draw >= 0 && (t < 0 || sunk_ground((unsigned)t, in->season) == SG_NONE) && bmap_tile(s, x, z) != BMAP_TILE_OPEN) {
        const int u = same_picture(s, draw);

        if (u >= 0) {
            t = u;
        }
    }
    m->priv = s->priv;
    m->terrain = t;
    m->ground = t < 0 ? SG_NONE : sunk_ground((unsigned)t, in->season);
    if (m->ground == SG_PUDDLE && draw >= 0) {        /* (a puddle's rim: a tile of water, but grass is drawn there) */
        const int u = same_picture(s, draw);

        if (u >= 0 && !sunk_is_water(sunk_ground((unsigned)u, in->season))) {
            m->ground = SG_NONE;
        }
    }
    if (m->ground != SG_NONE && !sunk_is_water(m->ground) && unlevel(s, in) > SUNK_LEVEL) {
        m->ground = SG_NONE;
    }
    shade_of(m, s, draw);
    m->kind = sunk_kind(&m->mon, m->ground);
    m->texels = sunk_texels(&m->mon, m->kind, m->ground);
}

static int g_step;
static float g_low;                     /* the sine of the camera's pitch */
static float g_eye[3], g_way[3];        /* where the camera is, and which way it looks */

void sunk_tick(const struct BmapScene *s, int counts, const float eye[3], const float target[3])
{
    static const void *scene;
    const float f[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] };
    int i;

    if (g_owed) {                       /* (a frame that was never drawn) */
        sunk_ready();
    }
    g_step = counts != 0;
    g_scene = s;
    g_clock += counts != 0;
    g_at ^= 1;
    g_frame[g_at].n_line = g_frame[g_at].n_quad = 0;
    if (g_frame[g_at].quad == NULL) {
        g_frame[g_at].quad = (SunkQuad *)malloc(SUNK_QUADS * sizeof(SunkQuad));
    }
    g_low = fmaxf(fabsf(f[1]) / fmaxf(sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]), 1e-6f), 0.12f);
    for (i = 0; i < 3; i++) {
        g_eye[i] = eye[i];
        g_way[i] = f[i] / fmaxf(sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]), 1e-6f);
    }
    fx_camera(eye, target);
    if (s->priv != scene) {
        scene = s->priv;
        fx_clear();
        memset(g_mon, 0, sizeof g_mon);
    }
    for (i = 0; i < 8; i++) {
        g_mon[i].was_shown = g_mon[i].was_shown && g_mon[i].seen;
        g_mon[i].gone = g_mon[i].seen ? 0 : g_mon[i].gone + 1;
        if (g_mon[i].gone > 60) {       /* (a second away: it fainted or was called back) */
            g_mon[i].low = g_mon[i].view_low = 0.0f;
        }
        g_mon[i].seen = g_mon[i].seen_line = 0;
    }
    g_n_wait = 0;
}

int sunk_on_ground(int pos, const float at[3])
{
    const Mon *m = &g_mon[pos & 7];
    float x, z;
    int t;

    if (g_scene == NULL) {
        return 1;
    }
    to_map(g_scene, at[0], at[2], &x, &z);
    if ((int)floorf(x / 16.0f) == m->tile[0] && (int)floorf(z / 16.0f) == m->tile[1]) {
        return 1;
    }
    t = bmap_terrain_at(g_scene, x, z, g_scene->place_g[0] + at[1] / (g_scene->place_k > 0.0f ? g_scene->place_k : 1.0f));
    return t < 0x04 || t > 0x06;        /* (tall grass, all three kinds: leaves stand there) */
}

float sunk_there(int pos) { return g_mon[pos & 7].there; }

void sunk_done(void)
{
    int i;

    for (i = 0; i < 8 && g_step; i++) {         /* (it goes over a few frames: a blow's blinking does not count) */
        const float to = g_mon[i].seen ? fminf((float)g_mon[i].alpha / 31.0f, 1.0f) : 0.0f;

        g_mon[i].there += fminf(fmaxf(to - g_mon[i].there, -0.125f), 0.125f);
    }
    g_owed = 1;
}

/* What its movement since the last frame does: it comes down, it lunges, it is shaken by a hit. */
static void stirred(Mon *m, const SunkIn *in, const FxBody *b)
{
    const float u = in->unit > 0.0f ? in->unit : 1.0f, up = (in->place[1] - in->rest) / u;
    const float dx = (in->place[0] - m->was[0]) / u, dz = (in->place[2] - m->was[2]) / u, dy = (in->place[1] - m->was[1]) / u;
    const float fast = sqrtf(dx * dx + dz * dz + (up < 3.0f ? dy * dy : 0.0f));

    if (!m->was_shown) {
        m->stir = 0.0f;
        m->most_up = up > 0.0f ? up : 0.0f;
        m->landed = in->grown > 0.95f;          /* (there from the first on: it has been standing) */
    } else if (g_step) {
        m->stir *= 0.90f;
        if (fast > 0.6f && fast < 60.0f && up < 4.0f) {
            m->stir = fminf(m->stir + fast * 0.06f, 1.0f);
        }
        if (up > m->most_up) {
            m->most_up = up;
        }
        if (!m->landed && in->grown > 0.95f && up < 1.5f) {
            m->landed = 1;                      /* (out of its ball, at its full size on the ground) */
            m->most_up = 0.0f;
            fx_burst(b, 0.9f);
        } else if (m->most_up > 4.0f && up < 1.5f) {
            fx_burst(b, fminf(0.35f + m->most_up / 40.0f, 1.0f));
            m->most_up = 0.0f;
        } else if (fast > 5.0f && fast < 60.0f && up < 4.0f && m->still > 12) {
            fx_burst(b, 0.45f);                 /* (a lunge, a blow: from rest) */
            m->still = 0;
        }
        m->still = fast < 0.4f ? m->still + 1 : 0;
    }
    memcpy(m->was, in->place, sizeof m->was);
    m->was_shown = 1;
}

/* A part of the picture a texel nearer to the camera than its place is seen over a lower point of the surface: along the
 * line of sight it has come down that much less.  How many texels lower the surface meets it. */
static float slope_at(const float at[3])
{
    const float r[3] = { at[0] - g_eye[0], at[1] - g_eye[1], at[2] - g_eye[2] };
    const float along = r[0] * g_way[0] + r[1] * g_way[1] + r[2] * g_way[2], lift = sqrtf(fmaxf(1.0f - g_way[1] * g_way[1], 0.01f));

    return along > 0.1f && r[1] < 0.0f ? fminf(-r[1] / along / lift, 1.0f) : 0.0f;
}

float sunk_eye(int pos, int s, int t)
{
    const Mon *m = &g_mon[pos & 7];

    if (!m->have || !m->deep || (sunk_is_water(m->ground) && m->ground != SG_DEEP && m->kind != SK_SWIM) || s < 0 || t < 0 || s > 255 || t > 127) {
        return 0.0f;
    }
    return fminf(m->slope * sunk_forward(m->cell[(t >> 3) * 32 + (s >> 3)]), 0.0f);
}

float sunk_sprite(const struct BmapScene *s, const SunkIn *in)
{
    Mon *m = &g_mon[in->pos & 7];
    SunkFrame *f = &g_frame[g_at];
    float n, bob = 0.0f, up;
    FxBody b;
    Wait *w = NULL;

    if (!sunk_on() || in->header == NULL || in->pos < 0 || in->pos > 7 || s == NULL || in->unit <= 0.0f) {
        return 0.0f;
    }
    if (!m->have || m->species != in->species || m->form != in->form || m->doll != in->doll || m->header != in->header) {
        const int shown = m->was_shown;

        take_mon(m, in);
        m->was_shown = shown;
        m->landed = 1;
    }
    if (in->at_slot || m->terrain == -1 || m->priv != s->priv) {
        ground_of(m, s, in);
    }
    if (!in->shown || m->ground == SG_NONE) {
        return 0.0f;
    }
    m->seen = 1;
    m->alpha = in->alpha;
    if (in->at_slot) {
        m->home[0] = in->place[0] - in->ofs[0];
        m->home[1] = in->place[2] - in->ofs[2];
    }
    if (in->eye_sure && !m->eye_sure) {
        m->eye_sure = 1;
        m->eye = m->mon.eye = in->eye;
        m->texels = sunk_texels(&m->mon, m->kind, m->ground);
    }
    n = m->texels;
    if (m->kind == SK_SWIM && n > 0.0f) {
        /* the picture hops up and down as it is animated: one that lies in the water follows a part of that, its eyes
         * are over the water in every pose */
        if (in->eye > 0.0f) {
            m->eye += m->eye == 0.0f ? in->eye : (in->eye - m->eye) * (g_step ? 0.05f : 0.0f);
            m->mon.eye = m->eye;
            n = fminf(sunk_texels(&m->mon, m->kind, m->ground), in->eye - 3.0f);
        }
        bob = 1.5f * sinf((float)g_clock * 6.2831853f / 150.0f + (float)in->pos);       /* (2.5 seconds, a texel and a half) */
    }
    n -= n > 0.0f ? bob : 0.0f;
    up = (in->place[1] - in->rest) / in->unit;
    memset(&b, 0, sizeof b);
    b.pos = in->pos;
    b.water = sunk_is_water(m->ground);
    b.snow = sunk_is_snow(m->ground);
    b.sinks = m->ground == SG_QUICKSAND;
    b.swims = m->kind == SK_SWIM;
    b.at[0] = in->place[0];
    b.at[1] = in->rest;
    b.at[2] = in->place[2];
    b.feet = b.water && n > 0.0f && m->ground != SG_DEEP && m->kind != SK_SWIM;
    b.cut = in->unit;
    b.unit = in->unit / (in->grown > 0.05f ? in->grown : 1.0f);         /* (its effects have their full size at once) */
    b.mid = m->measured ? 0.5f * (m->wide0 + m->wide1) : m->mid;
    b.wide = m->measured ? m->wide1 - m->wide0 : 2.0f * m->half;
    b.arc = fminf(fmaxf(b.wide * 0.075f, 1.0f), 5.0f);
    b.n_span = m->measured ? m->n_span : 0;
    memcpy(b.span, m->span, sizeof b.span);
    b.over = n > 0.0f ? 0.0f : fmaxf(m->gap, 1.0f);
    m->slope = slope_at(b.at);
    b.nearer = (9.0f + b.arc) * b.unit / g_low;
    memcpy(b.colour, m->colour, sizeof b.colour);
    memcpy(b.light, m->light, sizeof b.light);
    memcpy(b.shade, m->shade, sizeof b.shade);
    memcpy(b.top, m->top, sizeof b.top);
    b.high = m->ground == SG_QUICKSAND ? 3.0f : 2.0f;
    b.wave = b.feet ? 0.7f : b.water ? 1.0f : 2.2f;
    b.clock = b.water ? (float)g_clock : 37.0f * (float)in->pos + (float)(m->species % 97) * 11.0f;
    if (n > 0.0f || m->kind != SK_ROOTED) {
        w = g_n_wait < 8 ? &g_wait[g_n_wait++] : NULL;
    }
    if (w != NULL) {
        w->b = b;
        w->in = *in;
        w->n = n;
        w->line = -1;
        w->moves = g_step && in->alpha > 8 && up < 6.0f && in->grown > 0.9f;
        w->foam = n > 0.0f && up < n && in->grown > 0.5f && in->alpha > 8;
    }
    if (n <= 0.0f) {
        return 0.0f;
    }
    if (f->n_line < 8) {
        SunkLine *l = &f->line[f->n_line++];

        memset(l, 0, sizeof *l);
        l->pos = in->pos;
        l->water = sunk_is_water(m->ground);
        l->clear = l->water ? 0.45f : -b.high;
        memcpy(l->key, in->key, sizeof l->key);
        memcpy(l->at, b.at, sizeof l->at);
        l->unit = in->unit;
        l->mid = b.mid;
        l->half = 0.5f * b.wide;
        l->arc = b.arc;
        l->wave = b.wave;                       /* (sand and snow lie unevenly and still) */
        l->clock = b.clock;
        l->feet = b.feet;
        l->dip = b.arc;
        l->deep = b.feet || !m->deep ? NULL : m->cell;    /* (each foot in the shallows has its own line, at its own sole) */
        l->slope = m->slope;
        if (w != NULL) {
            w->line = f->n_line - 1;
        }
    }
    if (in->grown > 0.9f) {
        m->view_low = m->texels * in->unit / (in->lift > 0.2f ? in->lift : 1.0f);
        m->low = n * in->unit / (in->lift > 0.2f ? in->lift : 1.0f);
    }
    return n * in->unit / (in->lift > 0.2f ? in->lift : 1.0f);
}

/* The battle's camera looks at the middle of the field at rest (0, 0) and turns to one Pokemon for a blow.  It goes down
 * with that one as far as it is sunk, so that its head stays where it was on the screen: the whole way when it looks right
 * at it, nothing at rest, between the two by how far the turn has come. */
float sunk_camera(const float target[3])
{
    float low = 0.0f;
    int i;

    if (!sunk_on()) {
        return 0.0f;
    }
    for (i = 0; i < 8; i++) {
        const Mon *m = &g_mon[i];
        const float far = sqrtf(m->home[0] * m->home[0] + m->home[1] * m->home[1]);
        const float dx = target[0] - m->home[0], dz = target[2] - m->home[1];

        if (m->have && m->view_low > 0.0f && far > 0.5f) {
            const float w = (1.0f - sqrtf(dx * dx + dz * dz) / far - 0.15f) / 0.6f;

            low = fmaxf(low, m->view_low * fminf(fmaxf(w, 0.0f), 1.0f));
        }
    }
    return low;
}

void sunk_loose(int line, float from, float to, float top)
{
    SunkLine *l = &g_frame[g_at].line[line & 7];

    if (l->n_loose < SUNK_LOOSE) {
        l->loose[l->n_loose][0] = from;
        l->loose[l->n_loose][1] = to;
        l->loose[l->n_loose++][2] = top;
    }
}

/* Where the picture's own pixels cross the surface (battle_view.c looks at the frame's polygons), texels from its place:
 * the whole eased, so that a step of its animation does not make the rings jump, the pieces as they are. */
void sunk_spans(int pos, int n, const float (*span)[2])
{
    Mon *m = &g_mon[pos & 7];
    int i;

    m->n_span = 0;
    for (i = 0; i < n && i < SUNK_SPANS; i++) {
        memcpy(m->span[m->n_span++], span[i], sizeof m->span[0]);
    }
    if (g_mon[pos & 7].seen_line) {
        return;                         /* (in water nothing is eased: the frame's own width) */
    }
    if (n <= 0 || span[n - 1][1] - span[0][0] < 3.0f) {
        return;
    }
    if (!m->measured) {
        m->wide0 = span[0][0];
        m->wide1 = span[n - 1][1];
        m->measured = 1;
    }
    m->wide0 += (span[0][0] - m->wide0) * 0.15f;
    m->wide1 += (span[n - 1][1] - m->wide1) * 0.15f;
}

/* The waves of a line, for each column of the picture (texels -128 to 127), in texels. */
static float g_wave[256];

/* (floorf is a call on some of our targets, and these run for every column of every sprite) */
static int down(float v) { const int i = (int)v; return i - (v < (float)i); }

/* The sprites' shader has the same words (plat_gl3d.c). */
void sunk_rows(const SunkLine *l, signed char row[256][SUNK_LEVELS])
{
    /* (the two waves go on from column to column by a turn of an angle, not by a sine each) */
    const float a = l->clock * 0.05f - 127.5f * 0.55f, b = l->clock * -0.031f - 127.5f * 0.21f, low = 0.5f - (l->water ? 0.0f : l->clear);
    const float ca = cosf(0.55f), sa = sinf(0.55f), cb = cosf(0.21f), sb = sinf(0.21f);
    float s0 = sinf(a), c0 = cosf(a), s1 = sinf(b), c1 = cosf(b), base[SUNK_LEVELS];
    int k, level;

    for (k = 0; k < 256; k++) {
        const float s = s0 * ca + c0 * sa, t = s1 * cb + c1 * sb;

        g_wave[k] = l->wave * (s0 + s1) * 0.5f;
        c0 = c0 * ca - s0 * sa;
        s0 = s;
        c1 = c1 * cb - s1 * sb;
        s1 = t;
    }
    for (k = 0; k < 256 && !l->water; k += 2) {     /* (snow and sand go in steps of two texels: the wave between them) */
        const float x = (float)(k - 127);

        g_wave[k] = g_wave[k + 1] = l->wave * (sinf(x * 0.55f + l->clock * 0.05f) + sinf(x * 0.21f - l->clock * 0.031f)) * 0.5f;
    }
    for (level = 0; level < SUNK_LEVELS; level++) {
        base[level] = low - l->slope * sunk_forward(level);
    }
    for (k = 0; k < 256; k++) {
        if (l->deep != NULL) {
            for (level = 0; level < SUNK_LEVELS; level++) {
                const int r = down(base[level] + g_wave[k]);

                row[k][level] = (signed char)(r < -127 ? -127 : r > 126 ? 126 : r);
            }
        } else {
            const float c = l->water ? (float)(k - 128) + 0.5f : (float)(k / 2 * 2 - 127), u = (c - l->mid) / fmaxf(l->half, 1.0f);
            const int r = down(low + l->arc * (fminf(u * u, 1.0f) - 1.0f) + g_wave[k]);

            memset(row[k], r < -127 ? -127 : r > 126 ? 126 : r, SUNK_LEVELS);
        }
    }
}

/* The surface's row at column `k` of a line in water (sunk_rows has made its waves). */
static int line_row(float y, float arc, float mid, float half, int k)
{
    const float u = ((float)(k - 128) + 0.5f - mid) / fmaxf(half, 1.0f);

    return down(y + arc * (fminf(u * u, 1.0f) - 1.0f) + g_wave[k] + 0.5f) + SUNK_LOW;
}

/* Whether the picture crosses the surface at column c: it has a texel right over it and one right under it. */
static int crossed(unsigned char (*solid)[SUNK_COLS], float y, float arc, float mid, float half, int c)
{
    const int r = line_row(y, arc, mid, half, c >> 2);

    return r > 0 && r < SUNK_ROWS && solid[r][c] && solid[r - 1][c];
}

/* The pieces in which the picture crosses the line, columns c0 to c1; a gap of three texels is none. */
static int pieces(unsigned char (*solid)[SUNK_COLS], float y, float arc, float mid, float half, int c0, int c1, float span[SUNK_SPANS][2])
{
    int c, from = -1, last = 0, n = 0;

    for (c = c0; c <= c1 + 1; c++) {
        const int on = c <= c1 && crossed(solid, y, arc, mid, half, c);

        if (on) {
            from = from < 0 ? c : from;
            last = c;
        } else if (from >= 0 && (c - last > 12 || c == c1 + 1)) {
            if (n < SUNK_SPANS && last - from >= 11) {          /* (three texels at least) */
                span[n][0] = (float)from / 4.0f - 128.0f;
                span[n++][1] = (float)(last + 1) / 4.0f - 128.0f;
            }
            from = -1;
        }
    }
    return n;
}

/* The feet of one in shallow water.  A guess: the game does not say where a picture's feet are.  Taken for one is a
 * low point of the picture's outline, three texels wide at least, from which it rises by three texels to both sides (seen
 * so once, a lower part may hide one side), no higher than a sixth of the picture over the lowest (what stands farther
 * back stands higher).  The ground is under its lowest pose; the water is as high over it as the Pokemon is sunk. */
static void feet(Mon *m, SunkLine *l, float n, float up, unsigned char (*solid)[SUNK_COLS])
{
    const float arc_of = 0.10f, reach = fminf(fmaxf(m->mon.size_y / 6.0f, 5.0f), 14.0f);
    float bot[256], low = 1e9f;
    unsigned char used[256];
    int k, r, c, i, j, kept[SUNK_FEET];

    memset(used, 0, sizeof used);
    memset(kept, 0, sizeof kept);
    for (k = 0; k < 256; k++) {
        bot[k] = 1e9f;
        for (r = 0; r + 1 < SUNK_ROWS && bot[k] > 1e8f; r++) {
            for (c = 4 * k, i = 0; c < 4 * k + 4; c++) {
                i += solid[r][c] && solid[r + 1][c];
            }
            bot[k] = i >= 2 ? (float)(r - SUNK_LOW) - up : bot[k];
        }
        low = fminf(low, bot[k]);
    }
    for (j = 0; up < 1.0f && low < 1e8f && j < 32; j++) {
        int best = -1, a, b, slope, side, rises;
        float y, nearest = 0.0f, rise;

        for (k = 0; k < 256; k++) {
            best = !used[k] && bot[k] <= low + reach && (best < 0 || bot[k] < bot[best]) ? k : best;
        }
        if (best < 0) {
            break;
        }
        rise = bot[best] <= low + 3.0f ? 2.0f : 3.0f;       /* (at the picture's bottom a smaller step makes a foot) */
        y = bot[best] + fmaxf(n - 2.0f, 2.0f);  /* (to both sides as far as its outline is two texels under the water: a belly that just
                                                 * touches it is not in it) */
        for (a = best; a > 0 && !used[a - 1] && bot[a - 1] <= y; a--) {
        }
        for (b = best; b < 255 && !used[b + 1] && bot[b + 1] <= y; b++) {
        }
        for (side = -1, slope = 0, rises = 0; side <= 1; side += 2) {
            for (k = best; k > 0 && k < 255 && bot[k] < bot[best] + rise && bot[k] >= bot[best]; k += side) {
            }
            rises += bot[k] >= bot[best] + rise;
            slope |= bot[k] < bot[best] && bot[k - side] - bot[k] < 3.0f;   /* (a step down of three: another part, before this one) */
        }
        for (i = 0; rises == 1 && !slope && i < m->n_foot; i++) {   /* (one that was seen whole before, now half hidden) */
            rises += !kept[i] && (float)best - 127.5f > m->foot[i].x0 && (float)best - 127.5f < m->foot[i].x1 && fabsf(bot[best] - m->foot[i].y) <= 3.0f;
        }
        slope |= rises < 2;
        for (k = a; k <= b; k++) {
            used[k] = 1;
        }
        if (slope || b - a < 2) {
            continue;                   /* (a belly between two legs, a body that slopes up from its foot; or a crumb) */
        }
        for (k = 0; k < 4 && a > 0 && !used[a - 1] && bot[a - 1] < bot[best] + n; k++) {
            a--;                        /* (what of it hangs just into the water beside that is wet too) */
        }
        for (k = 0; k < 4 && b < 255 && !used[b + 1] && bot[b + 1] < bot[best] + n; k++) {
            b++;
        }
        for (i = 0, c = -1; i < m->n_foot; i++) {
            const float off = fabsf((float)(a + b + 1) * 0.5f - 128.0f - 0.5f * (m->foot[i].x0 + m->foot[i].x1));

            if (!kept[i] && (float)a - 128.0f < m->foot[i].x1 && (float)b - 127.0f > m->foot[i].x0 && (c < 0 || off < nearest)) {
                c = i;
                nearest = off;
            }
        }
        if (c < 0 && m->n_foot < SUNK_FEET) {
            c = m->n_foot++;
            m->foot[c].y = bot[best];
        }
        if (c >= 0) {
            kept[c] = 1;
            m->foot[c].gone = 0;
            m->foot[c].x0 = (float)a - 128.0f;
            m->foot[c].x1 = (float)b - 127.0f;
            m->foot[c].y = bot[best] < m->foot[c].y ? bot[best] : m->foot[c].y + (g_step ? fminf(bot[best] - m->foot[c].y, 0.03f) : 0.0f);
        }
    }
    for (i = 0; up < 1.0f && i < m->n_foot; i++) {
        if (!kept[i]) {
            m->foot[i] = m->foot[--m->n_foot];
            kept[i--] = kept[m->n_foot];
        }
    }
    l->n_foot = 0;
    for (i = 0; i < m->n_foot; i++) {
        float *p = l->foot[l->n_foot++], span[SUNK_SPANS][2];
        const float wide = m->foot[i].x1 - m->foot[i].x0;
        float arc = fminf(wide * arc_of, 4.0f), y;
        const int c0 = (int)((m->foot[i].x0 + 128.0f) * 4.0f), c1 = (int)((m->foot[i].x1 + 128.0f) * 4.0f) - 1;

        for (k = 0; k < m->n_foot; k++) {       /* (a line that bends up at its end makes a step where the next foot begins) */
            if (k != i && m->foot[k].x0 < m->foot[i].x1 + 4.0f && m->foot[k].x1 > m->foot[i].x0 - 4.0f) {
                arc = fminf(arc, 1.0f);
            }
        }
        y = m->foot[i].y + n + arc;

        p[0] = m->foot[i].x0;
        p[1] = m->foot[i].x1;
        p[2] = y;
        p[3] = arc;
        p[4] = 0.5f * (p[0] + p[1]);
        p[5] = 0.0f;
        for (k = 0; k < 2; k++) {       /* (the line's own ends move its arc: twice) */
            const int q = pieces(solid, y, arc, p[4], p[5] > 0.0f ? p[5] : 0.5f * wide, c0, c1, span);

            p[4] = q > 0 ? 0.5f * (span[0][0] + span[q - 1][1]) : p[4];
            p[5] = q > 0 ? 0.5f * (span[q - 1][1] - span[0][0]) : 0.0f;
        }
    }
}

/* Where each column of a picture whose depth is known meets the surface: its lowest texel over the highest that is under. */
void sunk_edges(int line, unsigned char (*solid)[SUNK_COLS], signed char row[256][SUNK_LEVELS])
{
    SunkLine *l = &g_frame[g_at].line[line & 7];
    Mon *m = &g_mon[l->pos & 7];
    int k, r;

    l->edge = m->edge;
    l->dip = 0.0f;
    for (k = 0; k < 256; k++) {
        const int c = 4 * k + 1;

        m->edge[k] = SUNK_NO_EDGE;
        r = row[k][1] + SUNK_LOW;       /* (level 1 lies farthest back: no line is higher) */
        for (r = r < SUNK_ROWS ? r : SUNK_ROWS - 1; r > 0; r--) {
            if (solid[r][c] && solid[r - 1][c] && r - SUNK_LOW >= row[k][solid[r][c] - 1] && r - 1 - SUNK_LOW < row[k][solid[r - 1][c] - 1]) {
                m->edge[k] = (signed char)(r - SUNK_LOW);
                l->dip = fmaxf(l->dip, (float)(SUNK_LOW - r));
                break;
            }
        }
    }
}

/* The pieces of that edge; a gap of three texels is none. */
static int edge_pieces(const signed char *edge, float span[SUNK_SPANS][2])
{
    int k, from = -1, last = 0, n = 0;

    for (k = 0; k <= 256; k++) {
        if (k < 256 && edge[k] != SUNK_NO_EDGE) {
            from = from < 0 ? k : from;
            last = k;
        } else if (from >= 0 && (k - last > 3 || k == 256)) {
            if (n < SUNK_SPANS && last - from >= 2) {
                span[n][0] = (float)(from - 128);
                span[n++][1] = (float)(last - 127);
            }
            from = -1;
        }
    }
    return n;
}

/* Where the frame's own picture meets the water: line `line`'s middle, half width and arc, and its pieces or its feet. */
void sunk_cut(int line, unsigned char (*solid)[SUNK_COLS], signed char row[256][SUNK_LEVELS])
{
    SunkLine *l = &g_frame[g_at].line[line & 7];
    Mon *m = &g_mon[l->pos & 7];
    float span[SUNK_SPANS][2];
    int i, r, c, n = 0;

    m->seen_line = 1;
    memcpy(m->at, l->at, sizeof m->at);
    m->unit = l->unit;
    l->arc = 0.0f;
    if (l->deep != NULL) {
        sunk_edges(line, solid, row);
        if ((n = edge_pieces(m->edge, span)) > 0) {
            l->mid = 0.5f * (span[0][0] + span[n - 1][1]);
            l->half = 0.5f * (span[n - 1][1] - span[0][0]);
            l->arc = fminf(fmaxf(l->half * 0.15f, 1.0f), 5.0f);
        }
    }
    for (i = 0; l->deep == NULL && i < 4; i++) {           /* (the arc is of the width, the width of the row the arc cuts) */
        if ((n = pieces(solid, 0.0f, l->arc, l->mid, l->half, 0, SUNK_COLS - 1, span)) == 0) {
            break;
        }
        l->mid = 0.5f * (span[0][0] + span[n - 1][1]);
        l->half = 0.5f * (span[n - 1][1] - span[0][0]);
        l->arc = fminf(fmaxf(l->half * 0.15f, 1.0f), 5.0f);
    }
    if (n > 0 && l->deep == NULL) {     /* (and the pieces are those of the line as it is drawn) */
        n = pieces(solid, 0.0f, l->arc, l->mid, l->half, 0, SUNK_COLS - 1, span);
    }
    if (l->feet) {
        for (i = 0; i < g_n_wait && g_wait[i].line != line; i++) {
        }
        feet(m, l, i < g_n_wait ? g_wait[i].n : 0.0f, i < g_n_wait ? (g_wait[i].in.place[1] - g_wait[i].in.rest) / l->unit : 0.0f, solid);
    }
    if (n > 0) {
        m->wide0 = span[0][0];
        m->wide1 = span[n - 1][1];
        m->measured = 1;
    }
    sunk_spans(l->pos, n, (const float (*)[2])span);
    memset(m->over, 0, sizeof m->over);
    for (c = 0; c < 256; c++) {
        int at = l->feet ? 0 : line_row(0.0f, l->arc, l->mid, l->half, c);

        for (i = 0; l->feet && i < l->n_foot; i++) {
            const float *p = l->foot[i];

            at = (float)(c - 128) >= p[0] - 0.5f && (float)(c - 127) <= p[1] + 0.5f ? line_row(p[2], p[3], p[4], p[5], c) : at;
        }
        for (r = 0; r < SUNK_ROWS; r++) {
            const int here = solid[r][4 * c + 1];

            if ((here || solid[r][4 * c + 2]) && r >= (l->deep != NULL ? row[c][here ? here - 1 : 0] + SUNK_LOW : at)) {
                m->over[r][c >> 5] |= 1u << (c & 31);
            }
        }
    }
}

int sunk_body_at(int pos, const float at[3], const float right[3], const float up[3], float unit, float x, float y)
{
    const Mon *m = &g_mon[pos & 7];
    float dx = 0.0f, dy = 0.0f;
    int k, c, r;

    if (!m->seen_line || m->unit <= 0.0f) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        dx += (at[k] - m->at[k]) * right[k];
        dy += (at[k] - m->at[k]) * up[k];
    }
    c = (int)floorf((dx + x * unit) / m->unit) + 128;
    r = (int)floorf((dy + y * unit) / m->unit) + SUNK_LOW;
    return c >= 0 && c < 256 && r >= 0 && r < SUNK_ROWS && (m->over[r][c >> 5] >> (c & 31) & 1u) != 0;
}

/* The frame's pictures are measured: now what the bodies do to the water, the snow and the sand round them. */
void sunk_ready(void)
{
    SunkFrame *f = &g_frame[g_at];
    int i;

    if (!g_owed) {
        return;
    }
    g_owed = 0;
    for (i = 0; i < g_n_wait; i++) {
        Wait *w = &g_wait[i];
        FxBody *b = &w->b;
        Mon *m = &g_mon[b->pos & 7];

        if (w->line >= 0) {
            const SunkLine *l = &f->line[w->line];

            b->n_span = m->n_span;
            memcpy(b->span, m->span, sizeof b->span);
            b->n_foot = l->n_foot;
            memcpy(b->foot, l->foot, sizeof b->foot);
            if (m->seen_line) {
                b->mid = l->mid;
                b->wide = 2.0f * l->half;
                b->arc = l->arc;
            }
            b->edge = l->edge;
            if (l->edge != NULL) {
                b->nearer = (9.0f + l->dip) * b->unit / g_low;
            }
        }
        stirred(m, &w->in, b);
        if (w->moves) {
            fx_body(b, g_clock, w->n > 0.0f ? m->stir : 0.0f);
        }
        if (w->foam) {
            fx_foam(f, b, g_clock, m->stir);
        }
    }
    if (sunk_on()) {
        fx_draw(f, g_step);
    }
}

const SunkFrame *sunk_frame(void) { return &g_frame[g_at]; }

int sunk_in_water(void)
{
    int i;

    for (i = 0; i < g_frame[g_at].n_line; i++) {
        if (g_frame[g_at].line[i].water) {
            return 1;
        }
    }
    return 0;
}

/* Where the game's own shadow of the sprite at `pos` starts (battle_view.c), for this frame's line. */
void sunk_shadow(int pos, const float from[3], const float side[3], const float back[3], float texel)
{
    SunkFrame *f = &g_frame[g_at];
    int i;

    for (i = 0; i < f->n_line; i++) {
        if (f->line[i].pos == pos) {
            f->line[i].cast = 1;
            f->line[i].cast_texel = texel;
            memcpy(f->line[i].from, from, sizeof f->line[i].from);
            memcpy(f->line[i].side, side, sizeof f->line[i].side);
            memcpy(f->line[i].back, back, sizeof f->line[i].back);
        }
    }
}

const SunkLine *sunk_line_of(unsigned tex, unsigned pltt)
{
    const SunkFrame *f = sunk_frame();
    int i;

    for (i = 0; i < f->n_line; i++) {
        if (f->line[i].key[0] == tex && f->line[i].key[1] == pltt) {
            return &f->line[i];
        }
    }
    return NULL;
}

float sunk_low(int pos)
{
    return pos >= 0 && pos < 8 && g_mon[pos].have ? g_mon[pos].low : 0.0f;
}

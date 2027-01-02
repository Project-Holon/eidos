/*
 * engine/world/place/rock_foam.c -- the water round the rocks in the sea.
 *
 * A remade rock has a ring of water from its own card, made for the field's camera.  Where the map has the game's foam at
 * the foot of a cliff in the sea (sea_gake02, "sea cliff": a strip whose picture washes in and out), the rock gets that
 * instead, laid round it as the game lays it round its cliffs.
 *
 * On the beach the strip goes only as far as the waves always reach: a wave's picture is solid up to a row, and its slide
 * says how far back that row ever goes.  Toward that line the strip narrows to nothing; past it the wave itself washes
 * against the rock, and dry sand meets it bare.
 *
 * A rock whose middle is not on the sea's water keeps its ring: a river's water is a painted floor, with no foam of its own.
 */

#include "decals.h"

/* the game's strip, measured on its cliffs */
#define FOAM_WIDE  7.0f
#define FOAM_V0    0.375f               /* its picture's row at the cliff's foot, and at the outer edge */
#define FOAM_V1    0.875f
/* our choices */
#define FOAM_IN    3.0f                 /* the strip goes on under the rock, whose foot is stepped */
#define FOAM_TURNS 48                   /* the corners round a rock */
#define FOAM_ROWS  5                    /* the rows of corners outward: one inside, the foot, and three more */
#define FOAM_PASS  8.0f                 /* the part of the wave, in rows of its picture, over which the strip narrows */
#define FOAM_SLOW  0.08f                /* the most its width changes from one turn to the next */
#define RING_WIDE  3.0f                 /* the rock's own ring: three pixels, a unit each (remade/rock/layers.c) */

/* our choices, for a rock on the beach: how near a wave counts, how far over the highest one the sand counts (the waves end
 * up to 0.7 under the flat sand's edge), and where round its foot the height is taken */
#define SHORE_NEAR 6.83f
#define SHORE_SAND 1.0f
#define FOOT_TURNS 16
#define FOOT_PART  0.85f

#define FOAM_OVER  9.0f                 /* what lies higher over the ring is not the ground the rock stands on */

/* The rocks (BmapScene.wet), and the triangles of each: tri[start[w]] .. tri[start[w + 1]] - 1. */
typedef struct {
    unsigned *start, *tri;
    unsigned char *of;                  /* by draw: it holds a rock's triangles */
} Rocks;

typedef struct { Box b; float y; } Ring;

/* Triangles of the ground that look up, with the draw and the box of each. */
typedef struct { unsigned *tri, *draw, n; Box *box; } Near;

/* The rock triangle t is of; n_wet: none.  (A number is used again in a far part of the map.) */
static unsigned rock_of(const BmapScene *s, unsigned t, unsigned guess)
{
    const BmapVertex *v = &s->v[t * 3u];
    unsigned i, w;

    for (i = 0; i <= s->n_wet; i++) {
        w = i == 0u ? guess : i - 1u;
        if (s->wet_obj[w] == v->obj && fabsf(v->x - s->wet[w][0]) < 24.0f && fabsf(v->z - s->wet[w][1]) < 24.0f) {
            return w;
        }
    }
    return s->n_wet;
}

static int rocks_list(const BmapScene *s, Rocks *r)
{
    const unsigned ntri = s->nv / 3u;
    unsigned *rock = (unsigned *)malloc((ntri + 1u) * sizeof *rock), i, t, w, last = 0;
    unsigned char some[256] = { 0 };            /* (by a number's last byte: a rock has such a one) */

    r->start = (unsigned *)calloc(s->n_wet + 2u, sizeof *r->start);
    r->tri = (unsigned *)malloc((ntri + 1u) * sizeof *r->tri);
    r->of = (unsigned char *)calloc(s->nd + 1u, 1);
    if (rock == NULL || r->start == NULL || r->tri == NULL || r->of == NULL) {
        free(rock);
        return 0;
    }
    for (t = 0; t < ntri; t++) {
        rock[t] = s->n_wet;
    }
    for (w = 0; w < s->n_wet; w++) {
        some[s->wet_obj[w] & 0xFFu] = 1;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        for (t = d->first / 3u; !d->billboard && t < (d->first + d->count) / 3u; t++) {
            if ((s->v[t * 3u].obj & 0x80000000u) && some[s->v[t * 3u].obj & 0xFFu] && (w = rock_of(s, t, last)) < s->n_wet) {
                rock[t] = last = w;
                r->of[i] = 1;
                r->start[w + 2u]++;
            }
        }
    }
    for (w = 2; w < s->n_wet + 2u; w++) {
        r->start[w] += r->start[w - 1u];
    }
    for (t = 0; t < ntri; t++) {
        if (rock[t] < s->n_wet) {
            r->tri[r->start[rock[t] + 1u]++] = t;
        }
    }
    free(rock);
    return 1;
}

/* Is triangle v of a rock its ring?  (A face taken out is a point.) */
static int ring_tri(const BmapVertex *v, float y)
{
    return level_tri(v) && fabsf(v[0].y - y) < 0.05f;
}

/* Rock w's own ring: its lowest level faces.  0: it has none. */
static int ring_of(const BmapScene *s, const Rocks *r, unsigned w, Ring *g)
{
    unsigned i;

    g->y = g->b.x0 = g->b.z0 = 1e30f;
    g->b.x1 = g->b.z1 = -1e30f;
    for (i = r->start[w]; i < r->start[w + 1u]; i++) {
        const BmapVertex *v = &s->v[r->tri[i] * 3u];

        if (level_tri(v)) {
            g->y = place_minf(g->y, v->y);
        }
    }
    for (i = r->start[w]; i < r->start[w + 1u]; i++) {
        const BmapVertex *v = &s->v[r->tri[i] * 3u];

        if (ring_tri(v, g->y)) {
            const Box b = tri_box(v);

            g->b.x0 = place_minf(g->b.x0, b.x0);
            g->b.x1 = place_maxf(g->b.x1, b.x1);
            g->b.z0 = place_minf(g->b.z0, b.z0);
            g->b.z1 = place_maxf(g->b.z1, b.z1);
        }
    }
    return g->y < 1e29f;
}

/* A draw the ground's triangles are taken from: the ground's own mesh, no grass, no painted shadow, and no foam of a cliff
 * (it moves and is no water by itself). */
static int ground_of(const BmapScene *s, const BmapDraw *d, const unsigned char *kind)
{
    return !d->billboard && !d->grass && !d->painted && d->first % 3u == 0u && d->count >= 3u && d->first + d->count <= s->nv
           && s->v[d->first].obj == 0u && !((d->translucent || d->uvanim != 0) && kind[d->first / 3u] == WATER_NONE);
}

static int near_room(Near *g, unsigned n)
{
    g->tri = (unsigned *)malloc((n + 1u) * sizeof *g->tri);
    g->draw = (unsigned *)malloc((n + 1u) * sizeof *g->draw);
    g->box = (Box *)malloc((n + 1u) * sizeof *g->box);
    g->n = 0;
    return g->tri != NULL && g->draw != NULL && g->box != NULL;
}

static void near_free(Near *g)
{
    free(g->tri);
    free(g->draw);
    free(g->box);
}

/* The ground near any rock. */
static void near_rocks(const BmapScene *s, const SeaWater *w, Near *g)
{
    Box all = { 1e30f, 1e30f, -1e30f, -1e30f };
    unsigned i, t;

    for (i = 0; i < s->n_wet; i++) {
        all.x0 = place_minf(all.x0, s->wet[i][0] - 32.0f);
        all.x1 = place_maxf(all.x1, s->wet[i][0] + 32.0f);
        all.z0 = place_minf(all.z0, s->wet[i][1] - 32.0f);
        all.z1 = place_maxf(all.z1, s->wet[i][1] + 32.0f);
    }
    for (i = 0; i < s->nd; i++) {
        for (t = s->d[i].first / 3u; ground_of(s, &s->d[i], w->kind) && t < (s->d[i].first + s->d[i].count) / 3u; t++) {
            const Box b = tri_box(&s->v[t * 3u]);

            if (up_tri(&s->v[t * 3u]) && b.x0 <= all.x1 && b.x1 >= all.x0 && b.z0 <= all.z1 && b.z1 >= all.z0) {
                g->tri[g->n] = t;
                g->draw[g->n] = i;
                g->box[g->n++] = b;
            }
        }
    }
}

/* Those of `all` that touch the box. */
static void near_box(const Near *all, const Box *at, Near *out)
{
    unsigned i;

    for (i = 0, out->n = 0; i < all->n; i++) {
        const Box *b = &all->box[i];

        if (b->x0 <= at->x1 && b->x1 >= at->x0 && b->z0 <= at->z1 && b->z1 >= at->z0) {
            out->box[out->n] = *b;
            out->tri[out->n] = all->tri[i];
            out->draw[out->n++] = all->draw[i];
        }
    }
}

/* What lies highest at (x, z), up to `top`: its place in `g`, and its height in *y with its triangle's a and b (tri_at).
 * -1: nothing. */
static int top_at(const BmapScene *s, const Near *g, float x, float z, float top, float *y, float *a, float *b)
{
    unsigned i;
    int at = -1;

    *y = -1e30f;
    for (i = 0; i < g->n; i++) {
        const BmapVertex *v = &s->v[g->tri[i] * 3u];
        float p, q, h;

        if (!in_box(&g->box[i], x, z) || !tri_at(v, x, z, &p, &q)) {
            continue;
        }
        h = v[0].y + p * (v[1].y - v[0].y) + q * (v[2].y - v[0].y);
        if (h <= top && h > *y) {
            *y = h;
            *a = p;
            *b = q;
            at = (int)i;
        }
    }
    return at;
}

/* A rock that stands where the shallows meet the beach goes up onto it: its water line to the lowest height the ground has
 * round its foot. */
static void stand_on_beach(BmapScene *s, const SeaWater *w, const Rocks *r, unsigned rock, const Near *all, Near *near_)
{
    float top = -1e30f, low = 1e30f, sea, cx, cz, a, b, y;
    unsigned i, j;
    int on = 0, k;
    Ring g;

    if (!ring_of(s, r, rock, &g)) {
        return;
    }
    sea = g.y - DECAL_LIFT;
    for (i = 0; i < w->nshore; i++) {
        const BmapVertex *v = &s->v[w->shore[i].tri * 3u];
        const Box o = tri_box(v);

        if (fabsf(sea - w->shore[i].sea + SHALLOW_LIFT) >= 0.02f) {
            continue;
        }
        on |= o.x0 < g.b.x1 && o.x1 > g.b.x0 && o.z0 < g.b.z1 && o.z1 > g.b.z0;
        if (o.x0 < g.b.x1 + SHORE_NEAR && o.x1 > g.b.x0 - SHORE_NEAR && o.z0 < g.b.z1 + SHORE_NEAR && o.z1 > g.b.z0 - SHORE_NEAR) {
            top = place_maxf(top, place_maxf(v[0].y, place_maxf(v[1].y, v[2].y)));
        }
    }
    if (!on || top <= sea + SHALLOW_LIFT) {
        return;
    }
    near_box(all, &g.b, near_);
    cx = (g.b.x0 + g.b.x1) * 0.5f;
    cz = (g.b.z0 + g.b.z1) * 0.5f;
    for (k = 0; k < FOOT_TURNS; k++) {
        const float turn = 6.2831853f * (float)k / FOOT_TURNS;

        if (top_at(s, near_, cx + cosf(turn) * (g.b.x1 - g.b.x0) * 0.5f * FOOT_PART, cz + sinf(turn) * (g.b.z1 - g.b.z0) * 0.5f * FOOT_PART,
                   top + SHORE_SAND, &y, &a, &b) >= 0) {
            low = place_minf(low, y);
        }
    }
    if (low > 1e29f) {
        return;
    }
    for (i = r->start[rock]; i < r->start[rock + 1u]; i++) {
        for (k = 0; k < 3; k++) {
            s->v[r->tri[i] * 3u + (unsigned)k].y += low - sea;
        }
    }
    for (i = 0; i < s->nd; i++) {               /* (its card's shade on the water goes up with it) */
        BmapDraw *d = &s->d[i];

        if (d->billboard && d->count >= 3u && rock_of(s, d->first / 3u, rock) == rock) {
            for (j = 0; j < d->count; j++) {
                s->v[d->first + j].y += low - sea;
            }
            d->pivot[1] += low - sea;
        }
    }
}

/* The row of a wave's picture, from its top (the land's side), from which on it is solid at every moment. */
static float wave_end(const BmapScene *s, const BmapDraw *d)
{
    const BmapTexture *t = d->tex >= 0 && (unsigned)d->tex < s->nt ? &s->t[d->tex] : NULL;
    float least = 0.0f;
    int row, x;
    unsigned f;

    if (t == NULL || t->rgba == NULL) {
        return 1e30f;
    }
    for (row = 0; row < t->h; row++) {
        for (x = 0; x < t->w && t->rgba[(row * t->w + x) * 4 + 3] >= 253u; x++) {
        }
        if (x == t->w) {
            break;
        }
    }
    if (d->uvanim != 0 && d->uvanim <= s->nuva) {
        const BmapUvAnim *ua = &s->uva[d->uvanim - 1];

        for (f = 0; f < ua->frames; f++) {
            least = f == 0u ? ua->m[5] : place_minf(least, ua->m[f * 6u + 5u]);
        }
    }
    return ((float)row / (float)t->h - least) * (float)t->h;
}

/* How many rows of the wave's picture inside the water (x, z) always is (1e30: in the sea or in the shallows; -1e30: dry);
 * *y: the height of what lies there. */
static float wet_at(const BmapScene *s, const SeaWater *w, const Near *g, const float *ends, float x, float z, float top, float *y)
{
    float a, b;
    const int i = top_at(s, g, x, z, top, y, &a, &b);
    const BmapVertex *v;
    int tex;

    if (i < 0 || w->kind[g->tri[i]] == WATER_NONE) {
        return -1e30f;
    }
    if (w->kind[g->tri[i]] != WATER_WAVE) {
        return 1e30f;
    }
    tex = s->d[g->draw[i]].tex;
    if (tex < 0 || (unsigned)tex >= s->nt) {
        return -1e30f;
    }
    v = &s->v[g->tri[i] * 3u];
    return (v[0].v + a * (v[1].v - v[0].v) + b * (v[2].v - v[0].v)) * (float)s->t[tex].h - ends[g->draw[i]];
}

/* The strip round a rock of radius r in the middle (cx, cz), its ring at height `ring`: its triangles at the scene's end. */
static void put_strip(BmapScene *s, const SeaWater *w, const Near *g, const float *ends, float cx, float cz, float r, float ring, BmapVertex like)
{
    static const unsigned char k_quad[6][2] = { { 0, 0 }, { 1, 1 }, { 1, 0 }, { 0, 0 }, { 0, 1 }, { 1, 1 } };  /* (turn, row), seen from above */
    const float reps = floorf(6.2831853f * (r + FOAM_WIDE * 0.5f) / 16.0f + 0.5f);     /* (whole pictures round it, of about their own width) */
    float wide[FOAM_TURNS], p[FOAM_TURNS][FOAM_ROWS][3];
    unsigned j, k, c;

    for (j = 0; j < FOAM_TURNS; j++) {
        const float turn = 6.2831853f * (float)j / FOAM_TURNS;
        float in = 1e30f, y;

        for (k = 0; k < 3u; k++) {              /* (at the foot, in the middle and at the outer edge) */
            const float at = r + FOAM_WIDE * 0.5f * (float)k;

            in = place_minf(in, wet_at(s, w, g, ends, cx + cosf(turn) * at, cz + sinf(turn) * at, ring + FOAM_OVER, &y));
        }
        wide[j] = place_minf(1.0f, place_maxf(0.0f, in / FOAM_PASS));
    }
    for (j = 0; j < FOAM_TURNS * 4u; j++) {     /* (twice round each way: it narrows slowly) */
        const int back = j >= FOAM_TURNS * 2u;
        const unsigned at = back ? FOAM_TURNS - 1u - j % FOAM_TURNS : j % FOAM_TURNS;

        wide[at] = place_minf(wide[at], wide[(at + (back ? 1u : FOAM_TURNS - 1u)) % FOAM_TURNS] + FOAM_SLOW);
    }
    for (j = 0; j < FOAM_TURNS; j++) {
        const float turn = 6.2831853f * (float)j / FOAM_TURNS;

        for (k = 0; k < FOAM_ROWS; k++) {
            const float out = r + wide[j] * (k == 0u ? -FOAM_IN : FOAM_WIDE * (float)(k - 1u) / (float)(FOAM_ROWS - 2));

            p[j][k][0] = cx + cosf(turn) * out;
            p[j][k][2] = cz + sinf(turn) * out;
            (void)wet_at(s, w, g, ends, p[j][k][0], p[j][k][2], ring + FOAM_OVER, &p[j][k][1]);
            if (p[j][k][1] < -1e29f) {
                p[j][k][1] = ring - DECAL_LIFT;
            }
            p[j][k][1] += DECAL_LIFT * (1.0f - 0.15f * (float)k);       /* (where two strips cross, the nearer rock's is on top) */
        }
    }
    for (j = 0; j < FOAM_TURNS; j++) {
        const unsigned next = (j + 1u) % FOAM_TURNS;

        for (k = 0; k + 1u < FOAM_ROWS && (wide[j] > 0.0f || wide[next] > 0.0f); k++) {
            for (c = 0; c < 6u; c++) {
                const unsigned row = k + k_quad[c][1];
                const float *at = p[k_quad[c][0] ? next : j][row];
                BmapVertex *o = &s->v[s->nv++];

                *o = like;
                o->x = at[0];
                o->y = at[1];
                o->z = at[2];
                o->u = reps * (float)(j + k_quad[c][0]) / FOAM_TURNS;
                o->v = FOAM_V0 + (FOAM_V1 - FOAM_V0) * (row == 0u ? -FOAM_IN / FOAM_WIDE : (float)(row - 1u) / (float)(FOAM_ROWS - 2));
            }
        }
    }
}

/* The rocks that got the strip lose the moving picture of their card, whose painted foam goes up and down the wall.  One
 * draw may hold rocks that keep it (keep[]) too: those go on in a draw of their own.  (put_strips made the room.) */
static void part_draws(BmapScene *s, const Rocks *r, const unsigned char *keep)
{
    const unsigned nd0 = s->nd;
    unsigned i, w, k, c;

    for (i = 0; i < nd0; i++) {
        const unsigned from = s->nv, first = s->d[i].first, end = first + s->d[i].count;
        const BmapDraw was = s->d[i];
        unsigned n = 0;

        if (!r->of[i] || was.patanim == 0) {
            continue;
        }
        for (w = 0; w < s->n_wet; w++) {
            for (k = r->start[w]; keep[w] && k < r->start[w + 1u]; k++) {
                n += r->tri[k] * 3u >= first && r->tri[k] * 3u < end;
            }
        }
        if (n * 3u == was.count) {
            continue;
        }
        for (w = 0; n > 0u && w < s->n_wet; w++) {
            for (k = r->start[w]; keep[w] && k < r->start[w + 1u]; k++) {
                const unsigned at = r->tri[k] * 3u;

                for (c = 0; at >= first && at < end && c < 3u; c++) {
                    s->v[s->nv++] = s->v[at + c];
                }
                if (at >= first && at < end) {
                    s->v[at + 1u] = s->v[at + 2u] = s->v[at];
                }
            }
        }
        s->d[i].patanim = 0;
        if (s->nv > from) {
            (void)bmap_draw_more(s, was, from);
        }
    }
}

static const BmapDraw *cliff_foam(const BmapScene *s)
{
    static const char *const k_foam[] = { "sea_gake02" };
    unsigned i;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->uvanim != 0 && !d->billboard && d->count >= 3u && s->v[d->first].obj == 0u && NAMED(s, d, k_foam)) {
            return d;
        }
    }
    return NULL;
}

/* The strips round the rocks.  keep[w]: rock w keeps its own ring.  0: no memory. */
static int put_strips(BmapScene *s, SeaWater *w, const Rocks *r, const Near *all, Near *near_, const BmapDraw like, unsigned char *keep)
{
    const BmapVertex corner = s->v[like.first];
    const unsigned nv0 = s->nv;
    float *ends = (float *)calloc(s->nd + 1u, sizeof *ends);           /* by draw of a wave: wave_end */
    /* (room for the strips, for the rocks once more, part_draws, and for what comes next, the floor under the shallows: the
     * array is tens of megabytes, copied each time it grows) */
    const unsigned room = s->nv + (s->n_wet * FOAM_TURNS * (FOAM_ROWS - 1) * 2u + r->start[s->n_wet] + w->nshallow) * 3u;
    BmapVertex *v = (BmapVertex *)realloc(s->v, room * sizeof *v);
    const int ok = ends != NULL && v != NULL;
    unsigned i, k, n = 0;
    BmapDraw *o;

    s->v = v != NULL ? v : s->v;
    w->room = v != NULL ? room : 0u;
    for (i = 0; ok && i < s->nd; i++) {
        ends[i] = ground_of(s, &s->d[i], w->kind) && w->kind[s->d[i].first / 3u] == WATER_WAVE ? wave_end(s, &s->d[i]) : 0.0f;
    }
    for (i = 0; ok && i < s->n_wet; i++) {
        const float cx = s->wet[i][0], cz = s->wet[i][1];
        float rad, y;
        Ring g;
        Box at;

        if (!ring_of(s, r, i, &g)) {
            continue;
        }
        rad = (g.b.x1 - g.b.x0) * 0.5f - RING_WIDE;
        at.x0 = cx - rad - FOAM_WIDE - 1.0f;
        at.x1 = cx + rad + FOAM_WIDE + 1.0f;
        at.z0 = cz - rad - FOAM_WIDE - 1.0f;
        at.z1 = cz + rad + FOAM_WIDE + 1.0f;
        near_box(all, &at, near_);
        if (wet_at(s, w, near_, ends, cx, cz, g.y + FOAM_OVER, &y) < -1e29f) {
            if (getenv("BMAP_NAME_LOG") != NULL) {
                fprintf(stderr, "bmap: name rock-foam: the rock at %.0f %.0f keeps its ring\n", (double)cx, (double)cz);
            }
            continue;                           /* (a river) */
        }
        keep[i] = 0;
        n++;
        for (k = r->start[i]; k < r->start[i + 1u]; k++) {
            BmapVertex *q = &s->v[r->tri[k] * 3u];

            if (ring_tri(q, g.y)) {
                q[1] = q[2] = q[0];
            }
        }
        put_strip(s, w, near_, ends, cx, cz, rad, g.y, corner);
    }
    free(ends);
    if (s->nv > nv0) {
        o = bmap_draw_more(s, like, nv0);
        if (o != NULL) {
            o->cull = 0;
        }
    }
    if (getenv("BMAP_NAME_LOG") != NULL) {
        fprintf(stderr, "bmap: name rock-foam %u of %u rocks, %u triangles\n", n, s->n_wet, (s->nv - nv0) / 3u);
    }
    return ok;
}

void bmap_rock_foam(BmapScene *s, SeaWater *w)
{
    const BmapDraw *foam;
    unsigned char *keep;
    Rocks r;
    Near all, near_;
    unsigned i;

    if (s->n_wet == 0u) {
        return;
    }
    memset(&r, 0, sizeof r);
    memset(&all, 0, sizeof all);
    memset(&near_, 0, sizeof near_);
    keep = (unsigned char *)malloc(s->n_wet);
    if (keep != NULL && rocks_list(s, &r) && near_room(&all, s->nv / 3u) && near_room(&near_, s->nv / 3u)) {
        memset(keep, 1, s->n_wet);
        near_rocks(s, w, &all);
        for (i = 0; i < s->n_wet; i++) {
            stand_on_beach(s, w, &r, i, &all, &near_);
        }
        foam = cliff_foam(s);
        if (foam != NULL) {
            if (put_strips(s, w, &r, &all, &near_, *foam, keep)) {
                part_draws(s, &r, keep);
            }
        }
    }
    near_free(&all);
    near_free(&near_);
    free(r.start);
    free(r.tri);
    free(r.of);
    free(keep);
}

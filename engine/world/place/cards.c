/*
 * engine/world/place/cards.c -- the map's leaning flat pictures (a potted plant, a
 * sign) stood up and crossed.
 */

#include "place.h"

/* The field's cut-out cards: a flat picture on a placed object (a potted
 * plant's leaves, a sign) that the map leans toward the field's camera,
 * which never turns.  From a battle camera beside it the card shows edge on
 * and leaning.  Such a card is stood up (laid out flat as its own picture,
 * its foot where it stood) and crossed the way the grass tufts are: two
 * more copies turned 60 and 120 degrees about the upright through its foot,
 * so it has body from every side.
 *
 * A card: two or more triangles of one placed object that lie in one plane
 * and share no corner with the object's other triangles (a sheet set loose
 * in it; a bevel, a ring's segment are joined to their neighbours), the
 * plane leaning (not flat, not upright already: an upright side stays), at least a quarter tile high and at most three
 * tiles across, the part of the texture they show at least a fifth clear
 * (a pot's sides in the same texture are solid and stay as they are). */
#define CARD_COPIES 3
#define CARD_MAX    48.0f           /* map units                            */
#define CARD_MIN_H  4.0f

typedef struct Card {
    unsigned draw;              /* the draw its triangles are in           */
    unsigned *tri, ntri;        /* its triangles' first vertices           */
    float foot[3], ux, uz;      /* its foot (map units), its across (level) */
} Card;

/* The share of the texels a set of triangles shows that are clear. */
static float clear_share(const BmapScene *s, const BmapTexture *t, const unsigned *tri, unsigned ntri)
{
    float u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
    long clear = 0, all = 0;
    int x, y, x0, x1, y0, y1;
    unsigned i, j;

    if (t->rgba == NULL || t->w <= 0 || t->h <= 0) {
        return 0.0f;
    }
    for (i = 0; i < ntri; i++) {
        for (j = 0; j < 3; j++) {
            const BmapVertex *q = &s->v[tri[i] + j];

            u0 = place_minf(u0, q->u);
            u1 = place_maxf(u1, q->u);
            v0 = place_minf(v0, q->v);
            v1 = place_maxf(v1, q->v);
        }
    }
    x0 = (int)floorf(u0 * (float)t->w);
    x1 = (int)ceilf(u1 * (float)t->w);
    y0 = (int)floorf(v0 * (float)t->h);
    y1 = (int)ceilf(v1 * (float)t->h);
    if (x1 - x0 > 4 * t->w || y1 - y0 > 4 * t->h) {
        return 0.0f;
    }
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            int tx = ((x % t->w) + t->w) % t->w, ty = ((y % t->h) + t->h) % t->h;

            clear += t->rgba[((size_t)ty * (size_t)t->w + (size_t)tx) * 4u + 3u] < 128;
            all++;
        }
    }
    return all > 0 ? (float)clear / (float)all : 0.0f;
}

/* A triangle's plane: unit normal (its face toward the field's camera,
 * south) and distance; 0 when it has no area. */
static int tri_plane(const BmapScene *s, unsigned t, float n[3], float *dist)
{
    const BmapVertex *v = &s->v[t];
    float a[3] = { v[1].x - v[0].x, v[1].y - v[0].y, v[1].z - v[0].z };
    float b[3] = { v[2].x - v[0].x, v[2].y - v[0].y, v[2].z - v[0].z };
    float len;

    n[0] = a[1] * b[2] - a[2] * b[1];
    n[1] = a[2] * b[0] - a[0] * b[2];
    n[2] = a[0] * b[1] - a[1] * b[0];
    len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (len < 1e-4f) {
        return 0;
    }
    n[0] /= len;
    n[1] /= len;
    n[2] /= len;
    if (n[2] < 0.0f || (n[2] == 0.0f && n[0] < 0.0f)) {
        n[0] = -n[0];
        n[1] = -n[1];
        n[2] = -n[2];
    }
    *dist = n[0] * v[0].x + n[1] * v[0].y + n[2] * v[0].z;
    return 1;
}

/* Stand up one card's triangles in their plane n; fills its foot and
 * across.  0 when they are not a card after all. */
static int stand_card(BmapScene *s, const BmapTexture *t, Card *c, const float n[3])
{
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, m[3] = { 0.0f, 0.0f, 0.0f };
    float u[3], up[3], len, t0 = 1e9f;
    unsigned i, j, nv = c->ntri * 3;
    int k;

    if (fabsf(n[1]) > 0.94f || fabsf(n[1]) < 0.1f) {
        return 0;                       /* lying flat (a rug), or already upright (a side) */
    }
    for (i = 0; i < c->ntri; i++) {
        for (j = 0; j < 3; j++) {
            const BmapVertex *q = &s->v[c->tri[i] + j];
            float p[3] = { q->x, q->y, q->z };

            for (k = 0; k < 3; k++) {
                lo[k] = place_minf(lo[k], p[k]);
                hi[k] = place_maxf(hi[k], p[k]);
                m[k] += p[k] / (float)nv;
            }
        }
    }
    if (hi[0] - lo[0] > CARD_MAX || hi[1] - lo[1] > CARD_MAX || hi[2] - lo[2] > CARD_MAX
        || hi[1] - lo[1] < CARD_MIN_H || clear_share(s, t, c->tri, c->ntri) < 0.2f) {
        return 0;
    }
    /* its own frame: u across (level), up along it */
    len = sqrtf(n[2] * n[2] + n[0] * n[0]);
    u[0] = n[2] / len;
    u[1] = 0.0f;
    u[2] = -n[0] / len;
    up[0] = n[1] * u[2] - n[2] * u[1];
    up[1] = n[2] * u[0] - n[0] * u[2];
    up[2] = n[0] * u[1] - n[1] * u[0];
    if (up[1] < 0.0f) {
        for (k = 0; k < 3; k++) {
            up[k] = -up[k];
        }
    }
    /* the foot: the middle, taken down the card to its lowest edge */
    for (i = 0; i < c->ntri; i++) {
        for (j = 0; j < 3; j++) {
            const BmapVertex *q = &s->v[c->tri[i] + j];

            t0 = place_minf(t0, (q->x - m[0]) * up[0] + (q->y - m[1]) * up[1] + (q->z - m[2]) * up[2]);
        }
    }
    for (k = 0; k < 3; k++) {
        c->foot[k] = m[k] + up[k] * t0;
    }
    for (i = 0; i < c->ntri; i++) {
        for (j = 0; j < 3; j++) {
            BmapVertex *q = &s->v[c->tri[i] + j];
            float o[3] = { q->x - c->foot[0], q->y - c->foot[1], q->z - c->foot[2] };
            float ox = o[0] * u[0] + o[2] * u[2];
            float oy = o[0] * up[0] + o[1] * up[1] + o[2] * up[2];

            /* the picture kept as it was (its own across, its own height),
             * stood up straight where it was */
            q->x = c->foot[0] + ox * u[0];
            q->y = c->foot[1] + oy;
            q->z = c->foot[2] + ox * u[2];
        }
    }
    c->ux = u[0];
    c->uz = u[2];
    return 1;
}

/* The map's placed-object corners in a grid of LOOSE_CELL cubes (a hash of
 * the cube to a chain of vertex indices): loose() looks at the corners near
 * a card's corners only, not at every triangle of the map. */
#define LOOSE_CELL 0.05f
typedef struct CornerGrid {
    unsigned *head;     /* per bucket: the first vertex + 1, 0 none */
    unsigned *next;     /* per vertex: the next in its bucket + 1   */
    unsigned mask;
    unsigned char *moved;   /* per vertex: a stood card's, no longer where the grid has it */
    unsigned *mlist, nm;    /* those vertices                        */
} CornerGrid;

static unsigned corner_bucket(int cx, int cy, int cz, unsigned mask)
{
    return ((unsigned)cx * 73856093u ^ (unsigned)cy * 19349663u ^ (unsigned)cz * 83492791u) & mask;
}

static int corner_cell(float v)
{
    return (int)floorf(v / LOOSE_CELL);
}

static void corner_grid_make(const BmapScene *s, CornerGrid *g)
{
    unsigned n = 1, k;

    while (n < s->nv * 2u) {
        n <<= 1;
    }
    g->mask = n - 1u;
    g->nm = 0;
    g->head = (unsigned *)calloc(n, sizeof *g->head);
    g->next = (unsigned *)calloc(s->nv + 1u, sizeof *g->next);
    g->moved = (unsigned char *)calloc(s->nv + 1u, 1);
    g->mlist = (unsigned *)malloc((s->nv + 1u) * sizeof *g->mlist);
    if (g->head == NULL || g->next == NULL || g->moved == NULL || g->mlist == NULL) {
        free(g->head);
        free(g->next);
        free(g->moved);
        free(g->mlist);
        g->head = g->next = NULL;
        return;
    }
    for (k = 0; k < s->nv; k++) {
        const BmapVertex *v = &s->v[k];
        unsigned b;

        if (v->obj == 0 || (v->obj & 0x80000000u) != 0u) {     /* (a completed body: not a card, nor joined to one) */
            continue;
        }
        b = corner_bucket(corner_cell(v->x), corner_cell(v->y), corner_cell(v->z), g->mask);
        g->next[k] = g->head[b];
        g->head[b] = k + 1u;
    }
}

/* No corner of the card's triangles is a corner of another triangle of its
 * object, in any draw (the map's triangles are whole, three vertices each
 * from the start of the vertex array): the corners within LOOSE_CELL of
 * each of the card's, through the grid (the cubes around it). */
static int loose(const BmapScene *s, const Card *c, const CornerGrid *g)
{
    unsigned obj = s->v[c->tri[0]].obj, i, j, q2;

    for (i = 0; i < c->ntri; i++) {
        for (j = 0; j < 3; j++) {
            const BmapVertex *m = &s->v[c->tri[i] + j];
            int cx = corner_cell(m->x), cy = corner_cell(m->y), cz = corner_cell(m->z), dx, dy, dz;

            for (dx = -1; dx <= 1; dx++) {
                for (dy = -1; dy <= 1; dy++) {
                    for (dz = -1; dz <= 1; dz++) {
                        unsigned at = g->head[corner_bucket(cx + dx, cy + dy, cz + dz, g->mask)];

                        for (; at != 0; at = g->next[at - 1u]) {
                            unsigned k = at - 1u, t = k - k % 3u, q;
                            const BmapVertex *o = &s->v[k];
                            int mine = 0;

                            if (o->obj != obj || t + 2 >= s->nv || g->moved[k]) {
                                continue;
                            }
                            for (q = 0; q < c->ntri && !mine; q++) {
                                mine = c->tri[q] == t;
                            }
                            if (!mine && fabsf(m->x - o->x) < 0.05f && fabsf(m->y - o->y) < 0.05f
                                && fabsf(m->z - o->z) < 0.05f) {
                                return 0;
                            }
                        }
                    }
                }
            }
            for (q2 = 0; q2 < g->nm; q2++) {
                unsigned k = g->mlist[q2], t = k - k % 3u, q;
                const BmapVertex *o = &s->v[k];
                int mine = 0;

                if (o->obj != obj || t + 2 >= s->nv) {
                    continue;
                }
                for (q = 0; q < c->ntri && !mine; q++) {
                    mine = c->tri[q] == t;
                }
                if (!mine && fabsf(m->x - o->x) < 0.05f && fabsf(m->y - o->y) < 0.05f
                    && fabsf(m->z - o->z) < 0.05f) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

/* The pictures whose sheets are cards: each was found in the battles' places and looked at (2026-12-20).  A picture
 * that also covers other things (a lamp on a shop's sheet of pictures) is told apart by its shape (stand_card). */
static const char *const k_card_names[] = {
    "c01arch_b", "m_lab01_10", "plant",         /* plants of rooms and arches */
    "c4plant_02", "c4plant_03", "c4plant_04",   /* Castelia's flower beds */
    "c03_17",                                   /* Nacrene's butterfly */
    "c4m_kanban2", "c3_gymobj",                 /* a Poke Ball statue; a gym's ball and its plate */
    "bgate01_t01", "bgate01_t05",               /* the gates' furniture */
    "rst1", "tx1",                              /* a restaurant's and a theatre's ball signs */
    "light", "t_light", "t01_kira",             /* lamps' glow, a glint */
    "c09_hi.1", "c09_hka.1",                    /* Opelucid's purple flame and its glow */
    "d4ruinsuna2",                              /* the Desert Ruins' sand */
};

void bmap_stand_cards(BmapScene *s)
{
    unsigned i, j, nd0 = s->nd, ncard = 0, cap = 0, nvx = 0, nt_all;
    Card *card = NULL;
    unsigned *pool;
    unsigned char *used;
    unsigned pool_used = 0;
    CornerGrid grid;

    /* room for every triangle of the textured draws once */
    nt_all = s->nv / 3 + 1;
    pool = (unsigned *)malloc(nt_all * sizeof *pool);
    used = (unsigned char *)calloc(nt_all, 1);
    if (pool == NULL || used == NULL) {
        free(pool);
        free(used);
        return;
    }
    corner_grid_make(s, &grid);
    for (i = 0; i < nd0; i++) {
        BmapDraw *d = &s->d[i];
        const BmapTexture *t;
        unsigned first;

        if (d->billboard != 0 || d->count < 3 || d->first + d->count > s->nv || !NAMED(s, d, k_card_names)
            || !still_pic(s, d)) {
            continue;                   /* (an animated sheet: bmap_stand_drift, bmap_plants_both_sides) */
        }
        t = &s->t[d->tex];
        /* the draw holds every object with this material: one object a run
         * of triangles; in it, the triangles in one plane */
        for (first = d->first; first + 3 <= d->first + d->count;) {
            unsigned end = first + 3, a;

            while (end + 3 <= d->first + d->count && s->v[end].obj == s->v[first].obj) {
                end += 3;
            }
            for (a = first; s->v[first].obj != 0 && (s->v[first].obj & 0x80000000u) == 0 && a < end; a += 3) {
                float n[3], dist, n2[3], d2;
                unsigned b, base = 0;
                Card c;

                if (used[a / 3] || !tri_plane(s, a, n, &dist)) {
                    continue;
                }
                c.ntri = 0;
                /* this triangle's plane mates, gathered at the pool's end */
                base = pool_used;
                c.tri = &pool[base];
                for (b = a; b < end; b += 3) {
                    if (!used[b / 3] && tri_plane(s, b, n2, &d2) && n2[0] * n[0] + n2[1] * n[1] + n2[2] * n[2] > 0.995f
                        && fabsf(d2 - dist) < 0.5f && base + c.ntri < nt_all) {
                        c.tri[c.ntri++] = b;
                    }
                }
                if (c.ntri < 2 || grid.head == NULL || !loose(s, &c, &grid)) {
                    used[a / 3] = 1;
                    continue;
                }
                if (ncard == cap) {
                    unsigned ncap = cap ? cap * 2 : 16;
                    Card *nc = (Card *)realloc(card, ncap * sizeof *card);

                    if (nc == NULL) {
                        break;
                    }
                    card = nc;
                    cap = ncap;
                }
                if (stand_card(s, t, &c, n)) {
                    for (b = 0; b < c.ntri; b++) {
                        used[c.tri[b] / 3] = 1;
                    }
                    c.draw = i;
                    d->cull = 0;
                    nvx += c.ntri * 3 * (CARD_COPIES - 1);
                    card[ncard++] = c;
                    pool_used += c.ntri;
                    for (b = 0; grid.head != NULL && b < c.ntri; b++) {
                        unsigned q3;

                        for (q3 = 0; q3 < 3; q3++) {
                            /* stood up: compared where it is now */
                            if (!grid.moved[c.tri[b] + q3]) {
                                grid.moved[c.tri[b] + q3] = 1;
                                grid.mlist[grid.nm++] = c.tri[b] + q3;
                            }
                        }
                    }
                } else {
                    used[a / 3] = 1;    /* not a card: never looked at again */
                }
            }
            first = end;
        }
    }
    if (ncard > 0) {
        /* the crossed copies */
        BmapVertex *v = (BmapVertex *)realloc(s->v, (s->nv + nvx) * sizeof *v);
        BmapDraw *dd = v != NULL ? (BmapDraw *)realloc(s->d, (s->nd + ncard * (CARD_COPIES - 1)) * sizeof *dd) : NULL;

        if (v != NULL) {
            s->v = v;
        }
        if (dd != NULL) {
            s->d = dd;
            for (i = 0; i < ncard; i++) {
                const Card *c = &card[i];
                unsigned k, b;

                for (k = 1; k < CARD_COPIES; k++) {
                    BmapDraw *cp = &s->d[s->nd];
                    float ang = (float)k * 3.14159265f / (float)CARD_COPIES;
                    float ca = cosf(ang), sa = sinf(ang);
                    /* the card's across turned about the upright */
                    float ux = c->ux * ca - c->uz * sa, uz = c->ux * sa + c->uz * ca;

                    *cp = s->d[c->draw];
                    cp->first = s->nv;
                    cp->count = c->ntri * 3;
                    for (b = 0; b < c->ntri; b++) {
                        for (j = 0; j < 3; j++) {
                            BmapVertex q = s->v[c->tri[b] + j];
                            float ox = (q.x - c->foot[0]) * c->ux + (q.z - c->foot[2]) * c->uz;

                            q.x = c->foot[0] + ox * ux;
                            q.z = c->foot[2] + ox * uz;
                            s->v[s->nv++] = q;
                        }
                    }
                    s->nd++;
                }
            }
        }
    }
    free(card);
    free(pool);
    free(used);
    free(grid.head);
    free(grid.next);
    free(grid.moved);
    free(grid.mlist);
}

/* Route 1's seasonal plant (a placed model of Routes 1, 2, 3, 17 and 18 and the towns round them: spring's flower
 * spike, summer's flower, autumn's stalk, winter's dry tuft; the pictures r01_<season>_01, each looked at beside
 * its picture).  Rows of flat sheets that lean 24 degrees back from upright and show their south face only: made
 * for the field's camera, in the south.  A battle camera north of a row saw nothing of it.  Both faces are drawn;
 * the sheets stay where and as the map has them (not stood up, not crossed: their picture sways, bmap_stand_cards
 * leaves them).  For these plants only, by their pictures' names.  BMAP_PLANTS_ONE_SIDE=1 (research): as before. */
static const char *const k_season_plant_names[] = { "r01_sp_01", "r01_su_01", "r01_au_01", "r01_wi_01" };

void bmap_plants_both_sides(BmapScene *s)
{
    unsigned i;

    if (getenv("BMAP_PLANTS_ONE_SIDE") != NULL) {
        return;
    }
    for (i = 0; i < s->nd; i++) {
        BmapDraw *d = &s->d[i];

        if (d->billboard == 0 && d->cull != 0 && NAMED(s, d, k_season_plant_names)) {
            d->cull = 0;
        }
    }
}

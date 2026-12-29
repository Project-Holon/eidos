/*
 * engine/world/place/shallows.c -- the shallow water and the waves on the sand, laid on the sea and on the beach.
 *
 * The map holds the shallows as a moving picture on a solid level sheet a few units over the see-through sea, and the
 * waves as a see-through moving picture that slopes from the sheet's edge up over the sand, up to four units over it.  The
 * field looks down on them and never sees the gap; a battle's low camera looks in under them.  The sheet comes down to the
 * sea as one piece and the waves down onto the sand.  Who stands there stands on them (bmap_stand_y).
 *
 * The water of the caves (Wellspring Cave, Victory Road, Giant Chasm, Challenger's Cave) has no see-through sea: its bed
 * is a solid picture and its surface a moving picture with holes, two units over it.  That film stays where the map has
 * it, and who stands there stands on it too: on the bed, the film was drawn across the body.
 */

#include "decals.h"

/* What a triangle turns out to be. */
enum { OTHER, SHEET, WAVE, FILM, MAYBE_SHEET, MAYBE_WAVE };

typedef struct { long long key; float from, to; } Moved;        /* a corner, its height in the map, and what it goes down to */

/* What bmap_lay_shallows works on, by triangle. */
typedef struct {
    const Lay *l;
    unsigned char *is;                  /* the enum above */
    unsigned *par;                      /* the pieces: triangles of one draw joined by shared corners */
    float *sea;                         /* by piece: the sea under it */
    unsigned char *mark;                /* by piece */
    Moved *mv;                          /* the sheets' corners, sorted */
    unsigned nmv;
} Work;

#define CELL_ROOM 0.5f                  /* (what tri_at and in_tri_xz count as in the triangle past its edge is less) */

static long long col_key(const BmapVertex *v)           /* (a corner's place without its height) */
{
    return pos_key(v) & ~(0xFFFFFLL << 20);
}

static int moved_cmp(const void *a, const void *b)
{
    const Moved *x = (const Moved *)a, *y = (const Moved *)b;

    return x->key < y->key ? -1 : x->key > y->key;
}

/* The first of the n sorted records with that key; NULL: none. */
static const Moved *moved_find(const Moved *m, unsigned n, long long key)
{
    unsigned lo = 0, hi = n;

    while (lo < hi) {
        const unsigned mid = lo + (hi - lo) / 2u;

        if (m[mid].key < key) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < n && m[lo].key == key ? &m[lo] : NULL;
}

/* A draw of the ground's own mesh. */
static int ground_draw(const BmapScene *s, const BmapDraw *d)
{
    return !d->billboard && d->first % 3u == 0u && d->count >= 3u && d->first + d->count <= s->nv && s->v[d->first].obj == 0u;
}

/* The sheets: pieces of a solid moving picture, every triangle level (the foam round a cliff has sloped parts and stays),
 * at most DECAL_MAX_H over the sea.  0: there is none. */
static int find_sheets(Work *k)
{
    const Lay *l = k->l;
    const BmapScene *s = l->s;
    unsigned char *wat = (unsigned char *)malloc(l->ntri + 1u);
    TriCells g;
    unsigned t, u;
    int c;

    if (wat == NULL) {
        return 0;
    }
    for (t = 0; t < l->ntri; t++) {
        wat[t] = l->wsheet[t] && level_tri(&s->v[t * 3u]);
    }
    if (!bmap_cells_make(s, wat, l->ntri, CELL_ROOM, &g)) {
        bmap_cells_free(&g);
        free(wat);
        return 0;
    }
    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &s->v[t * 3u];
        const float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
        float best = -1e30f;
        unsigned r, cell;

        if (k->is[t] != MAYBE_SHEET) {
            continue;
        }
        r = tree_root(k->par, t);
        if (!level_tri(v)) {
            k->mark[r] = 1;
            continue;
        }
        if (!in_cells(&g, cx, cz)) {
            continue;
        }
        cell = cell_at(&g, cx, cz);
        for (u = g.start[cell]; u < g.start[cell + 1u]; u++) {
            const BmapVertex *w = &s->v[g.idx[u] * 3u];

            if (w[0].y < v[0].y - 0.05f && w[0].y >= v[0].y - DECAL_MAX_H && w[0].y > best && in_tri_xz(w, cx, cz)) {
                best = w[0].y;
            }
        }
        k->sea[r] = place_maxf(k->sea[r], best);
    }
    bmap_cells_free(&g);
    free(wat);
    for (t = 0; t < l->ntri; t++) {
        const unsigned r = k->is[t] == MAYBE_SHEET ? tree_root(k->par, t) : 0u;

        if (k->is[t] != MAYBE_SHEET || k->mark[r] || k->sea[r] < -1e29f) {
            continue;
        }
        k->is[t] = SHEET;
        l->textured[t] = 0;                     /* (decals.c has nothing left to do with it) */
        for (c = 0; c < 3; c++) {
            const BmapVertex *v = &s->v[t * 3u + (unsigned)c];

            k->mv[k->nmv].key = col_key(v);
            k->mv[k->nmv].from = v->y;
            k->mv[k->nmv++].to = k->sea[r] + SHALLOW_LIFT;
        }
    }
    qsort(k->mv, k->nmv, sizeof *k->mv, moved_cmp);
    return k->nmv > 0u;
}

/* The waves: pieces of a see-through moving picture that slope and share a corner with a sheet. */
static void find_waves(Work *k, SeaWater *w)
{
    const Lay *l = k->l;
    unsigned t;
    int c;

    memset(k->mark, 0, l->ntri);
    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &l->s->v[t * 3u];
        unsigned r;

        if (k->is[t] != MAYBE_WAVE) {
            continue;
        }
        r = tree_root(k->par, t);
        for (c = 0; c < 3; c++) {
            const Moved *m = moved_find(k->mv, k->nmv, col_key(&v[c]));

            if (m != NULL && fabsf(v[c].y - m->from) <= 0.05f) {
                k->mark[r] |= 1;
                k->sea[r] = place_maxf(k->sea[r], m->to);
            }
        }
        k->mark[r] |= level_tri(v) ? 0 : 2;
    }
    for (t = 0; t < l->ntri; t++) {
        const unsigned r = k->is[t] == MAYBE_WAVE ? tree_root(k->par, t) : 0u;

        if (k->is[t] == MAYBE_WAVE && k->mark[r] == 3) {
            k->is[t] = WAVE;
            w->shore[w->nshore].tri = t;
            w->shore[w->nshore].sea = k->sea[r];
            w->shore[w->nshore++].wave = 1;
        }
    }
}

/* The sheets come down to the sea, and the ground's corners at a sheet's corner straight down with it (a cliff's foot).
 * Where a sheet joins the waves its edge stays with them: it comes down in its first row of triangles there. */
static void lower_sheets(Work *k, SeaWater *w)
{
    BmapScene *s = k->l->s;
    long long *wave = (long long *)malloc((w->nshore * 3u + 1u) * sizeof *wave);     /* the waves' corners */
    unsigned i, t, n = 0;
    int c;

    if (wave == NULL) {
        return;
    }
    for (i = 0; i < w->nshore; i++) {
        for (c = 0; c < 3; c++) {
            wave[n++] = pos_key(&s->v[w->shore[i].tri * 3u + (unsigned)c]);
        }
    }
    bmap_sort_keys(wave, n);
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (!ground_draw(s, d)) {
            continue;
        }
        for (t = d->first / 3u; t < (d->first + d->count) / 3u; t++) {
            BmapVertex *v = &s->v[t * 3u];
            int up = 0;
            float sea = 0.0f;

            for (c = 0; c < 3 && k->is[t] != WAVE; c++) {
                const Moved *m = moved_find(k->mv, k->nmv, col_key(&v[c]));
                BmapVertex foot = v[c];

                if (m == NULL) {
                    continue;
                }
                foot.y = m->from;
                if (bmap_keys_have(wave, n, pos_key(&foot))) {
                    up += k->is[t] == SHEET;
                    sea = m->to;
                } else if (k->is[t] == SHEET) {
                    v[c].y = m->to;
                } else if (v[c].y <= m->from + 0.05f && v[c].y > m->to - SHALLOW_LIFT + 0.05f) {
                    v[c].y -= m->from - m->to;
                }
            }
            if (up > 0 && up < 3) {
                w->shore[w->nshore].tri = t;
                w->shore[w->nshore].sea = sea;
                w->shore[w->nshore++].wave = 0;
            }
        }
    }
    free(wave);
}

/* The height of the solid ground at (x, z): the highest of the triangles of `g` there. */
static float ground_at(const BmapScene *s, const TriCells *g, float x, float z)
{
    float best = -1e30f, a, b;
    unsigned u, cell;

    if (!in_cells(g, x, z)) {
        return best;
    }
    cell = cell_at(g, x, z);
    for (u = g->start[cell]; u < g->start[cell + 1u]; u++) {
        const BmapVertex *w = &s->v[g->idx[u] * 3u];

        if (tri_at(w, x, z, &a, &b)) {          /* (its edge too: the sand ends under the waves' own edge) */
            best = place_maxf(best, w[0].y + a * (w[1].y - w[0].y) + b * (w[2].y - w[0].y));
        }
    }
    return best;
}

/* Each corner of the waves comes down to DECAL_LIFT over the solid ground under it, and the sheets' corners at it with it. */
static void lower_waves(Work *k, const SeaWater *w)
{
    BmapScene *s = k->l->s;
    const unsigned ntri = k->l->ntri;
    Moved *mv = (Moved *)malloc((ntri * 3u + 1u) * sizeof *mv);
    unsigned char *und = (unsigned char *)calloc(ntri + 1u, 1);         /* the solid ground near the waves */
    Box all = { 1e30f, 1e30f, -1e30f, -1e30f };
    TriCells g;
    unsigned i, t, n = 0, m = 0;
    int c;

    for (i = 0; mv != NULL && und != NULL && i < w->nshore; i++) {
        const BmapVertex *v = &s->v[w->shore[i].tri * 3u];
        const Box b = tri_box(v);

        if (!w->shore[i].wave) {
            continue;
        }
        all.x0 = place_minf(all.x0, b.x0);
        all.x1 = place_maxf(all.x1, b.x1);
        all.z0 = place_minf(all.z0, b.z0);
        all.z1 = place_maxf(all.z1, b.z1);
        for (c = 0; c < 3; c++, n++) {
            mv[n].key = pos_key(&v[c]);
            mv[n].from = v[c].x;                /* (its place, until its new height is known) */
            mv[n].to = v[c].z;
        }
    }
    if (n == 0u) {
        free(mv);
        free(und);
        return;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        for (t = d->first / 3u; !d->translucent && ground_draw(s, d) && t < (d->first + d->count) / 3u; t++) {
            const BmapVertex *v = &s->v[t * 3u];
            const Box b = tri_box(v);

            und[t] = k->is[t] != SHEET && up_tri(v) && b.x0 <= all.x1 && b.x1 >= all.x0 && b.z0 <= all.z1 && b.z1 >= all.z0;
        }
    }
    if (!bmap_cells_make(s, und, ntri, CELL_ROOM, &g)) {
        n = 0;
    }
    qsort(mv, n, sizeof *mv, moved_cmp);
    for (i = 0; i < n; i++) {                   /* (one record a corner) */
        if (m == 0u || mv[i].key != mv[m - 1u].key) {
            mv[m] = mv[i];
            mv[m].to = ground_at(s, &g, mv[i].from, mv[i].to) + DECAL_LIFT;
            m++;
        }
    }
    for (t = 0; t < ntri; t++) {
        for (c = 0; c < 3 && (k->is[t] == SHEET || k->is[t] == WAVE); c++) {
            BmapVertex *v = &s->v[t * 3u + (unsigned)c];
            const Moved *o = moved_find(mv, m, pos_key(v));

            if (o != NULL && o->to < v->y && o->to - DECAL_LIFT >= v->y - DECAL_MAX_H) {
                v->y = o->to;
            }
        }
    }
    bmap_cells_free(&g);
    free(mv);
    free(und);
}

/* Is the triangle, a solid picture that moves, a part of a cave water's surface: level, with holes, over the middle of a
 * water tile where the map has no see-through water? */
static int cave_film(const Lay *l, unsigned t)
{
    const BmapScene *s = l->s;
    const BmapVertex *v = &s->v[t * 3u];
    const Box b = tri_box(v);
    float x, z;
    int film = 0;
    unsigned u;

    if (!l->cutc[t] || !level_tri(v)) {
        return 0;
    }
    for (z = floorf(b.z0 / 16.0f) * 16.0f + 8.0f; z <= b.z1; z += 16.0f) {
        for (x = floorf(b.x0 / 16.0f) * 16.0f + 8.0f; x <= b.x1; x += 16.0f) {
            if (!in_tri_xz(v, x, z) || bmap_tile(s, x, z) != BMAP_TILE_WATER) {
                continue;
            }
            for (u = 0; u < l->ntri; u++) {
                if (l->wsheet[u] && in_tri_xz(&s->v[u * 3u], x, z)) {
                    return 0;           /* (a leaf on a pond, the foam of the sea) */
                }
            }
            film = 1;
        }
    }
    return film;
}

/* What the rest of the battle's map has to know: the shallows, the waves and a cave water's film are a floor to stand on,
 * and the waves take a shadow as the ground does, not as a card with holes. */
static void tell_ground(const Work *k)
{
    BmapScene *s = k->l->s;
    float (*tri)[9] = (float (*)[9])malloc((k->l->ntri + 1u) * sizeof *tri);
    unsigned i, t, n = 0;
    int c;

    for (i = 0; i < s->nd; i++) {
        if (ground_draw(s, &s->d[i]) && k->is[s->d[i].first / 3u] == WAVE) {
            s->d[i].holes = 0;
        }
    }
    for (t = 0; tri != NULL && t < k->l->ntri; t++) {
        const int stood = k->is[t] == SHEET || k->is[t] == WAVE || k->is[t] == FILM;

        for (c = 0; c < 3 && stood; c++) {
            tri[n][c * 3] = s->v[t * 3u + (unsigned)c].x;
            tri[n][c * 3 + 1] = s->v[t * 3u + (unsigned)c].y;
            tri[n][c * 3 + 2] = s->v[t * 3u + (unsigned)c].z;
        }
        n += stood;
    }
    bmap_ground_shoal(s, tri, n);
}

void bmap_lay_shallows(const Lay *l, SeaWater *w)
{
    const size_t n = l->ntri + 1u;
    BmapScene *s = l->s;
    unsigned *tri = (unsigned *)malloc(n * sizeof *tri);          /* 0, 1, 2 ...: a draw's triangles are one run of it */
    unsigned i, t;
    int ok = 1, sheets, films = 0;
    Work k;

    memset(&k, 0, sizeof k);
    k.l = l;
    k.is = (unsigned char *)calloc(n, 1);
    k.par = (unsigned *)malloc(n * sizeof *k.par);
    k.sea = (float *)malloc(n * sizeof *k.sea);
    k.mark = (unsigned char *)calloc(n, 1);
    k.mv = (Moved *)malloc((s->nv + 1u) * sizeof *k.mv);
    w->ntri = l->ntri;
    w->kind = (unsigned char *)calloc(n, 1);
    w->shore = (ShoreTri *)malloc(n * sizeof *w->shore);
    if (tri != NULL && k.is != NULL && k.par != NULL && k.sea != NULL && k.mark != NULL && k.mv != NULL && w->kind != NULL && w->shore != NULL) {
        for (t = 0; t < l->ntri; t++) {
            tri[t] = k.par[t] = t;
            k.sea[t] = -1e30f;
        }
        for (i = 0; ok && i < s->nd; i++) {
            const BmapDraw *d = &s->d[i];

            if (ground_draw(s, d) && !still_pic(s, d) && (d->translucent || l->textured[d->first / 3u] == 2)) {
                ok = bmap_join_corners(s, &tri[d->first / 3u], d->count / 3u, k.par);
                memset(&k.is[d->first / 3u], d->translucent ? MAYBE_WAVE : MAYBE_SHEET, d->count / 3u);
            }
        }
        sheets = ok && find_sheets(&k);
        for (t = 0; ok && t < l->ntri; t++) {
            if (k.is[t] == MAYBE_SHEET && cave_film(l, t)) {
                k.is[t] = FILM;
                films = 1;
            }
        }
        if (sheets) {
            find_waves(&k, w);
            lower_sheets(&k, w);
            lower_waves(&k, w);
        }
        if (sheets || films) {
            tell_ground(&k);
        }
        for (t = 0; t < l->ntri; t++) {
            w->kind[t] = k.is[t] == WAVE ? WATER_WAVE : k.is[t] == SHEET ? WATER_SHALLOW : l->wsheet[t] ? WATER_SEA : WATER_NONE;
            w->nshallow += k.is[t] == SHEET;
        }
    }
    free(tri);
    free(k.is);
    free(k.par);
    free(k.sea);
    free(k.mark);
    free(k.mv);
}

/* (u, v) of triangle q's picture at the map's (x, z), in the triangle or past it. */
static void uv_at(const BmapVertex *q, float x, float z, float *u, float *v)
{
    const float ax = q[1].x - q[0].x, az = q[1].z - q[0].z, bx = q[2].x - q[0].x, bz = q[2].z - q[0].z;
    const float det = ax * bz - bx * az, px = x - q[0].x, pz = z - q[0].z;
    const float a = (px * bz - bx * pz) / det, b = (ax * pz - px * az) / det;

    *u = q[0].u + a * (q[1].u - q[0].u) + b * (q[2].u - q[0].u);
    *v = q[0].v + a * (q[1].v - q[0].v) + b * (q[2].v - q[0].v);
}

/* The shallows' outer edge is cut in scallops, and the sea's floor ends where the beach begins: a low camera that looks in
 * under the edge saw the sky through the see-through sea.  The floor's own picture, running on, lies right under them. */
#define FLOOR_UNDER 0.6f                /* our choice: under the sheet's lowest corner */
#define FLOOR_NEAR  16.0f               /* the floor beside a piece of the sheet: a tile away at most */

typedef struct { unsigned draw, bed, sheet; } FloorTri;         /* a triangle of the sheet, and the one of the floor beside it */

/* By triangle: bed, it is of the sea's floor; of, the first draw with its picture and its movement. */
static void sea_floor(const BmapScene *s, unsigned ntri, unsigned char *bed, unsigned *of)
{
    static const char *const k_floor[] = { "sea_mizu1" };
    unsigned i, j, t;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (!ground_draw(s, d) || d->translucent || d->first + d->count > ntri * 3u || !NAMED(s, d, k_floor)) {
            continue;
        }
        for (j = 0; j < i && !(s->d[j].tex == d->tex && s->d[j].uvanim == d->uvanim && !s->d[j].translucent); j++) {
        }
        for (t = d->first / 3u; t < (d->first + d->count) / 3u; t++) {
            if (level_tri(&s->v[t * 3u]) && up_tri(&s->v[t * 3u])) {
                bed[t] = 1;
                of[t] = j;
            }
        }
    }
}

static int floor_cmp(const void *a, const void *b)
{
    const FloorTri *x = (const FloorTri *)a, *y = (const FloorTri *)b;

    return x->draw != y->draw ? (x->draw < y->draw ? -1 : 1) : x->sheet < y->sheet ? -1 : x->sheet > y->sheet;
}

/* The triangle of the floor `g` nearest to triangle t of the sheet, FLOOR_NEAR away at most and lower.  0: none. */
static int floor_near(const BmapScene *s, const TriCells *g, unsigned t, unsigned *bed)
{
    const Box b = tri_box(&s->v[t * 3u]);
    const int x0 = (int)place_maxf(0.0f, (b.x0 - FLOOR_NEAR - g->x0) / DECAL_CELL), x1 = (int)floorf((b.x1 + FLOOR_NEAR - g->x0) / DECAL_CELL);
    const int z0 = (int)place_maxf(0.0f, (b.z0 - FLOOR_NEAR - g->z0) / DECAL_CELL), z1 = (int)floorf((b.z1 + FLOOR_NEAR - g->z0) / DECAL_CELL);
    float least = 1e30f;
    int x, z;
    unsigned u;

    for (z = z0; z <= z1 && z < g->gh; z++) {
        for (x = x0; x <= x1 && x < g->gw; x++) {
            const unsigned c = (unsigned)(z * g->gw + x);

            for (u = g->start[c]; u < g->start[c + 1u]; u++) {
                const unsigned q = g->idx[u];
                const Box o = tri_box(&s->v[q * 3u]);
                const float dx = place_maxf(0.0f, place_maxf(o.x0 - b.x1, b.x0 - o.x1));
                const float dz = place_maxf(0.0f, place_maxf(o.z0 - b.z1, b.z0 - o.z1));
                const float d = dx * dx + dz * dz;

                if ((d < least || (d == least && q < *bed)) && s->v[q * 3u].y < s->v[t * 3u].y - 1.0f) {
                    least = d;
                    *bed = q;
                }
            }
        }
    }
    return least <= FLOOR_NEAR * FLOOR_NEAR;
}

void bmap_floor_under_shallows(BmapScene *s, const SeaWater *w)
{
    unsigned t, j, c, n = 0, *of;
    unsigned char *bed;
    TriCells g;
    FloorTri *f;
    BmapVertex *v;

    if (w->nshallow == 0u) {
        return;
    }
    memset(&g, 0, sizeof g);
    bed = (unsigned char *)calloc(w->ntri + 1u, 1);
    of = (unsigned *)malloc((w->ntri + 1u) * sizeof *of);
    f = (FloorTri *)malloc(w->nshallow * sizeof *f);
    v = s->v;
    if (s->nv + w->nshallow * 3u > w->room) {
        v = (BmapVertex *)realloc(s->v, (s->nv + w->nshallow * 3u) * sizeof *v);
        s->v = v != NULL ? v : s->v;
    }
    if (bed != NULL && of != NULL && f != NULL && v != NULL) {
        sea_floor(s, w->ntri, bed, of);
        if (bmap_cells_make(s, bed, w->ntri, 0.0f, &g)) {
            for (t = 0; t < w->ntri; t++) {
                if (w->kind[t] == WATER_SHALLOW && floor_near(s, &g, t, &f[n].bed)) {
                    f[n].draw = of[f[n].bed];
                    f[n++].sheet = t;
                }
            }
        }
    }
    qsort(f, n, sizeof *f, floor_cmp);
    for (j = 0; j < n; ) {                      /* (one draw for each picture) */
        const unsigned draw = f[j].draw, from = s->nv;
        BmapDraw *o;

        for (; j < n && f[j].draw == draw; j++) {
            const BmapVertex *q = &s->v[f[j].sheet * 3u];

            for (c = 0; c < 3u; c++) {
                BmapVertex *p = &s->v[s->nv++];

                *p = s->v[f[j].bed * 3u];
                p->x = q[c].x;
                p->z = q[c].z;
                p->y = place_minf(q[0].y, place_minf(q[1].y, q[2].y)) - FLOOR_UNDER;
                uv_at(&s->v[f[j].bed * 3u], p->x, p->z, &p->u, &p->v);
            }
        }
        o = bmap_draw_more(s, s->d[draw], from);
        if (o != NULL) {
            o->cull = 0;
        }
    }
    bmap_cells_free(&g);
    free(bed);
    free(of);
    free(f);
}

/*
 * engine/world/place/decals.c -- the floor's flat pictures (an emblem, a flower) laid
 * on the surface under them.
 */

#include "decals.h"

/* The field's floor pictures: a gym's emblem, a button's icon, a flower,
 * a flat sheet the map lays a few units over the surface under it.  The
 * field's camera looks almost straight down and never sees the gap; a
 * battle camera low over the floor sees them float.  Each is laid on the
 * surface under it (a hair above, so it still draws over it).  A shadow at
 * the floor's own height is raised by that hair too (lift_shadows).
 *
 * A floor picture: a level triangle, textured and solid (a see-through
 * sheet, water over its bed, a shadow, keeps its height), none of its corners a
 * corner of a triangle that is not level (a platform's top is joined to its
 * sides and stays), with a level surface under its middle at most
 * DECAL_MAX_H below it (the highest such: an icon lies on its button's top,
 * not on the floor under the button). */

/* The wind: pale streaks that run over the ground and go out again, a sheet 3 units over it.  It moves, and is laid all the
 * same, on whatever is under it: seen from the side it ran through the air, before trees and Pokemon. */
static const char *const k_wind_names[] = { "ue_grass01" };

static int key_cmp(const void *a, const void *b)
{
    const long long *x = (const long long *)a, *y = (const long long *)b;

    return *x < *y ? -1 : *x > *y;
}

/* The corners' keys in increasing order.  They are plain numbers, so every sort gives the same array; this one
 * compares them in place, where qsort called key_cmp through a pointer for each comparison (in the 64-bit build a
 * checked call, a tenth of a grassy route's build). */
void bmap_sort_keys(long long *k, size_t n)
{
    long long *tmp = (long long *)malloc((n ? n : 1u) * sizeof *tmp), *src = k, *dst = tmp;
    size_t w, i;

    if (tmp == NULL) {
        qsort(k, n, sizeof *k, key_cmp);
        return;
    }
    for (i = 0; i < n; i += 16u) {
        const size_t e = i + 16u < n ? i + 16u : n;
        size_t j;

        for (j = i + 1u; j < e; j++) {
            const long long x = k[j];
            size_t m = j;

            while (m > i && k[m - 1u] > x) {
                k[m] = k[m - 1u];
                m--;
            }
            k[m] = x;
        }
    }
    for (w = 16u; w < n; w *= 2u) {
        long long *t;

        for (i = 0; i < n; i += 2u * w) {
            const size_t mid = i + w < n ? i + w : n, end = i + 2u * w < n ? i + 2u * w : n;
            size_t a = i, b = mid, o = i;

            while (a < mid && b < end) {
                dst[o++] = src[b] < src[a] ? src[b++] : src[a++];
            }
            while (a < mid) {
                dst[o++] = src[a++];
            }
            while (b < end) {
                dst[o++] = src[b++];
            }
        }
        t = src;
        src = dst;
        dst = t;
    }
    if (src != k) {
        memcpy(k, src, n * sizeof *k);
    }
    free(tmp);
}

/* Whether the sorted keys hold `key` (what bsearch with key_cmp answered, with the comparison in place). */
int bmap_keys_have(const long long *keys, unsigned nk, long long key)
{
    unsigned lo = 0, hi = nk;

    while (lo < hi) {
        const unsigned mid = lo + (hi - lo) / 2u;

        if (keys[mid] < key) {
            lo = mid + 1u;
        } else if (keys[mid] > key) {
            hi = mid;
        } else {
            return 1;
        }
    }
    return 0;
}

/* A number that sorts as (y, n) does. */
static long long height_key(float y, unsigned n)
{
    int bits;

    y += 0.0f;                          /* (-0 is 0) */
    memcpy(&bits, &y, sizeof bits);
    return (long long)(bits < 0 ? -(bits & 0x7FFFFFFF) : bits) * 0x100000000LL + n;
}

/* A number that sorts as (a, b) does. */
static long long pair_key(unsigned a, unsigned b)
{
    return (long long)a * 0x100000000LL + b;
}

/* par: the n triangles tri[] joined by shared corners.  0: no memory. */
int bmap_join_corners(const BmapScene *s, const unsigned *tri, unsigned n, unsigned *par)
{
    const unsigned nk = n * 3u;
    long long *key = (long long *)malloc((nk * 2u + 1u) * sizeof *key), *sorted = key != NULL ? key + nk : NULL;
    unsigned *first = (unsigned *)calloc(nk + 1u, sizeof *first);       /* by place in sorted[]: the first triangle there, plus 1 */
    unsigned i;

    if (key == NULL || first == NULL) {
        free(key);
        free(first);
        return 0;
    }
    for (i = 0; i < nk; i++) {
        key[i] = pos_key(&s->v[tri[i / 3u] * 3u + i % 3u]);
    }
    memcpy(sorted, key, nk * sizeof *key);
    bmap_sort_keys(sorted, nk);
    for (i = 0; i < nk; i++) {
        unsigned lo = 0, hi = nk;

        while (lo < hi) {
            const unsigned mid = lo + (hi - lo) / 2u;

            if (sorted[mid] < key[i]) {
                lo = mid + 1u;
            } else {
                hi = mid;
            }
        }
        if (first[lo] == 0u) {
            first[lo] = tri[i / 3u] + 1u;
        } else {
            par[tree_root(par, tri[i / 3u])] = tree_root(par, first[lo] - 1u);
        }
    }
    free(key);
    free(first);
    return 1;
}

/* (research) the name of the picture of triangle t's draw */
static const char *decal_name(const BmapScene *s, unsigned t)
{
    unsigned q;

    for (q = 0; q < s->nd; q++) {
        if (t * 3u >= s->d[q].first && t * 3u < s->d[q].first + s->d[q].count) {
            return s->d[q].tex >= 0 && (unsigned)s->d[q].tex < s->nt && s->t[s->d[q].tex].name[0] ? s->t[s->d[q].tex].name : "-";
        }
    }
    return "-";
}

/* Has triangle t a corner of a wall or a slope? */
static int on_upright(const Lay *l, unsigned t)
{
    int k, on = 0;

    for (k = 0; !on && k < 3; k++) {
        on = bmap_keys_have(l->keys, l->nk, pos_key(&l->s->v[t * 3u + (unsigned)k]));
    }
    return on;
}

/* Whether one candidate triangle may be laid, and on what: 1 with *best the height of the level surface under its
 * middle (the highest at most DECAL_MAX_H under it) and *water set when that surface is a water sheet; 0 when it
 * stays where the map has it. */
static int decal_target(const Lay *l, unsigned t, float *best_out, int *water)
{
    const BmapScene *s = l->s;
    const BmapVertex *v = &s->v[t * 3u];
    float cx, cz, y, best = -1e30f;
    unsigned c, j;
    int on_water = 0;

    if (v[0].obj & 0x80000000u) {
        /* research: a completed body's own flat pieces (its shadow) keep the height they were made at */
        return 0;
    }
    cx = (v[0].x + v[1].x + v[2].x) / 3.0f;
    cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
    /* the grass's stacked layers stay: their height is their volume.  That is for the tiles where wild Pokemon
     * appear on land; on a water tile (the game's own terrain of the tile) there is no grass, and what the map
     * holds a little over the water (floating leaves, lily pads) is laid on the water like any other picture on
     * its surface: it hung in the air over a pond with wild Pokemon, and lay on the water of a pond without */
    if (l->textured[t] != 3 && bmap_tile_encounter(s, cx, cz) && (bmap_tile(s, cx, cz) != BMAP_TILE_WATER || getenv("BMAP_NO_WATER_LAY") != NULL)) {
        return 0;
    }
    if (on_upright(l, t)) {
        return 0;                       /* (a corner of a wall or a slope: part of the ground's own shape) */
    }
    y = v[0].y;
    c = cell_at(&l->at, cx, cz);
    for (j = l->at.start[c]; j < l->at.start[c + 1]; j++) {
        const BmapVertex *u = &s->v[l->at.idx[j] * 3u];

        if (l->at.idx[j] != t && u[0].y < y - 0.05f && u[0].y >= y - DECAL_MAX_H && u[0].y > best && in_tri_xz(u, cx, cz)) {
            best = u[0].y;
            on_water = l->wsheet[l->at.idx[j]];
        }
    }
    if (best < -1e29f) {
        return 0;
    }
    if (l->textured[t] == 2 && (!on_water || getenv("BMAP_NO_WATER_LAY") != NULL)) {
        return 0;                       /* (a moving picture: only onto a water sheet) */
    }
    *best_out = best;
    *water = on_water;
    return 1;
}

/* Does the picture have a see-through texel? */
static int cut_out(const BmapTexture *tx)
{
    int q;

    for (q = 0; q < tx->w * tx->h; q++) {
        if (tx->rgba[q * 4 + 3] == 0) {
            return 1;
        }
    }
    return 0;
}

/* By draw: which triangles are candidates, which are water, which wear a cut-out picture. */
static void look_at_draws(Lay *l, const unsigned char *grass, unsigned ngrass)
{
    const BmapScene *s = l->s;
    unsigned i;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        const unsigned t = d->first / 3, n = d->count / 3;
        const int pic = d->tex >= 0 && (unsigned)d->tex < s->nt, gr = grass != NULL && i < ngrass && grass[i];
        const int still = still_pic(s, d);
        int own, kind = 0;

        if (d->billboard || d->first % 3 != 0 || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        own = s->v[d->first].obj == 0u;         /* (the ground's own mesh) */
        if (pic && cut_out(&s->t[d->tex])) {
            memset(&l->cutc[t], 1, n);
        }
        if (d->translucent && !still && own) {
            memset(&l->wsheet[t], 1, n);        /* (the map's water as it draws it: a see-through, moving sheet) */
        }
        if (d->tex >= 0 && !d->translucent && !gr) {
            kind = still ? 1 : NAMED(s, d, k_wind_names) ? 3 : own ? 2 : 0;     /* (2: what floats on a pond) */
        }
        if (kind != 0) {
            memset(&l->textured[t], kind, n);
        } else if (l->log && pic) {
            fprintf(stderr, "bmap: name no-decal %s billboard %d see-through %d moving %d (uvanim %u) grass %d\n", s->t[d->tex].name,
                    d->billboard, d->translucent, !still, (unsigned)d->uvanim, gr);
        }
    }
}

/* By triangle: which lie level; the corners of the others.  A completed body is neither:
 * nothing is laid on it, and it has thousands of faces. */
static void look_at_triangles(Lay *l)
{
    unsigned t;
    int k;

    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &l->s->v[t * 3];

        if (v->obj & 0x80000000u) {
            continue;
        }
        l->level[t] = (unsigned char)level_tri(v);
        for (k = 0; k < 3 && !l->level[t]; k++) {
            l->keys[l->nk++] = pos_key(&v[k]);
        }
    }
    bmap_sort_keys(l->keys, l->nk);
}

/* The triangles t with want[t] by the cells they cover, each with `room` more on every side.  0: there is none, or no
 * memory. */
int bmap_cells_make(const BmapScene *s, const unsigned char *want, unsigned ntri, float room, TriCells *g)
{
    unsigned *fill, t, c, cells;
    int pass, cx, cz;

    memset(g, 0, sizeof *g);
    g->x0 = g->z0 = 1e9f;
    g->x1 = g->z1 = -1e9f;
    for (t = 0; t < ntri; t++) {
        if (want[t]) {
            const Box b = tri_box(&s->v[t * 3u]);

            g->x0 = place_minf(g->x0, b.x0 - room);
            g->x1 = place_maxf(g->x1, b.x1 + room);
            g->z0 = place_minf(g->z0, b.z0 - room);
            g->z1 = place_maxf(g->z1, b.z1 + room);
        }
    }
    if (g->x1 < g->x0) {
        return 0;
    }
    g->gw = (int)((g->x1 - g->x0) / DECAL_CELL) + 1;
    g->gh = (int)((g->z1 - g->z0) / DECAL_CELL) + 1;
    cells = (unsigned)g->gw * (unsigned)g->gh;
    g->start = (unsigned *)calloc((size_t)cells + 1, sizeof *g->start);
    fill = (unsigned *)calloc((size_t)cells + 1, sizeof *fill);
    for (pass = 0; g->start != NULL && fill != NULL && pass < 2; pass++) {      /* (counted, then listed) */
        for (t = 0; t < ntri; t++) {
            Box b;
            int cx0, cx1, cz0, cz1;

            if (!want[t]) {
                continue;
            }
            b = tri_box(&s->v[t * 3u]);
            cx0 = (int)((b.x0 - room - g->x0) / DECAL_CELL);
            cx1 = (int)((b.x1 + room - g->x0) / DECAL_CELL);
            cz0 = (int)((b.z0 - room - g->z0) / DECAL_CELL);
            cz1 = (int)((b.z1 + room - g->z0) / DECAL_CELL);
            for (cz = cz0; cz <= cz1; cz++) {
                for (cx = cx0; cx <= cx1; cx++) {
                    c = (unsigned)(cz * g->gw + cx);
                    if (pass == 0) {
                        g->start[c + 1]++;
                    } else {
                        g->idx[g->start[c] + fill[c]++] = t;
                    }
                }
            }
        }
        if (pass == 0) {
            for (c = 0; c < cells; c++) {
                g->start[c + 1] += g->start[c];
            }
            g->idx = (unsigned *)malloc((g->start[cells] > 0 ? g->start[cells] : 1) * sizeof *g->idx);
            if (g->idx == NULL) {
                break;
            }
        }
    }
    free(fill);
    return g->idx != NULL;
}

void bmap_cells_free(TriCells *g)
{
    free(g->start);
    free(g->idx);
}

static void lay_at(BmapScene *s, unsigned t, float y)
{
    int k;

    for (k = 0; k < 3; k++) {
        s->v[t * 3u + (unsigned)k].y = y + DECAL_LIFT;
    }
}

/* One sheet, its n triangles m[].  A cut-out picture (flowers, blades, the shore's foam, a shadow) is laid triangle by
 * triangle, each on the ground under it, as it lies over ground of several heights; a gap between two of them does not
 * show.  A solid picture is laid as one piece or not at all: it is ground or a floor, and laid a triangle at a time the
 * triangles of one piece ended at different heights and the far ground showed through the slit between them (Route 5's
 * path by the gate).  A placed model's sheet joined to its upright faces is a part of a body, whatever its picture: it
 * stays whole (an office chair's seat, whose two middle triangles were laid on the floor under it). */
static void lay_sheet(const Lay *l, const unsigned *m, unsigned n)
{
    BmapScene *s = l->s;
    const int cut = l->cutc[m[0]];
    float lo = 1e30f, hi = -1e30f, best;
    unsigned i, nok = 0;
    int water = 0;

    if (cut && s->v[m[0] * 3u].obj != 0u) {
        for (i = 0; i < n; i++) {
            if (on_upright(l, m[i])) {
                if (l->log) {
                    fprintf(stderr, "bmap: name body-kept %s tris %u\n", decal_name(s, m[0]), n);
                }
                return;
            }
        }
    }
    for (i = 0; i < n; i++) {
        int w = 0;

        if (!decal_target(l, m[i], &best, &w)) {
            continue;
        }
        nok++;
        lo = place_minf(lo, best);
        hi = place_maxf(hi, best);
        water |= w;
        if (cut) {
            if (l->log && w) {
                fprintf(stderr, "bmap: name on-water %s class %d tris 1 from %.1f onto %.1f\n", decal_name(s, m[i]),
                        l->textured[m[i]], (double)s->v[m[i] * 3u].y, (double)best);
            }
            lay_at(s, m[i], best);
        }
    }
    if (cut) {
        return;
    }
    if (nok == n && hi - lo <= 0.05f) {
        if (l->log && water) {
            fprintf(stderr, "bmap: name on-water %s class %d tris %u from %.1f onto %.1f\n", decal_name(s, m[0]),
                    l->textured[m[0]], n, (double)s->v[m[0] * 3u].y, (double)lo);
        }
        for (i = 0; i < n; i++) {
            lay_at(s, m[i], lo);
        }
    } else if (nok > 0u && l->log) {    /* (a sheet the old rule tore) */
        const BmapVertex *v = &s->v[m[0] * 3u];

        fprintf(stderr, "bmap: name sheet-kept %s tris %u of them %u had a surface under them (%.1f..%.1f), at %.0f %.1f %.0f\n",
                decal_name(s, m[0]), n, nok, (double)lo, (double)hi, (double)v->x, (double)v->y, (double)v->z);
    }
}

/* Lays the candidates, sheet by sheet (the triangles of one flat piece of the mesh, joined by shared corners: a path's edge
 * strip, a rug), the sheet with the lowest triangle first: a picture laid on another picture finds it laid already. */
static void lay_candidates(const Lay *l)
{
    unsigned i, j, n = 0;
    long long *order;                   /* the candidates by height, the lowest first (one height: the scene's own order) */
    long long *mem;                     /* by sheet, then in that order */
    unsigned *tri;                      /* the triangles of order[], then of mem[] */
    unsigned *par, *first;              /* by triangle: its sheet; by sheet: where it begins in mem, plus 1 */

    for (i = 0; i < l->ntri; i++) {
        n += l->level[i] && l->textured[i];
    }
    order = (long long *)malloc((n * 2u + 1u) * sizeof *order);
    tri = (unsigned *)malloc((n * 2u + 1u) * sizeof *tri);
    par = (unsigned *)malloc((l->ntri + 1u) * sizeof *par);
    first = (unsigned *)calloc(l->ntri + 1u, sizeof *first);
    if (order != NULL && tri != NULL && par != NULL && first != NULL) {
        mem = order + n;
        for (i = j = 0; i < l->ntri; i++) {
            par[i] = i;
            if (l->level[i] && l->textured[i]) {
                order[j++] = height_key(l->s->v[i * 3u].y, i);
            }
        }
        bmap_sort_keys(order, n);
        for (i = 0; i < n; i++) {
            tri[i] = (unsigned)(order[i] & 0xFFFFFFFFLL);
        }
        if (bmap_join_corners(l->s, tri, n, par)) {
            for (i = 0; i < n; i++) {
                mem[i] = pair_key(tree_root(par, tri[i]), i);
            }
            bmap_sort_keys(mem, n);
            for (i = n; i-- > 0; ) {
                first[mem[i] >> 32] = i + 1u;
                tri[n + i] = tri[mem[i] & 0xFFFFFFFFLL];
            }
            for (i = 0; i < n; i++) {
                const unsigned sheet = tree_root(par, tri[i]), m0 = first[sheet];

                if (m0 != 0) {          /* (not laid yet) */
                    first[sheet] = 0;
                    for (j = m0; j < n && (unsigned)(mem[j] >> 32) == sheet; j++) {
                    }
                    lay_sheet(l, &tri[n + m0 - 1u], j - (m0 - 1u));
                }
            }
        }
    }
    free(order);
    free(tri);
    free(par);
    free(first);
}

/* A placed model's floor at the ground's own height (Route 5's gate: the tunnel's floor runs out over the lawn, both at
 * height 0).  The field shows the model's floor there, whole; here the two took the same depth and the lawn came through
 * the floor in stripes.  Each level face of a placed model that looks up, with the map's own solid ground under its middle
 * at its height, is laid over that ground as a picture on the ground is (DECAL_LIFT): its solid faces, and its see-through
 * ones (the gate's shadow, a ring round its floor at the lawn's height: it came through in streaks). */
static void lift_floors(const Lay *l)
{
    BmapScene *s = l->s;
    unsigned char *solid = (unsigned char *)calloc(l->ntri > 0 ? l->ntri : 1, 1);       /* 1: solid, 2: see-through */
    unsigned n = 0, i, t, c, j;

    if (solid == NULL) {
        return;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard == 0 && d->count >= 3u && d->first % 3 == 0 && d->first + d->count <= s->nv) {
            memset(&solid[d->first / 3], !d->translucent && d->alpha >= 31u ? 1 : 2, d->count / 3);
        }
    }
    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &s->v[t * 3];
        const float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
        int on = 0;

        if (!l->level[t] || !solid[t] || (v[0].obj & 0x3FFFFFFFu) == 0u || (v[0].obj & 0x80000000u) || !up_tri(v)) {
            continue;
        }
        c = cell_at(&l->at, cx, cz);
        for (j = l->at.start[c]; !on && j < l->at.start[c + 1]; j++) {
            const BmapVertex *u = &s->v[l->at.idx[j] * 3u];

            on = l->at.idx[j] != t && solid[l->at.idx[j]] == 1 && u[0].obj == 0u && fabsf(u[0].y - v[0].y) <= 0.05f && up_tri(u)
                 && in_tri_xz(u, cx, cz);
        }
        if (on) {
            BmapVertex *w = &s->v[t * 3];

            w[0].y += DECAL_LIFT;
            w[1].y += DECAL_LIFT;
            w[2].y += DECAL_LIFT;
            n++;
        }
    }
    if (n > 0u && getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: %u floor triangles of placed models at the ground's own height laid over it\n", n);
    }
    free(solid);
}

/* The shadows painted on the map's floor (a see-through, still sheet), those that go with a completed body too: most of
 * them lie a hair over the floor, and some at the floor's own height (the low cabinet's in the player's room).  The
 * field's camera is far and steep; a battle's comes in low, and there the two took the same depth: the shadow flickered
 * in stripes from frame to frame.  Each face of one that looks up and lies less than SHADOW_NEAR over the map's solid
 * ground goes to DECAL_LIFT over that ground, as a floor picture does. */
#define SHADOW_NEAR 0.1f

static void lift_shadows(const Lay *l)
{
    BmapScene *s = l->s;
    unsigned char *kind = (unsigned char *)calloc(l->ntri > 0 ? l->ntri : 1, 1);        /* 1: solid, 2: a still see-through sheet */
    unsigned n = 0, i, t, j;
    int k;

    if (kind == NULL) {
        return;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard == 0 && d->count >= 3u && d->first % 3 == 0 && d->first + d->count <= s->nv) {
            memset(&kind[d->first / 3], !d->translucent && d->alpha >= 31u ? 1 : d->translucent && still_pic(s, d) ? 2 : 0,
                   d->count / 3);
        }
    }
    for (t = 0; t < l->ntri; t++) {
        BmapVertex *v = &s->v[t * 3];
        const float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
        const float lo = place_minf(v[0].y, place_minf(v[1].y, v[2].y)), hi = place_maxf(v[0].y, place_maxf(v[1].y, v[2].y));
        float best = -1e30f;
        unsigned c;

        if (kind[t] != 2 || hi - lo > SHADOW_NEAR || !up_tri(v) || cx < l->at.x0 || cx >= l->at.x1 || cz < l->at.z0 || cz >= l->at.z1) {
            continue;
        }
        c = cell_at(&l->at, cx, cz);
        for (j = l->at.start[c]; j < l->at.start[c + 1]; j++) {
            const BmapVertex *u = &s->v[l->at.idx[j] * 3u];

            if (kind[l->at.idx[j]] == 1 && u[0].obj == 0u && fabsf(u[0].y - lo) <= SHADOW_NEAR && u[0].y > best && up_tri(u)
                && in_tri_xz(u, cx, cz)) {
                best = u[0].y;
            }
        }
        if (best > -1e29f) {
            for (k = 0; k < 3; k++) {
                v[k].y = best + DECAL_LIFT;
            }
            n++;
        }
    }
    if (n > 0u && getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: %u shadow triangles at the floor's own height laid over it\n", n);
    }
    free(kind);
}

/* (BMAP_NAME_LOG) what still lies a little over a water tile's surface (0.5 to 6 units over the game's height of the
 * tile), by its picture's name. */
static void log_over_water(const Lay *l)
{
    const BmapScene *s = l->s;
    unsigned t, q;

    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &s->v[t * 3];
        const float mx = (v[0].x + v[1].x + v[2].x) / 3.0f, mz = (v[0].z + v[1].z + v[2].z) / 3.0f;
        float ty;

        if (!l->level[t] || bmap_tile(s, mx, mz) != BMAP_TILE_WATER || !bmap_tile_height(s, mx, mz, &ty) || v[0].y < ty + 0.5f
            || v[0].y > ty + DECAL_MAX_H) {
            continue;
        }
        for (q = 0; q < s->nd && !(t * 3u >= s->d[q].first && t * 3u < s->d[q].first + s->d[q].count); q++) {
        }
        if (q < s->nd) {
            fprintf(stderr, "bmap: name over-water %s %.1f over, see-through %d object %d candidate %d\n", decal_name(s, t),
                    (double)(v[0].y - ty), s->d[q].translucent, (v[0].obj & 0x3FFFFFFFu) != 0u, l->textured[t]);
        }
    }
}

/* One draw more at the scene's end, like `like`, of the vertices from `first` on.  NULL: no memory (those vertices go). */
BmapDraw *bmap_draw_more(BmapScene *s, BmapDraw like, unsigned first)
{
    BmapDraw *d = (BmapDraw *)realloc(s->d, (s->nd + 1u) * sizeof *d);
    unsigned char *prep = d != NULL && s->prep != NULL ? (unsigned char *)calloc(s->nd + 1u + s->nv / 3u + 2u, 1) : NULL;

    s->d = d != NULL ? d : s->d;
    if (d == NULL || (s->prep != NULL && prep == NULL)) {
        s->nv = first;
        return NULL;
    }
    if (prep != NULL) {                         /* (the grass marks: by draw, then by triangle) */
        memcpy(prep, s->prep, s->prep_nd0);
        memcpy(prep + s->prep_nd0 + 1u, s->prep + s->prep_nd0, s->prep_ntri);
        free(s->prep);
        s->prep = prep;
        s->prep_nd0++;
        s->prep_ntri = s->nv / 3u + 1u;
    }
    like.first = first;
    like.count = s->nv - first;
    like.grass = 0;
    d[s->nd] = like;
    return &d[s->nd++];
}

void bmap_lay_decals(BmapScene *s, const unsigned char *grass, unsigned ngrass)
{
    Lay l;
    SeaWater w;
    size_t n;

    memset(&w, 0, sizeof w);
    memset(&l, 0, sizeof l);
    l.s = s;
    l.ntri = s->nv / 3;
    l.log = getenv("BMAP_NAME_LOG") != NULL;
    n = l.ntri > 0 ? l.ntri : 1;
    l.keys = (long long *)malloc((s->nv > 0 ? s->nv : 1) * sizeof *l.keys);
    l.level = (unsigned char *)calloc(n, 1);
    l.textured = (unsigned char *)calloc(n, 1);
    l.wsheet = (unsigned char *)calloc(n, 1);
    l.cutc = (unsigned char *)calloc(n, 1);
    if (l.keys != NULL && l.level != NULL && l.textured != NULL && l.wsheet != NULL && l.cutc != NULL) {
        look_at_draws(&l, grass, ngrass);
        bmap_lay_shallows(&l, &w);
        look_at_triangles(&l);
        if (bmap_cells_make(s, l.level, l.ntri, 0.0f, &l.at)) {
            lay_candidates(&l);
            lift_floors(&l);
            lift_shadows(&l);
            if (l.log) {
                log_over_water(&l);
            }
        }
    }
    free(l.keys);
    free(l.level);
    free(l.textured);
    free(l.wsheet);
    free(l.cutc);
    bmap_cells_free(&l.at);
    if (w.kind != NULL) {
        bmap_rock_foam(s, &w);
        bmap_floor_under_shallows(s, &w);
    }
    free(w.kind);
    free(w.shore);
}

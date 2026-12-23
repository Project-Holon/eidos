/*
 * engine/world/place/decals.c -- the floor's flat pictures (an emblem, a flower) laid
 * on the surface under them.
 */

#include "place.h"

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
#define DECAL_MAX_H 6.0f            /* map units                            */
#define DECAL_CELL  32.0f

/* (a triangle whose corners turn so that its front looks up: the ground's own winding) */
static int up_tri(const BmapVertex *v)
{
    return (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z) > 0.0f;
}

static int key_cmp(const void *a, const void *b)
{
    const long long *x = (const long long *)a, *y = (const long long *)b;

    return *x < *y ? -1 : *x > *y;
}

/* The corners' keys in increasing order.  They are plain numbers, so every sort gives the same array; this one
 * compares them in place, where qsort called key_cmp through a pointer for each comparison (in the 64-bit build a
 * checked call, a tenth of a grassy route's build). */
static void sort_keys(long long *k, size_t n)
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
static int keys_has(const long long *keys, unsigned nk, long long key)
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

static long long pos_key(const BmapVertex *v)
{
    long long qx = (long long)lroundf(v->x * 4.0f) & 0xFFFFF, qy = (long long)lroundf(v->y * 4.0f) & 0xFFFFF;
    long long qz = (long long)lroundf(v->z * 4.0f) & 0xFFFFF;

    return (qx << 40) | (qy << 20) | qz;
}

/* The candidates, sorted: by height, the lowest first (one height: the scene's own order, not the sort's); by sheet. */
typedef struct { float y; unsigned tri; } ByHeight;
typedef struct { unsigned sheet, at; unsigned tri; } BySheet;

static int height_cmp(const void *a, const void *b)
{
    const ByHeight *x = (const ByHeight *)a, *y = (const ByHeight *)b;

    return x->y != y->y ? (x->y < y->y ? -1 : 1) : x->tri < y->tri ? -1 : x->tri > y->tri;
}

static int sheet_cmp(const void *a, const void *b)
{
    const BySheet *x = (const BySheet *)a, *y = (const BySheet *)b;

    return x->sheet != y->sheet ? (x->sheet < y->sheet ? -1 : 1) : x->at < y->at ? -1 : x->at > y->at;
}

typedef struct { long long key; unsigned tri; } CornerOf;

static int corner_cmp(const void *a, const void *b)
{
    const CornerOf *x = (const CornerOf *)a, *y = (const CornerOf *)b;

    return x->key < y->key ? -1 : x->key > y->key;
}

/* What bmap_lay_decals knows of the scene's triangles. */
typedef struct {
    BmapScene *s;
    unsigned ntri;
    unsigned char *level;               /* by triangle: it lies level */
    unsigned char *textured;            /* 1: a picture that may be laid; 2: a moving one, only onto a water sheet */
    unsigned char *wsheet;              /* it is of a water sheet */
    unsigned char *cutc;                /* it wears a cut-out picture */
    long long *keys;                    /* the corners of walls and slopes, sorted */
    unsigned nk;
    float x0, z0, x1, z1;               /* the ground the level triangles cover, in cells of DECAL_CELL */
    int gw, gh;
    unsigned *start, *idx;              /* the level triangles of cell c: idx[start[c]..start[c + 1]) */
    int log;                            /* BMAP_NAME_LOG */
} Lay;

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

static unsigned cell_at(const Lay *l, float x, float z)
{
    return (unsigned)((int)((z - l->z0) / DECAL_CELL) * l->gw + (int)((x - l->x0) / DECAL_CELL));
}

/* Has triangle t a corner of a wall or a slope? */
static int on_upright(const Lay *l, unsigned t)
{
    int k, on = 0;

    for (k = 0; !on && k < 3; k++) {
        on = keys_has(l->keys, l->nk, pos_key(&l->s->v[t * 3u + (unsigned)k]));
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
    if (bmap_tile_encounter(s, cx, cz) && (bmap_tile(s, cx, cz) != BMAP_TILE_WATER || getenv("BMAP_NO_WATER_LAY") != NULL)) {
        return 0;
    }
    if (on_upright(l, t)) {
        return 0;                       /* (a corner of a wall or a slope: part of the ground's own shape) */
    }
    y = v[0].y;
    c = cell_at(l, cx, cz);
    for (j = l->start[c]; j < l->start[c + 1]; j++) {
        const BmapVertex *u = &s->v[l->idx[j] * 3u];

        if (l->idx[j] != t && u[0].y < y - 0.05f && u[0].y >= y - DECAL_MAX_H && u[0].y > best && in_tri_xz(u, cx, cz)) {
            best = u[0].y;
            on_water = l->wsheet[l->idx[j]];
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
            kind = still ? 1 : own ? 2 : 0;     /* (2: what floats on a pond) */
        }
        if (kind != 0) {
            memset(&l->textured[t], kind, n);
        } else if (l->log && pic) {
            fprintf(stderr, "bmap: name no-decal %s billboard %d see-through %d moving %d (uvanim %u) grass %d\n", s->t[d->tex].name,
                    d->billboard, d->translucent, !still, (unsigned)d->uvanim, gr);
        }
    }
}

/* By triangle: which lie level, and the ground those cover; the corners of the others.  A completed body is neither:
 * nothing is laid on it, and it has thousands of faces. */
static void look_at_triangles(Lay *l)
{
    unsigned t;
    int k;

    l->x0 = l->z0 = 1e9f;
    l->x1 = l->z1 = -1e9f;
    for (t = 0; t < l->ntri; t++) {
        const BmapVertex *v = &l->s->v[t * 3];

        if (v->obj & 0x80000000u) {
            continue;
        }
        l->level[t] = (unsigned char)level_tri(v);
        for (k = 0; k < 3; k++) {
            if (l->level[t]) {
                l->x0 = place_minf(l->x0, v[k].x);
                l->x1 = place_maxf(l->x1, v[k].x);
                l->z0 = place_minf(l->z0, v[k].z);
                l->z1 = place_maxf(l->z1, v[k].z);
            } else {
                l->keys[l->nk++] = pos_key(&v[k]);
            }
        }
    }
    sort_keys(l->keys, l->nk);
}

/* The level triangles by the cells they cover.  0: no memory. */
static int bin_level(Lay *l)
{
    unsigned *fill, t, c, cells;
    int pass, cx, cz;

    l->gw = (int)((l->x1 - l->x0) / DECAL_CELL) + 1;
    l->gh = (int)((l->z1 - l->z0) / DECAL_CELL) + 1;
    cells = (unsigned)l->gw * (unsigned)l->gh;
    l->start = (unsigned *)calloc((size_t)cells + 1, sizeof *l->start);
    fill = (unsigned *)calloc((size_t)cells + 1, sizeof *fill);
    for (pass = 0; l->start != NULL && fill != NULL && pass < 2; pass++) {      /* (counted, then listed) */
        for (t = 0; t < l->ntri; t++) {
            const BmapVertex *v = &l->s->v[t * 3];
            int cx0, cx1, cz0, cz1;

            if (!l->level[t]) {
                continue;
            }
            cx0 = (int)((place_minf(v[0].x, place_minf(v[1].x, v[2].x)) - l->x0) / DECAL_CELL);
            cx1 = (int)((place_maxf(v[0].x, place_maxf(v[1].x, v[2].x)) - l->x0) / DECAL_CELL);
            cz0 = (int)((place_minf(v[0].z, place_minf(v[1].z, v[2].z)) - l->z0) / DECAL_CELL);
            cz1 = (int)((place_maxf(v[0].z, place_maxf(v[1].z, v[2].z)) - l->z0) / DECAL_CELL);
            for (cz = cz0; cz <= cz1; cz++) {
                for (cx = cx0; cx <= cx1; cx++) {
                    c = (unsigned)(cz * l->gw + cx);
                    if (pass == 0) {
                        l->start[c + 1]++;
                    } else {
                        l->idx[l->start[c] + fill[c]++] = t;
                    }
                }
            }
        }
        if (pass == 0) {
            for (c = 0; c < cells; c++) {
                l->start[c + 1] += l->start[c];
            }
            l->idx = (unsigned *)malloc((l->start[cells] > 0 ? l->start[cells] : 1) * sizeof *l->idx);
            if (l->idx == NULL) {
                break;
            }
        }
    }
    free(fill);
    return l->idx != NULL;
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
static void lay_sheet(const Lay *l, const BySheet *m, unsigned n)
{
    BmapScene *s = l->s;
    const int cut = l->cutc[m[0].tri];
    float lo = 1e30f, hi = -1e30f, best;
    unsigned i, nok = 0;
    int water = 0;

    if (cut && s->v[m[0].tri * 3u].obj != 0u) {
        for (i = 0; i < n; i++) {
            if (on_upright(l, m[i].tri)) {
                if (l->log) {
                    fprintf(stderr, "bmap: name body-kept %s tris %u\n", decal_name(s, m[0].tri), n);
                }
                return;
            }
        }
    }
    for (i = 0; i < n; i++) {
        int w = 0;

        if (!decal_target(l, m[i].tri, &best, &w)) {
            continue;
        }
        nok++;
        lo = place_minf(lo, best);
        hi = place_maxf(hi, best);
        water |= w;
        if (cut) {
            if (l->log && w) {
                fprintf(stderr, "bmap: name on-water %s class %d tris 1 from %.1f onto %.1f\n", decal_name(s, m[i].tri),
                        l->textured[m[i].tri], (double)s->v[m[i].tri * 3u].y, (double)best);
            }
            lay_at(s, m[i].tri, best);
        }
    }
    if (cut) {
        return;
    }
    if (nok == n && hi - lo <= 0.05f) {
        if (l->log && water) {
            fprintf(stderr, "bmap: name on-water %s class %d tris %u from %.1f onto %.1f\n", decal_name(s, m[0].tri),
                    l->textured[m[0].tri], n, (double)s->v[m[0].tri * 3u].y, (double)lo);
        }
        for (i = 0; i < n; i++) {
            lay_at(s, m[i].tri, lo);
        }
    } else if (nok > 0u && l->log) {    /* (a sheet the old rule tore) */
        const BmapVertex *v = &s->v[m[0].tri * 3u];

        fprintf(stderr, "bmap: name sheet-kept %s tris %u of them %u had a surface under them (%.1f..%.1f), at %.0f %.1f %.0f\n",
                decal_name(s, m[0].tri), n, nok, (double)lo, (double)hi, (double)v->x, (double)v->y, (double)v->z);
    }
}

/* par: the candidates joined by shared corners into sheets (the triangles of one flat piece of the mesh: a path's edge
 * strip, a rug). */
static void join_sheets(const Lay *l, const ByHeight *order, unsigned n, CornerOf *co, unsigned *par)
{
    unsigned i, nco = 0;
    int k;

    for (i = 0; i < l->ntri; i++) {
        par[i] = i;
    }
    for (i = 0; i < n; i++) {
        for (k = 0; k < 3; k++) {
            co[nco].key = pos_key(&l->s->v[order[i].tri * 3u + (unsigned)k]);
            co[nco++].tri = order[i].tri;
        }
    }
    qsort(co, nco, sizeof *co, corner_cmp);
    for (i = 1; i < nco; i++) {
        if (co[i].key == co[i - 1u].key) {
            par[tree_root(par, co[i].tri)] = tree_root(par, co[i - 1u].tri);
        }
    }
}

/* Lays the candidates, sheet by sheet, the sheet with the lowest triangle first: a picture laid on another picture
 * finds it laid already. */
static void lay_candidates(const Lay *l)
{
    ByHeight *order = (ByHeight *)malloc((l->ntri + 1u) * sizeof *order);
    BySheet *mem = (BySheet *)malloc((l->ntri + 1u) * sizeof *mem);
    CornerOf *co = (CornerOf *)malloc((l->ntri * 3u + 1u) * sizeof *co);
    unsigned *par = (unsigned *)malloc((l->ntri + 1u) * sizeof *par);
    unsigned *first = (unsigned *)malloc((l->ntri + 1u) * sizeof *first);      /* by sheet: where it begins in mem, plus 1 */
    unsigned i, j, n = 0;

    if (order != NULL && mem != NULL && co != NULL && par != NULL && first != NULL) {
        for (i = 0; i < l->ntri; i++) {
            first[i] = 0;
            if (l->level[i] && l->textured[i]) {
                order[n].y = l->s->v[i * 3u].y;
                order[n++].tri = i;
            }
        }
        qsort(order, n, sizeof *order, height_cmp);
        join_sheets(l, order, n, co, par);
        for (i = 0; i < n; i++) {
            mem[i].sheet = tree_root(par, order[i].tri);
            mem[i].at = i;
            mem[i].tri = order[i].tri;
        }
        qsort(mem, n, sizeof *mem, sheet_cmp);
        for (i = n; i-- > 0; ) {
            first[mem[i].sheet] = i + 1u;
        }
        for (i = 0; i < n; i++) {
            const unsigned sheet = tree_root(par, order[i].tri), m0 = first[sheet];

            if (m0 != 0) {              /* (not laid yet) */
                first[sheet] = 0;
                for (j = m0; j < n && mem[j].sheet == sheet; j++) {
                }
                lay_sheet(l, &mem[m0 - 1u], j - (m0 - 1u));
            }
        }
    }
    free(order);
    free(mem);
    free(co);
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
        c = cell_at(l, cx, cz);
        for (j = l->start[c]; !on && j < l->start[c + 1]; j++) {
            const BmapVertex *u = &s->v[l->idx[j] * 3u];

            on = l->idx[j] != t && solid[l->idx[j]] == 1 && u[0].obj == 0u && fabsf(u[0].y - v[0].y) <= 0.05f && up_tri(u)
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

        if (kind[t] != 2 || hi - lo > SHADOW_NEAR || !up_tri(v) || cx < l->x0 || cx >= l->x1 || cz < l->z0 || cz >= l->z1) {
            continue;
        }
        c = cell_at(l, cx, cz);
        for (j = l->start[c]; j < l->start[c + 1]; j++) {
            const BmapVertex *u = &s->v[l->idx[j] * 3u];

            if (kind[l->idx[j]] == 1 && u[0].obj == 0u && fabsf(u[0].y - lo) <= SHADOW_NEAR && u[0].y > best && up_tri(u)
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

void bmap_lay_decals(BmapScene *s, const unsigned char *grass, unsigned ngrass)
{
    Lay l;
    size_t n;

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
        look_at_triangles(&l);
        if (l.x1 >= l.x0 && bin_level(&l)) {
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
    free(l.start);
    free(l.idx);
}

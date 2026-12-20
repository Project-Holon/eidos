/*
 * engine/world/place/decals.c -- the floor's flat pictures (an emblem, a flower) laid
 * on the surface under them.
 */

#include "place.h"

/* The field's floor pictures: a gym's emblem, a button's icon, a flower,
 * a flat sheet the map lays a few units over the surface under it.  The
 * field's camera looks almost straight down and never sees the gap; a
 * battle camera low over the floor sees them float.  Each is laid on the
 * surface under it (a hair above, so it still draws over it).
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

static const BmapVertex *g_sort_v;

static int tri_y_cmp(const void *a, const void *b)
{
    const unsigned ta = *(const unsigned *)a, tb = *(const unsigned *)b;
    float ya = g_sort_v[ta * 3].y, yb = g_sort_v[tb * 3].y;

    if (ya != yb) {
        return ya < yb ? -1 : 1;
    }
    return ta < tb ? -1 : ta > tb;      /* (one height: the scene's own order, not the sort's) */
}

static const unsigned *g_sort_root;

static int tri_root_cmp(const void *a, const void *b)
{
    const unsigned ra = g_sort_root[*(const unsigned *)a], rb = g_sort_root[*(const unsigned *)b];

    return ra < rb ? -1 : ra > rb;
}

static int corner_cmp(const void *a, const void *b)
{
    const long long x = *(const long long *)a, y = *(const long long *)b;     /* (the key is the record's first field) */

    return x < y ? -1 : x > y;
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

/* Whether one candidate triangle may be laid, and on what: 1 with *best the height of the level surface under its
 * middle (the highest at most DECAL_MAX_H under it) and *water set when that surface is a water sheet; 0 when it
 * stays where the map has it. */
static int decal_target(const BmapScene *s, unsigned t, const unsigned char *textured, const unsigned char *wsheet,
                        const long long *keys, unsigned nk, const unsigned *start, const unsigned *idx, float x0, float z0, int gw,
                        float *best_out, int *water)
{
    const BmapVertex *v = &s->v[t * 3u];
    float cx, cz, y, best = -1e30f;
    unsigned c, j;
    int k, on_water = 0;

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
    for (k = 0; k < 3; k++) {
        const long long key = pos_key(&v[k]);

        if (keys_has(keys, nk, key)) {
            return 0;                   /* (a corner of a wall or a slope: part of the ground's own shape) */
        }
    }
    y = v[0].y;
    c = (unsigned)((int)((cz - z0) / DECAL_CELL) * gw + (int)((cx - x0) / DECAL_CELL));
    for (j = start[c]; j < start[c + 1]; j++) {
        const BmapVertex *u = &s->v[idx[j] * 3u];

        if (idx[j] != t && u[0].y < y - 0.05f && u[0].y >= y - DECAL_MAX_H && u[0].y > best && in_tri_xz(u, cx, cz)) {
            best = u[0].y;
            on_water = wsheet[idx[j]];
        }
    }
    if (best < -1e29f) {
        return 0;
    }
    if (textured[t] == 2 && (!on_water || getenv("BMAP_NO_WATER_LAY") != NULL)) {
        return 0;                       /* (a moving picture: only onto a water sheet) */
    }
    *best_out = best;
    *water = on_water;
    return 1;
}

void bmap_lay_decals(BmapScene *s, const unsigned char *grass, unsigned ngrass)
{
    unsigned ntri = s->nv / 3, t, nk = 0, i, nlaid = 0, norder = 0, *order = NULL;
    long long *keys = (long long *)malloc((s->nv > 0 ? s->nv : 1) * sizeof *keys);
    unsigned char *level = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);
    unsigned char *textured = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);
    unsigned char *wsheet = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);    /* a triangle of a water sheet */
    unsigned char *cutc = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);      /* a triangle of a cut-out picture */
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    int gw, gh;
    unsigned *start = NULL, *idx = NULL, *fill = NULL;

    if (keys == NULL || level == NULL || textured == NULL || wsheet == NULL || cutc == NULL) {
        goto out;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard == 0 && d->tex >= 0 && (unsigned)d->tex < s->nt && d->count >= 3u && d->first % 3 == 0
            && d->first + d->count <= s->nv) {
            /* (a cut-out picture: one with a see-through texel) */
            const BmapTexture *tx = &s->t[d->tex];
            int cut = 0, q;

            for (q = 0; !cut && q < tx->w * tx->h; q++) {
                cut = tx->rgba[q * 4 + 3] == 0;
            }
            for (t = d->first / 3; cut && t < (d->first + d->count) / 3; t++) {
                cutc[t] = 1;
            }
        }

        if (d->billboard == 0 && d->translucent && !still_pic(s, d) && d->count >= 3u && d->first % 3 == 0
            && d->first + d->count <= s->nv && s->v[d->first].obj == 0u) {
            /* (the map's water as it draws it: a see-through, moving sheet of the ground's own mesh) */
            for (t = d->first / 3; t < (d->first + d->count) / 3; t++) {
                wsheet[t] = 1;
            }
        }

        if (d->billboard == 0 && d->tex >= 0 && !d->translucent && still_pic(s, d) && d->first % 3 == 0 && d->first + d->count <= s->nv
            && !(grass != NULL && i < ngrass && grass[i])) {
            for (t = d->first / 3; t < (d->first + d->count) / 3; t++) {
                textured[t] = 1;
            }
        } else if (d->billboard == 0 && d->tex >= 0 && !d->translucent && d->count >= 3u && d->first % 3 == 0
                   && d->first + d->count <= s->nv && !(grass != NULL && i < ngrass && grass[i]) && s->v[d->first].obj == 0u) {
            /* (a moving picture of the ground's own mesh, what floats on a pond: laid only on a water sheet, below) */
            for (t = d->first / 3; t < (d->first + d->count) / 3; t++) {
                textured[t] = 2;
            }
        } else if (getenv("BMAP_NAME_LOG") != NULL && d->tex >= 0 && (unsigned)d->tex < s->nt && d->count >= 3u) {    /* research */
            fprintf(stderr, "bmap: name no-decal %s billboard %d see-through %d moving %d (uvanim %u) grass %d\n", s->t[d->tex].name,
                    d->billboard, d->translucent, !still_pic(s, d), (unsigned)d->uvanim, grass != NULL && i < ngrass && grass[i]);
        }
    }
    for (t = 0; t < ntri; t++) {
        const BmapVertex *v = &s->v[t * 3];
        int k;

        if (v->obj & 0x80000000u) {    /* (a completed body: nothing is laid on it, and it has thousands of faces) */
            level[t] = 0;
            continue;
        }
        level[t] = (unsigned char)level_tri(v);
        if (!level[t]) {
            for (k = 0; k < 3; k++) {
                keys[nk++] = pos_key(&v[k]);    /* a corner of a wall or a slope */
            }
        } else {
            for (k = 0; k < 3; k++) {
                x0 = place_minf(x0, v[k].x);
                x1 = place_maxf(x1, v[k].x);
                z0 = place_minf(z0, v[k].z);
                z1 = place_maxf(z1, v[k].z);
            }
        }
    }
    if (x1 < x0) {
        goto out;
    }
    sort_keys(keys, nk);
    /* the level triangles binned by the cells they cover */
    gw = (int)((x1 - x0) / DECAL_CELL) + 1;
    gh = (int)((z1 - z0) / DECAL_CELL) + 1;
    start = (unsigned *)calloc((size_t)gw * gh + 1, sizeof *start);
    fill = (unsigned *)calloc((size_t)gw * gh + 1, sizeof *fill);
    if (start == NULL || fill == NULL) {
        goto out;
    }
    {
        int pass;

        for (pass = 0; pass < 2; pass++) {
            for (t = 0; t < ntri; t++) {
                const BmapVertex *v = &s->v[t * 3];
                int cx0, cx1, cz0, cz1, cx, cz;

                if (!level[t]) {
                    continue;
                }
                cx0 = (int)((place_minf(v[0].x, place_minf(v[1].x, v[2].x)) - x0) / DECAL_CELL);
                cx1 = (int)((place_maxf(v[0].x, place_maxf(v[1].x, v[2].x)) - x0) / DECAL_CELL);
                cz0 = (int)((place_minf(v[0].z, place_minf(v[1].z, v[2].z)) - z0) / DECAL_CELL);
                cz1 = (int)((place_maxf(v[0].z, place_maxf(v[1].z, v[2].z)) - z0) / DECAL_CELL);
                for (cz = cz0; cz <= cz1; cz++) {
                    for (cx = cx0; cx <= cx1; cx++) {
                        unsigned c = (unsigned)(cz * gw + cx);

                        if (pass == 0) {
                            start[c + 1]++;
                        } else {
                            idx[start[c] + fill[c]++] = t;
                        }
                    }
                }
            }
            if (pass == 0) {
                unsigned c;

                for (c = 0; c < (unsigned)(gw * gh); c++) {
                    start[c + 1] += start[c];
                }
                idx = (unsigned *)malloc((start[gw * gh] > 0 ? start[gw * gh] : 1) * sizeof *idx);
                if (idx == NULL) {
                    goto out;
                }
            }
        }
    }
    /* (the candidates, the lowest first) */
    order = (unsigned *)malloc((ntri > 0 ? ntri : 1) * sizeof *order);
    if (order == NULL) {
        goto out;
    }
    for (t = 0; t < ntri; t++) {
        if (level[t] && textured[t]) {
            order[norder++] = t;
        }
    }
    g_sort_v = s->v;
    qsort(order, norder, sizeof *order, tri_y_cmp);
    {
        /* The sheets: candidates joined by shared corners (the triangles of one flat piece of the mesh: a path's edge
         * strip, a rug).  A sheet of a solid picture is laid as one piece or not at all: it is ground or a floor,
         * and laid a triangle at a time, each on what lay under its own middle, the triangles of one piece ended at
         * different heights and the far ground showed through the slit between them (Route 5's path by the gate).
         * A sheet of a cut-out picture is laid triangle by triangle (below). */
        typedef struct { long long key; unsigned tri; } CornerOf;
        CornerOf *co = (CornerOf *)malloc((norder * 3u + 1u) * sizeof *co);
        unsigned *par = (unsigned *)malloc((ntri > 0 ? ntri : 1) * sizeof *par);
        unsigned *mem = (unsigned *)malloc((norder + 1u) * sizeof *mem);
        unsigned *mstart = (unsigned *)malloc((ntri > 0 ? ntri : 1) * sizeof *mstart);
        unsigned char *done = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);
        unsigned q, nco = 0;

        if (co != NULL && par != NULL && mem != NULL && mstart != NULL && done != NULL) {
            for (t = 0; t < ntri; t++) {
                par[t] = t;
                mstart[t] = 0xFFFFFFFFu;
            }
            for (i = 0; i < norder; i++) {
                int k;

                for (k = 0; k < 3; k++) {
                    co[nco].key = pos_key(&s->v[order[i] * 3u + (unsigned)k]);
                    co[nco++].tri = order[i];
                }
            }
            qsort(co, nco, sizeof *co, corner_cmp);
            for (q = 1; q < nco; q++) {
                if (co[q].key == co[q - 1u].key) {
                    par[tree_root(par, co[q].tri)] = tree_root(par, co[q - 1u].tri);
                }
            }
            for (i = 0; i < norder; i++) {
                (void)tree_root(par, order[i]);     /* (every path flat: par[t] is the sheet from here on) */
                mem[i] = order[i];
            }
            for (i = 0; i < norder; i++) {
                par[order[i]] = tree_root(par, order[i]);
            }
            g_sort_root = par;
            qsort(mem, norder, sizeof *mem, tri_root_cmp);
            for (i = 0; i < norder; i++) {
                if (mstart[par[mem[i]]] == 0xFFFFFFFFu) {
                    mstart[par[mem[i]]] = i;
                }
            }
            /* lowest first: a picture laid on another picture finds it laid already */
            for (i = 0; i < norder; i++) {
                const unsigned r = par[order[i]];
                unsigned m0, m1, nok = 0;
                float lo = 1e30f, hi = -1e30f;
                int water = 0;

                if (done[r]) {
                    continue;
                }
                done[r] = 1;
                m0 = mstart[r];
                for (m1 = m0; m1 < norder && par[mem[m1]] == r; m1++) {
                    float best;
                    int w = 0;

                    if (decal_target(s, mem[m1], textured, wsheet, keys, nk, start, idx, x0, z0, gw, &best, &w)) {
                        nok++;
                        lo = place_minf(lo, best);
                        hi = place_maxf(hi, best);
                        water |= w;
                    }
                }
                if (cutc[mem[m0]]) {
                    /* a cut-out picture (flowers, blades, the shore's foam, a shadow): each triangle on the ground
                     * under it, as it lies over ground of several heights; a gap between two of them does not show */
                    for (q = m0; q < m1; q++) {
                        float best;
                        int w = 0, k;

                        if (!decal_target(s, mem[q], textured, wsheet, keys, nk, start, idx, x0, z0, gw, &best, &w)) {
                            continue;
                        }
                        if (getenv("BMAP_NAME_LOG") != NULL && w) {     /* research */
                            fprintf(stderr, "bmap: name on-water %s class %d tris 1 from %.1f onto %.1f\n", decal_name(s, mem[q]),
                                    textured[mem[q]], (double)s->v[mem[q] * 3u].y, (double)best);
                        }
                        for (k = 0; k < 3; k++) {
                            s->v[mem[q] * 3u + (unsigned)k].y = best + DECAL_LIFT;
                        }
                        nlaid++;
                    }
                } else if (nok == m1 - m0 && hi - lo <= 0.05f) {
                    if (getenv("BMAP_NAME_LOG") != NULL && water) {     /* research */
                        fprintf(stderr, "bmap: name on-water %s class %d tris %u from %.1f onto %.1f\n", decal_name(s, mem[m0]),
                                textured[mem[m0]], m1 - m0, (double)s->v[mem[m0] * 3u].y, (double)lo);
                    }
                    for (q = m0; q < m1; q++) {
                        int k;

                        for (k = 0; k < 3; k++) {
                            s->v[mem[q] * 3u + (unsigned)k].y = lo + DECAL_LIFT;
                        }
                        nlaid++;
                    }
                } else if (nok > 0u && getenv("BMAP_NAME_LOG") != NULL) {   /* research: a sheet the old rule tore */
                    fprintf(stderr, "bmap: name sheet-kept %s tris %u of them %u had a surface under them (%.1f..%.1f), at %.0f %.1f %.0f\n",
                            decal_name(s, mem[m0]), m1 - m0, nok, (double)lo, (double)hi, (double)s->v[mem[m0] * 3u].x,
                            (double)s->v[mem[m0] * 3u].y, (double)s->v[mem[m0] * 3u].z);
                }
            }
        }
        free(co);
        free(par);
        free(mem);
        free(mstart);
        free(done);
    }
    if (start != NULL && idx != NULL) {
        /* A placed model's floor at the ground's own height (Route 5's gate: the tunnel's floor runs out over the
         * lawn, both at height 0).  The field shows the model's floor there, whole; here the two took the same
         * depth and the lawn came through the floor in stripes.  Each level face of a placed model that looks up,
         * with the map's own solid ground under its middle at its height, is laid over that ground as a picture on
         * the ground is (DECAL_LIFT): its solid faces, and its see-through ones (the gate's shadow, a ring round its
         * floor at the lawn's height: it came through in streaks). */
        unsigned char *solid = (unsigned char *)calloc(ntri > 0 ? ntri : 1, 1);
        unsigned nfloor = 0;

        for (i = 0; solid != NULL && i < s->nd; i++) {
            const BmapDraw *d = &s->d[i];

            if (d->billboard == 0 && d->count >= 3u && d->first % 3 == 0 && d->first + d->count <= s->nv) {
                for (t = d->first / 3; t < (d->first + d->count) / 3; t++) {
                    solid[t] = !d->translucent && d->alpha >= 31u ? 1 : 2;     /* (2: see-through) */
                }
            }
        }
        for (t = 0; solid != NULL && t < ntri; t++) {
            BmapVertex *v = &s->v[t * 3];
            const float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
            unsigned c, j;
            int k, on = 0;

            if (!level[t] || !solid[t] || (v[0].obj & 0x3FFFFFFFu) == 0u || (v[0].obj & 0x80000000u) || !up_tri(v)) {
                continue;
            }
            c = (unsigned)((int)((cz - z0) / DECAL_CELL) * gw + (int)((cx - x0) / DECAL_CELL));
            for (j = start[c]; !on && j < start[c + 1]; j++) {
                const BmapVertex *u = &s->v[idx[j] * 3u];

                on = idx[j] != t && solid[idx[j]] == 1 && u[0].obj == 0u && fabsf(u[0].y - v[0].y) <= 0.05f && up_tri(u)
                     && in_tri_xz(u, cx, cz);
            }
            if (on) {
                for (k = 0; k < 3; k++) {
                    v[k].y += DECAL_LIFT;
                }
                nfloor++;
            }
        }
        if (nfloor > 0u && getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: %u floor triangles of placed models at the ground's own height laid over it\n", nfloor);
        }
        free(solid);
    }
    (void)nlaid;
    if (getenv("BMAP_NAME_LOG") != NULL) {
        /* research: what still lies a little over a water tile's surface (0.5 to 6 units over the game's height
         * of the tile), by its picture's name */
        for (t = 0; t < ntri; t++) {
            const BmapVertex *v = &s->v[t * 3];
            const float mx = (v[0].x + v[1].x + v[2].x) / 3.0f, mz = (v[0].z + v[1].z + v[2].z) / 3.0f;
            float ty;
            unsigned q;

            if (!level[t] || (v[0].obj & 0x80000000u) || bmap_tile(s, mx, mz) != BMAP_TILE_WATER || !bmap_tile_height(s, mx, mz, &ty)
                || v[0].y < ty + 0.5f || v[0].y > ty + DECAL_MAX_H) {
                continue;
            }
            for (q = 0; q < s->nd; q++) {
                if (t * 3u >= s->d[q].first && t * 3u < s->d[q].first + s->d[q].count) {
                    fprintf(stderr, "bmap: name over-water %s %.1f over, see-through %d object %d candidate %d\n",
                            s->d[q].tex >= 0 && (unsigned)s->d[q].tex < s->nt && s->t[s->d[q].tex].name[0] ? s->t[s->d[q].tex].name : "-",
                            (double)(v[0].y - ty), s->d[q].translucent, (v[0].obj & 0x3FFFFFFFu) != 0u, textured[t]);
                    break;
                }
            }
        }
    }
out:
    free(keys);
    free(level);
    free(textured);
    free(wsheet);
    free(cutc);
    free(start);
    free(fill);
    free(idx);
    free(order);
}

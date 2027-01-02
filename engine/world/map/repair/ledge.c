/*
 * engine/world/map/repair/ledge.c -- a side for a low ledge of the map's own
 * ground.
 */

#include "../map.h"

/*
 * A ledge with no side gets one.
 *
 * The maps lay their level ground in layers a little apart: a town's paving 2 units under its grass, a path
 * under the ground beside it.  Where the higher ground ends over the lower one the map has a face between the
 * two only where the field's camera would see it.  A battle's low camera looks in under the higher ground's
 * edge from the other side: in Lacunosa Town through the 2 units between the paving and the grass behind a
 * bench, to the sea and a cliff 80 units lower.  Of the 107 places a battle was looked at in, 26 have such an
 * edge within 400 units of the battle, 0.6 to 4 units high.
 *
 * So: an edge of the map's own solid level ground gets a face from the edge straight down to the lower ground
 * where, LEDGE_OUT out from the edge,
 *   - the map's solid level ground lies LEDGE_MIN to LEDGE_MAX units lower, and none lies higher than that
 *     (the same ground going on, a layer on it, ground over it);
 *   - no face that is not level stands at the edge between the two heights: a solid one of the map or of a
 *     model (a wall, a slope down from the edge), or a cut-out one of the map's own mesh (a rock wall's
 *     picture has a ragged see-through foot).
 * The face shows the higher ground's own picture folded down over the edge, in the edge's own colours, and
 * looks out over the lower ground.  An edge is tried a stretch at a time (LEDGE_STEP), so a ledge that is
 * open on a part of its length is closed on that part.
 * A sheet the map lays over the ground is no higher ground and gets no side: ground lies under its middle (a
 * drain's grate 4 units over Lacunosa's paving: with sides it was a stone box).  It is a floor picture, and
 * the battle sets it down onto the ground (place/decals.c).  One that a solid face goes down from is no picture
 * but the top step of a stair, and gets its side: in Undella Town the stairs' top step lies 2 units over the
 * ledge's ground, and the lit gate behind them showed through under it.
 * BMAP_NO_LEDGE_SIDE=1: the map as it is.
 */
#define LEDGE_MIN 0.5f
#define LEDGE_MAX 4.0f
#define LEDGE_OUT 0.5f
#define LEDGE_STEP 2.0f
#define LEDGE_CELL 32.0f
#define LEDGE_WALL 0.6f             /* a wall counts this far from the edge */
#define LEDGE_SHEET 6.0f            /* a sheet over the ground: ground this far under its middle (DECAL_MAX_H) */

typedef struct { int ax, az, bx, bz, y; unsigned edge; } LedgeKey;
typedef struct { BmapVertex t[3]; TriTag tag; } LedgeFace;

static int ledge_key_cmp(const void *pa, const void *pb)
{
    return memcmp(pa, pb, offsetof(LedgeKey, edge));
}

/* The level edge p-q as a key: its two ends in one order, and its height. */
static LedgeKey ledge_key(const BmapVertex *p, const BmapVertex *q, unsigned edge)
{
    const int px = (int)lroundf(p->x * 4.0f), pz = (int)lroundf(p->z * 4.0f);
    const int qx = (int)lroundf(q->x * 4.0f), qz = (int)lroundf(q->z * 4.0f);
    const int first = px < qx || (px == qx && pz <= qz);
    LedgeKey e;

    memset(&e, 0, sizeof e);
    e.ax = first ? px : qx; e.az = first ? pz : qz;
    e.bx = first ? qx : px; e.bz = first ? qz : pz;
    e.y = (int)lroundf(p->y * 4.0f);
    e.edge = edge;
    return e;
}

/* The sheets (over[i]) that are a stair's top step: a solid face (kind 2) goes down from one of their edges, or from
 * one of a sheet's they share an edge with.  They are no sheets any more.  -1: no memory. */
static int ledge_steps(const Ctx *c, const u8 *kind, u8 *over, size_t ntag)
{
    LedgeKey *keys;
    size_t i, n = 0, m = 0;
    int k, more = 1;

    for (i = 0; i < ntag; i++) {
        n += over[i] != 0u;
    }
    if (n == 0u) {
        return 0;
    }
    keys = (LedgeKey *)malloc(n * 3u * sizeof *keys);
    if (keys == NULL) {
        return -1;
    }
    for (i = 0; i < ntag; i++) {
        for (k = 0; over[i] != 0u && k < 3; k++) {
            keys[m++] = ledge_key(&c->v[i * 3u + (size_t)k], &c->v[i * 3u + (size_t)((k + 1) % 3)], (unsigned)i);
        }
    }
    qsort(keys, m, sizeof *keys, ledge_key_cmp);
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];

        for (k = 0; kind[i] == 2u && k < 3; k++) {
            const BmapVertex *p = &v[k], *q = &v[(k + 1) % 3], *r = &v[(k + 2) % 3];

            if (fabsf(p->y - q->y) < 0.01f && r->y < p->y - LEDGE_MIN) {
                const LedgeKey want = ledge_key(p, q, 0u);
                LedgeKey *hit = (LedgeKey *)bsearch(&want, keys, m, sizeof *keys, ledge_key_cmp);

                if (hit != NULL) {
                    while (hit > keys && ledge_key_cmp(hit - 1, &want) == 0) {
                        hit--;
                    }
                    for (; hit < keys + m && ledge_key_cmp(hit, &want) == 0; hit++) {
                        over[hit->edge] = 0u;
                    }
                }
            }
        }
    }
    while (more) {
        more = 0;
        for (i = 1; i < m; i++) {
            u8 *a = &over[keys[i - 1u].edge], *b = &over[keys[i].edge];

            if (*a != *b && ledge_key_cmp(&keys[i - 1u], &keys[i]) == 0) {
                *a = *b = 0u;
                more = 1;
            }
        }
    }
    free(keys);
    return 0;
}

/* A corner of a ledge's side: the place (x, y, z), with the ground triangle g's picture at (ux, uz) and its colour
 * at (x, z). */
static void ledge_corner(BmapVertex *o, const BmapVertex *g, float gd, float x, float y, float z, float ux, float uz)
{
    const float w1 = ((ux - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (uz - g[0].z)) / gd;
    const float w2 = ((g[1].x - g[0].x) * (uz - g[0].z) - (ux - g[0].x) * (g[1].z - g[0].z)) / gd;
    const float k1 = ((x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (z - g[0].z)) / gd;
    const float k2 = ((g[1].x - g[0].x) * (z - g[0].z) - (x - g[0].x) * (g[1].z - g[0].z)) / gd;
    const float c1 = fminf(fmaxf(k1, 0.0f), 1.0f), c2 = fminf(fmaxf(k2, 0.0f), 1.0f - c1);

    memset(o, 0, sizeof *o);
    o->x = x;
    o->y = y;
    o->z = z;
    o->u = g[0].u + w1 * (g[1].u - g[0].u) + w2 * (g[2].u - g[0].u);
    o->v = g[0].v + w1 * (g[1].v - g[0].v) + w2 * (g[2].v - g[0].v);
    o->r = (u8)((float)g[0].r + c1 * (float)(g[1].r - g[0].r) + c2 * (float)(g[2].r - g[0].r) + 0.5f);
    o->g = (u8)((float)g[0].g + c1 * (float)(g[1].g - g[0].g) + c2 * (float)(g[2].g - g[0].g) + 0.5f);
    o->b = (u8)((float)g[0].b + c1 * (float)(g[1].b - g[0].b) + c2 * (float)(g[2].b - g[0].b) + 0.5f);
    o->a = g[0].a;
}

int bmap_side_open_ledges(Ctx *c)
{
    const size_t ntag = c->ntag;
    u8 *kind = NULL;                /* a triangle: 1 the map's solid level ground, 2 another solid face */
    u8 *over = NULL;                /* a ground triangle: a sheet laid over the ground */
    u8 *shared = NULL;              /* an edge (triangle * 3 + corner) that another ground triangle at its height has too */
    LedgeKey *keys = NULL;
    unsigned *start = NULL, *gend = NULL, *idx = NULL;
    LedgeFace *faces = NULL;
    size_t nkeys = 0, nfaces = 0, cap = 0, i, nground = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    double length = 0.0;
    const clock_t t_start = clock();
    int rc = 0, gw, gh, k, pass;

    if (getenv("BMAP_NO_LEDGE_SIDE") != NULL || ntag == 0u) {
        return 0;
    }
    kind = (u8 *)calloc(ntag, 1);
    over = (u8 *)calloc(ntag, 1);
    shared = (u8 *)calloc(ntag, 3);
    if (kind == NULL || over == NULL || shared == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const TexEnt *e = tri_tex(c, i);

        if (t->bb != 0 || t->translucent) {
            continue;
        }
        if (e != NULL && (e->cutout || e->partial)) {
            /* a cut-out picture: no ground; a wall where the map's own mesh stands it up (a rock wall's picture
             * with a ragged foot is one) */
            if (v[0].obj == 0u && (fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f)) {
                kind[i] = 2u;
            }
            continue;
        }
        if (e != NULL && coast_level(c, i) && !water_picture(c, i)) {
            kind[i] = 1u;
            nground++;
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
            }
        } else if (fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f) {
            kind[i] = 2u;
        }
    }
    if (nground == 0u) {
        goto done;
    }
    /* the edges two ground triangles at one height share: no ledge */
    keys = (LedgeKey *)malloc(nground * 3u * sizeof *keys);
    if (keys == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];

        for (k = 0; kind[i] == 1u && k < 3; k++) {
            keys[nkeys++] = ledge_key(&v[k], &v[(k + 1) % 3], (unsigned)(i * 3u + (size_t)k));
        }
    }
    qsort(keys, nkeys, sizeof *keys, ledge_key_cmp);
    for (i = 1; i < nkeys; i++) {
        if (ledge_key_cmp(&keys[i - 1u], &keys[i]) == 0) {
            shared[keys[i - 1u].edge] = shared[keys[i].edge] = 1u;
        }
    }
    free(keys);
    keys = NULL;
    /* the solid faces by cell (a face is in every cell its box, LEDGE_WALL wider, touches): a cell's ground
     * first, start..gend, then its other faces, gend..the next cell's start */
    gw = (int)floorf((hi[0] - lo[0]) / LEDGE_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / LEDGE_CELL) + 1;
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    gend = (unsigned *)malloc(((size_t)gw * (size_t)gh + 1u) * sizeof *gend);
    if (start == NULL || gend == NULL) {
        rc = -1;
        goto done;
    }
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < ntag; i++) {
            const BmapVertex *v = &c->v[i * 3u];
            const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)) - LEDGE_WALL, x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) + LEDGE_WALL;
            const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)) - LEDGE_WALL, z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) + LEDGE_WALL;
            int cx, cz, cx0, cx1, cz0, cz1;

            if (kind[i] == 0u || (pass > 0 && kind[i] != (u8)pass) || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]) {
                continue;
            }
            cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / LEDGE_CELL);
            cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / LEDGE_CELL);
            cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / LEDGE_CELL);
            cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / LEDGE_CELL);
            for (cz = cz0; cz <= cz1; cz++) {
                for (cx = cx0; cx <= cx1; cx++) {
                    if (pass == 0) {
                        start[cz * gw + cx + 1]++;
                    } else {
                        idx[start[cz * gw + cx]++] = (unsigned)i;
                    }
                }
            }
        }
        if (pass == 0) {
            for (k = 0; k < gw * gh; k++) {
                start[k + 1] += start[k];
            }
            idx = (unsigned *)malloc(((size_t)start[gw * gh] + 1u) * sizeof *idx);
            if (idx == NULL) {
                rc = -1;
                goto done;
            }
        } else if (pass == 1) {
            memcpy(gend, start, (size_t)gw * (size_t)gh * sizeof *gend);   /* (where each cell's ground ends) */
        } else {
            for (k = gw * gh; k > 0; k--) {         /* (the fill moved each cell's start to its end) */
                start[k] = start[k - 1];
            }
            start[0] = 0u;
        }
    }
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const float y = v[0].y;
        int sheet = 0;

        if (kind[i] == 1u) {
            /* a sheet laid over the ground (ground under its middle: a floor picture, place/decals.c sets
             * it down) is no higher ground */
            const float mx = (v[0].x + v[1].x + v[2].x) / 3.0f, mz = (v[0].z + v[1].z + v[2].z) / 3.0f;
            const int cx = (int)floorf((mx - lo[0]) / LEDGE_CELL), cz = (int)floorf((mz - lo[1]) / LEDGE_CELL);
            unsigned s;

            for (s = start[cz * gw + cx]; !sheet && s < gend[cz * gw + cx]; s++) {
                const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];

                sheet = idx[s] != (unsigned)i && g[0].y < y - 0.05f && g[0].y >= y - LEDGE_SHEET
                        && level_over(g[0].x, g[0].z, g[1].x, g[1].z, g[2].x, g[2].z, mx, mz);
            }
        }
        over[i] = (u8)sheet;
    }
    if (ledge_steps(c, kind, over, ntag) != 0) {
        rc = -1;
        goto done;
    }
    /* the ledges */
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const float y = v[0].y;
        const float gd = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);

        for (k = 0; kind[i] == 1u && over[i] == 0u && k < 3; k++) {
            const BmapVertex *p = &v[k], *q = &v[(k + 1) % 3], *r = &v[(k + 2) % 3];
            const float ex = q->x - p->x, ez = q->z - p->z, len = sqrtf(ex * ex + ez * ez);
            float ox, oz, run_h = 0.0f;
            int n, j, run = -1, flip;

            if (shared[i * 3u + (size_t)k] || len < 1e-3f) {
                continue;
            }
            ox = ez / len;
            oz = -ex / len;
            flip = ox * (r->x - p->x) + oz * (r->z - p->z) > 0.0f;      /* (out: away from the triangle's third corner) */
            if (flip) {
                ox = -ox;
                oz = -oz;
            }
            n = (int)ceilf(len / LEDGE_STEP);
            for (j = 0; j <= n; j++) {
                float h = -1e30f;
                int open = 0;

                if (j < n) {
                    const float f = ((float)j + 0.5f) / (float)n;
                    const float mx = p->x + ex * f, mz = p->z + ez * f, px = mx + ox * LEDGE_OUT, pz = mz + oz * LEDGE_OUT;
                    const int cx = (int)floorf((px - lo[0]) / LEDGE_CELL), cz = (int)floorf((pz - lo[1]) / LEDGE_CELL);
                    const int wx = (int)floorf((mx - lo[0]) / LEDGE_CELL), wz = (int)floorf((mz - lo[1]) / LEDGE_CELL);
                    unsigned s;

                    open = cx >= 0 && cz >= 0 && cx < gw && cz < gh && wx >= 0 && wz >= 0 && wx < gw && wz < gh;
                    for (s = open ? start[cz * gw + cx] : 0u; open && s < gend[cz * gw + cx]; s++) {
                        const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];

                        if (idx[s] != (unsigned)i && level_over(g[0].x, g[0].z, g[1].x, g[1].z, g[2].x, g[2].z, px, pz)) {
                            if (g[0].y > y - LEDGE_MIN) {
                                open = 0;           /* (ground at the edge's own height there, or a layer, or higher) */
                            } else if (g[0].y >= y - LEDGE_MAX && g[0].y > h) {
                                h = g[0].y;
                            }
                        }
                    }
                    open = open && h > -1e29f;
                    for (s = open ? gend[wz * gw + wx] : 0u; open && s < start[wz * gw + wx + 1]; s++) {
                        const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];
                        const float mid = (y + h) * 0.5f;

                        if (fminf(g[0].y, fminf(g[1].y, g[2].y)) <= mid && fmaxf(g[0].y, fmaxf(g[1].y, g[2].y)) >= mid
                            && fminf(g[0].x, fminf(g[1].x, g[2].x)) - LEDGE_WALL <= mx && fmaxf(g[0].x, fmaxf(g[1].x, g[2].x)) + LEDGE_WALL >= mx
                            && fminf(g[0].z, fminf(g[1].z, g[2].z)) - LEDGE_WALL <= mz && fmaxf(g[0].z, fmaxf(g[1].z, g[2].z)) + LEDGE_WALL >= mz) {
                            open = 0;               /* (a wall stands there) */
                        }
                    }
                }
                if (run >= 0 && (!open || fabsf(h - run_h) > 0.01f)) {
                    /* the stretch run..j of the edge's n: its side, two triangles that look out */
                    const float f0 = (float)run / (float)n, f1 = (float)j / (float)n, drop = y - run_h;
                    const float ax = p->x + ex * f0, az = p->z + ez * f0, bx = p->x + ex * f1, bz = p->z + ez * f1;
                    /* (a, b, b down) looks along (ez, -ex) when the ground's own corners turn the way that looks up */
                    const int swap = (gd > 0.0f) != (flip != 0);
                    BmapVertex a, b, ad, bd;
                    LedgeFace *f;

                    if (nfaces + 2u > cap) {
                        LedgeFace *g = (LedgeFace *)realloc(faces, (cap ? cap * 2u : 256u) * sizeof *faces);

                        if (g == NULL) {
                            rc = -1;
                            goto done;
                        }
                        faces = g;
                        cap = cap ? cap * 2u : 256u;
                    }
                    ledge_corner(&a, v, gd, ax, y, az, ax, az);
                    ledge_corner(&b, v, gd, bx, y, bz, bx, bz);
                    ledge_corner(&ad, v, gd, ax, run_h, az, ax + ox * drop, az + oz * drop);
                    ledge_corner(&bd, v, gd, bx, run_h, bz, bx + ox * drop, bz + oz * drop);
                    f = &faces[nfaces];
                    f[0].tag = f[1].tag = c->tag[i];
                    f[0].tag.keep = f[1].tag.keep = 0;
                    f[0].t[0] = swap ? b : a; f[0].t[1] = swap ? a : b; f[0].t[2] = swap ? ad : bd;
                    f[1].t[0] = swap ? b : a; f[1].t[1] = swap ? ad : bd; f[1].t[2] = swap ? bd : ad;
                    nfaces += 2u;
                    length += (double)(len * (f1 - f0));
                    run = -1;
                }
                if (open && run < 0) {
                    run = j;
                    run_h = h;
                }
            }
        }
    }
    for (i = 0; i < nfaces; i++) {
        float pos[3][3];

        for (k = 0; k < 3; k++) {
            pos[k][0] = faces[i].t[k].x;
            pos[k][1] = faces[i].t[k].y;
            pos[k][2] = faces[i].t[k].z;
        }
        if (bmap_add_tri(c, faces[i].t, &faces[i].tag, pos, 0, 0) != 0) {
            rc = -1;
            goto done;
        }
        c->tag[c->ntag - 1u] = faces[i].tag;
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: ledges: %u faces down the side of %.0f units of ledge that had none (%.0f ms)\n", (unsigned)nfaces, length,
                1000.0 * (double)(clock() - t_start) / CLOCKS_PER_SEC);
    }
done:
    free(kind);
    free(over);
    free(shared);
    free(keys);
    free(start);
    free(gend);
    free(idx);
    free(faces);
    return rc;
}

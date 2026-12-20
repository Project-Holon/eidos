/*
 * engine/world/map/repair/shore_lip.c -- a beach's foam strips laid on the sand and
 * shown from both sides.
 */

#include "../map.h"

/*
 * A beach's shore strips in a battle.
 *
 * A beach ends in strips the map's makers named sea_gake ("sea cliff": the
 * wet sand's lip sea_gake01 and the foam sea_gake02 at its foot; the same
 * shape on every coast).  The lip's inland edge lies over the beach's edge, a
 * unit above the sand, and the lip slopes 10 down to the water.  The field's
 * steep camera sees a line of foam round the sand.  The battle's low camera
 * stands beside them, and three things were wrong there (#80, the Route 4
 * Fishermen):
 *
 *   - The map draws them from the sea's side alone.  A camera on the beach
 *     looked through the lip's back: the dirt hung in the air over the water
 *     with the sea showing under it.  So each strip face is its own other
 *     side too, in its own picture (as Liberty Garden's banks got theirs:
 *     engine/world/remade/tower.c backof).
 *   - The camera's clearance takes a ball out of every upright face of the
 *     map near the camera, so that no wall stands in the view, and keeps the
 *     floor.  A lip's slope is steep enough to count as upright, so the
 *     stretch of lip beside the camera went, and the sea lay straight
 *     against the sand there in a wedge: a hole in the shore.  A shore's
 *     strips are the ground's own edge, no wall: the clearance leaves them
 *     whole (TriTag.keep, BmapDraw.keep, the vertex tag 254 in place/trees.c).
 *   - The lip's inland edge hangs a unit over the sand it lies over.  From
 *     the side it was a step along the beach's edge, and where a lip ends
 *     the camera looked in under it and saw the water: a blue spot on the
 *     sand.  Every strip corner with solid ground of the map straight under
 *     it, at most SHORE_RISE below, is set down onto that ground.
 *
 * The rest of their shape and the water's height stay the map's.  (Tried and
 * dropped: the lip's foot set down to the water, the strips laid flat on it,
 * the sea raised to the foam.  Each left the foam off the lip's wall or
 * stretched the lip into a wall of its own.)
 * BMAP_NO_SHORE_LIP: the strips as the map has them.
 */
#define SHORE_RISE 3.0f             /* a lip's inland corner lies at most this far over its beach (the map's: 1) */
#define SHORE_CELL 32.0f            /* the corners' search grid, map units */

typedef struct { float p[3], ground; } ShoreCorner;

static int shore_corner_cmp(const void *pa, const void *pb)
{
    const float *a = ((const ShoreCorner *)pa)->p, *b = ((const ShoreCorner *)pb)->p;
    int k;

    for (k = 0; k < 3; k++) {
        if (a[k] != b[k]) {
            return a[k] < b[k] ? -1 : 1;
        }
    }
    return 0;
}

static int shore_strip(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return c->tag[i].bb == 0 && c->v[i * 3u].obj == 0u && e != NULL && strstr(e->key, "|sea_gake") != NULL;
}

/* The height of triangle v's plane over (x, z), where (x, z) lies in the triangle seen from above; 0: it does not
 * (or the triangle stands upright). */
int bmap_shore_height(const BmapVertex *v, float x, float z, float *y)
{
    const float d = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
    float w1, w2;

    if (fabsf(d) < 1e-3f) {
        return 0;
    }
    w1 = ((x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (z - v[0].z)) / d;
    w2 = ((v[1].x - v[0].x) * (z - v[0].z) - (x - v[0].x) * (v[1].z - v[0].z)) / d;
    if (w1 < -1e-3f || w2 < -1e-3f || w1 + w2 > 1.001f) {
        return 0;
    }
    *y = v[0].y + w1 * (v[1].y - v[0].y) + w2 * (v[2].y - v[0].y);
    return 1;
}

int bmap_lower_shore_lips(Ctx *c)
{
    ShoreCorner *co = NULL;
    unsigned *start = NULL, *idx = NULL;
    size_t i, j, nc = 0, nstrip = 0, moved = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    int k, rc = 0, gw, gh;

    if (getenv("BMAP_NO_SHORE_LIP") != NULL) {
        return 0;
    }
    for (i = 0; i < c->ntag; i++) {
        if (shore_strip(c, i)) {
            c->tag[i].cull = 0;             /* (seen from both sides) */
            c->tag[i].keep = 1;             /* (and kept by the camera's clearance) */
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], c->v[i * 3u + (size_t)k].x);
                hi[0] = fmaxf(hi[0], c->v[i * 3u + (size_t)k].x);
                lo[1] = fminf(lo[1], c->v[i * 3u + (size_t)k].z);
                hi[1] = fmaxf(hi[1], c->v[i * 3u + (size_t)k].z);
            }
            nstrip++;
        }
    }
    if (nstrip == 0u) {
        return 0;
    }
    /* the strips' corners, each place once, by cell (a counting sort) for the ground's faces to find the ones over
     * them */
    gw = (int)floorf((hi[0] - lo[0]) / SHORE_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / SHORE_CELL) + 1;
    co = (ShoreCorner *)malloc(nstrip * 3u * sizeof *co);
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    idx = (unsigned *)malloc(nstrip * 3u * sizeof *idx);
    if (co == NULL || start == NULL || idx == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < c->ntag; i++) {
        if (shore_strip(c, i)) {
            for (k = 0; k < 3; k++) {
                const BmapVertex *p = &c->v[i * 3u + (size_t)k];

                co[nc].p[0] = p->x;
                co[nc].p[1] = p->y;
                co[nc].p[2] = p->z;
                nc++;
            }
        }
    }
    qsort(co, nc, sizeof *co, shore_corner_cmp);
    for (i = 0, j = 0; i < nc; i++) {
        if (j == 0u || shore_corner_cmp(&co[j - 1u], &co[i]) != 0) {
            co[j++] = co[i];
        }
    }
    nc = j;
    for (i = 0; i < nc; i++) {
        co[i].ground = -1e30f;
        start[(int)floorf((co[i].p[2] - lo[1]) / SHORE_CELL) * gw + (int)floorf((co[i].p[0] - lo[0]) / SHORE_CELL) + 2]++;
    }
    for (i = 2; i < (size_t)gw * (size_t)gh + 2u; i++) {
        start[i] += start[i - 1u];
    }
    for (i = 0; i < nc; i++) {
        idx[start[(int)floorf((co[i].p[2] - lo[1]) / SHORE_CELL) * gw + (int)floorf((co[i].p[0] - lo[0]) / SHORE_CELL) + 1]++] = (unsigned)i;
    }
    /* the solid ground under each corner: the highest face of the map's mesh (no strip, no water, no shadow or
     * cut-out sheet) under it, at most SHORE_RISE below */
    for (i = 0; i < c->ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        int cx, cz, cx0, cx1, cz0, cz1;

        if (t->bb != 0 || v[0].obj != 0u || t->translucent || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]
            || tri_cutout(c, i) || shore_strip(c, i)) {
            continue;
        }
        cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / SHORE_CELL);
        cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / SHORE_CELL);
        cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / SHORE_CELL);
        cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / SHORE_CELL);
        for (cz = cz0; cz <= cz1; cz++) {
            for (cx = cx0; cx <= cx1; cx++) {
                unsigned q;

                for (q = start[cz * gw + cx]; q < start[cz * gw + cx + 1]; q++) {
                    ShoreCorner *s = &co[idx[q]];
                    float h;

                    if (bmap_shore_height(v, s->p[0], s->p[2], &h) && h < s->p[1] - 0.01f && h >= s->p[1] - SHORE_RISE && h > s->ground) {
                        s->ground = h;
                    }
                }
            }
        }
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        float was[3];

        if (!shore_strip(c, i)) {
            continue;
        }
        was[0] = v[0].y;
        was[1] = v[1].y;
        was[2] = v[2].y;
        for (k = 0; k < 3; k++) {
            ShoreCorner key;
            const ShoreCorner *f;

            key.p[0] = v[k].x;
            key.p[1] = v[k].y;
            key.p[2] = v[k].z;
            f = (const ShoreCorner *)bsearch(&key, co, nc, sizeof *co, shore_corner_cmp);
            if (f != NULL && f->ground > -1e29f) {
                v[k].y = f->ground;
                moved++;
            }
        }
        if (v[0].y == was[0] && v[1].y == was[1] && v[2].y == was[2]) {
            continue;
        }
        for (j = 0; j < c->ngt; j++) {      /* (the ground list's copy of it) */
            GTri *g = &c->gt[j];
            int same = !g->water && !g->placed;

            for (k = 0; k < 3; k++) {
                same &= fabsf(g->p[k][0] - v[k].x) < 0.01f && fabsf(g->p[k][1] - was[k]) < 0.01f && fabsf(g->p[k][2] - v[k].z) < 0.01f;
            }
            if (same) {
                g->p[0][1] = v[0].y;
                g->p[1][1] = v[1].y;
                g->p[2][1] = v[2].y;
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: shore: %u strip triangles, two-sided and kept by the camera's clearance; %u corners set down onto the beach\n",
                (unsigned)nstrip, (unsigned)moved);
    }
done:
    free(co);
    free(start);
    free(idx);
    return rc;
}

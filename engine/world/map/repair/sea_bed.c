/*
 * engine/world/map/repair/sea_bed.c -- the sea's bed closed where it ends under a shore.
 */

#include "../map.h"

/*
 * The sea is a see-through sheet with its bed 13 units under it, and both end a little way in under the beach, where
 * the sand covers them.  The field's steep camera always meets the bed.  A battle's low camera looks in through the
 * water in front of the beach, along under the sand and past the bed's end, and saw the sky there: a pale strip in
 * the water along the whole shore (Route 13).  So where an edge of the bed lies under the water, or a little past the
 * water's own end (a corner of Route 13's shore), and no bed goes on beyond it, the bed turns up there and stands to
 * the water's height, its picture going on as the bed lays it.
 * Only the sea does so: the level water, and the level ground under it, that cover the most, where the game's own
 * tiles are water under that sheet (the see-through floor of Nimbasa City's Gym is no water).  An edge on the side
 * of everything loaded is left alone: it is the horizon.  Runs after bmap_close_coast, which lays the sea into the
 * cells that hold nothing, and bmap_extend_sea, whose sheet has a bed that ends beside the map's land as well.
 * BMAP_NO_SEA_BED: the bed as the map has it.
 */
#define BED_CELL 64.0f              /* the search grid, map units */
#define BED_STEP 16.0f              /* an edge is looked at in pieces of a tile */
#define BED_LOOK 1.0f               /* this far beyond (and inside) the edge */
#define BED_REACH 96.0f             /* the bed goes on this far at most past the end of the water */

typedef struct {
    const Ctx *c;
    float lo[2], hi[2];
    int w, h;
    unsigned *start, *idx;          /* a cell's triangles */
} BedGrid;

static int bed_kind(const Ctx *c, size_t i, float y, int water)
{
    return coast_level(c, i) && fabsf(c->v[i * 3u].y - y) < 0.05f && (water ? c->tag[i].alpha < 31u && c->tag[i].translucent : !c->tag[i].translucent);
}

/* The height of the level water (or, `under` it, of the solid ground at most WATER_MAX down) with the most area.  0: none. */
static int most_level(const Ctx *c, size_t ntri, int bed, float under, float *y)
{
    float at[64], area[64], best = 0.0f;
    unsigned n = 0, k;
    size_t i;

    for (i = 0; i < ntri; i++) {
        const BmapVertex *v = &c->v[i * 3u];

        if (!coast_level(c, i) || (bed ? c->tag[i].translucent || v[0].y >= under - 0.01f || under - v[0].y > WATER_MAX
                                       : !c->tag[i].translucent || c->tag[i].alpha >= 31u)) {
            continue;
        }
        for (k = 0; k < n && fabsf(at[k] - v[0].y) > 0.05f; k++) {
        }
        if (k == n && n < 64u) {
            area[n] = 0.0f;
            at[n++] = v[0].y;
        }
        if (k < n) {
            area[k] += 0.5f * fabsf((v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z));
        }
    }
    for (k = 0; k < n; k++) {
        if (area[k] > best) {
            best = area[k];
            *y = at[k];
        }
    }
    return best > 0.0f;
}

static void bed_bin(BedGrid *g, size_t i, int pass)
{
    const BmapVertex *v = &g->c->v[i * 3u];
    const int x0 = (int)((fminf(v[0].x, fminf(v[1].x, v[2].x)) - g->lo[0]) / BED_CELL), x1 = (int)((fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) - g->lo[0]) / BED_CELL);
    const int z0 = (int)((fminf(v[0].z, fminf(v[1].z, v[2].z)) - g->lo[1]) / BED_CELL), z1 = (int)((fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) - g->lo[1]) / BED_CELL);
    int x, z;

    for (z = z0; z <= z1; z++) {
        for (x = x0; x <= x1; x++) {
            const int cell = z * g->w + x;

            if (pass == 0) {
                g->start[cell + 1]++;
            } else {
                g->idx[g->start[cell]++] = (unsigned)i;
            }
        }
    }
}

/* The bed's and the water's triangles by place.  1: made; 0: too large to; -1: no memory. */
static int bed_grid(BedGrid *g, size_t ntri, float sea, float bed)
{
    int pass, k, cells;
    size_t i;

    g->lo[0] = g->lo[1] = 1e30f;
    g->hi[0] = g->hi[1] = -1e30f;
    for (i = 0; i < ntri * 3u; i++) {
        const BmapVertex *v = &g->c->v[i];

        g->lo[0] = fminf(g->lo[0], v->x); g->hi[0] = fmaxf(g->hi[0], v->x);
        g->lo[1] = fminf(g->lo[1], v->z); g->hi[1] = fmaxf(g->hi[1], v->z);
    }
    g->w = (int)((g->hi[0] - g->lo[0]) / BED_CELL) + 1;
    g->h = (int)((g->hi[1] - g->lo[1]) / BED_CELL) + 1;
    if (g->w <= 0 || g->h <= 0 || g->w > 1024 || g->h > 1024) {
        return 0;
    }
    cells = g->w * g->h;
    if ((g->start = (unsigned *)calloc((size_t)cells + 2u, sizeof *g->start)) == NULL) {
        return -1;
    }
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < ntri; i++) {
            if (bed_kind(g->c, i, bed, 0) || bed_kind(g->c, i, sea, 1)) {
                bed_bin(g, i, pass);
            }
        }
        if (pass == 0) {
            for (k = 0; k < cells; k++) {
                g->start[k + 1] += g->start[k];
            }
            if ((g->idx = (unsigned *)malloc(((size_t)g->start[cells] + 1u) * sizeof *g->idx)) == NULL) {
                return -1;
            }
        }
    }
    for (k = cells; k > 0; k--) {       /* (the listing moved each start to its end) */
        g->start[k] = g->start[k - 1];
    }
    g->start[0] = 0;
    return 1;
}

/* Does triangle v lie over (x, z), its rim taken in by a hundredth of a unit?  (bmap_shore_height's reach past the rim grows
 * with the triangle: 16 units on the horizon's.) */
static int bed_over(const BmapVertex v[3], float x, float z)
{
    int e, side = 0;

    for (e = 0; e < 3; e++) {
        const BmapVertex *p = &v[e], *q = &v[(e + 1) % 3];
        const float dx = q->x - p->x, dz = q->z - p->z, d = dx * (z - p->z) - dz * (x - p->x), rim = 0.01f * sqrtf(dx * dx + dz * dz);

        if (rim <= 0.0f || (fabsf(d) > rim && side != 0 && (d > 0.0f) != (side > 0))) {
            return 0;
        }
        if (fabsf(d) > rim) {
            side = d > 0.0f ? 1 : -1;
        }
    }
    return side != 0;
}

/* Does the bed (or the water) lie at (x, z)? */
static int bed_at(const BedGrid *g, float x, float z, int water)
{
    const int cx = (int)floorf((x - g->lo[0]) / BED_CELL), cz = (int)floorf((z - g->lo[1]) / BED_CELL);
    unsigned k;

    if (cx < 0 || cz < 0 || cx >= g->w || cz >= g->h) {
        return 0;
    }
    for (k = g->start[cz * g->w + cx]; k < g->start[cz * g->w + cx + 1]; k++) {
        if (g->c->tag[g->idx[k]].translucent == (water ? 1 : 0) && bed_over(&g->c->v[g->idx[k] * 3u], x, z)) {
            return 1;
        }
    }
    return 0;
}

/* Does the bed at (x, z) lie under the water, or go on without a break to where it does? */
static int bed_joins_water(const BedGrid *g, float x, float z)
{
    static const float k_way[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0.7071f, 0.7071f }, { 0.7071f, -0.7071f }, { -0.7071f, 0.7071f }, { -0.7071f, -0.7071f } };
    float d;
    int i;

    for (i = 0; i < 8; i++) {
        for (d = 0.0f; d <= BED_REACH && bed_at(g, x + k_way[i][0] * d, z + k_way[i][1] * d, 0); d += BED_STEP) {
            if (bed_at(g, x + k_way[i][0] * d, z + k_way[i][1] * d, 1)) {
                return 1;
            }
        }
    }
    return 0;
}

/* Does a water tile of the game lie under the sheet of water? */
static int bed_wet(const BedGrid *g)
{
    size_t k;
    int i;

    for (k = 0; k < g->c->nwalk; k++) {
        const WalkChunk *w = &g->c->walk[k];

        for (i = 0; i < 32 * 32; i++) {
            if ((w->cls[i] & 3u) == BMAP_TILE_WATER
                && bed_at(g, (float)w->cx * 512.0f + ((float)(i % 32) + 0.5f) * 16.0f, (float)w->cz * 512.0f + ((float)(i / 32) + 0.5f) * 16.0f, 1)) {
                return 1;
            }
        }
    }
    return 0;
}

/* The bed's picture at (x, z), as triangle v lays it. */
static void bed_uv(const BmapVertex v[3], float x, float z, BmapVertex *o)
{
    const float ax = v[1].x - v[0].x, az = v[1].z - v[0].z, bx = v[2].x - v[0].x, bz = v[2].z - v[0].z, det = ax * bz - bx * az;
    const float s = ((x - v[0].x) * bz - bx * (z - v[0].z)) / det, t = (ax * (z - v[0].z) - (x - v[0].x) * az) / det;

    o->u = v[0].u + s * (v[1].u - v[0].u) + t * (v[2].u - v[0].u);
    o->v = v[0].v + s * (v[1].v - v[0].v) + t * (v[2].v - v[0].v);
}

int bmap_close_sea_bed(Ctx *c)
{
    const size_t ntri = c->ntag;
    BedGrid g;
    float sea, bed;
    size_t i;
    unsigned made = 0;
    int e, k, n, rc;

    memset(&g, 0, sizeof g);
    g.c = c;
    if (getenv("BMAP_NO_SEA_BED") != NULL || !most_level(c, ntri, 0, 0.0f, &sea) || !most_level(c, ntri, 1, sea, &bed)) {
        return 0;
    }
    rc = bed_grid(&g, ntri, sea, bed);
    if (rc > 0 && !bed_wet(&g)) {
        rc = 0;
    }
    for (i = 0; rc > 0 && i < ntri; i++) {
        BmapVertex v[3];
        TriTag tag;

        if (!bed_kind(c, i, bed, 0)) {
            continue;
        }
        memcpy(v, &c->v[i * 3u], sizeof v);     /* (what is added may move the map's own) */
        tag = c->tag[i];
        tag.cull = 0;
        for (e = 0; e < 3 && rc > 0; e++) {
            const BmapVertex *p = &v[e], *q = &v[(e + 1) % 3], *r = &v[(e + 2) % 3];
            const float dx = q->x - p->x, dz = q->z - p->z, len = sqrtf(dx * dx + dz * dz);
            float ox, oz;

            if (len < 0.5f) {
                continue;
            }
            ox = dz / len;                      /* the way out: away from the third corner */
            oz = -dx / len;
            if ((r->x - p->x) * ox + (r->z - p->z) * oz > 0.0f) {
                ox = -ox;
                oz = -oz;
            }
            n = (int)ceilf(len / BED_STEP);
            for (k = 0; k < n && rc > 0; k++) {
                const float t0 = (float)k / (float)n, t1 = (float)(k + 1) / (float)n, mx = p->x + dx * 0.5f * (t0 + t1), mz = p->z + dz * 0.5f * (t0 + t1);
                BmapVertex cn[4];
                int j, tri;

                if (mx + ox < g.lo[0] || mx + ox > g.hi[0] || mz + oz < g.lo[1] || mz + oz > g.hi[1]
                    || bed_at(&g, mx + ox * BED_LOOK, mz + oz * BED_LOOK, 0) || !bed_joins_water(&g, mx - ox * BED_LOOK, mz - oz * BED_LOOK)) {
                    continue;
                }
                for (j = 0; j < 4; j++) {
                    const float t = j == 0 || j == 3 ? t0 : t1, up = j < 2 ? 0.0f : sea - bed;

                    cn[j] = *p;
                    cn[j].x = p->x + dx * t;
                    cn[j].z = p->z + dz * t;
                    bed_uv(v, cn[j].x + ox * up, cn[j].z + oz * up, &cn[j]);
                    cn[j].y = bed + up;
                }
                for (tri = 0; tri < 2 && rc > 0; tri++) {
                    BmapVertex w[3];
                    float wp[3][3];

                    w[0] = cn[0];
                    w[1] = cn[1 + tri];
                    w[2] = cn[2 + tri];
                    for (j = 0; j < 3; j++) {
                        wp[j][0] = w[j].x;
                        wp[j][1] = w[j].y;
                        wp[j][2] = w[j].z;
                    }
                    if (bmap_add_tri(c, w, &tag, (const float (*)[3])wp, 0, 0) != 0) {
                        rc = -1;
                    }
                    made++;
                }
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: sea bed: %u triangles stand the bed at %.1f up to the water at %.1f where it ended\n", made, (double)bed, (double)sea);
    }
    free(g.start);
    free(g.idx);
    return rc < 0 ? -1 : 0;
}

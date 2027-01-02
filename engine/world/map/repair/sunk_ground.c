/*
 * engine/world/map/repair/sunk_ground.c -- ground that lies a little under the height
 * people walk at, raised to it.
 */

#include "../map.h"

/*
 * Ground that lies under where the game has people walk comes up to it.
 *
 * Under a see-through sheet at the ground's height (the rails in Pinwheel
 * Forest) the map has its solid ground a little lower (2 units), reaching
 * only a few units in under the grass round it.  The battle's low camera saw
 * in under the grass's edge, past that lower ground, to the sky's picture
 * under the map: a bright strip at the rails' end.  And a battle on the
 * rails stood at the lower ground's height, its trainers beside the rails
 * with their feet under the grass.  The walk grid has the height people walk
 * at there (bmap_tile_height): solid level ground up to SUNK_MAX under it,
 * under such a sheet and nothing solid at that height, is raised to just
 * under the sheet.  A patch (the level ground at one height whose triangles
 * share corners) is raised whole or not at all: a floor of which a part may
 * not come up (Shopping Mall Nine's) stays as it is, with no gap in it.
 */
#define SUNK_MAX 4.0f
#define SUNK_GAP 0.1f

/* The walk grid's tile at (x, z): its chunk, and its place there at *at; NULL where there is none. */
static const WalkChunk *walk_tile(const Ctx *c, float x, float z, int *at)
{
    const int cx = (int)floorf(x / 512.0f), cz = (int)floorf(z / 512.0f);
    size_t i;

    for (i = 0; i < c->nwalk; i++) {
        if (c->walk[i].cx == cx && c->walk[i].cz == cz) {
            *at = (int)floorf((z - (float)cz * 512.0f) / 16.0f) * 32 + (int)floorf((x - (float)cx * 512.0f) / 16.0f);
            return &c->walk[i];
        }
    }
    return NULL;
}

#define SUNK_SOLID 1u       /* solid level ground at the tile's walk height ... */
#define SUNK_SHEET 2u       /* ... a see-through sheet there (in plane 1: << 2) */

typedef struct { float x, y, z; unsigned tri; } SunkCorner;

static int sunk_corner_cmp(const void *pa, const void *pb)
{
    const SunkCorner *a = (const SunkCorner *)pa, *b = (const SunkCorner *)pb;

    if (a->x != b->x) return a->x < b->x ? -1 : 1;
    if (a->z != b->z) return a->z < b->z ? -1 : 1;
    return a->y < b->y ? -1 : a->y > b->y;
}

static unsigned sunk_root(unsigned *up, unsigned i)
{
    while (up[i] != i) {
        up[i] = up[up[i]];
        i = up[i];
    }
    return i;
}

int bmap_raise_sunk_ground(Ctx *c)
{
    u8 (*mark)[32 * 32] = NULL;
    SunkCorner *co = NULL;
    unsigned *up = NULL;
    u8 *state = NULL;           /* a triangle: 0 no level ground, 1 may come up, 2 and is open, 3 may not */
    float *to = NULL;
    size_t i, j, nc = 0;
    int k, pl, any = 0;

    if (getenv("BMAP_NO_SUNK") != NULL || c->nwalk == 0u) {
        return 0;
    }
    mark = (u8 (*)[32 * 32])calloc(c->nwalk, sizeof *mark);
    co = (SunkCorner *)malloc((c->ntag + 1u) * 3u * sizeof *co);
    up = (unsigned *)malloc((c->ntag + 1u) * sizeof *up);
    state = (u8 *)calloc(c->ntag + 1u, 1);
    to = (float *)malloc((c->ntag + 1u) * sizeof *to);
    if (mark == NULL || co == NULL || up == NULL || state == NULL || to == NULL) {
        free(mark);
        free(co);
        free(up);
        free(state);
        free(to);
        return -1;
    }
    for (i = 0; i < c->ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        float x, z, x1, z1;

        if (t->far || !coast_level(c, i) || (t->translucent ? t->alpha != 31u : tri_cutout(c, i))) {
            continue;
        }
        x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        for (z = (floorf(fminf(v[0].z, fminf(v[1].z, v[2].z)) / 16.0f) + 0.5f) * 16.0f; z < z1; z += 16.0f) {
            for (x = (floorf(fminf(v[0].x, fminf(v[1].x, v[2].x)) / 16.0f) + 0.5f) * 16.0f; x < x1; x += 16.0f) {
                int at;
                const WalkChunk *w = level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z) ? walk_tile(c, x, z, &at) : NULL;

                for (pl = 0; w != NULL && pl < 2; pl++) {
                    if (w->y[pl][at] > TILE_NO_Y * 0.5f && fabsf(w->y[pl][at] - v[0].y) <= 0.5f) {
                        mark[w - c->walk][at] |= (u8)((t->translucent ? SUNK_SHEET : SUNK_SOLID) << (2 * pl));
                    }
                }
            }
        }
    }
    for (i = 0; i < c->nwalk && !any; i++) {
        for (k = 0; k < 32 * 32; k++) {
            any |= (mark[i][k] & 3u) == SUNK_SHEET || ((mark[i][k] >> 2) & 3u) == SUNK_SHEET;
        }
    }
    if (!any) {                     /* (no tile to raise: below, a patch needs one) */
        goto done;
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        float x0, x1, z0, z1, h = 0.0f, y = v[0].y, x, z;
        int seen = 0, bad = 0, open = 0;

        up[i] = (unsigned)i;
        if (c->tag[i].translucent || c->tag[i].far || !coast_level(c, i) || water_picture(c, i) || tri_cutout(c, i)) {
            continue;
        }
        x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)); x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)); z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        for (z = (floorf(z0 / 16.0f) + 0.5f) * 16.0f; z < z1 && !bad; z += 16.0f) {
            for (x = (floorf(x0 / 16.0f) + 0.5f) * 16.0f; x < x1 && !bad; x += 16.0f) {
                const WalkChunk *w;
                int at, found = -1;

                if (!level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z)) {
                    continue;
                }
                w = walk_tile(c, x, z, &at);
                for (pl = 0; w != NULL && (w->cls[at] & 3u) != BMAP_TILE_WATER && pl < 2 && found < 0; pl++) {
                    if (w->y[pl][at] > TILE_NO_Y * 0.5f && w->y[pl][at] - y > 0.5f && w->y[pl][at] - y <= SUNK_MAX) {
                        found = pl;
                    }
                }
                if (found < 0 || (seen && fabsf(w->y[found][at] - h) > 0.01f)) {
                    bad = 1;
                    break;
                }
                h = w->y[found][at];
                seen = 1;
                open |= ((mark[w - c->walk][at] >> (2 * found)) & 3u) == SUNK_SHEET;
            }
        }
        state[i] = bad ? 3u : !seen ? 1u : open ? 2u : 1u;
        to[i] = seen ? h : -1e30f;
        for (k = 0; k < 3; k++) {
            co[nc].x = v[k].x; co[nc].y = v[k].y; co[nc].z = v[k].z;
            co[nc++].tri = (unsigned)i;
        }
    }
    /* the patches: triangles that share a corner; one that may not come up, or two heights, hold the whole patch */
    qsort(co, nc, sizeof *co, sunk_corner_cmp);
    for (i = 1; i < nc; i++) {
        if (sunk_corner_cmp(&co[i - 1u], &co[i]) == 0) {
            const unsigned ra = sunk_root(up, co[i - 1u].tri), rb = sunk_root(up, co[i].tri);

            if (ra != rb) {
                state[ra] = state[ra] == 3u || state[rb] == 3u || (to[ra] > -1e29f && to[rb] > -1e29f && fabsf(to[ra] - to[rb]) > 0.01f) ? 3u
                          : state[ra] == 2u || state[rb] == 2u ? 2u : 1u;
                to[ra] = fmaxf(to[ra], to[rb]);
                up[rb] = ra;
            }
        }
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        const unsigned r = state[i] != 0u ? sunk_root(up, (unsigned)i) : 0u;
        const float y = v[0].y, h = state[i] != 0u ? to[r] : 0.0f;

        if (state[i] == 0u || state[r] != 2u) {
            continue;
        }
        for (j = 0; j < c->ngt; j++) {
            GTri *g = &c->gt[j];
            int same = !g->water && !g->placed;

            for (k = 0; k < 3; k++) {
                same &= fabsf(g->p[k][0] - v[k].x) < 0.01f && fabsf(g->p[k][1] - v[k].y) < 0.01f && fabsf(g->p[k][2] - v[k].z) < 0.01f;
            }
            if (same) {
                g->p[0][1] = g->p[1][1] = g->p[2][1] = h - SUNK_GAP;
            }
        }
        v[0].y = v[1].y = v[2].y = h - SUNK_GAP;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: sunk ground raised from %.2f to %.2f: x %.0f..%.0f z %.0f..%.0f\n", (double)y, (double)(h - SUNK_GAP),
                    (double)fminf(v[0].x, fminf(v[1].x, v[2].x)), (double)fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)),
                    (double)fminf(v[0].z, fminf(v[1].z, v[2].z)), (double)fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)));
        }
    }
done:
    free(mark);
    free(co);
    free(up);
    free(state);
    free(to);
    return 0;
}

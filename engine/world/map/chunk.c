/*
 * engine/world/map/chunk.c -- one cell of the map: its ground and the
 * buildings that stand on it.
 */

#include "map.h"

/* A building's sub-model (its door, Area.bsub), beside the copy of building `mi` placed at `t` turned `turn`:
 * at t plus the sub-model's offset (not turned) and turned as the building is, as FIELD_BUILDMODEL_RegisterObjects
 * adds it.  Its animations (a door's opening) are not played: the door stands as the field shows it, shut.
 * Returns bmap_add_model's result, 0 when there is none to add. */
int bmap_add_sub_model(Ctx *c, const Area *ar, unsigned mi, const char *bkey, const float t[3], float turn)
{
    unsigned si;
    float st[3];
    Aff place;
    int rc;

    if (ar->bsub == NULL || ar->bsub[mi] == 0xFFFFu) {
        return 0;
    }
    for (si = 0; si < ar->nb && ar->bids[si] != ar->bsub[mi]; si++) {
    }
    if (si >= ar->nb) {
        return 0;
    }
    st[0] = t[0] + ar->boff[mi][0];
    st[1] = t[1] + ar->boff[mi][1];
    st[2] = t[2] + ar->boff[mi][2];
    place = aff_yaw(turn, st);
    /* (no number of its own: the door is its building's object, so the camera's clearance takes or leaves the two
     * together, place/trees.c; a building left out had left its door standing alone) */
    if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
        fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f y %.0f (the sub-model of b%d_%05u)\n", ar->indoor, ar->bids[si],
                (double)st[0], (double)st[2], (double)st[1], ar->indoor, ar->bids[mi]);
    }
    g_bmap_done = bmap_done_get(c, ar->indoor, ar->bids[si], &ar->bmodels[si], bkey, bb_of(&ar->btex));
    rc = bmap_add_model(c, &ar->bmodels[si], bkey, bb_of(&ar->btex), &place, 2, NULL);
    g_bmap_done = NULL;
    return rc;
}

/* A placed model stands on the room's own floor.  The game places furniture at the placement's height, and the map
 * mesh often lays the room's floor 2 to 4 units lower (a plant, a stool, an office chair): the field's steep camera
 * hides the gap, a battle's low one shows the thing hovering over its shadow.  The model added from vertex v0 and
 * ground triangle g0 on is lowered onto the highest floor of the chunk's own mesh (ground triangles gm0..gm1) under
 * its middle, when that floor lies at most DROP_MAX under its foot.  Only placed models move; the room stays.
 * The mesh's faces are the map's own and the ones a builder made in their place (a repaired counter's top, where
 * the builder set it down). */
#define DROP_MAX 6.0f

static float drop_to_floor(Ctx *c, size_t v0, size_t g0, size_t gm0, size_t gm1)
{
    float foot = 1e30f, lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f, x, z, floor_y = -1e30f, gap;
    const char *e = getenv("BMAP_DROP");
    size_t i;
    int on_made = 0;

    if ((e != NULL && e[0] == '0') || c->nv <= v0) {
        return 0.0f;
    }
    for (i = v0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        foot = v->y < foot ? v->y : foot;
        lx = v->x < lx ? v->x : lx;
        hx = v->x > hx ? v->x : hx;
        lz = v->z < lz ? v->z : lz;
        hz = v->z > hz ? v->z : hz;
    }
    x = (lx + hx) * 0.5f;
    z = (lz + hz) * 0.5f;
    for (i = gm0; i < gm1 && i < c->ngt; i++) {
        const GTri *t = &c->gt[i];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]), w0, w1, w2, h;

        if (area == 0.0f || t->water || t->placed) {
            continue;
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
            continue;
        }
        h = w0 * a[1] + w1 * b[1] + w2 * cc[1];
        if (h <= foot + 0.05f && h > floor_y) {
            floor_y = h;
            on_made = t->made;
        }
    }
    gap = foot - floor_y;
    if (gap <= 0.05f || gap > DROP_MAX) {
        return 0.0f;
    }
    for (i = v0; i < c->nv; i++) {
        c->v[i].y -= gap;
    }
    for (i = g0; i < c->ngt; i++) {
        c->gt[i].p[0][1] -= gap;
        c->gt[i].p[1][1] -= gap;
        c->gt[i].p[2][1] -= gap;
    }
    if (getenv("BMAP_MODEL_LOG") != NULL) {
        fprintf(stderr, "bmap: dropped %.1f onto the floor at %.0f %.0f%s\n", (double)gap, (double)x, (double)z,
                on_made ? " (a builder's face)" : "");
    }
    return gap;
}

/* One placed model of a chunk, for stack_down: its vertices [v0, v1), its ground triangles [g0, g1), its foot and
 * middle as placed, and how far it has been set down. */
typedef struct { size_t v0, v1, g0, g1; float foot, x, z, drop; } Placed;

static int placed_foot_cmp(const void *a, const void *b)
{
    const float x = ((const Placed *)a)->foot, y = ((const Placed *)b)->foot;

    return x < y ? -1 : x > y;
}

/* Placed models stacked on placed models (Cold Storage's ice blocks: 11 high, stacked every 16 units, each standing
 * 2 over its placement): the game leaves a gap between each and the one under it, which the field's steep camera
 * hides.  The lowest first, each model is set down onto the top of a placed model under its middle when that top, as
 * it was placed, lay at most DROP_MAX under its foot; it goes down as far as that model went plus the gap, so the
 * stack touches.  The floor's own drop (drop_to_floor) has already been made. */
static void stack_down(Ctx *c, Placed *pl, unsigned n)
{
    unsigned j, k;
    size_t i;

    qsort(pl, n, sizeof *pl, placed_foot_cmp);
    for (j = 0; j < n; j++) {
        float best = -1e30f, bdrop = 0.0f, shift;
        const float foot0 = pl[j].foot;     /* (as placed: drop_to_floor's drop is already in pl[j].drop) */
        int on_made = 0;

        for (k = 0; k < j; k++) {
            for (i = pl[k].g0; i < pl[k].g1 && i < c->ngt; i++) {
                const GTri *t = &c->gt[i];
                const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
                const float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
                float w0, w1, w2, h;

                if (area == 0.0f || t->water) {
                    continue;
                }
                w0 = ((b[0] - pl[j].x) * (cc[2] - pl[j].z) - (b[2] - pl[j].z) * (cc[0] - pl[j].x)) / area;
                w1 = ((cc[0] - pl[j].x) * (a[2] - pl[j].z) - (cc[2] - pl[j].z) * (a[0] - pl[j].x)) / area;
                w2 = 1.0f - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
                    continue;
                }
                h = w0 * a[1] + w1 * b[1] + w2 * cc[1] + pl[k].drop;    /* (its top as it was placed) */
                if (h <= foot0 + 0.05f && h > best) {
                    best = h;
                    bdrop = pl[k].drop;
                    on_made = t->made;
                }
            }
        }
        if (best < -1e29f || foot0 - best <= 0.05f || foot0 - best > DROP_MAX) {
            continue;
        }
        shift = (foot0 - best) + bdrop - pl[j].drop;    /* (onto that top where it now is) */
        if (shift <= 0.0f) {
            continue;
        }
        for (i = pl[j].v0; i < pl[j].v1; i++) {
            c->v[i].y -= shift;
        }
        for (i = pl[j].g0; i < pl[j].g1 && i < c->ngt; i++) {
            c->gt[i].p[0][1] -= shift;
            c->gt[i].p[1][1] -= shift;
            c->gt[i].p[2][1] -= shift;
        }
        pl[j].drop += shift;
        if (getenv("BMAP_MODEL_LOG") != NULL) {
            fprintf(stderr, "bmap: stacked %.1f down onto the model under it at %.0f %.0f%s\n", (double)shift, (double)pl[j].x,
                    (double)pl[j].z, on_made ? " (a builder's face)" : "");
        }
    }
}

/* Cell chunk: ground model and its placed objects. */
/* Placements the map's data puts at the wrong height, set right for battles (the field's steep camera hides them).
 * Village Bridge (chunk 193): two of its four hedge planters (model 69) stand 8 over the street, the other two and
 * the 18 elsewhere stand on it.  Each entry: the chunk, the model, the placement's x and z as stored, its height. */
static const struct { unsigned chunk, id; s32 x, z; float y; } g_place_fix[] = {
    { 193u, 69u, -96 * 4096, -104 * 4096, 0.0f },
    { 193u, 69u, -104 * 4096, -56 * 4096, 0.0f },
};

static float placed_height(unsigned chunk, unsigned id, s32 x, s32 z, float y)
{
    size_t i;

    for (i = 0; i < sizeof g_place_fix / sizeof g_place_fix[0]; i++) {
        if (g_place_fix[i].chunk == chunk && g_place_fix[i].id == id && g_place_fix[i].x == x && g_place_fix[i].z == z) {
            return g_place_fix[i].y;
        }
    }
    return y;
}

/* The rooms whose mesh has a black cover behind it: a skirt from the top of the near wall down and away, so that the
 * field's steep camera sees black there and not the wall's back.  A battle's camera can stand behind that wall, and the
 * skirt then lay before its lens and hid the room (the player's first Pokemon in the Black Tower).  By the number of the
 * mesh; Black has no such room. */
static const unsigned k_black_cover[] = { 0xFFFFFFFFu };

/* Takes the cover away from the mesh added from vertex v0 (its triangles from tag t0) in the cell of the walk grid w: the
 * faces that are black at every corner, drawn from one side, have no open tile under their corners and middle, and
 * face away from the middle of the open tiles.  From inside the room none of them is ever drawn. */
static void drop_black_cover(Ctx *c, unsigned chunk, const WalkChunk *w, size_t v0, size_t t0)
{
    const float x0 = (float)w->cx * CELL_UNITS, z0 = (float)w->cz * CELL_UNITS;
    float mid[2] = { 0.0f, 0.0f };
    unsigned i, n = 0, gone = 0;
    size_t t, to = t0;
    int q;

    for (i = 0; i < sizeof k_black_cover / sizeof k_black_cover[0] && k_black_cover[i] != chunk; i++) {
    }
    if (i == sizeof k_black_cover / sizeof k_black_cover[0] || (c->nv - v0) / 3u != c->ntag - t0) {
        return;
    }
    for (i = 0; i < 32u * 32u; i++) {
        if ((w->cls[i] & 3) == BMAP_TILE_OPEN) {
            mid[0] += x0 + ((float)(i % 32u) + 0.5f) * TILE;
            mid[1] += z0 + ((float)(i / 32u) + 0.5f) * TILE;
            n++;
        }
    }
    if (n == 0u) {
        return;
    }
    mid[0] /= (float)n;
    mid[1] /= (float)n;
    for (t = t0; t < c->ntag; t++) {
        const BmapVertex *v = &c->v[v0 + 3u * (t - t0)];
        const float ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, az = v[1].z - v[0].z;
        const float bx = v[2].x - v[0].x, by = v[2].y - v[0].y, bz = v[2].z - v[0].z;
        const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
        const float mx = (v[0].x + v[1].x + v[2].x) / 3.0f, mz = (v[0].z + v[1].z + v[2].z) / 3.0f;
        int cover = c->tag[t].cull == 1 && !c->tag[t].translucent
                    && nx * nx + nz * nz > 0.04f * (nx * nx + ny * ny + nz * nz)
                    && nx * (mx - mid[0]) + nz * (mz - mid[1]) > 0.0f;

        for (q = 0; q < 4 && cover; q++) {
            const float x = q < 3 ? v[q].x : mx, z = q < 3 ? v[q].z : mz;
            const int tx = (int)floorf((x - x0) / TILE), tz = (int)floorf((z - z0) / TILE);

            cover = (q == 3 || (v[q].r | v[q].g | v[q].b) == 0)
                    && (tx < 0 || tz < 0 || tx > 31 || tz > 31 || (w->cls[tz * 32 + tx] & 3) != BMAP_TILE_OPEN);
        }
        if (cover) {
            gone++;
            continue;
        }
        if (to != t) {
            memmove(&c->v[v0 + 3u * (to - t0)], v, 3u * sizeof *v);
            c->tag[to] = c->tag[t];
        }
        to++;
    }
    c->ntag = to;
    c->nv = v0 + 3u * (to - t0);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: mesh m%05u: %u faces of its black cover left out\n", chunk, gone);
    }
}

int bmap_add_chunk(Ctx *c, Area *ar, unsigned chunk, int cx, int cz)
{
    Blob b;
    Buf bb;
    Model md;
    float center[3];
    Aff base;
    char setkey[24];
    Blob *gs;
    u32 bmd, from, to, a, e;
    unsigned count, k;
    const size_t mesh_v0 = c->nv, mesh_t0 = c->ntag;
    size_t gm0, gm1, v0, g0, nwet;
    int rc = 0;
    Placed *pl = NULL;
    unsigned npl = 0;

    if (bmap_arc_load(c, "a/0/0/8", chunk, &b) != 0) {
        return 0;
    }
    bb = bb_of(&b);
    center[0] = (float)cx * CELL_UNITS + CELL_UNITS / 2.0f;
    center[1] = 0.0f;
    center[2] = (float)cz * CELL_UNITS + CELL_UNITS / 2.0f;
    base = aff_identity();
    memcpy(base.t, center, sizeof center);
    gs = bmap_ground_set(c, ar->texset);
    snprintf(setkey, sizeof setkey, "g%u", ar->texset);
    bmd = rd32(bb, 4);
    gm0 = c->ngt;
    if (bmd < bb.n && gs != NULL && bmap_model_parse(sub(bb, bmd), &md) == 0) {
        char mkey[24];

        /* (a chunk's mesh can be remade too: "m" and the chunk's number.  A far one keeps the hedges and benches the map
         * drew, which are remade by their picture: 40 tiles away they are a few pixels) */
        snprintf(mkey, sizeof mkey, "m%05u", chunk);
        g_bmap_done = c->cur_far && bmap_remade_find(mkey) == NULL ? NULL : bmap_done_get_key(c, mkey, &md, setkey, bb_of(gs));
        if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
            fprintf(stderr, "bmap: mesh %s at %.0f %.0f%s\n", mkey, (double)center[0], (double)center[2],
                    g_bmap_done != NULL ? " completed" : "");
        }
        rc = bmap_add_model(c, &md, setkey, bb_of(gs), &base, 1, ar->ita.n > 0u || ar->ita.itp.p != NULL ? &ar->ita : NULL);
        g_bmap_done = NULL;
        model_free(&md);
    }
    gm1 = c->ngt;
    if (rc != 0) {
        blob_free(&b);
        return rc;
    }
    if (bb.n >= 2u && bb.p[0] == 'N' && bb.p[1] == 'G') {
        from = 8; to = 12;
    } else if (bb.n >= 2u && bb.p[0] == 'G' && bb.p[1] == 'C') {
        from = 16; to = 20;
    } else {
        from = 12; to = 16;
    }
    if (!c->cur_far && from > 8u) {
        {
            const size_t walks = c->nwalk;

            bmap_add_walk(c, bb, from == 16u ? 2u : 1u, cx, cz);
            if (c->nwalk > walks) {
                drop_black_cover(c, chunk, &c->walk[c->nwalk - 1u], mesh_v0, mesh_t0);
            }
        }
    }
    a = rd32(bb, from);
    e = rd32(bb, to);
    if (e > a && e <= bb.n && ar->nb > 0u) {
        char bkey[40];

        snprintf(bkey, sizeof bkey, "b%d_%u", ar->indoor, ar->id);
        count = rd32(bb, a);
        pl = (Placed *)calloc(count ? count : 1u, sizeof *pl);
        for (k = 0; k < count && k < (e - a) / 16u; k++) {
            size_t at = a + 4u + (size_t)k * 16u;
            u32 id = rd16(bb, at + 14);
            unsigned mi;
            float t[3];
            Aff place;

            id = ((id & 0xFFu) << 8) | (id >> 8);
            for (mi = 0; mi < ar->nb && ar->bids[mi] != id; mi++) {
            }
            if (mi >= ar->nb) {
                if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {    /* research: a placement the area's set lacks */
                    fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f NOT IN THE AREA'S SET\n", ar->indoor, (unsigned)id,
                            (double)(center[0] + (float)rds32(bb, at) / 4096.0f), (double)(center[2] - (float)rds32(bb, at + 8) / 4096.0f));
                }
                continue;
            }
            t[0] = center[0] + (float)rds32(bb, at) / 4096.0f;
            t[1] = placed_height(chunk, id, rds32(bb, at), rds32(bb, at + 8), (float)rds32(bb, at + 4) / 4096.0f);
            t[2] = center[2] - (float)rds32(bb, at + 8) / 4096.0f;
            place = aff_yaw((float)rd16(bb, at + 12) / 65536.0f, t);
            c->obj++;
            /* (far chunks keep the picture: 40 tiles away it is a few pixels) */
            g_bmap_made_anim = &ar->banims[mi];
            g_bmap_done = bmap_done_get(c, ar->indoor, (unsigned)id, &ar->bmodels[mi], bkey, bb_of(&ar->btex));
            g_bmap_made_anim = NULL;
            if (getenv("BMAP_MODEL_LOG") != NULL && (!c->cur_far || strcmp(getenv("BMAP_MODEL_LOG"), "all") == 0)) {
                /* ("all": the far ones too: a census of what a zone places) */
                fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f y %.0f turn %u%s\n", ar->indoor, (unsigned)id, (double)t[0],
                        (double)t[2], (double)t[1], (unsigned)rd16(bb, at + 12), g_bmap_done != NULL ? " completed" : "");
            }
            v0 = c->nv;
            g0 = c->ngt;
            nwet = c->nwet;
            rc = bmap_add_model(c, &ar->bmodels[mi], bkey, bb_of(&ar->btex), &place, 2,
                           &ar->banims[mi]);   /* placed */
            g_bmap_done = NULL;
            if (rc == 0 && c->nwet == nwet) {   /* (a rock in water is set down by repair/rock_water.c: it goes on under it) */
                const float dropped = drop_to_floor(c, v0, g0, gm0, gm1);

                if (pl != NULL && c->nv > v0) {
                    Placed *q = &pl[npl++];
                    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f, foot = 1e30f;
                    size_t i;

                    for (i = v0; i < c->nv; i++) {
                        foot = c->v[i].y < foot ? c->v[i].y : foot;
                        lx = c->v[i].x < lx ? c->v[i].x : lx;
                        hx = c->v[i].x > hx ? c->v[i].x : hx;
                        lz = c->v[i].z < lz ? c->v[i].z : lz;
                        hz = c->v[i].z > hz ? c->v[i].z : hz;
                    }
                    q->v0 = v0;
                    q->v1 = c->nv;
                    q->g0 = g0;
                    q->g1 = c->ngt;
                    q->foot = foot + dropped;       /* (as placed) */
                    q->x = (lx + hx) * 0.5f;
                    q->z = (lz + hz) * 0.5f;
                    q->drop = dropped;
                }
            }
            if (rc == 0) {
                rc = bmap_add_sub_model(c, ar, mi, bkey, t, (float)rd16(bb, at + 12) / 65536.0f);
            }
            if (rc != 0) {
                break;
            }
        }
    }
    if (rc == 0 && pl != NULL && npl > 1u && !c->cur_far) {
        stack_down(c, pl, npl);
    }
    free(pl);
    blob_free(&b);
    return rc;
}

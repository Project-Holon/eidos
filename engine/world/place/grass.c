/*
 * engine/world/place/grass.c -- the tall grass of a placed battle: the field's flat
 * sheets replaced by tufts and bushes that stand on the ground.
 */

#include "place.h"

#define TUFT_SPAN   160             /* tiles per side around the battle (the
                                       editor's field view loads a wide area) */

/* Append a quad (two triangles) to the scene's vertex array. */
static void quad(BmapVertex *v, const float p[4][3], const BmapVertex *src)
{
    static const int ix[6] = { 0, 1, 2, 0, 2, 3 };
    static const float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
    int k;

    for (k = 0; k < 6; k++) {
        v[k] = *src;
        v[k].x = p[ix[k]][0];
        v[k].y = p[ix[k]][1];
        v[k].z = p[ix[k]][2];
        v[k].u = uv[ix[k]][0];
        v[k].v = uv[ix[k]][1];
        v[k].a = 255;
    }
}

/* What a picture of the map is, by the name its makers gave it in the game's files (BmapTexture.name: the
 * model's own texture name, the same in every season; a season only changes the pixels).  Exact names, each
 * looked at beside its picture; a name not listed is none of these.
 *
 * k_tuft_names: the sheets that stand as tufts where they lie just over the ground: the tall grass and the dark
 * tall grass (kusa_ec1, kusa_ec2 and their "s"), the flowers (hana01.1, the season's kisetu_hana), the loose grass
 * blades and weeds (ue_grass00, ue_grass01, ou40_kusa01, t02kusa), the flower bushes (plant01, out40_pla01..03). */
static const char *const k_tuft_names[] = {
    "kusa_ec1", "kusa_ec1s", "kusa_ec2", "kusa_ec2s", "hana01.1", "kisetu_hana", "ue_grass00", "ue_grass01",
    "ou40_kusa01", "t02kusa", "plant01", "out40_pla01", "out40_pla02", "out40_pla03",
};

/* Whether a sheet is one of the grass and flower sheets that stand as tufts (by its picture's name). */
int bmap_leafy(const BmapScene *s, const BmapDraw *g)
{
    return !g->translucent && NAMED(s, g, k_tuft_names);
}

const unsigned char *g_bmap_tmask;      /* the grass triangles (bmap_place_spec), by index */

/* ---- The hand-made grass (bmap_grass.c): its tiles are listed while the sheets are walked, put in the order of their
 * blocks, and then each is made straight into the scene's own lists ---- */
/* A map tile with a bush: its corner of the sheet (vertex src, whose light its triangles take), its place, its block
 * (4 x 4 map tiles) and its number in the sheet. */
typedef struct { unsigned src, no; int cx, cz, key; } GmTile;
typedef struct {
    GmTile *tile;
    unsigned n, cap;
    int fail;
} GmBuf;
/* Where the triangles go: the scene's vertices and leaves. */
typedef struct {
    BmapScene *s;
    const BmapVertex *src;
    unsigned n, cap, lcap;      /* the next vertex; the room there is for vertices and for leaves */
    int fail;
} GlCtx;
static void gl_emit(void *ctx, const float p[3][3], const float uv[3][2], float shade)
{
    GlCtx *c = (GlCtx *)ctx;
    const float light = shade > 1.0f ? 1.0f : shade;
    int k;

    if (c->fail) {
        return;
    }
    if (c->n + 3u > c->cap) {           /* (a tile with more than was counted: none has) */
        c->fail = 1;
        return;
    }
    for (k = 0; k < 3; k++) {
        BmapVertex *o = &c->s->v[c->n++];

        *o = *c->src;
        o->x = p[k][0];
        o->y = p[k][1];
        o->z = p[k][2];
        o->u = uv[k][0];
        o->v = uv[k][1];
        o->a = 255;
        if (light != 1.0f) {
            o->r = (unsigned char)(o->r * light);
            o->g = (unsigned char)(o->g * light);
            o->b = (unsigned char)(o->b * light);
        }
    }
    if (c->s->n_leaf > 0u) {
        BmapLeaf *lf = &c->s->leaf[c->s->n_leaf - 1u];

        lf->count = c->n - lf->first;
    }
}

/* (research) a hand-made grass leaf begins: listed, for the pass that lays the grass over a Pokemon leaf by leaf */
static void gl_leaf(void *ctx, const float tip[3], const float heart[2], float reach)
{
    GlCtx *c = (GlCtx *)ctx;
    BmapLeaf *lf;

    if (c->fail || c->s->n_leaf == c->lcap) {
        c->fail = 1;
        return;
    }
    lf = &c->s->leaf[c->s->n_leaf++];
    lf->first = c->n;
    lf->count = 0u;
    lf->draw = 0u;
    memcpy(lf->tip, tip, sizeof lf->tip);
    memcpy(lf->heart, heart, sizeof lf->heart);
    lf->reach = reach;
}

/* The same two, counting only: a tile of a kind has as many triangles and leaves wherever it stands. */
static void gl_count_emit(void *ctx, const float p[3][3], const float uv[3][2], float shade)
{
    (void)p;
    (void)uv;
    (void)shade;
    ((unsigned *)ctx)[0] += 3u;
}

static void gl_count_leaf(void *ctx, const float tip[3], const float heart[2], float reach)
{
    (void)tip;
    (void)heart;
    (void)reach;
    ((unsigned *)ctx)[1]++;
}

/* A tile of the sheet is listed. */
static void gm_tile(GmBuf *b, unsigned src, int cx, int cz, int key)
{
    GmTile *t;

    if (b->fail) {
        return;
    }
    if (b->n == b->cap) {
        const unsigned nc = b->cap ? b->cap * 2u : 256u;
        GmTile *nt = (GmTile *)realloc(b->tile, nc * sizeof *nt);

        if (nt == NULL) {
            b->fail = 1;
            return;
        }
        b->tile = nt;
        b->cap = nc;
    }
    t = &b->tile[b->n];
    t->src = src;
    t->no = b->n++;
    t->cx = cx;
    t->cz = cz;
    t->key = key;
}

/* By block, a block's tiles in the order they were listed. */
static int gm_tile_cmp(const void *pa, const void *pb)
{
    const GmTile *a = (const GmTile *)pa, *b = (const GmTile *)pb;

    return a->key != b->key ? (a->key < b->key ? -1 : 1) : a->no < b->no ? -1 : a->no > b->no;
}

int g_bmap_place_doubles;     /* the rule of the battle being placed (BmapPlaceSpec.doubles): 0 single, 1 double, 2 triple, 3 rotation */
/* A triple battle's and a rotation battle's six places (ov094 gBtlvMcssSlotPosTriple, gBtlvMcssSlotPosRotation):
 * the player's three, then the foe's three. */
static const float k_triple[6][2] = {
    { -4.0f, 7.0f }, { 0.75f, 4.75f }, { 5.19f, 6.19f }, { 4.5f, -12.0f }, { 0.74f, -9.0f }, { -4.39f, -12.0f },
};
static const float k_rotation[6][2] = {
    { 0.0f, 7.0f }, { -4.33f, 14.5f }, { 4.33f, 14.5f }, { 0.0f, -8.0f }, { 4.33f, -15.5f }, { -4.33f, -15.5f },
};

/* The places of the battle's Pokemon by its rule (battle units, x and z): the player's side first, then the foe's
 * (pushed back with the foe's slot).  Returns how many. */
static int battle_places(float at[6][2])
{
    const float (*t)[2] = g_bmap_place_doubles == 1 ? k_bmap_double : g_bmap_place_doubles == 2 ? k_triple : g_bmap_place_doubles == 3 ? k_rotation : NULL;
    const int n = g_bmap_place_doubles == 1 ? 4 : 6;
    int k;

    if (t == NULL) {
        at[0][0] = 0.5f;
        at[0][1] = PLACE_SZ;
        at[1][0] = FOE_SX;
        at[1][1] = FOE_SZ;
        return 2;
    }
    for (k = 0; k < n; k++) {
        at[k][0] = t[k][0];
        at[k][1] = t[k][1] + (k >= n / 2 ? FOE_SZ - FOE_SZ_GAME : 0.0f);
    }
    return n;
}

/* Where the hand-made bush of the map tile (cx, cz) stands, map units: the tile's middle, or, when one of the
 * battle's Pokemon stands on the tile, that Pokemon's place: it stands in the bush, not beside it.  A tile has one
 * bush: with two Pokemon on the tile it stays at the tile's middle.  ca, sa, pk: the placement's turn and scale.
 * BMAP_GRASS_FEET=0: every bush at its tile's middle. */
static void grass_bush_place(const BmapScene *s, float ca, float sa, float pk, int cx, int cz, float *mx, float *mz)
{
    static int on = -1;
    float at[6][2];
    int k, n = 0, hit = -1, hits = 0;

    if (on < 0) {
        const char *e = getenv("BMAP_GRASS_FEET");

        on = e == NULL || e[0] != '0';
    }
    if (!on) {
        return;
    }
    if (g_bmap_place_doubles != 0) {
        float bt[6][2];
        const int nb = battle_places(bt);

        for (k = 0; k < nb; k++) {
            const float fx = (bt[k][0] - PLACE_SX) / pk, fz = (bt[k][1] - PLACE_SZ) / pk;

            at[n][0] = s->place_x + ca * fx + sa * fz;
            at[n][1] = s->place_z - sa * fx + ca * fz;
            n++;
        }
    } else {
        const float fx = (FOE_SX - PLACE_SX) / pk, fz = (FOE_SZ - PLACE_SZ) / pk;

        at[0][0] = s->place_x;
        at[0][1] = s->place_z;
        at[1][0] = s->place_x + ca * fx + sa * fz;
        at[1][1] = s->place_z - sa * fx + ca * fz;
        n = 2;
    }
    for (k = 0; k < n; k++) {
        if ((int)floorf(at[k][0] / 16.0f) == cx && (int)floorf(at[k][1] / 16.0f) == cz) {
            hit = k;
            hits++;
        }
    }
    if (hits == 1) {
        *mx = at[hit][0];
        *mz = at[hit][1];
    }
}

/* The picture of a grass kind's pieces in the scene, or NULL. */
static const BmapTexture *grass_atlas(const BmapScene *s, const BmapGrassKind *g)
{
    char an[17];
    unsigned k;

    if (g == NULL) {
        return NULL;
    }
    bmap_grass_atlas_name(g, an);
    for (k = 0; k < s->nt; k++) {
        if (strcmp(s->t[k].name, an) == 0) {
            return &s->t[k];
        }
    }
    return NULL;
}

/* The tufts, one set on each tile of the MAP that a grass triangle covers
 * (the map's own 16-unit tiles, found by undoing the placement: the tufts
 * of a patch stand at the same places of the map whatever the battle's
 * spot and angle): the same three tufts, the same height (`tile` is a
 * tile in battle units), on every tile, the whole grass picture on each;
 * the grass triangles are dropped after. */
void bmap_grass_grow_fixed(BmapScene *s, const unsigned char *grass, unsigned nd0, float tile)
{
    const unsigned char *mask = g_bmap_tmask;
    static const float spot[3][2] = { { -0.25f, -0.2f }, { 0.25f, -0.2f }, { 0.0f, 0.25f } };
    const float w = 0.3f * tile * 0.7071f, hh = 0.5f * tile;
    unsigned i, need = 0, nv, nd;
    BmapVertex *v;
    BmapDraw *d;
    unsigned char *used;
    /* (the placement: the map turned by place_a and scaled by place_k about the own Pokemon's place) */
    const float ca = cosf(s->place_a), sa = sinf(s->place_a), pk = s->place_k > 0.0f ? s->place_k : tile / 16.0f;
    const int tx0 = (int)floorf(s->place_x / 16.0f), tz0 = (int)floorf(s->place_z / 16.0f);
    GmBuf *gbuf = NULL;             /* (the hand-made grass: a buffer a draw) */
    int *gdraw_m = NULL;
    unsigned tufts_all = 0, tufts_ok = 0;

    free(s->leaf);                  /* (the leaves of an earlier placement) */
    s->leaf = NULL;
    s->n_leaf = 0u;
    s->grass_lost = 0;

    for (i = 0; i < nd0; i++) {
        if (grass[i]) {
            need += s->d[i].count / 3 * 8 * 36;
        }
    }
    if (need > 0) {
        /* (test switch EIDOS_BMAP_FAIL=grass: the room is not given, as on a console with no memory for it) */
        const char *fail = getenv("EIDOS_BMAP_FAIL");

        v = fail != NULL && strcmp(fail, "grass") == 0 ? NULL : (BmapVertex *)realloc(s->v, (s->nv + need) * sizeof *v);
        d = v != NULL ? (BmapDraw *)realloc(s->d, (s->nd + nd0) * sizeof *d) : NULL;
        used = d != NULL ? (unsigned char *)calloc((size_t)TUFT_SPAN * TUFT_SPAN, 1) : NULL;
        if (v != NULL) s->v = v;
        if (d != NULL) s->d = d;
        if (used == NULL) {
            /* (always said: the map then has no tall grass at all, and nothing else tells why.  The room asked
             * for is the most the grass can take, 288 vertices a grass triangle: a console's memory does not
             * have it for a route.  The scene is marked: a route with bare ground where its grass stands is not
             * the place, and the battle's job gives it up for the game's own backdrop) */
            fprintf(stderr, "bmap: the tall grass is left out: no memory for its room (%u vertices, %u MiB)\n", need,
                    (unsigned)((size_t)need * sizeof *v >> 20));
            s->grass_lost = 1;
        }
    } else {
        used = NULL;
    }
    nv = s->nv;
    nd = s->nd;
    {
        if (bmap_grass_count() > 0 && nd0 > 0) {
            /* (the hand-made grass that is pressed down where a Pokemon stands: the places, battle units) */
            float at[6][2];
            const int nat = battle_places(at);

            bmap_grass_press((const float (*)[2])at, nat);
            gbuf = (GmBuf *)calloc(nd0, sizeof *gbuf);
            gdraw_m = (int *)calloc(nd0, sizeof *gdraw_m);
            for (i = 0; gbuf != NULL && gdraw_m != NULL && i < nd0; i++) {
                const BmapTexture *gt = grass[i] && s->d[i].tex >= 0 && (unsigned)s->d[i].tex < s->nt ? &s->t[s->d[i].tex] : NULL;

                if (gt == NULL) {
                    continue;
                }
                if (getenv("BMAP_GRASS_LOG") != NULL) {
                    fprintf(stderr, "bmap grass sheet %u: picture %s, kind %d\n", i, gt->name, bmap_grass_find(gt->name) != NULL);
                }
                if (bmap_grass_find(gt->name) != NULL) {
                    gdraw_m[i] = 30;         /* (a hand-made kind) */
                }
            }
            if (gdraw_m == NULL || gbuf == NULL) {
                free(gbuf);
                free(gdraw_m);
                gbuf = NULL;
                gdraw_m = NULL;
                fprintf(stderr, "bmap: the hand-made grass is left out: no memory for its lists\n");
                s->grass_lost = 1;
            }
        }
    }
    for (i = 0; used != NULL && i < nd0; i++) {
        BmapDraw *g = &s->d[i];
        BmapDraw n;
        unsigned j, start = nv;

        if (!grass[i]) {
            continue;
        }
        if (gdraw_m != NULL && gdraw_m[i] == 30) {      /* (a hand-made sheet begins: no tile is its own yet) */
            unsigned q2;

            for (q2 = 0; q2 < (unsigned)TUFT_SPAN * TUFT_SPAN; q2++) {
                used[q2] &= (unsigned char)~2u;
            }
        }
        for (j = g->first; j + 2 < g->first + g->count; j += 3) {
            const BmapVertex *a = &s->v[j], *b = &s->v[j + 1], *c = &s->v[j + 2];
            float m[3][2], x0, x1, z0, z1;
            int cx, cz, q;

            if (mask != NULL && !mask[j / 3]) {
                continue;               /* not grass (a rug, a path in the same draw) */
            }
            /* (the triangle in map units: the placement undone) */
            for (q = 0; q < 3; q++) {
                const BmapVertex *vq = &s->v[j + (unsigned)q];
                const float bx = (vq->x - PLACE_SX) / pk, bz = (vq->z - PLACE_SZ) / pk;

                m[q][0] = s->place_x + ca * bx + sa * bz;
                m[q][1] = s->place_z - sa * bx + ca * bz;
            }
            x0 = place_minf(m[0][0], place_minf(m[1][0], m[2][0]));
            x1 = place_maxf(m[0][0], place_maxf(m[1][0], m[2][0]));
            z0 = place_minf(m[0][1], place_minf(m[1][1], m[2][1]));
            z1 = place_maxf(m[0][1], place_maxf(m[1][1], m[2][1]));
            for (cx = (int)floorf(x0 / 16.0f); (float)cx * 16.0f <= x1; cx++) {
                for (cz = (int)floorf(z0 / 16.0f); (float)cz * 16.0f <= z1; cz++) {
                    /* (the map's own tile: its middle) */
                    const float mx = ((float)cx + 0.5f) * 16.0f, mz = ((float)cz + 0.5f) * 16.0f;
                    const float d1 = (m[1][0] - m[0][0]) * (mz - m[0][1]) - (m[1][1] - m[0][1]) * (mx - m[0][0]);
                    const float d2 = (m[2][0] - m[1][0]) * (mz - m[1][1]) - (m[2][1] - m[1][1]) * (mx - m[1][0]);
                    const float d3 = (m[0][0] - m[2][0]) * (mz - m[2][1]) - (m[0][1] - m[2][1]) * (mx - m[2][0]);
                    const int ux = cx - tx0 + TUFT_SPAN / 2, uz = cz - tz0 + TUFT_SPAN / 2;
                    const float y = a->y;
                    int t;

                    if (!((d1 >= 0 && d2 >= 0 && d3 >= 0) || (d1 <= 0 && d2 <= 0 && d3 <= 0))) continue;
                    if (ux < 0 || uz < 0 || ux >= TUFT_SPAN || uz >= TUFT_SPAN) continue;
                    if (gdraw_m != NULL && gdraw_m[i] == 30) {
                        /* (a hand-made grass: each of a tile's sheets is built, the light top and the dark body;
                         * bit 1: this sheet has this tile) */
                        if (used[uz * TUFT_SPAN + ux] & 2u) continue;
                        used[uz * TUFT_SPAN + ux] |= 2u;
                    } else {
                        if (used[uz * TUFT_SPAN + ux] & 1u) continue;
                        used[uz * TUFT_SPAN + ux] |= 1u;
                    }
                    {
                        /* research (BMAP_TUFT_LOG): the tile's middle put into the battle must lie in the triangle
                         * as the battle has it (the way there and the way back agree) */
                        const float rx = mx - s->place_x, rz = mz - s->place_z;
                        const float tx = PLACE_SX + pk * (ca * rx - sa * rz), tz = PLACE_SZ + pk * (sa * rx + ca * rz);
                        const float e1 = (b->x - a->x) * (tz - a->z) - (b->z - a->z) * (tx - a->x);
                        const float e2 = (c->x - b->x) * (tz - b->z) - (c->z - b->z) * (tx - b->x);
                        const float e3 = (a->x - c->x) * (tz - c->z) - (a->z - c->z) * (tx - c->x);
                        const float tol = 1e-3f;

                        tufts_ok += (e1 >= -tol && e2 >= -tol && e3 >= -tol) || (e1 <= tol && e2 <= tol && e3 <= tol);
                        tufts_all++;
                    }
                    if (gbuf != NULL && gdraw_m[i] != 0) {
                        const BmapTexture *gt = g->tex >= 0 && (unsigned)g->tex < s->nt ? &s->t[g->tex] : NULL;

                        if (gdraw_m[i] == 30 && gt != NULL) {
                            if (grass_atlas(s, bmap_grass_find(gt->name)) == NULL) {
                                goto old_tufts;         /* (a scene built without the atlas) */
                            }
                            gm_tile(&gbuf[i], j, cx, cz, (uz / 4) * (TUFT_SPAN / 4 + 1) + ux / 4);
                            continue;
                        }
                        goto old_tufts;
                    }
old_tufts:
                    for (t = 0; t < 3 && nv + 12 <= s->nv + need; t++) {
                        /* (the tuft's place on the map, then in the battle; its two crossed cards along the map's
                         * diagonals, turned with the map) */
                        const float tmx = mx + spot[t][0] * 16.0f - s->place_x, tmz = mz + spot[t][1] * 16.0f - s->place_z;
                        const float ox = PLACE_SX + pk * (ca * tmx - sa * tmz), oz = PLACE_SZ + pk * (sa * tmx + ca * tmz);
                        const float ax = w * (ca - sa), az = w * (sa + ca);     /* the map's (1, 1) way */
                        const float cxw = w * (ca + sa), czw = w * (sa - ca);   /* the map's (1, -1) way */
                        float q1[4][3] = { { ox - ax, y, oz - az }, { ox + ax, y, oz + az }, { ox + ax, y + hh, oz + az }, { ox - ax, y + hh, oz - az } };
                        float q2[4][3] = { { ox - cxw, y, oz - czw }, { ox + cxw, y, oz + czw }, { ox + cxw, y + hh, oz + czw }, { ox - cxw, y + hh, oz - czw } };

                        quad(&s->v[nv], (const float (*)[3])q1, a);
                        nv += 6;
                        quad(&s->v[nv], (const float (*)[3])q2, a);
                        nv += 6;
                    }
                }
            }
        }
        if (nv > start) {
            n = *g;
            n.first = start;
            n.count = nv - start;
            n.cull = 0;
            n.billboard = 0;
            n.grass = 1;
            s->d[nd++] = n;
        }
    }
    free(used);
    if (gbuf != NULL) {
        /* (each sheet's hand-made triangles: a draw a block of 4 x 4 map tiles, so a renderer leaves out the blocks
         * that are off the screen) */
        GlCtx gc;
        unsigned nblocks = 0, nverts = 0, nleaves = 0, k;
        int room;

        for (i = 0; i < nd0; i++) {
            if (gbuf[i].n > 0u) {
                qsort(gbuf[i].tile, gbuf[i].n, sizeof *gbuf[i].tile, gm_tile_cmp);
            }
            for (k = 0; k < gbuf[i].n; k++) {
                nblocks += k == 0u || gbuf[i].tile[k].key != gbuf[i].tile[k - 1u].key;
            }
            if (gbuf[i].n > 0u) {
                const float m1[2] = { 1.0f, 0.0f }, m2[2] = { 0.0f, 1.0f };
                const BmapGrassKind *gg = bmap_grass_find(s->t[s->d[i].tex].name);
                unsigned per[2] = { 0u, 0u };

                bmap_grass_tile(gg, grass_atlas(s, gg), 0.0f, 0.0f, 0.0f, m1, m2, 1.0f, 0u, gl_count_emit, gl_count_leaf, per);
                nverts += per[0] * gbuf[i].n;
                nleaves += per[1] * gbuf[i].n;
            }
            if (gbuf[i].fail) {
                /* (a sheet's tiles had no memory: its grass is not in the scene) */
                fprintf(stderr, "bmap: the hand-made grass is left out: no memory for its tiles (%u so far)\n", gbuf[i].n);
                s->grass_lost = 1;
            }
        }
        memset(&gc, 0, sizeof gc);
        gc.s = s;
        gc.n = nv;
        gc.cap = s->nv + need;
        room = 1;
        if (nverts > 0u && !s->grass_lost) {        /* all the room at once, to the vertex */
            BmapVertex *v2 = (BmapVertex *)realloc(s->v, ((size_t)nv + nverts) * sizeof *v2);
            BmapDraw *d2 = v2 != NULL ? (BmapDraw *)realloc(s->d, ((size_t)nd + nblocks) * sizeof *d2) : NULL;

            s->leaf = d2 != NULL && nleaves > 0u ? (BmapLeaf *)malloc((size_t)nleaves * sizeof *s->leaf) : NULL;
            if (v2 != NULL) s->v = v2;
            if (d2 != NULL) s->d = d2;
            room = d2 != NULL && (nleaves == 0u || s->leaf != NULL);
            gc.cap = nv + nverts;
            gc.lcap = nleaves;
        }
        for (i = 0; room && i < nd0 && !gc.fail && !s->grass_lost; i++) {
            const BmapTexture *gt = gbuf[i].n > 0u ? &s->t[s->d[i].tex] : NULL, *at;
            const BmapGrassKind *gg = gt != NULL ? bmap_grass_find(gt->name) : NULL;
            const unsigned v_sheet = gc.n;
            BmapDraw n2;

            if (gg == NULL || (at = grass_atlas(s, gg)) == NULL) {
                continue;
            }
            n2 = s->d[i];
            n2.cull = 0;
            n2.billboard = 0;
            n2.grass = (unsigned char)bmap_grass_over(gg);
            n2.tex = (int)(at - s->t);
            for (k = 0; k < gbuf[i].n && !gc.fail; k++) {
                const GmTile *t = &gbuf[i].tile[k];
                float bmx = ((float)t->cx + 0.5f) * 16.0f, bmz = ((float)t->cz + 0.5f) * 16.0f;     /* (where its bush stands) */
                const float mxv[2] = { pk * ca, pk * sa }, mzv[2] = { -pk * sa, pk * ca };
                const unsigned v0 = gc.n, l0 = s->n_leaf;
                unsigned q;
                float rx, rz;

                /* (the bush at the feet: not for a kind that is pressed down there, its tile holds several) */
                if (!bmap_grass_parts(gg)) {
                    grass_bush_place(s, ca, sa, pk, t->cx, t->cz, &bmx, &bmz);
                }
                rx = bmx - s->place_x;
                rz = bmz - s->place_z;
                gc.src = &s->v[t->src];
                bmap_grass_tile(gg, at, PLACE_SX + pk * (ca * rx - sa * rz), gc.src->y, PLACE_SZ + pk * (sa * rx + ca * rz), mxv, mzv, pk,
                                ((unsigned)(t->cx * 73856093) ^ (unsigned)(t->cz * 19349663)), gl_emit, gl_leaf, &gc);
                if (gc.n == v0) {
                    continue;           /* (a kind with no pieces) */
                }
                if (k == 0u || t->key != gbuf[i].tile[k - 1u].key) {    /* (a block begins) */
                    n2.first = v0;
                    n2.count = 0;
                    n2.leaf0 = l0;
                    n2.nleaf = 0;
                    s->d[nd++] = n2;
                }
                s->d[nd - 1u].count = gc.n - s->d[nd - 1u].first;
                s->d[nd - 1u].nleaf = s->n_leaf - s->d[nd - 1u].leaf0;
                s->d[nd - 1u].leafy = s->n_leaf > s->d[nd - 1u].leaf0;
                for (q = l0; q < s->n_leaf; q++) {
                    s->leaf[q].draw = nd - 1u;
                }
            }
            if (getenv("BMAP_GRASS_LOG") != NULL) {
                fprintf(stderr, "bmap grass draw %u: %u triangles on %u tiles, picture %s\n", i, (gc.n - v_sheet) / 3u, gbuf[i].n, gt->name);
            }
        }
        if (gc.fail || !room) {
            /* (the scene's own list could not take the grass) */
            fprintf(stderr, "bmap: the hand-made grass is left out: no memory for its place in the scene (%u vertices, %u MiB)\n",
                    nverts, (unsigned)((size_t)nverts * sizeof *s->v >> 20));
            s->grass_lost = 1;
        }
        nv = gc.n;
        for (i = 0; i < nd0; i++) {
            free(gbuf[i].tile);
        }
        free(gbuf);
        free(gdraw_m);
    }
    if (getenv("BMAP_TUFT_LOG") != NULL) {
        fprintf(stderr, "tufts: %u tiles, %u of them in their triangle in battle space; place %.0f %.0f angle %.0f\n", tufts_all,
                tufts_ok, (double)s->place_x, (double)s->place_z, (double)(s->place_a * 57.29578f));
    }
    for (i = 0; i < nd0; i++) {
        unsigned j;

        if (!grass[i]) {
            continue;
        }
        /* the grass triangles: the tufts stand in their place (folded to
         * nothing; the rest of the draw stays) */
        for (j = s->d[i].first; j + 2 < s->d[i].first + s->d[i].count; j += 3) {
            if (mask == NULL || mask[j / 3]) {
                s->v[j + 1] = s->v[j];
                s->v[j + 2] = s->v[j];
            }
        }
    }
    s->nv = nv;
    s->nd = nd;
}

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

/* The grass of one placement being grown. */
typedef struct {
    BmapScene *s;
    const unsigned char *grass;         /* by draw: it is a grass sheet */
    unsigned nd0;                       /* the draws before any grass was added */
    const unsigned char *mask;          /* by triangle: it is grass (NULL: all are) */
    float ca, sa, pk;                   /* the placement: the map turned and scaled about the own Pokemon's place */
    float tile;                         /* a tile of the map in battle units */
    int tx0, tz0;                       /* the map tile in the middle of `used` */
    unsigned char *used;                /* by map tile round the battle: 1: it has its tufts; 2: this hand-made sheet has it */
    unsigned need;                      /* the most vertices the tufts can take */
    unsigned nv, nd;                    /* the scene's vertices and draws with the grass so far */
    GmBuf *made;                        /* by draw: the tiles of a sheet of hand-made grass, or NULL: none at all */
    unsigned tufts_all, tufts_ok;       /* BMAP_TUFT_LOG */
} Grow;

/* (x, z) of the map in battle space. */
static void to_battle(const Grow *g, float x, float z, float out[2])
{
    const float rx = x - g->s->place_x, rz = z - g->s->place_z;

    out[0] = PLACE_SX + g->pk * (g->ca * rx - g->sa * rz);
    out[1] = PLACE_SZ + g->pk * (g->sa * rx + g->ca * rz);
}

/* Is p on the inner side of the triangle's three edges, whichever way round it goes (a little outside: tol)? */
static int in_tri(const float m[3][2], float x, float z, float tol)
{
    const float d1 = (m[1][0] - m[0][0]) * (z - m[0][1]) - (m[1][1] - m[0][1]) * (x - m[0][0]);
    const float d2 = (m[2][0] - m[1][0]) * (z - m[1][1]) - (m[2][1] - m[1][1]) * (x - m[1][0]);
    const float d3 = (m[0][0] - m[2][0]) * (z - m[2][1]) - (m[0][1] - m[2][1]) * (x - m[2][0]);

    return (d1 >= -tol && d2 >= -tol && d3 >= -tol) || (d1 <= tol && d2 <= tol && d3 <= tol);
}

/* The grass is left out of the scene: always said, as nothing else tells why the map has none.  The scene is marked: a
 * route with bare ground where its grass stands is not the place, and the battle's job gives it up for the game's own
 * backdrop. */
static void grass_lost(BmapScene *s, const char *what, size_t verts)
{
    fprintf(stderr, "bmap: %s is left out: no memory for it (%u vertices, %u MiB)\n", what, (unsigned)verts,
            (unsigned)(verts * sizeof *s->v >> 20));
    s->grass_lost = 1;
}

/* Room for the tufts: the most they can take, 288 vertices a grass triangle (a console's memory does not have it for a
 * route). */
static void make_room(Grow *g)
{
    BmapScene *s = g->s;
    /* (test switch EIDOS_BMAP_FAIL=grass: the room is not given, as on a console with no memory for it) */
    const char *fail = getenv("EIDOS_BMAP_FAIL");
    BmapVertex *v;
    BmapDraw *d;
    unsigned i;

    for (i = 0; i < g->nd0; i++) {
        g->need += g->grass[i] ? s->d[i].count / 3 * 8 * 36 : 0u;
    }
    if (g->need == 0) {
        return;
    }
    v = fail != NULL && strcmp(fail, "grass") == 0 ? NULL : (BmapVertex *)realloc(s->v, (s->nv + g->need) * sizeof *v);
    d = v != NULL ? (BmapDraw *)realloc(s->d, (s->nd + g->nd0) * sizeof *d) : NULL;
    if (v != NULL) {
        s->v = v;
    }
    if (d != NULL) {
        s->d = d;
        g->used = (unsigned char *)calloc((size_t)TUFT_SPAN * TUFT_SPAN, 1);
    }
    if (g->used == NULL) {
        grass_lost(s, "the tall grass", g->need);
    }
}

/* The hand-made kind of draw i's grass, or NULL. */
static const BmapGrassKind *made_kind(const Grow *g, unsigned i)
{
    const BmapDraw *d = &g->s->d[i];
    const BmapTexture *t = g->grass[i] && d->tex >= 0 && (unsigned)d->tex < g->s->nt ? &g->s->t[d->tex] : NULL;

    return t != NULL ? bmap_grass_find(t->name) : NULL;
}

/* The hand-made grass that is pressed down where a Pokemon stands: the places (battle units), and a list of tiles for
 * each sheet. */
static void begin_made(Grow *g)
{
    float at[6][2];
    const int nat = battle_places(at);
    unsigned i;

    if (bmap_grass_count() == 0 || g->nd0 == 0) {
        return;
    }
    bmap_grass_press((const float (*)[2])at, nat);
    g->made = (GmBuf *)calloc(g->nd0, sizeof *g->made);
    if (g->made == NULL) {
        grass_lost(g->s, "the hand-made grass", 0);
        return;
    }
    for (i = 0; i < g->nd0 && getenv("BMAP_GRASS_LOG") != NULL; i++) {
        if (g->grass[i] && g->s->d[i].tex >= 0 && (unsigned)g->s->d[i].tex < g->s->nt) {
            fprintf(stderr, "bmap grass sheet %u: picture %s, kind %d\n", i, g->s->t[g->s->d[i].tex].name, made_kind(g, i) != NULL);
        }
    }
}

/* The three tufts of the map tile whose middle is (mx, mz), each two crossed cards along the map's diagonals, turned with
 * the map; `a`: the vertex their triangles are copied from. */
static void tufts_on(Grow *g, const BmapVertex *a, float mx, float mz)
{
    static const float spot[3][2] = { { -0.25f, -0.2f }, { 0.25f, -0.2f }, { 0.0f, 0.25f } };
    const float w = 0.3f * g->tile * 0.7071f, y = a->y, top = y + 0.5f * g->tile;
    const float way[2][2] = { { w * (g->ca - g->sa), w * (g->sa + g->ca) },     /* the map's (1, 1) way */
                              { w * (g->ca + g->sa), w * (g->sa - g->ca) } };   /* the map's (1, -1) way */
    int t, c;

    for (t = 0; t < 3 && g->nv + 12 <= g->s->nv + g->need; t++) {
        const float tmx = mx + spot[t][0] * 16.0f - g->s->place_x, tmz = mz + spot[t][1] * 16.0f - g->s->place_z;
        const float ox = PLACE_SX + g->pk * (g->ca * tmx - g->sa * tmz), oz = PLACE_SZ + g->pk * (g->sa * tmx + g->ca * tmz);

        for (c = 0; c < 2; c++) {
            const float x = way[c][0], z = way[c][1];
            const float q[4][3] = { { ox - x, y, oz - z }, { ox + x, y, oz + z }, { ox + x, top, oz + z }, { ox - x, top, oz - z } };

            quad(&g->s->v[g->nv], q, a);
            g->nv += 6;
        }
    }
}

/* The grass triangle at vertex j of draw i: the map tiles whose middles it covers, each given its grass once. */
static void grow_triangle(Grow *g, unsigned i, unsigned j, const BmapGrassKind *kind)
{
    const BmapVertex *v = &g->s->v[j];
    const unsigned char bit = kind != NULL ? 2u : 1u;   /* (a hand-made grass: each of a tile's sheets is built, the
                                                         * light top and the dark body) */
    float m[3][2], in_battle[3][2], x0, x1, z0, z1;
    int cx, cz, q;

    for (q = 0; q < 3; q++) {                           /* (in map units: the placement undone) */
        const float bx = (v[q].x - PLACE_SX) / g->pk, bz = (v[q].z - PLACE_SZ) / g->pk;

        m[q][0] = g->s->place_x + g->ca * bx + g->sa * bz;
        m[q][1] = g->s->place_z - g->sa * bx + g->ca * bz;
        in_battle[q][0] = v[q].x;
        in_battle[q][1] = v[q].z;
    }
    x0 = place_minf(m[0][0], place_minf(m[1][0], m[2][0]));
    x1 = place_maxf(m[0][0], place_maxf(m[1][0], m[2][0]));
    z0 = place_minf(m[0][1], place_minf(m[1][1], m[2][1]));
    z1 = place_maxf(m[0][1], place_maxf(m[1][1], m[2][1]));
    for (cx = (int)floorf(x0 / 16.0f); (float)cx * 16.0f <= x1; cx++) {
        for (cz = (int)floorf(z0 / 16.0f); (float)cz * 16.0f <= z1; cz++) {
            const float mx = ((float)cx + 0.5f) * 16.0f, mz = ((float)cz + 0.5f) * 16.0f;
            const int ux = cx - g->tx0 + TUFT_SPAN / 2, uz = cz - g->tz0 + TUFT_SPAN / 2;
            unsigned char *used;
            float at[2];

            if (!in_tri((const float (*)[2])m, mx, mz, 0.0f) || ux < 0 || uz < 0 || ux >= TUFT_SPAN || uz >= TUFT_SPAN) {
                continue;
            }
            used = &g->used[uz * TUFT_SPAN + ux];
            if (*used & bit) {
                continue;
            }
            *used |= bit;
            to_battle(g, mx, mz, at);                   /* (the way there and the way back agree) */
            g->tufts_ok += (unsigned)in_tri((const float (*)[2])in_battle, at[0], at[1], 1e-3f);
            g->tufts_all++;
            if (kind != NULL && grass_atlas(g->s, kind) != NULL) {
                gm_tile(&g->made[i], j, cx, cz, (uz / 4) * (TUFT_SPAN / 4 + 1) + ux / 4);
            } else {                                    /* (or a scene built without the atlas) */
                tufts_on(g, v, mx, mz);
            }
        }
    }
}

/* The grass sheets, one after the other: the tufts of each a draw of its own, its hand-made tiles listed. */
static void grow_sheets(Grow *g)
{
    unsigned i, j, q;

    for (i = 0; i < g->nd0; i++) {
        const BmapGrassKind *kind = g->made != NULL ? made_kind(g, i) : NULL;
        const unsigned first = g->s->d[i].first, end = first + g->s->d[i].count, start = g->nv;

        if (!g->grass[i]) {
            continue;
        }
        for (q = 0; kind != NULL && q < (unsigned)TUFT_SPAN * TUFT_SPAN; q++) {
            g->used[q] &= (unsigned char)~2u;           /* (a hand-made sheet begins: no tile is its own yet) */
        }
        for (j = first; j + 2 < end; j += 3) {
            if (g->mask == NULL || g->mask[j / 3]) {    /* (else: a rug, a path in the same draw) */
                grow_triangle(g, i, j, kind);
            }
        }
        if (g->nv > start) {
            BmapDraw n = g->s->d[i];

            n.first = start;
            n.count = g->nv - start;
            n.cull = 0;
            n.billboard = 0;
            n.grass = 1;
            g->s->d[g->nd++] = n;
        }
    }
}

/* All the room the hand-made grass takes, at once, to the vertex.  0: no memory; *nverts: how many it takes. */
static int made_room(Grow *g, GlCtx *gc, unsigned *nverts)
{
    static const float m1[2] = { 1.0f, 0.0f }, m2[2] = { 0.0f, 1.0f };
    BmapScene *s = g->s;
    unsigned nblocks = 0, nleaves = 0, i, k;
    BmapVertex *v;
    BmapDraw *d;

    *nverts = 0;
    for (i = 0; i < g->nd0; i++) {
        const GmBuf *b = &g->made[i];

        if (b->fail) {
            grass_lost(s, "the hand-made grass", 0);
        }
        if (b->n > 0u) {
            const BmapGrassKind *kind = made_kind(g, i);
            unsigned per[2] = { 0u, 0u };               /* (a tile's vertices and leaves) */

            qsort(b->tile, b->n, sizeof *b->tile, gm_tile_cmp);
            for (k = 0; k < b->n; k++) {
                nblocks += k == 0u || b->tile[k].key != b->tile[k - 1u].key;
            }
            bmap_grass_tile(kind, grass_atlas(s, kind), 0.0f, 0.0f, 0.0f, m1, m2, 1.0f, 0u, gl_count_emit, gl_count_leaf, per);
            *nverts += per[0] * b->n;
            nleaves += per[1] * b->n;
        }
    }
    gc->cap = s->nv + g->need;
    if (*nverts == 0u || s->grass_lost) {
        return 1;
    }
    v = (BmapVertex *)realloc(s->v, ((size_t)g->nv + *nverts) * sizeof *v);
    d = v != NULL ? (BmapDraw *)realloc(s->d, ((size_t)g->nd + nblocks) * sizeof *d) : NULL;
    s->leaf = d != NULL && nleaves > 0u ? (BmapLeaf *)malloc((size_t)nleaves * sizeof *s->leaf) : NULL;
    if (v != NULL) {
        s->v = v;
    }
    if (d != NULL) {
        s->d = d;
    }
    gc->cap = g->nv + *nverts;
    gc->lcap = nleaves;
    return d != NULL && (nleaves == 0u || s->leaf != NULL);
}

/* Sheet i's tiles of hand-made grass: a draw a block of 4 x 4 map tiles, so a renderer leaves out the blocks that are off
 * the screen. */
static void build_made(Grow *g, GlCtx *gc, unsigned i)
{
    BmapScene *s = g->s;
    const GmBuf *b = &g->made[i];
    const BmapGrassKind *kind = b->n > 0u ? made_kind(g, i) : NULL;
    const BmapTexture *at = grass_atlas(s, kind);
    const float way_x[2] = { g->pk * g->ca, g->pk * g->sa }, way_z[2] = { -g->pk * g->sa, g->pk * g->ca };
    const unsigned v_sheet = gc->n;
    BmapDraw n, *d = NULL;
    unsigned k, q;

    if (at == NULL) {
        return;
    }
    n = s->d[i];
    n.cull = 0;
    n.billboard = 0;
    n.grass = (unsigned char)bmap_grass_over(kind);
    n.tex = (int)(at - s->t);
    for (k = 0; k < b->n && !gc->fail; k++) {
        const GmTile *t = &b->tile[k];
        const unsigned v0 = gc->n, l0 = s->n_leaf;
        float mx = ((float)t->cx + 0.5f) * 16.0f, mz = ((float)t->cz + 0.5f) * 16.0f, p[2];

        /* (the bush at the feet: not for a kind that is pressed down there, its tile holds several) */
        if (!bmap_grass_parts(kind)) {
            grass_bush_place(s, g->ca, g->sa, g->pk, t->cx, t->cz, &mx, &mz);
        }
        to_battle(g, mx, mz, p);
        gc->src = &s->v[t->src];
        bmap_grass_tile(kind, at, p[0], gc->src->y, p[1], way_x, way_z, g->pk,
                        ((unsigned)(t->cx * 73856093) ^ (unsigned)(t->cz * 19349663)), gl_emit, gl_leaf, gc);
        if (gc->n == v0) {
            continue;                   /* (a kind with no pieces) */
        }
        if (k == 0u || t->key != b->tile[k - 1u].key) {         /* (a block begins) */
            n.first = v0;
            n.count = 0;
            n.leaf0 = l0;
            n.nleaf = 0;
            d = &s->d[g->nd++];
            *d = n;
        }
        d = &s->d[g->nd - 1u];
        d->count = gc->n - d->first;
        d->nleaf = s->n_leaf - d->leaf0;
        d->leafy = s->n_leaf > d->leaf0;
        for (q = l0; q < s->n_leaf; q++) {
            s->leaf[q].draw = g->nd - 1u;
        }
    }
    if (getenv("BMAP_GRASS_LOG") != NULL) {
        fprintf(stderr, "bmap grass draw %u: %u triangles on %u tiles, picture %s\n", i, (gc->n - v_sheet) / 3u, b->n,
                s->t[s->d[i].tex].name);
    }
}

static void finish_made(Grow *g)
{
    GlCtx gc;
    unsigned nverts, i;
    int room;

    memset(&gc, 0, sizeof gc);
    gc.s = g->s;
    gc.n = g->nv;
    room = made_room(g, &gc, &nverts);
    for (i = 0; room && i < g->nd0 && !gc.fail && !g->s->grass_lost; i++) {
        build_made(g, &gc, i);
    }
    if (gc.fail || !room) {
        grass_lost(g->s, "the hand-made grass", nverts);
    }
    g->nv = gc.n;
    for (i = 0; i < g->nd0; i++) {
        free(g->made[i].tile);
    }
    free(g->made);
}

/* The tufts, one set on each tile of the MAP that a grass triangle covers
 * (the map's own 16-unit tiles, found by undoing the placement: the tufts
 * of a patch stand at the same places of the map whatever the battle's
 * spot and angle): the same three tufts, the same height (`tile` is a
 * tile in battle units), on every tile, the whole grass picture on each;
 * the grass triangles are dropped after. */
void bmap_grass_grow_fixed(BmapScene *s, const unsigned char *grass, unsigned nd0, float tile)
{
    Grow g;
    unsigned i, j;

    memset(&g, 0, sizeof g);
    g.s = s;
    g.grass = grass;
    g.nd0 = nd0;
    g.mask = g_bmap_tmask;
    g.ca = cosf(s->place_a);
    g.sa = sinf(s->place_a);
    g.pk = s->place_k > 0.0f ? s->place_k : tile / 16.0f;
    g.tile = tile;
    g.tx0 = (int)floorf(s->place_x / 16.0f);
    g.tz0 = (int)floorf(s->place_z / 16.0f);
    free(s->leaf);                      /* (the leaves of an earlier placement) */
    s->leaf = NULL;
    s->n_leaf = 0u;
    s->grass_lost = 0;

    make_room(&g);
    g.nv = s->nv;
    g.nd = s->nd;
    begin_made(&g);
    if (g.used != NULL) {
        grow_sheets(&g);
    }
    free(g.used);
    if (g.made != NULL) {
        finish_made(&g);
    }
    if (getenv("BMAP_TUFT_LOG") != NULL) {
        fprintf(stderr, "tufts: %u tiles, %u of them in their triangle in battle space; place %.0f %.0f angle %.0f\n", g.tufts_all,
                g.tufts_ok, (double)s->place_x, (double)s->place_z, (double)(s->place_a * 57.29578f));
    }
    /* the grass triangles folded to nothing: the tufts stand in their place, the rest of the draw stays */
    for (i = 0; i < nd0; i++) {
        for (j = s->d[i].first; grass[i] && j + 2 < s->d[i].first + s->d[i].count; j += 3) {
            if (g.mask == NULL || g.mask[j / 3]) {
                s->v[j + 1] = s->v[j];
                s->v[j + 2] = s->v[j];
            }
        }
    }
    s->nv = g.nv;
    s->nd = g.nd;
}

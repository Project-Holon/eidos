/*
 * engine/world/map/repair/coast.c -- the far coast: the sea where the grid holds
 * nothing, cliffs under far ground whose edge hangs open, and the sea's sheet
 * carried on to the horizon.
 */

#include "../map.h"

/*
 * The far coast closed.
 *
 * The map is a grid of cells 32 tiles (512 units) wide.  A cell of open sea is one sheet of water over its bed; a
 * cell of forest between places is one square of ground with trees on it; some cells hold nothing at all.  The
 * field's steep camera never looks across them.  A battle's low camera on an island does: it sees the sea end at a
 * cell's border, the sky through the cell that holds nothing, and beyond it a square of forest that hangs in the
 * air, 27 units over the water, with no side.  So, for a scene with a sea (the level see-through water that covers
 * the most ground, and the bed that covers the most under it):
 *   - where a sheet of water (and its bed) ends on the whole side of a cell and the next cell holds no level
 *     ground or water at all, the same sheet goes on over that cell, laid on as bmap_extend_sea lays it, cell after cell;
 *   - where far ground (TriTag.far: beyond the battle's own reach) over the sea's height has an edge on a cell's
 *     border and nothing level lies beside it across the border within 2 units of its height, it gets a cliff: from
 *     the edge down, in the map's own cliff pictures (the rim gake1_1 on the top 4 units, the rock gake01a under
 *     it in rows 12 high, of the picture's solid rows only: its last rows are a ragged see-through edge), 0.86
 *     as bright as the ground, seen from both sides.  The land keeps its levels: with lower solid ground beside
 *     it the cliff is that step's own, ends on that ground and stands upright on the border (the lower level's
 *     trees stand to the border: a leaning cliff would bury them); with the sea or nothing beside it the cliff
 *     goes down to the sea's bed and leans out as the map's own cliffs do (the rim 8 out, the rock 0.8 out a
 *     unit down), and where such a stretch ends it is closed: a mitre at an outer corner of the ground, else a
 *     face under the corner.  A map without those two pictures gets none.  Only the ground itself gets one,
 *     and only ground counts beside it: a level sheet whose picture is a cut-out (a tree's flat layers of
 *     leaves, a patch laid on the ground) is not ground, nor is a see-through one that is no water (a shadow).
 * Only the map's own mesh (object 0) counts and changes.  BMAP_NO_COAST: the scene as the map has it.
 */
#define COAST_CELL 512.0f
#define COAST_RIM 4.0f              /* a cliff's rim: the top of the side, map units */
#define COAST_RIM_OUT 8.0f          /* ... and how far it leans out (the map's own rims: 4 down, 8 out) */
#define COAST_ROW 12.0f             /* a row of the cliff's rock, map units down */
#define COAST_LEAN 0.8f             /* the rock leans out this far a unit down (the map's own: 10 down, 8 out) */

/* A stretch of far ground's edge that hangs open: along z at x = c (along_z) or along x at z = c, from t0 to t1,
 * at the height y; out: the way out of the ground, +1 or -1 along the other axis. */
typedef struct {
    int along_z;
    float c, t0, t1, y, out;
    float bottom;               /* where its cliff ends: the lower ground beside it, or the sea's bed */
    int upright;                /* a step down to lower ground: the cliff stands on the border */
    BmapVertex ref;
    TriTag tag;
} CoastSide;

typedef struct {
    Ctx *c;
    size_t ntri;                /* the map's own triangles */
    float sea_y, bed_y;         /* the sea's height, and its bed's */
    float lo[2], hi[2];         /* what is level, x and z */
    int gx0, gz0, gw, gh;       /* the grid over it */
    unsigned char *cov;         /* a cell holds level ground or water                */
    unsigned char *fill;        /* this step's sea in it: 1 the water, 2 the bed     */
    unsigned *start, *idx;      /* a cell's level triangles                          */
    unsigned char *cut;         /* by texture: the picture is a cut-out              */
    int rock, rim;              /* the cliff's two pictures, or -1                   */
    float rock_v;               /* how much of the rock's picture is solid rows      */
    CoastSide *sd;              /* the open stretches                                */
    size_t nsd, sdcap;
    unsigned made_sea, made_side;       /* triangles made */
} Coast;

static int coast_cell(const Coast *g, float x, float z)
{
    const int cx = (int)floorf(x / COAST_CELL) - g->gx0, cz = (int)floorf(z / COAST_CELL) - g->gz0;

    return cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh ? -1 : cz * g->gw + cx;
}

static int coast_on_border(float t)
{
    return fabsf(t / COAST_CELL - roundf(t / COAST_CELL)) * COAST_CELL < 0.5f;
}

/* Is texture `tex` a cut-out: has it see-through pixels? */
static int coast_cut(const Coast *g, int tex)
{
    return tex >= 0 && (size_t)tex < (size_t)g->c->ntex && g->cut[tex];
}

static int coast_water(const TriTag *t)
{
    return t->translucent && t->alpha < 31u;
}

/* The ground of cell `cell` under (x, z): its highest solid level surface no higher than y + 2.  A level sheet whose
 * picture is a cut-out (`cut`: a tree's flat layers of leaves, a patch laid on the ground) is no ground; nor is a
 * see-through picture that is no water (a tree's shadow).  *water: water (a see-through sheet with a material alpha
 * under 31, as the loader tells water) lies over that ground there, or there is water and no ground (*found is then
 * the water's height).  0: nothing there. */
static int coast_below(const Coast *g, int cell, float x, float z, float y, float *found, int *water)
{
    const Ctx *c = g->c;
    unsigned k;
    int solid = 0, wet = 0;
    float sy = 0.0f, wy = 0.0f;

    for (k = g->start[cell]; k < g->start[cell + 1]; k++) {
        const size_t i = g->idx[k];
        const BmapVertex *v = &c->v[i * 3u];
        const float d = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
        const float w1 = ((x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (z - v[0].z)) / d;
        const float w2 = ((v[1].x - v[0].x) * (z - v[0].z) - (x - v[0].x) * (v[1].z - v[0].z)) / d;

        if (w1 < -1e-4f || w2 < -1e-4f || w1 + w2 > 1.0001f || v[0].y > y + 2.0f) {
            continue;
        }
        if (c->tag[i].translucent) {
            if (c->tag[i].alpha < 31u && (!wet || v[0].y > wy)) {
                wy = v[0].y;
                wet = 1;
            }
        } else if (!coast_cut(g, c->tag[i].tex) && (!solid || v[0].y > sy)) {
            sy = v[0].y;
            solid = 1;
        }
    }
    *found = solid ? sy : wy;
    *water = wet && (!solid || wy > sy);
    return solid || wet;
}

static void coast_box(Coast *g, const BmapVertex v[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        g->lo[0] = fminf(g->lo[0], v[k].x);
        g->hi[0] = fmaxf(g->hi[0], v[k].x);
        g->lo[1] = fminf(g->lo[1], v[k].z);
        g->hi[1] = fmaxf(g->hi[1], v[k].z);
    }
}

#define COAST_HEIGHTS 64

/* The height at which the most level ground lies: of the water, or (`bed`) of the solid ground under the sea.  0: none. */
static int coast_height(Coast *g, int bed, float *y)
{
    const Ctx *c = g->c;
    float at[COAST_HEIGHTS], area[COAST_HEIGHTS], best = 0.0f;
    unsigned n = 0, k;
    size_t i;

    for (i = 0; i < g->ntri; i++) {
        const BmapVertex *v = &c->v[i * 3u];

        if (!coast_level(c, i) || (bed ? c->tag[i].translucent || v[0].y >= g->sea_y - 0.01f || g->sea_y - v[0].y > WATER_MAX
                                       : !coast_water(&c->tag[i]))) {
            continue;
        }
        for (k = 0; k < n && fabsf(at[k] - v[0].y) > 0.01f; k++) {
        }
        if (k == n && n < COAST_HEIGHTS) {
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

/* The cells a level triangle's box touches, put to `g`: counted (pass 0), then listed. */
static void coast_bin(Coast *g, size_t i, int pass)
{
    const BmapVertex *v = &g->c->v[i * 3u];
    const int x0 = (int)floorf((fminf(v[0].x, fminf(v[1].x, v[2].x)) + 1.0f) / COAST_CELL) - g->gx0;
    const int x1 = (int)floorf((fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) - 1.0f) / COAST_CELL) - g->gx0;
    const int z0 = (int)floorf((fminf(v[0].z, fminf(v[1].z, v[2].z)) + 1.0f) / COAST_CELL) - g->gz0;
    const int z1 = (int)floorf((fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) - 1.0f) / COAST_CELL) - g->gz0;
    int x, z;

    for (z = z0 < 0 ? 0 : z0; z <= z1 && z < g->gh; z++) {
        for (x = x0 < 0 ? 0 : x0; x <= x1 && x < g->gw; x++) {
            const int cell = z * g->gw + x;

            g->cov[cell] = 1;
            if (pass == 0) {
                g->start[cell + 1]++;
            } else {
                g->idx[g->start[cell]++] = (unsigned)i;
            }
        }
    }
}

/* The grid over everything level of the map's own mesh.  1: made; 0: there is none to make; -1: no memory. */
static int coast_grid(Coast *g)
{
    int cells, pass, k;
    size_t i;

    g->lo[0] = g->lo[1] = 1e30f;
    g->hi[0] = g->hi[1] = -1e30f;
    for (i = 0; i < g->ntri; i++) {
        if (coast_level(g->c, i)) {
            coast_box(g, &g->c->v[i * 3u]);
        }
    }
    g->gx0 = (int)floorf(g->lo[0] / COAST_CELL);
    g->gz0 = (int)floorf(g->lo[1] / COAST_CELL);
    g->gw = (int)ceilf(g->hi[0] / COAST_CELL) - g->gx0;
    g->gh = (int)ceilf(g->hi[1] / COAST_CELL) - g->gz0;
    cells = g->gw * g->gh;
    if (g->gw <= 0 || g->gh <= 0 || cells > 16384) {
        return 0;
    }
    g->cov = (unsigned char *)calloc((size_t)cells, 1);
    g->fill = (unsigned char *)calloc((size_t)cells, 1);
    g->start = (unsigned *)calloc((size_t)cells + 2u, sizeof *g->start);
    if (g->cov == NULL || g->fill == NULL || g->start == NULL) {
        return -1;
    }
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < g->ntri; i++) {
            if (coast_level(g->c, i)) {
                coast_bin(g, i, pass);
            }
        }
        if (pass == 0) {
            for (k = 0; k < cells; k++) {
                g->start[k + 1] += g->start[k];
            }
            g->idx = (unsigned *)malloc(((size_t)g->start[cells] + 1u) * sizeof *g->idx);
            if (g->idx == NULL) {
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

/* Edge e of a level triangle, when it lies on the cells' borders. */
typedef struct {
    BmapVertex p;                       /* its first corner */
    int along_z;                        /* it runs along z, else along x */
    float a0, a1;                       /* from where to where */
    float out;                          /* the way out of the triangle along the other axis: 1 or -1 */
} CoastEdge;

static int coast_edge(const BmapVertex v[3], int e, CoastEdge *g)
{
    const BmapVertex *p = &v[e], *q = &v[(e + 1) % 3], *r = &v[(e + 2) % 3];
    const int along_x = fabsf(p->z - q->z) < 0.01f && coast_on_border(p->z);

    g->p = *p;
    g->along_z = fabsf(p->x - q->x) < 0.01f && coast_on_border(p->x);
    g->a0 = g->along_z ? fminf(p->z, q->z) : fminf(p->x, q->x);
    g->a1 = g->along_z ? fmaxf(p->z, q->z) : fmaxf(p->x, q->x);
    g->out = (g->along_z ? r->x < p->x : r->z < p->z) ? 1.0f : -1.0f;
    return g->along_z || along_x;
}

/* The two triangles of the four corners cn, round their edge; facing as `ny` (0: in their order). */
static int coast_quad(Ctx *c, const BmapVertex cn[4], const TriTag *tag, float ny)
{
    int tri, q, rc = 0;

    for (tri = 0; tri < 2 && rc == 0; tri++) {
        BmapVertex v[3];
        float p[3][3], e1x, e1z, e2x, e2z;

        v[0] = cn[0];
        v[1] = tri == 0 ? cn[1] : cn[2];
        v[2] = tri == 0 ? cn[2] : cn[3];
        e1x = v[1].x - v[0].x; e1z = v[1].z - v[0].z;
        e2x = v[2].x - v[0].x; e2z = v[2].z - v[0].z;
        if ((e1z * e2x - e1x * e2z) * ny < 0.0f) {
            const BmapVertex w = v[1];

            v[1] = v[2];
            v[2] = w;
        }
        for (q = 0; q < 3; q++) {
            p[q][0] = v[q].x;
            p[q][1] = v[q].y;
            p[q][2] = v[q].z;
        }
        rc = bmap_add_tri(c, v, tag, (const float (*)[3])p, 0, 0);
    }
    return rc;
}

/* The sheet v (the sea's, or its bed's: bit `kind`) goes on over the cell beyond the border from s0 on, when that cell
 * holds nothing and has no such sheet yet; the texture goes on as the triangle lays it, facing as the sheet it continues.
 * 1: laid; -1: no memory. */
static int fill_cell(Coast *g, const BmapVertex v[3], const TriTag *tag, unsigned kind, const CoastEdge *ed, float s0)
{
    const float ax = v[1].x - v[0].x, az = v[1].z - v[0].z, bx = v[2].x - v[0].x, bz = v[2].z - v[0].z;
    const float det = ax * bz - bx * az;
    BmapVertex cn[4];
    int cell, k;

    for (k = 0; k < 4; k++) {           /* (the cell's square: on the border, then across it) */
        const float t = k == 0 || k == 3 ? s0 : s0 + COAST_CELL, across = k < 2 ? 0.0f : ed->out * COAST_CELL;
        float dx, dz, s1, s2;

        cn[k] = ed->p;
        cn[k].x = ed->along_z ? ed->p.x + across : t;
        cn[k].z = ed->along_z ? t : ed->p.z + across;
        dx = cn[k].x - v[0].x;
        dz = cn[k].z - v[0].z;
        s1 = (dx * bz - bx * dz) / det;
        s2 = (ax * dz - dx * az) / det;
        cn[k].u = v[0].u + s1 * (v[1].u - v[0].u) + s2 * (v[2].u - v[0].u);
        cn[k].v = v[0].v + s1 * (v[1].v - v[0].v) + s2 * (v[2].v - v[0].v);
    }
    cell = coast_cell(g, 0.5f * (cn[0].x + cn[2].x), 0.5f * (cn[0].z + cn[2].z));
    if (cell < 0 || g->cov[cell] || (g->fill[cell] & kind) != 0) {
        return 0;
    }
    g->fill[cell] |= (unsigned char)kind;
    g->made_sea += 2u;
    return coast_quad(g->c, cn, tag, az * bx - ax * bz) == 0 ? 1 : -1;
}

/* The sea into the cells that hold nothing, cell after cell. */
static int lay_sea(Coast *g)
{
    int pass, any = 1, e, rc;

    for (pass = 0; pass < 32 && any; pass++) {
        const size_t n = g->c->ntag;
        size_t i;

        any = 0;
        for (i = 0; i < n; i++) {
            const TriTag tag = g->c->tag[i];
            const int water = coast_water(&tag);
            BmapVertex v[3];

            memcpy(v, &g->c->v[i * 3u], sizeof v);
            if (!coast_level(g->c, i) || (water ? fabsf(v[0].y - g->sea_y) > 0.01f
                                                : tag.translucent || fabsf(v[0].y - g->bed_y) > 0.01f || g->bed_y >= g->sea_y)) {
                continue;               /* (the sea's own sheet and its bed only) */
            }
            for (e = 0; e < 3; e++) {
                CoastEdge ed;
                float s0;

                if (!coast_edge(v, e, &ed)) {
                    continue;
                }
                /* (the edge cell by cell: a sheet of open sea is often one square over several cells) */
                for (s0 = floorf((ed.a0 + 0.5f) / COAST_CELL) * COAST_CELL; s0 + COAST_CELL <= ed.a1 + 0.5f; s0 += COAST_CELL) {
                    rc = s0 < ed.a0 - 0.5f ? 0 : fill_cell(g, v, &tag, water ? 1u : 2u, &ed, s0);
                    if (rc < 0) {
                        return -1;
                    }
                    any |= rc;
                }
            }
        }
    }
    return 0;
}

/* The cliff's two pictures, and how many of the rock's rows are solid (its last are a ragged, see-through edge); which
 * pictures are cut-outs.  -1: no memory. */
static int read_pictures(Coast *g)
{
    const Ctx *c = g->c;
    size_t k;

    g->rock = g->rim = -1;
    g->cut = (unsigned char *)calloc((size_t)(c->ntex > 0 ? c->ntex : 1), 1);
    if (g->cut == NULL) {
        return -1;
    }
    for (k = 0; k < (size_t)c->ntex; k++) {
        const BmapTexture *tx = &c->tex[k];
        long q, n = tx->rgba != NULL ? (long)tx->w * tx->h : 0;

        for (q = 0; q < n && tx->rgba[(size_t)q * 4u + 3u] >= 128; q++) {
        }
        g->cut[k] = q < n;
        if (g->rock < 0 && strcmp(tx->name, "gake01a") == 0) {
            g->rock = (int)k;
            g->rock_v = n > 0 ? (float)(q / tx->w) / (float)tx->h : 0.0f;
        }
        if (g->rim < 0 && strcmp(tx->name, "gake1_1") == 0) {
            g->rim = (int)k;
        }
    }
    return 0;
}

/* The stretch t0..t1 of a far ground's edge, when it hangs open.  -1: no memory. */
static int open_side(Coast *g, const CoastEdge *ed, float t0, float t1, const TriTag *tag)
{
    const BmapVertex *p = &ed->p;
    const float tm = 0.5f * (t0 + t1), x = ed->along_z ? p->x + ed->out : tm, z = ed->along_z ? tm : p->z + ed->out;
    const int cell = coast_cell(g, x, z);
    float found = 0.0f;
    int water = 0, hit, step;
    CoastSide *s;

    if (cell < 0) {
        return 0;                       /* (the edge of everything loaded) */
    }
    hit = coast_below(g, cell, x, z, p->y, &found, &water);
    if ((hit && !water && fabsf(found - p->y) <= 2.0f) || p->y - g->bed_y < 2.0f) {
        return 0;                       /* (the ground goes on across the border) */
    }
    s = (CoastSide *)grow(g->sd, &g->sdcap, g->nsd, sizeof *s);
    if (s == NULL) {
        return -1;
    }
    g->sd = s;
    s += g->nsd++;
    /* (lower solid ground beside it: the step's own cliff, down to that ground; the sea or nothing: down to the bed) */
    step = hit && !water && found > g->bed_y + 0.5f;
    s->along_z = ed->along_z;
    s->c = ed->along_z ? p->x : p->z;
    s->t0 = t0;
    s->t1 = t1;
    s->y = p->y;
    s->out = ed->out;
    s->bottom = step ? found : g->bed_y;
    s->upright = step;
    s->ref = *p;
    s->tag = *tag;
    return 0;
}

/* Far ground's open edges on the cells' borders, cell by cell.  (the ground only: no cut-out picture, as coast_below tells
 * ground) */
static int find_sides(Coast *g)
{
    const Ctx *c = g->c;
    size_t i;
    int e;

    for (i = 0; i < g->ntri; i++) {
        const TriTag *tag = &c->tag[i];
        const BmapVertex *v = &c->v[i * 3u];

        if (!tag->far || tag->translucent || !coast_level(c, i) || v->y < g->sea_y + 2.0f || coast_cut(g, tag->tex)) {
            continue;
        }
        for (e = 0; e < 3; e++) {
            CoastEdge ed;
            float s0;

            if (!coast_edge(v, e, &ed)) {
                continue;
            }
            for (s0 = floorf((ed.a0 + 0.5f) / COAST_CELL) * COAST_CELL; s0 < ed.a1 - 0.5f; s0 += COAST_CELL) {
                const float t0 = fmaxf(ed.a0, s0), t1 = fminf(ed.a1, s0 + COAST_CELL);

                if (t1 - t0 >= 1.0f && open_side(g, &ed, t0, t1, tag) != 0) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

#define COAST_STEPS 38

/* A slope's steps: how far down and how far out each begins, the rim first, then the rock's rows. */
typedef struct {
    int n;
    float down[COAST_STEPS + 2], out[COAST_STEPS + 2];
} CoastSlope;

static void slope_of(const CoastSide *s, CoastSlope *sl)
{
    sl->down[0] = sl->out[0] = 0.0f;
    sl->down[1] = fminf(COAST_RIM, s->y - s->bottom);
    sl->out[1] = s->upright ? 0.0f : COAST_RIM_OUT * sl->down[1] / COAST_RIM;
    for (sl->n = 1; s->y - sl->down[sl->n] > s->bottom + 0.25f && sl->n < COAST_STEPS; sl->n++) {
        const float d = fminf(COAST_ROW, s->y - sl->down[sl->n] - s->bottom);

        sl->down[sl->n + 1] = sl->down[sl->n] + d;
        sl->out[sl->n + 1] = sl->out[sl->n] + (s->upright ? 0.0f : COAST_LEAN * d);
    }
}

/* What a stretch's end needs: end -1 at t0, 1 at t1. */
enum { END_CAP, END_MITRE, END_NONE };  /* a face under the corner; a mitre (an outer corner of the ground); nothing */

static int end_kind(const Coast *g, const CoastSide *s, int end)
{
    const float at = end < 0 ? s->t0 : s->t1;
    size_t k;

    for (k = 0; k < g->nsd; k++) {
        const CoastSide *o = &g->sd[k];

        if (o == s || fabsf(o->y - s->y) > 0.01f || o->upright) {
            continue;
        }
        if (o->along_z == s->along_z && fabsf(o->c - s->c) < 0.5f && o->out == s->out && fabsf((end < 0 ? o->t1 : o->t0) - at) < 0.5f) {
            return END_NONE;            /* (the stretch goes on) */
        }
        if (o->along_z != s->along_z && fabsf(o->c - at) < 0.5f && o->out == (float)end
            && fabsf((s->out > 0.0f ? o->t1 : o->t0) - s->c) < 0.5f) {
            return END_MITRE;
        }
    }
    return END_CAP;
}

/* Step j of a stretch's slope: the stretch itself (end 0), or one of its ends. */
static int lay_step(Coast *g, const CoastSide *s, const CoastSlope *sl, int j, int end, int kind)
{
    const float at = end < 0 ? s->t0 : s->t1, away = (float)end, across = j == 0 ? 16.0f : 24.0f;
    TriTag tag = s->tag;
    BmapVertex cn[4];
    int k;

    tag.tex = j == 0 ? g->rim : g->rock;
    tag.alpha = 31;
    tag.translucent = 0;
    tag.cull = 0;
    tag.uvanim = 0;
    for (k = 0; k < 4; k++) {
        /* (the stretch: its two ends at this step, then at the next; an end: the slope's end and the point beside it, under
         * the corner or, for a mitre, out along the border, likewise) */
        const int lower = k >= 2, second = k == 1 || k == 2;
        const float o = sl->out[j + lower];
        float t, off = o, u;

        if (end == 0) {
            t = u = second ? s->t1 : s->t0;
        } else {
            t = u = second && kind == END_MITRE ? at + away * o : at;
            if (second && kind == END_CAP) {
                off = 0.0f;
                u = at - away * o;
            }
        }
        cn[k] = s->ref;
        cn[k].x = s->along_z ? s->c + s->out * off : t;
        cn[k].z = s->along_z ? t : s->c + s->out * off;
        cn[k].y = s->y - sl->down[j + lower];
        cn[k].u = u / across;
        cn[k].v = !lower ? 0.0f : j == 0 ? 1.0f : g->rock_v * (sl->down[j + 1] - sl->down[j]) / COAST_ROW;
        cn[k].r = (unsigned char)(cn[k].r * 0.86f);
        cn[k].g = (unsigned char)(cn[k].g * 0.86f);
        cn[k].b = (unsigned char)(cn[k].b * 0.86f);
    }
    g->made_side += 2u;
    return coast_quad(g->c, cn, &tag, 0.0f);
}

/* Each open stretch its slope, its two ends closed (an upright cliff has none to close). */
static int lay_cliffs(Coast *g)
{
    size_t i;
    int end, j;

    for (i = 0; i < g->nsd; i++) {
        const CoastSide *s = &g->sd[i];
        CoastSlope sl;

        slope_of(s, &sl);
        for (end = -1; end <= 1; end++) {
            const int kind = end == 0 ? END_CAP : s->upright ? END_NONE : end_kind(g, s, end);

            for (j = 0; j < sl.n && kind != END_NONE; j++) {
                if (lay_step(g, s, &sl, j, end, kind) != 0) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

int bmap_close_coast(Ctx *c)
{
    Coast g;
    int rc;

    memset(&g, 0, sizeof g);
    g.c = c;
    g.ntri = c->ntag;
    if (getenv("BMAP_NO_COAST") != NULL || !coast_height(&g, 0, &g.sea_y)) {
        return 0;                       /* (no sea: nothing to close) */
    }
    if (!coast_height(&g, 1, &g.bed_y)) {
        g.bed_y = g.sea_y;
    }
    rc = coast_grid(&g);
    if (rc > 0) {
        rc = lay_sea(&g) == 0 && read_pictures(&g) == 0 ? 0 : -1;
        if (rc == 0 && g.rock >= 0 && g.rim >= 0 && g.rock_v > 0.2f) {
            rc = find_sides(&g) == 0 && lay_cliffs(&g) == 0 ? 0 : -1;
        }
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: coast: the sea at %.1f over its bed at %.1f; %u triangles of sea into cells that hold nothing, %u of sides under far ground\n",
                    (double)g.sea_y, (double)g.bed_y, g.made_sea, g.made_side);
        }
    }
    free(g.sd);
    free(g.cut);
    free(g.cov);
    free(g.fill);
    free(g.start);
    free(g.idx);
    return rc;
}

/*
 * The sea goes on past the map's edge.
 *
 * A map ends where its model ends: the pier's sea is one sheet 61 by 65
 * tiles, and beyond it there is nothing.  The field's steep camera never
 * sees that edge; the battle's low camera does.  So where water lies on the
 * edge of everything loaded (the scene's box), it is continued outward, far
 * past what a battle camera sees: the same surface at the same height, with
 * the same texture laid on as it was (so it joins without a seam and moves
 * with the map's own water), and the bed under it the same way (the
 * surface is see-through: without its bed the far sea had another colour).
 *
 * Water is what the loader already takes for water: a level see-through
 * sheet (material alpha under 31).  The bed is whatever has a level edge on
 * the same stretch of the box's side, up to WATER_MAX under the surface.
 * Land on the box's side is left as it is.  At a corner of the box with
 * water on both sides the two strips meet along the diagonal.
 */
#define SEA_REACH 8192.0f           /* map units past the edge: 512 tiles */

typedef struct { int side; float a, b, y; } SeaEdge;    /* a stretch of water on a side of the box */

/* The side of the box the edge (p, q) lies on: 0 west, 1 east, 2 north, 3 south; -1 none. */
static int sea_side(const BmapVertex *p, const BmapVertex *q, const float lo[2], const float hi[2])
{
    const float e = 0.5f;

    if (fabsf(p->x - lo[0]) < e && fabsf(q->x - lo[0]) < e) return 0;
    if (fabsf(p->x - hi[0]) < e && fabsf(q->x - hi[0]) < e) return 1;
    if (fabsf(p->z - lo[1]) < e && fabsf(q->z - lo[1]) < e) return 2;
    if (fabsf(p->z - hi[1]) < e && fabsf(q->z - hi[1]) < e) return 3;
    return -1;
}

/* Is the point t of a side under (or on: dy 0) a stretch of water of that side? */
static int sea_over(const SeaEdge *se, size_t n, int side, float t, float y, float dy)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (se[i].side == side && t >= se[i].a - 1.0f && t <= se[i].b + 1.0f && se[i].y - y >= -0.01f && se[i].y - y <= dy) {
            return 1;
        }
    }
    return 0;
}

int bmap_extend_sea(Ctx *c)
{
    size_t ntri = c->ntag, i, nse = 0, cap = 0, made = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    SeaEdge *se = NULL;
    int e, rc = 0;

    for (i = 0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        lo[0] = fminf(lo[0], v->x); hi[0] = fmaxf(hi[0], v->x);
        lo[1] = fminf(lo[1], v->z); hi[1] = fmaxf(hi[1], v->z);
    }
    /* the water on the box's sides */
    for (i = 0; i < ntri; i++) {
        const TriTag *t = &c->tag[i];
        const BmapVertex *v = &c->v[i * 3u];

        if (t->bb != 0 || !t->translucent || t->alpha >= 31u || fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f) {
            continue;
        }
        for (e = 0; e < 3; e++) {
            const BmapVertex *p = &v[e], *q = &v[(e + 1) % 3];
            int side = sea_side(p, q, lo, hi);
            SeaEdge *ns;

            if (side < 0) {
                continue;
            }
            ns = (SeaEdge *)grow(se, &cap, nse + 1u, sizeof *ns);
            if (ns == NULL) {
                free(se);
                return -1;
            }
            se = ns;
            se[nse].side = side;
            se[nse].a = side < 2 ? fminf(p->z, q->z) : fminf(p->x, q->x);
            se[nse].b = side < 2 ? fmaxf(p->z, q->z) : fmaxf(p->x, q->x);
            se[nse].y = p->y;
            nse++;
        }
    }
    /* every level edge on those stretches goes on outward: the water's own, and the bed's under it */
    for (i = 0; i < ntri && nse > 0 && rc == 0; i++) {
        TriTag tag = c->tag[i];
        BmapVertex v[3];
        int water;
        float det, ax, az, bx, bz, ny;

        memcpy(v, &c->v[i * 3u], sizeof v);
        if (tag.bb != 0) {
            continue;
        }
        water = tag.translucent && tag.alpha < 31u && fabsf(v[1].y - v[0].y) <= 0.01f && fabsf(v[2].y - v[0].y) <= 0.01f;
        if (!water && tag.translucent) {
            continue;               /* (a mist sheet, a light: not a bed) */
        }
        ax = v[1].x - v[0].x; az = v[1].z - v[0].z;
        bx = v[2].x - v[0].x; bz = v[2].z - v[0].z;
        det = ax * bz - bx * az;
        if (fabsf(det) < 1e-4f) {
            continue;               /* upright: no place on the ground to lay its texture by */
        }
        ny = az * bx - ax * bz;     /* the way it faces (its normal's height) */
        for (e = 0; e < 3 && rc == 0; e++) {
            BmapVertex p = v[e], q = v[(e + 1) % 3], bv[3], far_p, far_q;
            int side = sea_side(&p, &q, lo, hi), k, tri;
            float tp, tq, out[2] = { 0.0f, 0.0f }, wp[3][3];

            if (side < 0 || fabsf(p.y - q.y) > 0.01f) {
                continue;
            }
            tp = side < 2 ? p.z : p.x;
            tq = side < 2 ? q.z : q.x;
            if (!sea_over(se, nse, side, 0.5f * (tp + tq), p.y, water ? 0.01f : WATER_MAX)) {
                continue;
            }
            out[side < 2 ? 0 : 1] = side == 0 || side == 2 ? -SEA_REACH : SEA_REACH;
            far_p = p;
            far_q = q;
            far_p.x += out[0]; far_p.z += out[1];
            far_q.x += out[0]; far_q.z += out[1];
            /* an end at a corner of the box, with water on the other side there too: the far point goes
             * out both ways (the strip of the other side does the same and meets this one on the diagonal) */
            for (k = 0; k < 2; k++) {
                BmapVertex *end = k == 0 ? &p : &q, *far_end = k == 0 ? &far_p : &far_q;
                float t = side < 2 ? end->z : end->x;
                int lo_c = fabsf(t - lo[side < 2 ? 1 : 0]) < 0.5f, hi_c = fabsf(t - hi[side < 2 ? 1 : 0]) < 0.5f;
                int other = side < 2 ? (lo_c ? 2 : 3) : (lo_c ? 0 : 1);

                if ((lo_c || hi_c) && sea_over(se, nse, other, side < 2 ? end->x : end->z, end->y, water ? 0.01f : WATER_MAX)) {
                    if (side < 2) {
                        far_end->z += lo_c ? -SEA_REACH : SEA_REACH;
                    } else {
                        far_end->x += lo_c ? -SEA_REACH : SEA_REACH;
                    }
                }
            }
            /* the texture goes on as the triangle lays it: its place is linear over the ground */
            for (k = 0; k < 2; k++) {
                BmapVertex *f = k == 0 ? &far_p : &far_q;
                float dx = f->x - v[0].x, dz = f->z - v[0].z;
                float s1 = (dx * bz - bx * dz) / det, s2 = (ax * dz - dx * az) / det;

                f->u = v[0].u + s1 * (v[1].u - v[0].u) + s2 * (v[2].u - v[0].u);
                f->v = v[0].v + s1 * (v[1].v - v[0].v) + s2 * (v[2].v - v[0].v);
            }
            for (tri = 0; tri < 2 && rc == 0; tri++) {
                float e1x, e1z, e2x, e2z;

                if (tri == 0) {
                    bv[0] = p; bv[1] = q; bv[2] = far_q;
                } else {
                    bv[0] = p; bv[1] = far_q; bv[2] = far_p;
                }
                e1x = bv[1].x - bv[0].x; e1z = bv[1].z - bv[0].z;
                e2x = bv[2].x - bv[0].x; e2z = bv[2].z - bv[0].z;
                if ((e1z * e2x - e1x * e2z) * ny < 0.0f) {      /* facing as the triangle it continues */
                    BmapVertex sw = bv[1];

                    bv[1] = bv[2];
                    bv[2] = sw;
                }
                for (k = 0; k < 3; k++) {
                    wp[k][0] = bv[k].x; wp[k][1] = bv[k].y; wp[k][2] = bv[k].z;
                }
                rc = bmap_add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0);
                made++;
            }
        }
    }
    free(se);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: sea: %u stretches of water on the map's edge, %u triangles added\n", (unsigned)nse, (unsigned)made);
    }
    return rc;
}

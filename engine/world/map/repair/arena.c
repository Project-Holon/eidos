/*
 * engine/world/map/repair/arena.c -- the stands all round the arena of the
 * Pokemon World Tournament.
 */

#include "../map.h"

/* The arena is made for the field's camera, which stands on its south side: there the map ends in a strip of floor with
 * a crowd drawn from behind, and nothing over it.  A battle's camera turns round the ring and looked into the void there;
 * and the spectators of every side are flat pictures that face south, a row of spikes seen along the row.  The room is
 * finished with its own pieces:
 *   - every spectator is a card of its own, 32 wide, and stands with its face to the middle of the ring;
 *   - the crowd drawn from behind goes, and the north side's rows stand in its place;
 *   - behind them the west stand goes on as a south stand: its wall, the wall of its upper tier and the crowds of the
 *     two tiers, black at both corners as the side walls are there.
 * All in the arena's own light.  Black has no such room. */
static const unsigned k_arena_zones[] = { 0xFFFFFFFFu };

#define MID_X 368.0f                    /* the ring's middle */
#define MID_Z 248.0f
#define CARD 32.0f                      /* a spectator's width */
#define SOUTH_X0 48.0f                  /* the south side, from wall to wall */
#define SOUTH_X1 688.0f
#define SOUTH_Z 400.0f                  /* where its floor ends */
#define WEST_X 48.0f                    /* the west stand's wall */
#define CORNER 112.0f                   /* a side wall is black at the corner and full this far from it */

typedef struct { BmapVertex c[4]; } Card;       /* bottom left, bottom right, top right, top left, from its front */

typedef struct {
    BmapVertex *v;
    unsigned n, cap;
    int fail;
} Mesh;

static void add(Mesh *m, const BmapVertex *v)
{
    if (m->n == m->cap) {
        const unsigned cap = m->cap ? m->cap * 2u : 4096u;
        BmapVertex *nv = (BmapVertex *)realloc(m->v, cap * sizeof *nv);

        if (nv == NULL) {
            m->fail = 1;
            return;
        }
        m->v = nv;
        m->cap = cap;
    }
    m->v[m->n++] = *v;
}

static void add_quad(Mesh *m, const BmapVertex c[4])
{
    static const int k[6] = { 0, 1, 2, 0, 2, 3 };
    int i;

    for (i = 0; i < 6; i++) {
        add(m, &c[k[i]]);
    }
}

static BmapVertex between(const BmapVertex *a, const BmapVertex *b, float t)
{
    BmapVertex o = *a;

    o.x += t * (b->x - a->x);
    o.y += t * (b->y - a->y);
    o.z += t * (b->z - a->z);
    o.u += t * (b->u - a->u);
    o.v += t * (b->v - a->v);
    o.r = (u8)((float)a->r + t * ((float)b->r - (float)a->r));
    o.g = (u8)((float)a->g + t * ((float)b->g - (float)a->g));
    o.b = (u8)((float)a->b + t * ((float)b->b - (float)a->b));
    return o;
}

/* The four corners of the two triangles at v, by their extent along x and y: a row of spectators (it leans back, 10 over
 * 26).  0: it is none. */
static int row_of(const BmapVertex *v, BmapVertex c[4])
{
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    int i, have = 0;

    for (i = 0; i < 6; i++) {
        lo[0] = fminf(lo[0], v[i].x); hi[0] = fmaxf(hi[0], v[i].x);
        lo[1] = fminf(lo[1], v[i].y); hi[1] = fmaxf(hi[1], v[i].y);
        lo[2] = fminf(lo[2], v[i].z); hi[2] = fmaxf(hi[2], v[i].z);
    }
    if (hi[0] - lo[0] < CARD - 1.0f || fabsf(hi[1] - lo[1] - 26.0f) > 1.0f || fabsf(hi[2] - lo[2] - 10.0f) > 1.0f) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        const int right = v[i].x > 0.5f * (lo[0] + hi[0]), top = v[i].y > 0.5f * (lo[1] + hi[1]), k = top ? 3 - right : right;

        c[k] = v[i];
        have |= 1 << k;
    }
    return have == 15;
}

/* The card's foot goes to (x, y, z), its face to the ring's middle; `lit` times its light. */
static void stand(Mesh *m, const Card *k, float x, float y, float z, float lit)
{
    const float dx = MID_X - x, dz = MID_Z - z, l = fmaxf(sqrtf(dx * dx + dz * dz), 1.0f), fx = dx / l, fz = dz / l;
    const float mx = 0.5f * (k->c[0].x + k->c[1].x), by = k->c[0].y, bz = k->c[0].z;
    BmapVertex o[4];
    int i;

    for (i = 0; i < 4; i++) {
        const float a = k->c[i].x - mx, b = k->c[i].z - bz;     /* to its right, forward (it faced +z) */

        o[i] = k->c[i];
        o[i].x = x + a * fz + b * fx;
        o[i].y = y + k->c[i].y - by;
        o[i].z = z - a * fx + b * fz;
        o[i].r = (u8)((float)o[i].r * lit);
        o[i].g = (u8)((float)o[i].g * lit);
        o[i].b = (u8)((float)o[i].b * lit);
    }
    add_quad(m, o);
}

/* How much of its light a place of the south side has: none in the corners. */
static float corner(float x)
{
    return fmaxf(0.0f, fminf(1.0f, fminf(x - SOUTH_X0, SOUTH_X1 - x) / CORNER));
}

/* The strip of the west stand's wall at x = wx from z0 to z1 (its two triangles in v) as a wall of the south side at z. */
static void south_wall(Mesh *m, const BmapVertex *v, unsigned n, float wx, float y0, float y1, float z)
{
    static const float cut[] = { SOUTH_X0, SOUTH_X0 + CORNER, SOUTH_X1 - CORNER, SOUTH_X1 };
    unsigned i, j;

    for (i = 0; i + 5u < n; i += 3u) {
        const BmapVertex *a = &v[i];
        const BmapVertex *q[4] = { NULL, NULL, NULL, NULL };    /* by height, then along z */
        float zl = 1e30f, zh = -1e30f;

        for (j = 0; j < 6u; j++) {
            if (fabsf(a[j].x - wx) > 0.5f || (fabsf(a[j].y - y0) > 0.5f && fabsf(a[j].y - y1) > 0.5f)) {
                break;
            }
            zl = fminf(zl, a[j].z);
            zh = fmaxf(zh, a[j].z);
        }
        if (j < 6u || zh - zl < 100.0f) {
            continue;
        }
        for (j = 0; j < 6u; j++) {
            q[(a[j].y > 0.5f * (y0 + y1) ? 2 : 0) + (a[j].z > 0.5f * (zl + zh))] = &a[j];
        }
        if (q[0] == NULL || q[1] == NULL || q[2] == NULL || q[3] == NULL) {
            continue;
        }
        for (j = 0; j + 1u < sizeof cut / sizeof cut[0]; j++) {
            BmapVertex o[4];
            int k;

            for (k = 0; k < 4; k++) {           /* seen from the ring the wall runs from the east to the west */
                const float x = cut[k == 0 || k == 3 ? j + 1u : j], lit = corner(x);
                const BmapVertex *s = q[k > 1 ? 2 : 0], *e = q[k > 1 ? 3 : 1];
                const unsigned full = s->r > e->r ? s->r : e->r;

                o[k] = *s;
                o[k].x = x;
                o[k].z = z;
                o[k].u = s->u + (e->u - s->u) * (x - SOUTH_X0) / (zh - zl);
                o[k].r = o[k].g = o[k].b = (u8)((float)full * lit);
            }
            add_quad(m, o);
        }
        return;
    }
}

void bmap_arena_stands(BmapScene *s, unsigned zone)
{
    Mesh m;
    Card *low = NULL, *up = NULL;           /* the north side's spectators, the west stand's */
    unsigned *first, i, j, k, nlow = 0, nup = 0, cap = 0;

    for (i = 0; i < sizeof k_arena_zones / sizeof k_arena_zones[0] && k_arena_zones[i] != zone; i++) {
    }
    if (i == sizeof k_arena_zones / sizeof k_arena_zones[0] || s->shared) {
        return;
    }
    memset(&m, 0, sizeof m);
    first = (unsigned *)calloc(2u * s->nd + 2u, sizeof *first);
    cap = s->nv / 6u * 8u + 1u;
    low = (Card *)malloc(cap * sizeof *low);
    up = (Card *)malloc(cap * sizeof *up);
    if (first == NULL || low == NULL || up == NULL) {
        goto out;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        const char *name = d->tex >= 0 && (unsigned)d->tex < s->nt ? s->t[d->tex].name : "";
        const int crowd = strcmp(name, "in79_fan1") == 0 || strcmp(name, "in79_fan3") == 0, guard = strcmp(name, "in79pol") == 0;
        const BmapVertex *v = &s->v[d->first];

        first[2u * i] = m.n;
        if (strcmp(name, "in79_fan2") == 0) {       /* (the crowd drawn from behind) */
            continue;
        }
        for (j = 0; j < d->count; ) {
            BmapVertex c[4];

            if ((crowd || guard) && j + 6u <= d->count && row_of(v + j, c)) {
                const unsigned n = (unsigned)((c[1].x - c[0].x) / CARD + 0.5f);

                for (k = 0; k < n; k++) {
                    const float a = (float)k / (float)n, b = (float)(k + 1u) / (float)n;
                    Card q;

                    q.c[0] = between(&c[0], &c[1], a);
                    q.c[1] = between(&c[0], &c[1], b);
                    q.c[2] = between(&c[3], &c[2], b);
                    q.c[3] = between(&c[3], &c[2], a);
                    if (crowd && c[0].y < 0.0f && c[0].z > 120.0f && nlow < cap) {
                        low[nlow++] = q;
                    }
                    if (strcmp(name, "in79_fan3") == 0 && c[0].x < WEST_X && c[0].z > 190.0f && c[0].z < 290.0f && nup < cap) {
                        up[nup++] = q;
                    }
                    stand(&m, &q, 0.5f * (q.c[0].x + q.c[1].x), q.c[0].y, q.c[0].z, 1.0f);
                }
                j += 6u;
                continue;
            }
            for (k = 0; k < 3u && j < d->count; k++) {
                add(&m, &v[j++]);
            }
        }
        if (strcmp(name, "in79_fan1") == 0) {       /* the rows on the floor: the north side's, the brightest in front */
            static const float from[4] = { 176.0f, 160.0f, 144.0f, 128.0f };

            for (k = 0; k < 4u; k++) {
                float x = SOUTH_X0 + (k & 1u ? CARD : 0.5f * CARD);
                unsigned at = 0, seen;

                for (seen = 0; seen < nlow; seen++) {
                    seen = fabsf(low[seen].c[0].z - from[k]) < 1.0f ? nlow : seen;
                }
                for (; seen > nlow && x < SOUTH_X1; at = (at + 1u) % nlow) {
                    if (fabsf(low[at].c[0].z - from[k]) < 1.0f) {
                        stand(&m, &low[at], x, low[at].c[0].y, 336.0f + 16.0f * (float)k, 1.0f);
                        x += CARD;
                    }
                }
            }
        }
        if (strcmp(name, "in79_fan3") == 0 && nup > 0u) {   /* the two tiers: two rows each, as deep as in the west stand */
            for (k = 0; k < 4u; k++) {
                const float y = k < 2u ? 32.0f : 56.0f;
                float x = SOUTH_X0 + (k & 1u ? CARD : 0.5f * CARD);
                unsigned at = k, tried = 0;

                while (x < SOUTH_X1 && tried <= nup) {
                    const Card *q = &up[at % nup];

                    at++;
                    tried++;
                    if (fabsf(q->c[0].y - y) < 1.0f) {
                        stand(&m, q, x, y, SOUTH_Z + (k < 2u ? 24.0f : 88.0f) + 16.0f * (float)(k & 1u), corner(x));
                        x += CARD;
                        tried = 0;
                    }
                }
            }
        }
        if (strcmp(name, "in79kabe01") == 0) {
            south_wall(&m, v, d->count, WEST_X, -8.0f, 48.0f, SOUTH_Z);
            south_wall(&m, v, d->count, -16.0f, 24.0f, 64.0f, SOUTH_Z + 64.0f);
        }
        first[2u * i + 1u] = m.n - first[2u * i];
    }
    if (m.fail || m.n == 0u) {
        goto out;
    }
    for (i = 0; i < s->nd; i++) {
        s->d[i].first = first[2u * i];
        s->d[i].count = first[2u * i + 1u];
    }
    free(s->v);
    s->v = m.v;
    s->nv = m.n;
    m.v = NULL;
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: arena: %u spectators of the north side, %u of the west stand carried on\n", nlow, nup);
    }
out:
    free(m.v);
    free(first);
    free(low);
    free(up);
}

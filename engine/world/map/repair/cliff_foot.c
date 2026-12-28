/*
 * engine/world/map/repair/cliff_foot.c -- a ground behind the ragged see-through foot
 * of a rock wall.
 */

#include "../map.h"

/*
 * Behind a cliff's ragged foot.
 *
 * The rock pictures of the map's cliffs and cave walls end in a ragged
 * see-through edge (ragged_foot names them: gake01a, the rock wall of 212 of
 * the 282 ground texture sets, and two more).  A row of rock is one such
 * picture high, so the edge is the foot of every row of every cliff.  The
 * field's steep camera looks down through the teeth at what the row stands
 * on: the sand or the grass at a cliff's base, the top of the row under it.
 * That is the look of the game's cliffs.  A battle's low camera looks at a
 * foot from the side or from below, and saw through the teeth to what is
 * behind the wall: the sky, the sea far off, a cave's black.  It was a line
 * of holes along the foot of each row of rock, on land and in the water
 * (#80).
 *
 * The pictures stay as the map has them.  Behind each foot (the part of a
 * wall face its picture's ragged rows cover) stands a face of the same shape,
 * FOOT_BACK behind the wall, that shows what the field's camera sees there:
 *
 *   - Where solid ground of the map lies behind the foot at the foot's
 *     height (FOOT_PROBE behind it, within FOOT_NEAR: the cliff stands on it),
 *     that ground: its picture carried on from where the ground meets the
 *     wall (the ground folded up behind the teeth), in its own lit colours.
 *   - Where there is none (a row that stands on the row under it), the rock
 *     going on: the wall's own picture from its top, as the next row of rock
 *     begins.
 *
 * A rock picture whose foot is an empty band and no teeth (foot_is_band: the
 * caves' rock) is on walls that end over the floor, which goes on under them:
 * its faces show the nearest ground under the foot at any depth.
 *
 * The faces are the map's own (vertex tag 0), so the camera's clearance cuts
 * them with their wall.  They are no ground for a battle.
 * BMAP_NO_CLIFF_FOOT: none are made.
 */
#define FOOT_BACK 0.25f             /* the face stands this far behind its wall */
#define FOOT_PROBE 1.0f             /* the ground is looked for this far behind the foot */
#define FOOT_NEAR 1.5f              /* ... and counts within this height of it */
#define FOOT_CELL 32.0f             /* the search grid, map units */

typedef struct { float p[3], u, v, c[4]; } FootPt;
typedef struct {
    FootPt q[3];
    unsigned wall;                  /* the wall's triangle */
    float n[3], nh[2];              /* the wall's front normal, and its level part (unit) */
    float m[3];                     /* the middle of the foot's line: where the picture ends */
    int band;                       /* the picture's repeat the foot lies in */
    u8 odd;                         /* ... a mirrored one */
    int ground;                     /* the ground's triangle behind the foot; -1 none */
    float gd;                       /* ... and how far its height is from the foot's */
} FootPiece;

/* The part of a polygon with v >= a (above) or v <= a. */
static int foot_clip(const FootPt *in, int n, float a, int above, FootPt *out)
{
    int i, k = 0;

    for (i = 0; i < n; i++) {
        const FootPt *p = &in[i], *q = &in[(i + 1) % n];
        const int pin = above ? p->v >= a : p->v <= a, qin = above ? q->v >= a : q->v <= a;

        if (pin) {
            out[k++] = *p;
        }
        if (pin != qin) {
            const float t = (a - p->v) / (q->v - p->v);
            FootPt r;
            int j;

            for (j = 0; j < 3; j++) {
                r.p[j] = p->p[j] + t * (q->p[j] - p->p[j]);
            }
            for (j = 0; j < 4; j++) {
                r.c[j] = p->c[j] + t * (q->c[j] - p->c[j]);
            }
            r.u = p->u + t * (q->u - p->u);
            r.v = a;
            out[k++] = r;
        }
    }
    return k;
}

/* The cell of a foot's place in the grid that starts at lo.  Kept inside the grid: the 32-bit program works the place
 * out with more digits than the box's corner keeps, and the outermost foot then lay a hair outside (the
 * cell before the first, written before the array). */
static size_t foot_cell(const FootPiece *p, const float lo[2], int gw, int gh)
{
    int x = (int)floorf((p->m[0] - p->nh[0] * FOOT_PROBE - lo[0]) / FOOT_CELL);
    int z = (int)floorf((p->m[2] - p->nh[1] * FOOT_PROBE - lo[1]) / FOOT_CELL);

    x = x < 0 ? 0 : x >= gw ? gw - 1 : x;
    z = z < 0 ? 0 : z >= gh ? gh - 1 : z;
    return (size_t)z * (size_t)gw + (size_t)x;
}

int bmap_back_cliff_feet(Ctx *c)
{
    const size_t ntag = c->ntag;
    FootPiece *pc = NULL;
    unsigned *start = NULL, *idx = NULL;
    size_t npc = 0, cap = 0, i;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    unsigned on_ground = 0, on_rock = 0, on_under = 0;
    int rc = 0, gw, gh, k;

    if (getenv("BMAP_NO_CLIFF_FOOT") != NULL) {
        return 0;
    }
    /* the feet: each wall face's part under its picture's ragged rows */
    for (i = 0; i < ntag; i++) {
        const TexEnt *e = tri_tex(c, i);
        const TriTag *t = &c->tag[i];
        const BmapVertex *v = &c->v[i * 3u];
        float n[3], len, nl, vmin, vmax;
        u8 flags;
        int b, b0, b1;

        if (e == NULL || e->foot <= 0.0f || t->bb != 0 || v[0].obj != 0u) {
            continue;
        }
        n[0] = (v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y);
        n[1] = (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z);
        n[2] = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-6f) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            n[k] = (t->cull == 2u ? -n[k] : n[k]) / len;
        }
        nl = sqrtf(n[0] * n[0] + n[2] * n[2]);
        if (fabsf(n[1]) > 0.9f || nl < 1e-4f) {
            continue;                   /* (a level face: no wall) */
        }
        flags = c->texrefs[t->tex].flags;
        vmin = fminf(v[0].v, fminf(v[1].v, v[2].v));
        vmax = fmaxf(v[0].v, fmaxf(v[1].v, v[2].v));
        b0 = (int)floorf(vmin + 1e-5f);
        b1 = (int)floorf(vmax - 1e-5f);
        if (!(flags & 2u)) {
            b0 = b1 = 0;                /* (a picture that does not repeat) */
        }
        if (b1 - b0 > 8) {
            continue;
        }
        for (b = b0; b <= b1; b++) {
            const int odd = (flags & 8u) != 0u && (b & 1) != 0;
            /* (the face is twice the foot's height: a camera under the foot looks up through the teeth and past a
             * face that is only as high as they are) */
            const float from = fmaxf(2.0f * e->foot - 1.0f, 0.0f);
            const float a0 = odd ? (float)b : (float)b + from, a1 = odd ? (float)(b + 1) - from : (float)(b + 1);
            const float end = odd ? (float)b : (float)(b + 1);          /* (where the picture ends) */
            FootPt in[3], p1[8], p2[8];
            float m[3] = { 0.0f, 0.0f, 0.0f };
            int n1, n2, j, on = 0, low = 0;

            for (j = 0; j < 3; j++) {
                in[j].p[0] = v[j].x;
                in[j].p[1] = v[j].y;
                in[j].p[2] = v[j].z;
                in[j].u = v[j].u;
                in[j].v = v[j].v;
                in[j].c[0] = (float)v[j].r;
                in[j].c[1] = (float)v[j].g;
                in[j].c[2] = (float)v[j].b;
                in[j].c[3] = (float)v[j].a;
            }
            n1 = foot_clip(in, 3, a0, 1, p1);
            n2 = n1 >= 3 ? foot_clip(p1, n1, a1, 0, p2) : 0;
            if (n2 < 3) {
                continue;
            }
            for (j = 0; j < n2; j++) {
                if (fabsf(p2[j].v - end) < 1e-4f) {
                    m[0] += p2[j].p[0];
                    m[1] += p2[j].p[1];
                    m[2] += p2[j].p[2];
                    on++;
                }
                if (p2[j].p[1] < p2[low].p[1]) {
                    low = j;
                }
            }
            if (on > 0) {
                m[0] /= (float)on;
                m[1] /= (float)on;
                m[2] /= (float)on;
            } else {
                memcpy(m, p2[low].p, sizeof m);
            }
            for (j = 1; j + 1 < n2; j++) {
                FootPiece *np;

                if (npc == cap) {
                    FootPiece *g = (FootPiece *)realloc(pc, (cap ? cap * 2u : 1024u) * sizeof *pc);

                    if (g == NULL) {
                        rc = -1;
                        goto done;
                    }
                    pc = g;
                    cap = cap ? cap * 2u : 1024u;
                }
                np = &pc[npc++];
                np->q[0] = p2[0];
                np->q[1] = p2[j];
                np->q[2] = p2[j + 1];
                np->wall = (unsigned)i;
                memcpy(np->n, n, sizeof np->n);
                np->nh[0] = n[0] / nl;
                np->nh[1] = n[2] / nl;
                memcpy(np->m, m, sizeof np->m);
                np->band = b;
                np->odd = (u8)odd;
                np->ground = -1;
                np->gd = 1e30f;
                lo[0] = fminf(lo[0], m[0] - np->nh[0] * FOOT_PROBE);
                hi[0] = fmaxf(hi[0], m[0] - np->nh[0] * FOOT_PROBE);
                lo[1] = fminf(lo[1], m[2] - np->nh[1] * FOOT_PROBE);
                hi[1] = fmaxf(hi[1], m[2] - np->nh[1] * FOOT_PROBE);
            }
        }
    }
    if (npc == 0u) {
        goto done;
    }
    /* the feet's places by cell (a counting sort), for the ground's faces to find the ones over them */
    gw = (int)floorf((hi[0] - lo[0]) / FOOT_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / FOOT_CELL) + 1;
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    idx = (unsigned *)malloc(npc * sizeof *idx);
    if (start == NULL || idx == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < npc; i++) {
        start[foot_cell(&pc[i], lo, gw, gh) + 2u]++;
    }
    for (i = 2; i < (size_t)gw * (size_t)gh + 2u; i++) {
        start[i] += start[i - 1u];
    }
    for (i = 0; i < npc; i++) {
        idx[start[foot_cell(&pc[i], lo, gw, gh) + 1u]++] = (unsigned)i;
    }
    /*
     * The ground behind each foot: a solid face of the map's mesh that looks up (no sheet, no cut-out, no rock
     * picture with a foot of its own).  Under a row of teeth it counts at the foot's height (within FOOT_NEAR:
     * the cliff stands on it).  Under a band picture's foot it counts at any depth below, the nearest one: a
     * cave wall's foot hangs over the floor, which goes on under it (Wellspring Cave's walls end 4 over a floor
     * that reaches 16 behind them), and that floor is what the field's camera sees through the band.
     */
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const TexEnt *e = tri_tex(c, i);
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        const float ny = (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z);
        const float nx = (v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y);
        const float nz = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        int cx, cz, cx0, cx1, cz0, cz1;

        if (t->bb != 0 || v[0].obj != 0u || t->translucent || t->tex < 0 || e == NULL || e->cutout || e->partial || e->foot > 0.0f
            || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1] || fabsf(ny) < 0.7f * sqrtf(nx * nx + ny * ny + nz * nz)) {
            continue;
        }
        cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / FOOT_CELL);
        cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / FOOT_CELL);
        cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / FOOT_CELL);
        cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / FOOT_CELL);
        for (cz = cz0; cz <= cz1; cz++) {
            for (cx = cx0; cx <= cx1; cx++) {
                unsigned q;

                for (q = start[cz * gw + cx]; q < start[cz * gw + cx + 1]; q++) {
                    FootPiece *p = &pc[idx[q]];
                    float h;

                    if (bmap_shore_height(v, p->m[0] - p->nh[0] * FOOT_PROBE, p->m[2] - p->nh[1] * FOOT_PROBE, &h)
                        && h - p->m[1] <= FOOT_NEAR && (p->m[1] - h <= FOOT_NEAR || tri_tex(c, p->wall)->foot_band)
                        && fabsf(h - p->m[1]) < p->gd) {
                        p->ground = (int)i;
                        p->gd = fabsf(h - p->m[1]);
                    }
                }
            }
        }
    }
    /* the faces */
    for (i = 0; i < npc; i++) {
        const FootPiece *p = &pc[i];
        const float foot = tri_tex(c, p->wall)->foot;
        TriTag tag = c->tag[p->wall];
        BmapVertex g[3], t[3];
        float pos[3][3];
        float gd = 0.0f;

        if (p->ground >= 0) {
            const u8 far = tag.far, cull = tag.cull;

            memcpy(g, &c->v[(size_t)p->ground * 3u], sizeof g);
            tag = c->tag[p->ground];
            tag.far = far;
            tag.cull = cull;
            tag.keep = 0;
            gd = (g[1].x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (g[1].z - g[0].z);
        }
        for (k = 0; k < 3; k++) {
            const FootPt *q = &p->q[k];

            memset(&t[k], 0, sizeof t[k]);
            t[k].x = q->p[0] - p->n[0] * FOOT_BACK;
            t[k].y = q->p[1] - p->n[1] * FOOT_BACK;
            t[k].z = q->p[2] - p->n[2] * FOOT_BACK;
            if (p->ground >= 0 && fabsf(gd) > 1e-3f) {
                /* the ground's picture where the ground would lie, folded down behind the wall: as far in as the
                 * place is over the foot's line */
                const float up = fmaxf(q->p[1] - p->m[1], 0.0f);
                const float x = q->p[0] - p->nh[0] * up, z = q->p[2] - p->nh[1] * up;
                const float w1 = ((x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (z - g[0].z)) / gd;
                const float w2 = ((g[1].x - g[0].x) * (z - g[0].z) - (x - g[0].x) * (g[1].z - g[0].z)) / gd;
                const float c1 = fminf(fmaxf(w1, 0.0f), 1.0f), c2 = fminf(fmaxf(w2, 0.0f), 1.0f - c1);

                t[k].u = g[0].u + w1 * (g[1].u - g[0].u) + w2 * (g[2].u - g[0].u);
                t[k].v = g[0].v + w1 * (g[1].v - g[0].v) + w2 * (g[2].v - g[0].v);
                t[k].r = (u8)((float)g[0].r + c1 * (float)(g[1].r - g[0].r) + c2 * (float)(g[2].r - g[0].r) + 0.5f);
                t[k].g = (u8)((float)g[0].g + c1 * (float)(g[1].g - g[0].g) + c2 * (float)(g[2].g - g[0].g) + 0.5f);
                t[k].b = (u8)((float)g[0].b + c1 * (float)(g[1].b - g[0].b) + c2 * (float)(g[2].b - g[0].b) + 0.5f);
                t[k].a = g[0].a;
            } else {
                /* the rock going on: the wall's picture from its top */
                const float w = q->v - (float)p->band;
                const float f = fmaxf((p->odd ? 1.0f - w : w) - foot, 0.0f);

                t[k].u = q->u;
                t[k].v = (float)p->band + (p->odd ? 1.0f - f : f);
                t[k].r = (u8)(q->c[0] + 0.5f);
                t[k].g = (u8)(q->c[1] + 0.5f);
                t[k].b = (u8)(q->c[2] + 0.5f);
                t[k].a = (u8)(q->c[3] + 0.5f);
            }
            pos[k][0] = t[k].x;
            pos[k][1] = t[k].y;
            pos[k][2] = t[k].z;
        }
        if (p->ground >= 0 && fabsf(gd) > 1e-3f) {
            on_ground++;
            on_under += p->gd > FOOT_NEAR;
        } else {
            tag = c->tag[p->wall];
            on_rock++;
        }
        if (bmap_add_tri(c, t, &tag, pos, 0, 0) != 0) {
            rc = -1;
            goto done;
        }
        c->tag[c->ntag - 1u] = tag;         /* (the wall's or the ground's own tag, whatever is being added now) */
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: cliff feet: %u faces behind ragged feet: %u show the ground the cliff stands on, %u the rock going on"
                " (%u of the ground ones: the floor that goes on under a band wall's foot)\n",
                (unsigned)npc, on_ground, on_rock, on_under);
    }
done:
    free(pc);
    free(start);
    free(idx);
    return rc;
}

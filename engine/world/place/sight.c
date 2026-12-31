/*
 * engine/world/place/sight.c -- how much of each Pokemon the map hides from the cameras a battle waits at, for a
 * place that is only being thought about (search.c): the same faces the renderer would draw there, each Pokemon on
 * its own ground.
 */

#include "place.h"

/* Where the battle waits.  The command menu's camera is set by the game's own effect scripts (a/0/6/7, members 14 to
 * 20; BTLV_INPUT_PrepareCommandSelect starts the one of the Pokemon that chooses): a single's and a triple's middle
 * one 14, a double's 15 and 16, a triple's sides 17 and 18, a rotation's 20.  In a double and a triple it also waits
 * further back while the player picks a target (d_0220ACA0, the camera view 14 of btlv_effvm.c).  Between the moves of a turn and while
 * its messages show, the battle waits at its default camera (BTLV_CAMERA_GetDefaultEyeAndTarget, k_bmap_cmd_eye). */
static const float k_menu[4][4][2][3] = {
    { { { 5.7f, 5.2f, 17.3f }, { -1.0f, 1.1f, 0.0f } } },
    { { { 2.7f, 5.2f, 17.3f }, { -4.0f, 1.1f, 0.0f } }, { { 7.7f, 5.2f, 17.3f }, { 1.0f, 1.1f, 0.0f } },
      { { 8.7f, 7.7f, 23.8f }, { 2.0f, 3.6f, 6.5f } } },
    { { { 0.7f, 5.2f, 17.3f }, { -6.0f, 1.1f, 0.0f } }, { { 5.7f, 5.2f, 17.3f }, { -1.0f, 1.1f, 0.0f } },
      { { 9.7f, 5.2f, 17.3f }, { 3.0f, 1.1f, 0.0f } }, { { 8.7f, 7.7f, 23.8f }, { 2.0f, 3.6f, 6.5f } } },
    { { { 8.7f, 7.7f, 27.3f }, { 2.0f, 3.6f, 10.0f } } },
};
static const int k_nmenu[4] = { 1, 3, 4, 1 };

/* The Pokemon's places by the battle's rule (ov094, the slot tables): the player's side first, then the foe's. */
const float k_bmap_slots[4][6][2] = {
    { { 0.5f, 7.0f }, { 0.3f, -10.0f } },
    { { -1.69f, 6.38f }, { 2.5f, 7.62f }, { 2.43f, -10.38f }, { -2.2f, -11.56f } },
    { { -4.0f, 7.0f }, { 0.75f, 4.75f }, { 5.19f, 6.19f }, { 4.5f, -12.0f }, { 0.74f, -9.0f }, { -4.39f, -12.0f } },
    { { 0.0f, 7.0f }, { -4.33f, 14.5f }, { 4.33f, 14.5f }, { 0.0f, -8.0f }, { 4.33f, -15.5f }, { -4.33f, -15.5f } },
};
const int k_bmap_nslots[4] = { 2, 4, 6, 6 };

#define CAMS 6                      /* the default camera, up to four of the menus, the intro's */
#define MONS 6
/* A Pokemon's figure: of all the game's standing pictures (a/0/0/4: 649 fronts, 649 backs), what part of them fills each
 * cell of FIG_CELL pixels, in hundredths; from the feet up, the middle column over the Pokemon's place.  So what most
 * Pokemon fill counts most, and the tail only a wide one has counts little. */
#define FIG_W 9
#define FIG_H 6
static const unsigned char k_figure[2][FIG_H][FIG_W] = {
    { { 0, 1, 7, 31, 47, 41, 14, 2, 0 }, { 0, 3, 16, 56, 83, 66, 29, 6, 0 }, { 0, 4, 21, 62, 87, 66, 31, 7, 0 },
      { 0, 4, 19, 50, 65, 48, 24, 6, 1 }, { 0, 3, 12, 29, 37, 27, 14, 4, 1 }, { 0, 2, 6, 11, 13, 10, 6, 2, 0 } },
    { { 0, 2, 13, 41, 51, 37, 9, 1, 0 }, { 0, 5, 26, 64, 83, 60, 19, 4, 0 }, { 0, 5, 25, 62, 86, 66, 24, 5, 0 },
      { 0, 4, 19, 43, 65, 53, 22, 4, 0 }, { 0, 3, 12, 25, 36, 32, 14, 3, 0 }, { 0, 1, 5, 8, 13, 12, 7, 3, 0 } },
};
#define FIG_HIGH 70.0f              /* the height of the taller ones, in pixels: 9 of 10 are no taller */
#define FIG_SUNK 0.4f               /* the part of it under water (../sunk/rule.h) */
#define SCREEN_W 12                 /* the picture's own points: what stands across it before the player's Pokemon */
#define SCREEN_H 7
#define POINTS 84                   /* the most points of a figure or of the picture */
#define FLOOR_STEP 8.0f             /* the floor beside a Pokemon is its own floor up to this much higher or lower (map units) */
#define CUT 3.0f                   /* a Pokemon with a third of it past the picture's edge has lost its head: it counts as all lost */
#define IN_FRONT 0.3f               /* the renderer's: the map this much nearer than the Pokemon covers it */
#define OUT_MAX 32
/* the space around the battle that is looked at: the lines of sight and on to the walls behind, and the trees round the
 * two still cameras */
#define BOX_X0 -45.0f
#define BOX_X1 45.0f
#define BOX_Z0 -60.0f
#define BOX_Z1 60.0f

typedef struct {
    float eye0[3], at0[3];                  /* the game's own camera */
    float eye[3], at[3], mid[3], ball;      /* the place's camera, the battle's middle, the clearance's radius */
    float steep;                            /* ... and which faces it takes (BMAP_STEEP) */
    /* the lines of sight, to each Pokemon's figure and (at MONS) to the picture's points */
    float p[MONS + 1][POINTS][3];
    unsigned char hid[MONS + 1][POINTS];    /* 1: by a tree or an object that may be left out, 2: by the ground */
    float lo[MONS + 1][3], hi[MONS + 1][3]; /* the box round the eye and the points */
    float side[MONS + 1][4][3];             /* the planes through the eye round the points, their normals outward */
    float back[MONS][POINTS];               /* how far on what is drawn behind the Pokemon lies, and is it black? */
    unsigned char dark[MONS][POINTS];
    int lens;                               /* 1, 2 as hid: something right before the camera */
} Cam;

struct BmapSight {
    const BmapScene *s;
    const BmapPlaceSpec *sp;
    float k, ca, sa;                /* the scale; the facing of the place */
    unsigned *tri;                  /* the first corners near the search, by draw */
    float (*ball)[4];               /* ... of each face its middle and how far its corners are from there */
    float (*lump)[4];               /* the same round each LUMP faces of a draw taken, and their first in it */
    unsigned *run;                  /* by draw taken: its number, its first in tri, its count */
    unsigned nrun;
    unsigned *lumps;                /* by draw taken: its first in lump */
    unsigned char *pic;             /* by draw taken: a tree's picture */
    BmapTreePic *trees;             /* by picture: what bmap_find_trees knows of it */
    unsigned char *met;             /* by tri: a line met it at the first look */
    unsigned *face;                 /* by face of near: its place in tri */
    BmapScene near;                 /* the faces round one place, stood in its battle */
    unsigned *from;                 /* by draw of near: the draw taken */
    unsigned cap_v;
    Cam cam[CAMS];
    float all_lo[3], all_hi[3];     /* the box round all their lines */
    int ncam, nmon;
    int np[MONS + 1];               /* how many points each Pokemon has (fewer in water) */
    float wt[MONS][POINTS];         /* what each counts, 1 in all */
    float off[MONS];                /* the part of its width beside the floor */
    float out[MONS];                /* the part of it past the top or a side of a waiting camera's picture */
    float low[MONS];                /* the part of it behind the command menu's panel */
    float cover[MONS];              /* the part of a foe behind the player's own Pokemon (BmapSeen.cover) */
};

#define LUMP 16u

/* A ball round n others. */
static void ball_round(float b[4], const float (*of)[4], unsigned n)
{
    unsigned i;
    int k;

    memset(b, 0, 4 * sizeof *b);
    for (i = 0; i < n; i++) {
        for (k = 0; k < 3; k++) {
            b[k] += of[i][k] / (float)n;
        }
    }
    for (i = 0; i < n; i++) {
        const float x = of[i][0] - b[0], y = of[i][1] - b[1], z = of[i][2] - b[2];

        b[3] = place_maxf(b[3], 1.001f * sqrtf(x * x + y * y + z * z) + of[i][3] + 0.01f);
    }
}

/* The middle of the face v and how far its corners are from there. */
static void ball_of(float b[4], const BmapVertex *v)
{
    float r = 0.0f;
    int q;

    b[0] = (v[0].x + v[1].x + v[2].x) / 3.0f;
    b[1] = (v[0].y + v[1].y + v[2].y) / 3.0f;
    b[2] = (v[0].z + v[1].z + v[2].z) / 3.0f;
    for (q = 0; q < 3; q++) {
        const float x = v[q].x - b[0], y = v[q].y - b[1], z = v[q].z - b[2];

        r = place_maxf(r, x * x + y * y + z * z);
    }
    b[3] = 1.001f * sqrtf(r) + 0.01f;
}

BmapSight *bmap_sight_open(const BmapScene *s, const BmapPlaceSpec *sp, const unsigned char *grass, float k, float px,
                           float pz, float reach)
{
    BmapSight *g = (BmapSight *)calloc(1, sizeof *g);
    const float far = reach + 80.0f / k;        /* (the box's far corner from the own Pokemon) */
    unsigned i, j, n = 0, nl = 0;

    if (g == NULL) {
        return NULL;
    }
    g->s = s;
    g->sp = sp;
    g->k = k;
    g->tri = (unsigned *)malloc((s->nv / 3u + 1u) * sizeof *g->tri);
    g->ball = (float (*)[4])malloc((s->nv / 3u + 1u) * sizeof *g->ball);
    g->run = (unsigned *)malloc((s->nd + 1u) * 3u * sizeof *g->run);
    g->pic = (unsigned char *)malloc(s->nd + 1u);
    g->lump = (float (*)[4])malloc((s->nv / 3u / LUMP + s->nd + 1u) * sizeof *g->lump);
    g->lumps = (unsigned *)malloc((s->nd + 1u) * sizeof *g->lumps);
    g->from = (unsigned *)malloc((s->nd + 1u) * sizeof *g->from);
    g->trees = (BmapTreePic *)calloc(s->nt + 1u, sizeof *g->trees);
    g->met = (unsigned char *)calloc(s->nv / 3u + 1u, 1);
    g->face = (unsigned *)malloc((s->nv / 3u + 1u) * sizeof *g->face);
    g->near = *s;
    g->near.d = (BmapDraw *)malloc((s->nd + 1u) * sizeof *g->near.d);
    g->near.v = NULL;
    g->near.trees = g->near.objs = NULL;
    if (g->tri == NULL || g->ball == NULL || g->lump == NULL || g->lumps == NULL || g->run == NULL || g->pic == NULL || g->from == NULL || g->trees == NULL
        || g->met == NULL || g->face == NULL || g->near.d == NULL) {
        bmap_sight_close(g);
        return NULL;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        const unsigned n0 = n;

        if (d->alpha < 16u || d->mount || d->grass || d->leafy || d->first + d->count > s->nv
            || (grass != NULL && i < s->prep_nd0 && grass[i])) {
            continue;               /* (what one sees through; the player's mount; what a Pokemon stands in) */
        }
        for (j = d->first; j + 2u < d->first + d->count; j += 3u) {
            const BmapVertex *v = &s->v[j];

            if ((g_bmap_tmask != NULL && j / 3u < s->prep_ntri && g_bmap_tmask[j / 3u]) || v->y < -900.0f
                || place_minf(v[0].x, place_minf(v[1].x, v[2].x)) > px + far || place_maxf(v[0].x, place_maxf(v[1].x, v[2].x)) < px - far
                || place_minf(v[0].z, place_minf(v[1].z, v[2].z)) > pz + far || place_maxf(v[0].z, place_maxf(v[1].z, v[2].z)) < pz - far) {
                continue;
            }
            ball_of(g->ball[n], v);
            g->tri[n++] = j;
        }
        if (n > n0) {
            g->run[g->nrun * 3u] = i;
            g->run[g->nrun * 3u + 1u] = n0;
            g->run[g->nrun * 3u + 2u] = n - n0;
            g->lumps[g->nrun] = nl;
            for (j = n0; j < n; j += LUMP) {
                ball_round(g->lump[nl++], (const float (*)[4])&g->ball[j], n - j < LUMP ? n - j : LUMP);
            }
            g->pic[g->nrun++] = (unsigned char)bmap_tree_picture(s, d);
        }
    }
    return g;
}

static void drop_trees(BmapSight *g)
{
    free(g->near.trees);
    free(g->near.objs);
    g->near.trees = g->near.objs = NULL;
    g->near.n_trees = g->near.n_objs = 0;
}

void bmap_sight_close(BmapSight *g)
{
    if (g == NULL) {
        return;
    }
    drop_trees(g);
    free(g->near.v);
    free(g->near.d);
    free(g->tri);
    free(g->ball);
    free(g->lump);
    free(g->lumps);
    free(g->run);
    free(g->pic);
    free(g->from);
    free(g->trees);
    free(g->met);
    free(g->face);
    free(g);
}

/* The battle at the place (x, z, a) without its faces. */
static void stand_at(BmapSight *g, float x, float z, double a)
{
    const BmapScene *s = g->s;
    const float ca = (float)cos(a), sa = (float)sin(a), k = g->k, gy = bmap_stand_y(s, x, z);
    const float fx = (FOE_SX - PLACE_SX) / k, fz = (FOE_SZ - PLACE_SZ) / k;
    BmapScene *o = &g->near;

    o->place_k = k;
    o->place_x = x;
    o->place_z = z;
    o->place_a = (float)a;
    g->ca = ca;
    g->sa = sa;
    o->foe_dz = g_bmap_foe_dz;
    o->foe_dy = k * (bmap_stand_y(s, x + ca * fx + sa * fz, z - sa * fx + ca * fz) - gy);
}

static int no_line(const BmapSight *g, const float b[4]);

/* Does what lies in the ball b (map units; gy the place's ground) matter for the place? */
static int beyond(const BmapSight *g, const float b[4], float gy, int lines)
{
    const float x = b[0] - g->near.place_x, z = b[2] - g->near.place_z, k = g->k;
    const float a[4] = { k * (g->ca * x - g->sa * z) + PLACE_SX, GROUND_Y + k * (b[1] - gy) - GROUND_LIFT, k * (g->sa * x + g->ca * z) + PLACE_SZ,
                         k * b[3] + 0.01f };

    return a[0] - a[3] > BOX_X1 || a[0] + a[3] < BOX_X0 || a[2] - a[3] > BOX_Z1 || a[2] + a[3] < BOX_Z0 || (lines && no_line(g, a));
}

/* May the face v of the draw d (the r-th taken) be left out with a tree or an object?  Such faces alone get a tag from
 * bmap_find_trees. */
static int may_go(const BmapSight *g, unsigned r, const BmapDraw *d, const BmapVertex *v)
{
    return !d->billboard && (v->obj != 0u || g->pic[r]);
}

/* The faces round the place of stand_at stood in its battle, as place.c stands the whole map.  lines: those alone that
 * the lines of sight can meet, else all the trees and objects round the battle too (outdoors those alone: the first look
 * has settled the rest, see look).  0: no memory. */
static int stand(BmapSight *g, int lines)
{
    const BmapScene *s = g->s;
    BmapScene *o = &g->near;
    const float x = o->place_x, z = o->place_z, ca = g->ca, sa = g->sa, k = g->k, gy = bmap_stand_y(s, x, z);
    unsigned r, t, q, nv = 0;

    drop_trees(g);
    o->nd = 0;
    for (r = 0; r < g->nrun; r++) {
        const BmapDraw *d = &s->d[g->run[r * 3u]];
        const unsigned *tri = &g->tri[g->run[r * 3u + 1u]], n0 = nv;
        const float (*ball)[4] = (const float (*)[4])&g->ball[g->run[r * 3u + 1u]];
        float pv[3];

        if (nv + g->run[r * 3u + 2u] * 3u > g->cap_v) {
            const unsigned cap = 2u * (nv + g->run[r * 3u + 2u] * 3u);
            BmapVertex *v = (BmapVertex *)realloc(o->v, cap * sizeof *v);

            if (v == NULL) {
                return 0;
            }
            o->v = v;
            g->cap_v = cap;
        }
        pv[0] = k * (ca * (d->pivot[0] - x) - sa * (d->pivot[2] - z)) + PLACE_SX;
        pv[1] = GROUND_Y + k * (d->pivot[1] - gy) - GROUND_LIFT;
        pv[2] = k * (sa * (d->pivot[0] - x) + ca * (d->pivot[2] - z)) + PLACE_SZ;
        for (t = 0; t < g->run[r * 3u + 2u]; t++) {
            BmapVertex *w = &o->v[nv];

            float p[3][3];

            if (!lines && s->outdoors && !may_go(g, r, d, &s->v[tri[t]])) {
                continue;
            }
            if (!d->billboard) {        /* (most faces lie elsewhere) */
                if (t % LUMP == 0u && beyond(g, g->lump[g->lumps[r] + t / LUMP], gy, lines)) {
                    t += LUMP - 1u;
                    continue;
                }
                if (beyond(g, ball[t], gy, lines)) {
                    continue;
                }
            }
            for (q = 0; q < 3u; q++) {
                const BmapVertex *u = &s->v[tri[t] + q];

                if (d->billboard) {
                    p[q][0] = pv[0] + k * (u->x - d->pivot[0]);
                    p[q][1] = pv[1] + k * (u->y - d->pivot[1]);
                    p[q][2] = pv[2] + k * (u->z - d->pivot[2]);
                } else {
                    p[q][0] = k * (ca * (u->x - x) - sa * (u->z - z)) + PLACE_SX;
                    p[q][1] = GROUND_Y + k * (u->y - gy) - GROUND_LIFT;
                    p[q][2] = k * (sa * (u->x - x) + ca * (u->z - z)) + PLACE_SZ;
                }
            }
            if ((p[0][0] >= BOX_X1 && p[1][0] >= BOX_X1 && p[2][0] >= BOX_X1) || (p[0][0] <= BOX_X0 && p[1][0] <= BOX_X0 && p[2][0] <= BOX_X0)
                || (p[0][2] >= BOX_Z1 && p[1][2] >= BOX_Z1 && p[2][2] >= BOX_Z1) || (p[0][2] <= BOX_Z0 && p[1][2] <= BOX_Z0 && p[2][2] <= BOX_Z0)) {
                continue;
            }
            memcpy(w, &s->v[tri[t]], 3 * sizeof *w);
            for (q = 0; q < 3u; q++) {
                w[q].x = p[q][0];
                w[q].y = p[q][1];
                w[q].z = p[q][2];
                w[q].a = 0;
            }
            g->face[nv / 3u] = (unsigned)(&tri[t] - g->tri);
            nv += 3u;
        }
        if (nv > n0) {
            BmapDraw *e = &o->d[o->nd];

            *e = *d;
            e->first = n0;
            e->count = nv - n0;
            memcpy(e->pivot, pv, sizeof pv);
            g->from[o->nd++] = r;
        }
    }
    o->nv = nv;
    return 1;
}

static float dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

/* What part of a Pokemon's width has no floor of its own height under it: at (its place), a cell to its right wx, wz. */
static float beside_floor(const BmapSight *g, const float at[3], float wx, float wz, int own)
{
    const BmapScene *s = g->s, *o = &g->near;
    const float ca = cosf(o->place_a), sa = sinf(o->place_a);
    float y0 = 0.0f, off = 0.0f, all = 0.0f;
    int i, iy;

    for (i = -1; i < FIG_W; i++) {
        const float w = i < 0 ? 0.0f : (float)(i - FIG_W / 2);
        const float bx = at[0] + w * wx, bz = at[2] + w * wz - PLACE_SZ;
        const float mx = o->place_x + (ca * bx + sa * bz) / g->k, mz = o->place_z + (-sa * bx + ca * bz) / g->k;
        unsigned char most = 0;
        float y;
        int hit = 0;

        if (i < 0) {
            y0 = bmap_stand_y(s, mx, mz);
            continue;
        }
        for (iy = 0; iy < FIG_H; iy++) {
            most = k_figure[own][iy][i] > most ? k_figure[own][iy][i] : most;
        }
        y = bmap_feet_floor(s, mx, mz, y0 + FLOOR_STEP, &hit);
        all += (float)most;
        off += hit && y > y0 - FLOOR_STEP ? 0.0f : (float)most;
    }
    return off / all;
}

/* The part of Pokemon i past the top or a side of the camera's picture, more than there is with the foe's side on the
 * player's level (`flat` that camera, `down` how far the Pokemon stands above that).  (The bottom cuts the player's own
 * everywhere, and some places of a double are past a side.)  `low`: the same of the part behind the command menu's
 * buttons and boxes (one-screen layout: the bottom sixth, and from PANEL_Y on at the right). */
#define PANEL_X 0.46f               /* (from the middle, 1 the picture's side) */
#define PANEL_Y -0.58f              /* (1 its top) */
#define PANEL_LOW -0.66f

static float past_edge(const BmapSight *g, const Cam *m, int i, const float flat[2][3], float down, float *low)
{
    const float tall = 0.5f * 192.0f * PIXEL, wide = tall * 16.0f / 9.0f;
    float part[2] = { 0.0f, 0.0f }, under[2] = { 0.0f, 0.0f };
    int k, q, n;

    for (n = 0; n < 2; n++) {
        const float *eye = n == 0 ? m->eye : flat[0], *at = n == 0 ? m->at : flat[1];
        float f[3], r[3], u[3], l;


        for (k = 0; k < 3; k++) {
            f[k] = at[k] - eye[k];
        }
        l = sqrtf(dot(f, f));
        for (k = 0; k < 3; k++) {
            f[k] /= l;
        }
        l = sqrtf(f[0] * f[0] + f[2] * f[2]);
        r[0] = -f[2] / l;
        r[1] = 0.0f;
        r[2] = f[0] / l;
        cross(r, f, u);
        for (q = 0; q < g->np[i]; q++) {
            const float *p = m->p[i][q];
            const float e[3] = { p[0] - eye[0], p[1] - (n == 1 ? down : 0.0f) - eye[1], p[2] - eye[2] };
            const float d = dot(e, f), h = dot(e, u) / (tall * d), w = dot(e, r) / (wide * d);

            under[n] += d > 0.0f && (h < PANEL_LOW || (h < PANEL_Y && w > PANEL_X)) ? g->wt[i][q] : 0.0f;
            part[n] += d <= 0.0f || dot(e, u) > tall * d || fabsf(dot(e, r)) > wide * d ? g->wt[i][q] : 0.0f;
        }
    }
    *low = place_maxf(under[0] - under[1], 0.0f);
    return place_maxf(part[0] - part[1], 0.0f);
}

/* The part of the foe i (its points as the camera m has them, `shift` further along z) behind the figures of the player's
 * own Pokemon, seen from eye toward look. */
static float own_over(const BmapSight *g, const Cam *m, const float eye[3], const float look[3], int i, const float at[MONS][3], const float size[MONS], float shift)
{
    float f[3], r[3], sum = 0.0f, l;
    int k, q, o;

    f[0] = look[0] - eye[0];
    f[2] = look[2] - eye[2];
    l = sqrtf(f[0] * f[0] + f[2] * f[2]);
    f[0] /= l;
    f[2] /= l;
    r[0] = -f[2];
    r[2] = f[0];
    for (q = 0; q < g->np[i]; q++) {
        const float *p = m->p[i][q];
        float show = 1.0f, way[3];

        for (k = 0; k < 3; k++) {
            way[k] = p[k] - eye[k];
        }
        way[2] -= shift;
        for (o = 0; o < g->nmon / 2; o++) {     /* (an upright picture before the camera) */
            const float cell = FIG_CELL * PIXEL * 2.0f * size[o];
            const float d = (at[o][0] - eye[0]) * f[0] + (at[o][2] - eye[2]) * f[2], w = way[0] * f[0] + way[2] * f[2], t = w > 0.0f ? d / w : 2.0f;
            const float x = (eye[0] + t * way[0] - at[o][0]) * r[0] + (eye[2] + t * way[2] - at[o][2]) * r[2];
            const int ix = (int)floorf(x / cell + 0.5f) + FIG_W / 2, iy = (int)floorf((eye[1] + t * way[1] - at[o][1]) / cell);

            if (t > 0.0f && t < 1.0f && ix >= 0 && ix < FIG_W && iy >= 0 && iy < FIG_H) {
                show *= 1.0f - 0.01f * (float)k_figure[1][iy][ix];
            }
        }
        sum += g->wt[i][q] * (1.0f - show);
    }
    return sum;
}

/* ... more than at the distance the battle asks for (BmapPlaceSpec.foe_dz). */
static float behind_own(const BmapSight *g, const Cam *m, int i, const float at[MONS][3], const float size[MONS])
{
    const float more = g->near.foe_dz - g->sp->foe_dz;      /* (0, or less: nearer) */
    BmapScene far = g->near;
    float eye[3], look[3];

    if (more == 0.0f) {
        return 0.0f;
    }
    memcpy(eye, m->eye0, sizeof eye);
    memcpy(look, m->at0, sizeof look);
    far.foe_dz = g->sp->foe_dz;
    bmap_battle_camera(eye, look, &far);
    return place_maxf(own_over(g, m, m->eye, m->at, i, at, size, 0.0f) - own_over(g, m, eye, look, i, at, size, -more), 0.0f);
}

/* The points of the picture itself, as far off as the nearest of the player's Pokemon stands (own: its place). */
static void screen_points(BmapSight *g, Cam *m, const float own[3])
{
    const float tall = 0.5f * 192.0f * PIXEL, wide = tall * 16.0f / 9.0f;
    float f[3], r[3], u[3], l, d = 0.0f;
    int ix, iy, k, n = 0;

    for (k = 0; k < 3; k++) {
        f[k] = m->at[k] - m->eye[k];
    }
    l = sqrtf(dot(f, f));
    for (k = 0; k < 3; k++) {
        f[k] /= l;
        d += (own[k] - m->eye[k]) * f[k];
        m->lo[MONS][k] = m->hi[MONS][k] = m->eye[k];
    }
    l = sqrtf(f[0] * f[0] + f[2] * f[2]);
    r[0] = -f[2] / l;
    r[1] = 0.0f;
    r[2] = f[0] / l;
    cross(r, f, u);
    for (iy = 0; iy < SCREEN_H; iy++) {
        for (ix = 0; ix < SCREEN_W; ix++) {
            const float sx = (((float)ix + 0.5f) / (float)SCREEN_W * 2.0f - 1.0f) * wide;
            const float sy = (((float)iy + 0.5f) / (float)SCREEN_H * 2.0f - 1.0f) * tall;

            for (k = 0; k < 3; k++) {
                m->p[MONS][n][k] = m->eye[k] + d * (f[k] + sx * r[k] + sy * u[k]);
                m->lo[MONS][k] = place_minf(m->lo[MONS][k], m->p[MONS][n][k]);
                m->hi[MONS][k] = place_maxf(m->hi[MONS][k], m->p[MONS][n][k]);
            }
            n++;
        }
    }
    g->np[MONS] = n;
}

/* The four planes through the eye that hold the points m of the camera between them. */
static void set_sides(const BmapSight *g, Cam *c, int m)
{
    float f[3], r[3], u[3], l, lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    int k, q;

    for (k = 0; k < 3; k++) {
        f[k] = c->at[k] - c->eye[k];
    }
    l = sqrtf(f[0] * f[0] + f[2] * f[2]);
    r[0] = -f[2] / l;
    r[1] = 0.0f;
    r[2] = f[0] / l;
    cross(r, f, u);
    for (q = 0; q < g->np[m]; q++) {
        const float e[3] = { c->p[m][q][0] - c->eye[0], c->p[m][q][1] - c->eye[1], c->p[m][q][2] - c->eye[2] };
        const float d = dot(e, f), x = dot(e, r) / d, y = dot(e, u) / d;

        lo[0] = place_minf(lo[0], x);
        hi[0] = place_maxf(hi[0], x);
        lo[1] = place_minf(lo[1], y);
        hi[1] = place_maxf(hi[1], y);
    }
    for (k = 0; k < 3; k++) {
        c->side[m][0][k] = r[k] - (hi[0] + 1e-4f) * f[k];
        c->side[m][1][k] = (lo[0] - 1e-4f) * f[k] - r[k];
        c->side[m][2][k] = u[k] - (hi[1] + 1e-4f) * f[k];
        c->side[m][3][k] = (lo[1] - 1e-4f) * f[k] - u[k];
    }
}

/* Does the face w lie wholly beside the points m, seen from the camera? */
static int beside(const Cam *c, int m, const float w[3][3])
{
    int s, q, k;
    float e[3][3];

    for (q = 0; q < 3; q++) {
        for (k = 0; k < 3; k++) {
            e[q][k] = w[q][k] - c->eye[k];
        }
    }
    for (s = 0; s < 4; s++) {
        const float *n = c->side[m][s];

        if (dot(e[0], n) > 0.0f && dot(e[1], n) > 0.0f && dot(e[2], n) > 0.0f) {
            return 1;
        }
    }
    return 0;
}

/* The cameras and the points of the Pokemon's figures at the place stood in g->near. */
static void set_cams(BmapSight *g)
{
    const int rule = g->sp->doubles >= 0 && g->sp->doubles < 4 ? g->sp->doubles : 0;
    const BmapScene *o = &g->near;
    const float ca = cosf(o->place_a), sa = sinf(o->place_a);
    float at[MONS][3], size[MONS], mid[3] = { 0.0f, 0.0f, 0.0f };
    BmapScene level = g->near;      /* (the same with the foe's side on the player's level) */
    int water[MONS], c, i, k, ix, iy;

    g->nmon = k_bmap_nslots[rule];
    g->ncam = k_nmenu[rule] + 2;
    for (i = 0; i < g->nmon; i++) {
        at[i][0] = k_bmap_slots[rule][i][0];
        at[i][1] = GROUND_Y;
        at[i][2] = k_bmap_slots[rule][i][1];
        size[i] = bmap_mon_size(at[i]);     /* (of its slot, before the foe is brought nearer: sdk/battle_view.c) */
        if (i >= g->nmon / 2) {             /* (all of the foe's side by the same, not stretched as the map: slot_delta there) */
            at[i][1] += o->foe_dy;
            at[i][2] -= o->foe_dz;
        }
        {
            const float x = o->place_x + (ca * at[i][0] + sa * (at[i][2] - PLACE_SZ)) / g->k;
            const float z = o->place_z + (-sa * at[i][0] + ca * (at[i][2] - PLACE_SZ)) / g->k;

            water[i] = bmap_water_at(g->s, x, z, bmap_stand_y(g->s, x, z));     /* (under a bridge the tile's class is the bridge's) */
        }
        for (k = 0; k < 3; k++) {
            mid[k] += at[i][k] / (float)g->nmon;
        }
    }
    for (c = 0; c < g->ncam; c++) {
        Cam *m = &g->cam[c];
        float rx, rz, l, near = 1e30f, flat[2][3];

        if (c == 0 || c == g->ncam - 1) {
            memcpy(m->eye, c == 0 ? k_bmap_cmd_eye : k_bmap_intro_eye, sizeof m->eye);
            memcpy(m->at, c == 0 ? k_bmap_cmd_target : k_bmap_intro_target, sizeof m->at);
        } else {
            memcpy(m->eye, k_menu[rule][c - 1][0], sizeof m->eye);
            memcpy(m->at, k_menu[rule][c - 1][1], sizeof m->at);
        }
        memcpy(m->eye0, m->eye, sizeof m->eye0);
        memcpy(m->at0, m->at, sizeof m->at0);
        memcpy(flat[0], m->eye, sizeof flat[0]);
        memcpy(flat[1], m->at, sizeof flat[1]);
        level.foe_dy = 0.0f;
        bmap_battle_camera(flat[0], flat[1], &level);
        bmap_battle_camera(m->eye, m->at, o);
        memcpy(m->mid, mid, sizeof mid);
        memset(m->hid, 0, sizeof m->hid);
        m->lens = 0;
        rx = -(m->at[2] - m->eye[2]);           /* (its right, level) */
        rz = m->at[0] - m->eye[0];
        l = sqrtf(rx * rx + rz * rz);
        for (i = 0; i < g->nmon; i++) {
            const int own = i < g->nmon / 2;
            const float px = PIXEL * (own ? 2.0f : 1.0f) * size[i];    /* (a back is drawn twice as large) */
            const float sunk = water[i] ? FIG_SUNK * FIG_HIGH * px : 0.0f;
            const float e[3] = { at[i][0] - m->eye[0], at[i][1] - m->eye[1], at[i][2] - m->eye[2] };
            float all = 0.0f, low = 0.0f;
            int n = 0;

            near = place_minf(near, sqrtf(dot(e, e)));
            for (k = 0; k < 3; k++) {
                m->lo[i][k] = m->hi[i][k] = m->eye[k];
            }
            for (iy = 0; iy < FIG_H; iy++) {
                for (ix = 0; ix < FIG_W; ix++) {
                    const float h = ((float)iy + 0.5f) * FIG_CELL * px - sunk, w = (float)(ix - FIG_W / 2) * FIG_CELL * px;
                    float *p = m->p[i][n];

                    if (k_figure[own][iy][ix] == 0 || (water[i] && h < 0.0f)) {
                        continue;
                    }
                    g->wt[i][n] = (float)k_figure[own][iy][ix];
                    all += g->wt[i][n];
                    p[0] = at[i][0] + rx / l * w;
                    p[1] = at[i][1] + h;
                    p[2] = at[i][2] + rz / l * w;
                    m->back[i][n] = 1e30f;
                    m->dark[i][n] = 0;
                    for (k = 0; k < 3; k++) {
                        m->lo[i][k] = place_minf(m->lo[i][k], p[k]);
                        m->hi[i][k] = place_maxf(m->hi[i][k], p[k]);
                    }
                    n++;
                }
            }
            g->np[i] = n;
            for (k = 0; k < n; k++) {
                g->wt[i][k] /= all;
            }
            if (c == 0) {
                g->low[i] = 0.0f;
            }
            g->out[i] = c == 0 ? 0.0f : c < g->ncam - 1 ? place_maxf(g->out[i], place_minf(CUT * past_edge(g, m, i, (const float (*)[3])flat, i < g->nmon / 2 ? 0.0f : o->foe_dy, &low), 1.0f)) : g->out[i];
            g->cover[i] = c == 0 ? 0.0f : own || c == g->ncam - 1 ? g->cover[i] : place_maxf(g->cover[i], behind_own(g, m, i, at, size));
            if (c > 0 && c < g->ncam - 1 && !own) {
                g->low[i] = place_maxf(g->low[i], low);
            }
            if (c == 1) {
                g->off[i] = water[i] ? 0.0f : beside_floor(g, at[i], rx / l * FIG_CELL * px, rz / l * FIG_CELL * px, own);
            }
        }
        m->ball = 0.5f * near;
        m->steep = BMAP_STEEP(g->s);
        screen_points(g, m, at[0]);
        for (i = 0; i < g->nmon; i++) {
            set_sides(g, m, i);
        }
        set_sides(g, m, MONS);
    }
}

/* Is the point p of a face (its normal n) left out by the camera's clearance, or with a tag, by the trees and objects
 * that go (`out`)?  The renderer's rule (plat_gl3d.c, BD_TREES_OUT).  s, du: the picture's place across there, and
 * the step of p for one repeat of it (NULL: none). */
static int left_out(const Cam *m, const float p[3], const float n[3], int tag, float s, const float *du,
                    const float (*out)[4], unsigned nout)
{
    const float ln = sqrtf(dot(n, n));
    unsigned i;

    if (tag != 0) {
        const int level = fabsf(n[1]) > 0.7f * ln;
        float cx = p[0], cz = p[2], dx = 0.0f, dz = 0.0f, sh = 0.0f;

        if (!level && du != NULL) {
            const float t = floorf(s) + 0.5f - s;

            cx += du[0] * t;
            cz += du[2] * t;
            sh = 0.5f * sqrtf(du[0] * du[0] + du[2] * du[2]);
            if (sh > 1e-6f) {
                dx = du[0] / (2.0f * sh);
                dz = du[2] / (2.0f * sh);
            }
        }
        for (i = 0; i < nout; i++) {
            const float *c = out[i];
            const float rx = cx - c[0], rz = cz - c[2], al = rx * dx + rz * dz, along = place_maxf(fabsf(al) - sh, 0.0f);
            const float bx = rx - al * dx, bz = rz - al * dz;

            if (tag == 255 && (p[0] - c[0]) * (p[0] - c[0]) + (p[2] - c[2]) * (p[2] - c[2]) < (1.5f - c[3]) * (1.5f - c[3])) {
                return 1;
            }
            if (fabsf((float)tag - c[1]) < 0.5f && sqrtf(along * along + bx * bx + bz * bz) < (level ? 40.0f : -c[3])) {
                return 1;
            }
        }
        return 0;
    } else {
        const float e[3] = { m->eye[0] - p[0], m->eye[1] - p[1], m->eye[2] - p[2] };
        const float q[3] = { m->mid[0] - p[0], m->mid[1] - p[1], m->mid[2] - p[2] };
        const float far = sqrtf(dot(e, e)), ne = dot(n, e);
        const int edge = fabsf(ne) < 0.35f * ln * far;

        return far < m->ball && ln > 0.0f
               && (fabsf(n[1]) < 0.7f * ln ? fabsf(n[1]) < m->steep * ln && (ne * dot(n, q) < 0.0f || edge)
                                           : edge && p[1] > m->mid[1] + 1.5f);
    }
}

/* 1: the picture is clear there; 2: black. */
static int clear_pixel(const BmapTexture *t, float s, float q)
{
    const unsigned char *px;
    const int ks = (int)floorf(s), kq = (int)floorf(q);
    int x, y;

    s = t->repeat_s ? s - (float)ks : s;
    q = t->repeat_t ? q - (float)kq : q;
    s = t->repeat_s && t->flip_s && (ks & 1) ? 1.0f - s : s;
    q = t->repeat_t && t->flip_t && (kq & 1) ? 1.0f - q : q;
    x = (int)(s * (float)t->w);
    y = (int)(q * (float)t->h);
    x = x < 0 ? 0 : x >= t->w ? t->w - 1 : x;
    y = y < 0 ? 0 : y >= t->h ? t->h - 1 : y;
    px = &t->rgba[(y * t->w + x) * 4];
    return px[3] < 128 ? 1 : px[0] < 16 && px[1] < 16 && px[2] < 16 ? 2 : 0;
}

/* Something right before the lens: a corner of an upright face, higher than a step, closer than LENS_NEAR along the
 * view and inside the picture (search.c, near_lens). */
#define LENS_NEAR 5.0f
#define LENS_LOW 1.0f
static int at_lens(const Cam *m, const float w[3][3], const float n[3], int tag, const float (*out)[4], unsigned nout)
{
    float f[3], v[3], l, d, side;
    int q, i;

    if (n[1] * n[1] > 0.5f * dot(n, n) || place_maxf(w[0][1], place_maxf(w[1][1], w[2][1])) < GROUND_Y + LENS_LOW) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        f[i] = m->at[i] - m->eye[i];
    }
    l = sqrtf(dot(f, f));
    for (q = 0; q < 3; q++) {
        side = 0.0f;
        for (i = 0; i < 3; i++) {
            v[i] = w[q][i] - m->eye[i];
        }
        d = dot(v, f) / l;
        if (d < 0.3f || d > LENS_NEAR) {
            continue;
        }
        for (i = 0; i < 3; i++) {
            const float o = v[i] - f[i] / l * d;

            side += o * o;
        }
        if (side < 0.36f * d * d && !left_out(m, w[q], n, tag, 0.0f, NULL, out, nout)) {
            return 1;
        }
    }
    return 0;
}

/* The box round all the lines (LENS_NEAR more: what stands at a lens; a room's walls behind the Pokemon: all). */
static void lines_box(BmapSight *g)
{
    int c, m, k;

    for (k = 0; k < 3; k++) {
        g->all_lo[k] = 1e30f;
        g->all_hi[k] = -1e30f;
    }
    for (c = 0; c < g->ncam; c++) {
        for (m = 0; m <= g->nmon; m++) {
            const int q = m < g->nmon ? m : MONS;

            for (k = 0; k < 3; k++) {
                g->all_lo[k] = place_minf(g->all_lo[k], g->cam[c].lo[q][k] - LENS_NEAR);
                g->all_hi[k] = place_maxf(g->all_hi[k], g->cam[c].hi[q][k] + LENS_NEAR);
            }
        }
    }
}

/* Can no line meet what lies in the ball b?  (In a room those of the menu's camera go on behind the Pokemon.) */
static int no_line(const BmapSight *g, const float b[4])
{
    const Cam *c = &g->cam[1];
    const float e[3] = { b[0] - c->eye[0], b[1] - c->eye[1], b[2] - c->eye[2] };
    int k, m, i;

    for (k = 0; k < 3 && b[k] + b[3] >= g->all_lo[k] && b[k] - b[3] <= g->all_hi[k]; k++) {
    }
    if (k == 3) {
        return 0;
    }
    for (m = 0; !g->s->outdoors && m < g->nmon; m++) {
        for (i = 0; i < 4 && dot(e, c->side[m][i]) <= b[3] * sqrtf(dot(c->side[m][i], c->side[m][i])) + 0.01f; i++) {
        }
        if (i == 4) {
            return 0;
        }
    }
    return 1;
}

/* Every line from every camera against every face.  first: the trees and objects are not known yet: what may be one is
 * marked 1, the rest 2.  The second look, which knows them, asks only the faces a line met at the first one: the lines are
 * the same, and no other face can hide anything.  Outdoors what the rest hides (the 2s) stays, whatever trees go; in a
 * room those faces are asked again, for the order of all faces counts for `back`. */
static void look(BmapSight *g, int first, const float (*out)[4], unsigned nout)
{
    const BmapScene *s = &g->near;
    const float *all_lo = g->all_lo, *all_hi = g->all_hi;
    unsigned i, j;
    int c, m, q, k;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        const BmapTexture *t = d->tex >= 0 && (unsigned)d->tex < s->nt && s->t[d->tex].rgba != NULL && s->t[d->tex].w > 0
                               ? &s->t[d->tex] : NULL;

        for (j = d->first; j + 2u < d->first + d->count; j += 3u) {
            const BmapVertex *v = &s->v[j];
            const int may = may_go(g, g->from[i], d, v);
            const int tag = d->keep ? 254 : first ? (may ? 256 : 0) : v->a, mark = first && may ? 1 : 2;
            float w[3][3], a[3], b[3], n[3], lo[3], hi[3];
            unsigned char *met = &g->met[g->face[j / 3u]];
            int outside;

            if (first) {
                *met = 0;
            } else if (!*met) {
                continue;
            }
            for (q = 0; q < 3; q++) {
                w[q][0] = v[q].x;
                w[q][1] = v[q].y;
                w[q][2] = v[q].z;
            }
            for (k = 0; k < 3 && !d->billboard; k++) {
                if ((w[0][k] < all_lo[k] && w[1][k] < all_lo[k] && w[2][k] < all_lo[k])
                    || (w[0][k] > all_hi[k] && w[1][k] > all_hi[k] && w[2][k] > all_hi[k])) {
                    break;
                }
            }
            outside = k < 3 && !d->billboard;
            if (outside && s->outdoors) {
                continue;
            }
            for (c = outside; c < (outside ? 2 : g->ncam); c++) {   /* (behind a Pokemon in a room: the one camera of `on`) */
                Cam *cam = &g->cam[c];
                float e[3], plane, edge[3][3];
                int edges = 0;

                if (d->billboard) {     /* (turned to this camera about its pivot; 2: upright) */
                    float f[3], r[3], u[3], l;

                    for (k = 0; k < 3; k++) {
                        f[k] = cam->at[k] - cam->eye[k];
                    }
                    l = sqrtf(dot(f, f));
                    f[0] /= l;
                    f[1] /= l;
                    f[2] /= l;
                    l = sqrtf(f[0] * f[0] + f[2] * f[2]);
                    r[0] = -f[2] / l;
                    r[1] = 0.0f;
                    r[2] = f[0] / l;
                    cross(r, f, u);
                    if (d->billboard == 2) {
                        u[0] = u[2] = 0.0f;
                        u[1] = 1.0f;
                    }
                    for (q = 0; q < 3; q++) {
                        const float ox = v[q].x - d->pivot[0], oy = v[q].y - d->pivot[1], oz = v[q].z - d->pivot[2];

                        for (k = 0; k < 3; k++) {
                            w[q][k] = d->pivot[k] + ox * r[k] + oy * u[k] - oz * f[k];
                        }
                    }
                }
                if (c == outside || d->billboard) {
                    for (k = 0; k < 3; k++) {
                        a[k] = w[1][k] - w[0][k];
                        b[k] = w[2][k] - w[0][k];
                        lo[k] = place_minf(w[0][k], place_minf(w[1][k], w[2][k]));
                        hi[k] = place_maxf(w[0][k], place_maxf(w[1][k], w[2][k]));
                    }
                    cross(a, b, n);
                }
                for (k = 0; k < 3; k++) {
                    e[k] = cam->eye[k] - w[0][k];
                }
                plane = dot(n, e);
                if (dot(n, n) < 1e-12f || (d->cull == 1 && plane < 0.0f) || (d->cull == 2 && plane > 0.0f)) {
                    continue;
                }
                /* (at_lens takes nothing farther from the eye than 1.2 LENS_NEAR) */
                for (k = 0; k < 3 && lo[k] < cam->eye[k] + 1.2f * LENS_NEAR && hi[k] > cam->eye[k] - 1.2f * LENS_NEAR; k++) {
                }
                *met |= k == 3;
                if (k == 3 && cam->lens < mark && lo[2] < cam->eye[2] && at_lens(cam, (const float (*)[3])w, n, tag, out, nout)) {
                    cam->lens = mark;
                }
                for (m = 0; m <= g->nmon; m++) {
                    const int mon = m < g->nmon;
                    /* (what lies behind a Pokemon: a room's walls, once) */
                    const int on = mon && c == 1 && !s->outdoors;

                    if (m == g->nmon) {
                        if (c != 1 || n[1] * n[1] > 0.5f * dot(n, n)) {
                            continue;       /* (the picture's own points: the menu's camera, upright faces) */
                        }
                        m = MONS;
                    }
                    if (!on && (lo[0] > cam->hi[m][0] || hi[0] < cam->lo[m][0] || lo[1] > cam->hi[m][1] || hi[1] < cam->lo[m][1]
                        || lo[2] > cam->hi[m][2] || hi[2] < cam->lo[m][2])) {
                        continue;
                    }
                    if (beside(cam, m, (const float (*)[3])w)) {
                        continue;
                    }
                    if (edges == 0) {       /* (the planes through the eye and the face's sides) */
                        for (q = 0; q < 3; q++) {
                            const float e0[3] = { w[q][0] - cam->eye[0], w[q][1] - cam->eye[1], w[q][2] - cam->eye[2] };
                            const float e1[3] = { w[(q + 1) % 3][0] - cam->eye[0], w[(q + 1) % 3][1] - cam->eye[1], w[(q + 1) % 3][2] - cam->eye[2] };

                            cross(e0, e1, edge[q]);
                        }
                        edges = 1;
                    }
                    for (q = 0; q < g->np[m]; q++) {
                        const float *to = cam->p[m][q];
                        const float x[3] = { to[0] - w[0][0], to[1] - w[0][1], to[2] - w[0][2] };
                        const float way[3] = { to[0] - cam->eye[0], to[1] - cam->eye[1], to[2] - cam->eye[2] };
                        const float behind = dot(n, x);
                        const int past = (plane > 0.0f) == (behind > 0.0f);     /* (both before the face) */
                        float p[3], r[3], du[3], at, d00, d01, d11, d20, d21, den, u1, u2, det, st = 0.0f;
                        int has_du = 0, px = 0, after;

                        if ((past && !on) || plane == behind) {
                            continue;
                        }
                        {
                            const float s0 = dot(way, edge[0]), s1 = dot(way, edge[1]), s2 = dot(way, edge[2]);

                            if ((s0 > 0.0f || s1 > 0.0f || s2 > 0.0f) && (s0 < 0.0f || s1 < 0.0f || s2 < 0.0f)) {
                                continue;
                            }
                        }
                        *met = 1;
                        at = plane / (plane - behind);
                        after = (1.0f - at) * sqrtf(dot(way, way)) < IN_FRONT;
                        if (at <= 0.0f || (after ? !on || at >= cam->back[m][q] : cam->hid[m][q] >= mark)) {
                            continue;
                        }
                        for (k = 0; k < 3; k++) {
                            p[k] = cam->eye[k] + at * way[k];
                            r[k] = p[k] - w[0][k];
                        }
                        d00 = dot(a, a);
                        d01 = dot(a, b);
                        d11 = dot(b, b);
                        d20 = dot(r, a);
                        d21 = dot(r, b);
                        den = d00 * d11 - d01 * d01;
                        if (den == 0.0f) {
                            continue;
                        }
                        u1 = (d11 * d20 - d01 * d21) / den;
                        u2 = (d00 * d21 - d01 * d20) / den;
                        if (u1 < 0.0f || u2 < 0.0f || u1 + u2 > 1.0f) {
                            continue;
                        }
                        if (t != NULL) {
                            st = v[0].u + u1 * (v[1].u - v[0].u) + u2 * (v[2].u - v[0].u);
                            px = clear_pixel(t, st, v[0].v + u1 * (v[1].v - v[0].v) + u2 * (v[2].v - v[0].v));
                            if (px == 1) {
                                continue;
                            }
                        }
                        det = (v[1].u - v[0].u) * (v[2].v - v[0].v) - (v[2].u - v[0].u) * (v[1].v - v[0].v);
                        if (fabsf(det) > 1e-12f) {
                            for (k = 0; k < 3; k++) {
                                du[k] = (a[k] * (v[2].v - v[0].v) - b[k] * (v[1].v - v[0].v)) / det;
                            }
                            has_du = dot(du, du) < 200.0f * 200.0f;
                        }
                        if (left_out(cam, p, n, tag, st, has_du ? du : NULL, out, nout)) {
                            continue;
                        }
                        if (after) {
                            cam->back[m][q] = at;
                            cam->dark[m][q] = px == 2;
                        } else {
                            cam->hid[m][q] = (unsigned char)mark;
                        }
                    }
                }
            }
        }
    }
}

/* What is hidden, by marks of `least` or more. */
static void add_up(const BmapSight *g, int least, BmapSeen *o)
{
    float still[MONS] = { 0.0f };
    int c, m, q;

    memset(o, 0, sizeof *o);
    for (c = 0; c < g->ncam; c++) {
        const int intro = c == g->ncam - 1;

        for (m = 0; m < g->nmon; m++) {
            float h = 0.0f;

            for (q = 0; q < g->np[m]; q++) {
                h += g->cam[c].hid[m][q] >= least ? g->wt[m][q] : 0.0f;
                if (c == 1 && !g->s->outdoors && (g->cam[c].back[m][q] > 1e29f || g->cam[c].dark[m][q])) {
                    o->black += g->wt[m][q] / (0.5f * (float)g->nmon);
                }
            }
            if (intro) {
                o->intro += h / (0.5f * (float)g->nmon);
            } else {
                still[m] = place_maxf(still[m], h);
            }
        }
        if (g->cam[c].lens >= least) {
            if (intro) {
                o->intro_lens = 1;
            } else {
                o->lens = 1;
            }
        }
    }
    for (q = 0; q < g->np[MONS]; q++) {
        o->wall += g->cam[1].hid[MONS][q] >= least ? 1.0f / (float)g->np[MONS] : 0.0f;
    }
    for (m = 0; m < g->nmon; m++) {
        o->own += m < g->nmon / 2 ? still[m] / (0.5f * (float)g->nmon) : 0.0f;
        o->off += g->off[m] / (0.5f * (float)g->nmon);
        o->out += g->out[m] / (0.5f * (float)g->nmon);
        o->low += g->low[m] / (0.5f * (float)g->nmon);
        o->still += still[m] / (0.5f * (float)g->nmon);
        o->worst = place_maxf(o->worst, still[m] + g->off[m] + g->out[m] + g->cover[m]);
        o->cover += g->cover[m] / (0.5f * (float)g->nmon);
    }
}

int bmap_sight_at(BmapSight *g, float x, float z, double a, int (*worth)(const BmapSeen *least, void *arg), void *arg,
                  BmapSeen *seen)
{
    float out[OUT_MAX][4];
    unsigned nout;
    BmapSeen all;
    int c, i;

    stand_at(g, x, z, a);
    set_cams(g);
    if (worth != NULL) {            /* (what is known without the map's faces may do already) */
        BmapSeen least;

        memset(&least, 0, sizeof least);
        for (i = 0; i < g->nmon; i++) {
            least.off += g->off[i] / (0.5f * (float)g->nmon);
            least.out += g->out[i] / (0.5f * (float)g->nmon);
            least.low += g->low[i] / (0.5f * (float)g->nmon);
            least.worst = place_maxf(least.worst, g->off[i] + g->out[i] + g->cover[i]);
            least.cover += g->cover[i] / (0.5f * (float)g->nmon);
        }
        if (!worth(&least, arg)) {
            return 0;
        }
    }
    lines_box(g);
    if (!stand(g, 1)) {
        return 0;
    }
    look(g, 1, NULL, 0);
    add_up(g, 2, seen);
    add_up(g, 1, &all);
    if (memcmp(seen, &all, sizeof all) == 0) {
        return 1;                   /* (no tree and no object in the way: which of them go does not matter) */
    }
    if (worth != NULL && !worth(seen, arg)) {
        return 0;
    }
    if (!stand(g, 0)) {
        return 0;
    }
    bmap_find_trees(&g->near, g->trees);
    nout = bmap_place_trees(&g->near, out, OUT_MAX);
    for (c = 0; c < g->ncam; c++) {
        for (i = 0; i < (MONS + 1) * POINTS; i++) {
            unsigned char *hid = &g->cam[c].hid[i / POINTS][i % POINTS];

            *hid = g->s->outdoors && *hid == 2 ? 2 : 0;
        }
        for (i = 0; i < MONS * POINTS; i++) {
            g->cam[c].back[i / POINTS][i % POINTS] = 1e30f;
        }
        memset(g->cam[c].dark, 0, sizeof g->cam[c].dark);
        g->cam[c].lens = g->s->outdoors && g->cam[c].lens == 2 ? 2 : 0;
    }
    look(g, 0, (const float (*)[4])out, nout);
    add_up(g, 2, seen);
    return 1;
}

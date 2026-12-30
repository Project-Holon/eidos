/*
 * tools/spot-editor/spots_views.c -- eidos_spots --check-views FILE (tests): how much of each
 * Pokemon the placed map hides from the battle's camera, for places the game's own picker chose.
 *
 * Each line of FILE is "ZONE X Z DEGREES [wild|trainer [single|double|triple|rotation [season [hour]]]]":
 * where the player stands (map units), the way the player looks (0 north, 90 west) and the battle.
 * The battle is placed as sdk/battle_view.c places it (job_spec: the spot table's row and view, else the
 * search), then the map is drawn into a small depth picture from the command camera and from the places the
 * idle camera takes, by the renderer's own rules (the side a face is drawn from, clear pixels, the camera's
 * clearance, the trees and objects left out), and each Pokemon's figure is held against it.  The figure is
 * what share of all Pokemon fill each part of their picture, standing where the battle stands them.  Tall grass
 * does not count: a Pokemon stands in it.
 *
 * "area ID N" takes up to N tiles of a wild area with all four facings (as doubles too where they can be), "line ID
 * [RULE]" the tiles a trainer meets the player on.  "tiles ZONE X0 Z0 X1 Z1" lists the walk tiles of a box instead: class, encounter, height, the wild row.
 *
 * "every" lists where each view of each row stands, to the last bit.
 *
 * It shares nothing with the search's own measurements (engine/world/place/search.c), so it can judge them.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bcam_sim.h"
#include "bmap.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "bmap_views.h"
#include "bmap_views.h"

#define W 320
#define H 180
#define FOV_SIN 0.225f
#define FOV_COS 0.974f
#define NEAR 1.0f
#define FAR 60.0f                       /* (the deepest Pokemon stands at about 45) */
#define FIGURE_PX 60.0f                 /* a middling Pokemon's height, in its own pixels */
#define IN_FRONT 0.3f                   /* the front pass's: the map this much nearer than the Pokemon covers it */
#define SUNK 0.40f                      /* a middling Pokemon's part under deep water */
#define OUT_MAX 32
#define IDLE_MAX 64

static float g_depth[W * H];
static unsigned char g_rgb[W * H * 3];
static int g_paint;
static float g_back[W * H];               /* (BMAP_VIEWS_THROUGH: the nearest back of the ground, a side that is not drawn) */
static int g_through;
static float g_stood[6][3];             /* where the Pokemon of the last measured placement stand */
static int g_nstood;
static float g_steep = 0.7f;            /* BMAP_STEEP of the scene that is drawn */
static float g_through_far = 1e30f;     /* the back of the ground counts up to this far from the camera */
static int g_step = 1;                  /* a picture of every g_step-th pixel, each way */
static float g_back[W * H];               /* (BMAP_VIEWS_THROUGH: the nearest back of the ground, a side that is not drawn) */
static int g_through;
static float g_stood[6][3];             /* where the Pokemon of the last measured placement stand */
static int g_nstood;
static float g_steep = 0.7f;            /* BMAP_STEEP of the scene that is drawn */
static float g_through_far = 1e30f;     /* the back of the ground counts up to this far from the camera */
static int g_step = 1;                  /* a picture of every g_step-th pixel, each way */
static int g_box[4] = { 0, 0, W, H };   /* the part of the picture that is asked for: the Pokemon's */

typedef struct {
    float eye[3], f[3], r[3], u[3];     /* where it stands, its way, its right, its up */
    float mid[3], ball;                 /* the clearance: the battle's middle, its radius */
    float out[OUT_MAX][4];              /* the trees and objects left out */
    unsigned n_out;
} View;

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

static void unit(float a[3])
{
    const float l = sqrtf(dot(a, a));

    a[0] /= l;
    a[1] /= l;
    a[2] /= l;
}

/* The Pokemon's places in the battle (ov094's slot tables): x, z, 1 the foe's side. */
static int slots(int rule, float at[6][3])
{
    static const float k[4][6][2] = {
        { { 0.5f, 7.0f }, { 0.3f, -10.0f } },
        { { -1.69f, 6.38f }, { 2.5f, 7.62f }, { 2.43f, -10.38f }, { -2.2f, -11.56f } },
        { { -4.0f, 7.0f }, { 0.75f, 4.75f }, { 5.19f, 6.19f }, { 4.5f, -12.0f }, { 0.74f, -9.0f }, { -4.39f, -12.0f } },
        { { 0.0f, 7.0f }, { -4.33f, 14.5f }, { 4.33f, 14.5f }, { 0.0f, -8.0f }, { 4.33f, -15.5f }, { -4.33f, -15.5f } },
    };
    const int n = rule == 0 ? 2 : rule == 1 ? 4 : 6;
    int i;

    for (i = 0; i < n; i++) {
        at[i][0] = k[rule][i][0];
        at[i][1] = 0.4f;
        at[i][2] = k[rule][i][1];
    }
    return n;
}

static void look(View *v, const float eye[3], const float target[3])
{
    static const float up[3] = { 0.0f, 1.0f, 0.0f };
    int k;

    for (k = 0; k < 3; k++) {
        v->eye[k] = eye[k];
        v->f[k] = target[k] - eye[k];
    }
    unit(v->f);
    cross(v->f, up, v->r);
    unit(v->r);
    cross(v->r, v->f, v->u);
}

/* Is the pixel of the face at p, with the normal n, the tag and the picture's place st, drawn (plat_gl3d.c:
 * BD_TREES_OUT and the clearance)?  du: the step of p for one repeat of the picture. */
static int drawn(const View *v, const float p[3], const float n[3], int tag, float s, const float du[3], int has_du)
{
    const float ln = sqrtf(dot(n, n));
    unsigned i;

    if (tag > 0) {
        const int level = fabsf(n[1]) > 0.7f * ln;
        float cx = p[0], cz = p[2], dx = 0.0f, dz = 0.0f, sh = 0.0f;

        if (!level && has_du) {
            const float t = floorf(s) + 0.5f - s;

            cx += du[0] * t;
            cz += du[2] * t;
            sh = 0.5f * sqrtf(du[0] * du[0] + du[2] * du[2]);
            if (sh > 1e-6f) {
                dx = du[0] / (2.0f * sh);
                dz = du[2] / (2.0f * sh);
            }
        }
        for (i = 0; i < v->n_out; i++) {
            const float *c = v->out[i];
            const float rx = cx - c[0], rz = cz - c[2], al = rx * dx + rz * dz;
            const float a = fabsf(al) - sh > 0.0f ? fabsf(al) - sh : 0.0f, bx = rx - al * dx, bz = rz - al * dz;

            if (tag == 255 && (p[0] - c[0]) * (p[0] - c[0]) + (p[2] - c[2]) * (p[2] - c[2]) < (1.5f - c[3]) * (1.5f - c[3])) {
                return 0;
            }
            if (fabsf((float)tag - c[1]) < 0.5f && sqrtf(a * a + bx * bx + bz * bz) < (level ? 40.0f : -c[3])) {
                return 0;
            }
        }
        return 1;
    }
    {
        const float e[3] = { v->eye[0] - p[0], v->eye[1] - p[1], v->eye[2] - p[2] };
        const float m[3] = { v->mid[0] - p[0], v->mid[1] - p[1], v->mid[2] - p[2] };
        const float far = sqrtf(dot(e, e)), ne = dot(n, e);
        const int edge = fabsf(ne) < 0.35f * ln * far;

        if (far < v->ball && ln > 0.0f) {
            if (fabsf(n[1]) < 0.7f * ln ? fabsf(n[1]) < g_steep * ln && (ne * dot(n, m) < 0.0f || edge)
                                        : edge && p[1] > v->mid[1] + 1.5f) {
            if (fabsf(n[1]) < 0.7f * ln ? fabsf(n[1]) < g_steep * ln && (ne * dot(n, m) < 0.0f || edge)
                                        : edge && p[1] > v->mid[1] + 1.5f) {
                return 0;
            }
        }
    }
    return 1;
}

static int clear_pixel(const BmapTexture *t, float s, float q, int *px)
{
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
    *px = (y * t->w + x) * 4;
    return t->rgba[*px + 3] < 128;
}

/* One triangle, its corners in the battle, into the depth picture. */
static void triangle(const View *v, const BmapScene *s, const BmapDraw *d, const BmapVertex *c, const float w[3][3])
{
    const BmapTexture *t = d->tex >= 0 && (unsigned)d->tex < s->nt && s->t[d->tex].rgba != NULL && s->t[d->tex].w > 0 ? &s->t[d->tex] : NULL;
    const float tn = FOV_SIN / FOV_COS, fy = 0.5f * (float)H / tn, side = tn * (float)W / (float)H;
    float a[3], b[3], n[3], e[3], cam[3][3], poly[4][3], du[3] = { 0, 0, 0 }, sx[4], sy[4], x0, x1, y0, y1, plane, det;
    float d00, d01, d11, den;
    int i, k, m = 0, x, y, has_du = 0, back = 0;
    float nearest = g_through && !d->billboard ? 0.05f : NEAR, *depth = g_depth;
    int i, k, m = 0, x, y, has_du = 0, back = 0;
    float nearest = g_through && !d->billboard ? 0.05f : NEAR, *depth = g_depth;

    for (k = 0; k < 3; k++) {
        a[k] = w[1][k] - w[0][k];
        b[k] = w[2][k] - w[0][k];
        e[k] = v->eye[k] - w[0][k];
    }
    cross(a, b, n);
    plane = dot(n, e);                  /* above 0: the eye before the face */
    if (dot(n, n) < 1e-12f || (d->cull == 1 && plane < 0.0f) || (d->cull == 2 && plane > 0.0f)) {
        back = g_through && !d->billboard && (d->cull == 1 ? n[1] : -n[1]) > 0.25f * sqrtf(dot(n, n));
        if (!back) {
            return;
        }
        nearest = 0.05f;
        depth = g_back;
        back = g_through && !d->billboard && (d->cull == 1 ? n[1] : -n[1]) > 0.25f * sqrtf(dot(n, n));
        if (!back) {
            return;
        }
        nearest = 0.05f;
        depth = g_back;
    }
    for (i = 0; i < 3; i++) {
        const float q[3] = { w[i][0] - v->eye[0], w[i][1] - v->eye[1], w[i][2] - v->eye[2] };

        cam[i][0] = dot(q, v->r);
        cam[i][1] = dot(q, v->u);
        cam[i][2] = dot(q, v->f);
    }
    if ((cam[0][2] < nearest && cam[1][2] < nearest && cam[2][2] < nearest) || (cam[0][0] > side * cam[0][2] && cam[1][0] > side * cam[1][2] && cam[2][0] > side * cam[2][2])
        || (cam[0][0] < -side * cam[0][2] && cam[1][0] < -side * cam[1][2] && cam[2][0] < -side * cam[2][2])
        || (cam[0][2] > FAR && cam[1][2] > FAR && cam[2][2] > FAR && !g_paint && !g_through)) {
    if ((cam[0][2] < nearest && cam[1][2] < nearest && cam[2][2] < nearest) || (cam[0][0] > side * cam[0][2] && cam[1][0] > side * cam[1][2] && cam[2][0] > side * cam[2][2])
        || (cam[0][0] < -side * cam[0][2] && cam[1][0] < -side * cam[1][2] && cam[2][0] < -side * cam[2][2])
        || (cam[0][2] > FAR && cam[1][2] > FAR && cam[2][2] > FAR && !g_paint && !g_through)) {
        return;                         /* (out of the picture; far behind the foe) */
    }
    for (i = 0; i < 3; i++) {
        const float *p = cam[i], *q = cam[(i + 1) % 3];

        if (p[2] >= nearest) {
            memcpy(poly[m++], p, sizeof poly[0]);
        }
        if ((p[2] >= nearest) != (q[2] >= nearest)) {
            const float g = (nearest - p[2]) / (q[2] - p[2]);
        if (p[2] >= nearest) {
            memcpy(poly[m++], p, sizeof poly[0]);
        }
        if ((p[2] >= nearest) != (q[2] >= nearest)) {
            const float g = (nearest - p[2]) / (q[2] - p[2]);

            for (k = 0; k < 3; k++) {
                poly[m][k] = p[k] + g * (q[k] - p[k]);
            }
            m++;
        }
    }
    if (m < 3) {
        return;
    }
    x0 = y0 = 1e30f;
    x1 = y1 = -1e30f;
    for (i = 0; i < m; i++) {
        sx[i] = 0.5f * (float)W + poly[i][0] / poly[i][2] * fy;
        sy[i] = 0.5f * (float)H - poly[i][1] / poly[i][2] * fy;
        x0 = sx[i] < x0 ? sx[i] : x0;
        x1 = sx[i] > x1 ? sx[i] : x1;
        y0 = sy[i] < y0 ? sy[i] : y0;
        y1 = sy[i] > y1 ? sy[i] : y1;
    }
    x0 = x0 > (float)g_box[0] ? x0 : (float)g_box[0];
    y0 = y0 > (float)g_box[1] ? y0 : (float)g_box[1];
    x1 = x1 < (float)g_box[2] - 0.01f ? x1 : (float)g_box[2] - 0.01f;
    y1 = y1 < (float)g_box[3] - 0.01f ? y1 : (float)g_box[3] - 0.01f;
    if (x0 > x1 || y0 > y1) {
        return;
    }
    d00 = dot(a, a);
    d01 = dot(a, b);
    d11 = dot(b, b);
    den = d00 * d11 - d01 * d01;
    if (den == 0.0f) {
        return;
    }
    det = (c[1].u - c[0].u) * (c[2].v - c[0].v) - (c[2].u - c[0].u) * (c[1].v - c[0].v);
    if (fabsf(det) > 1e-12f) {
        for (k = 0; k < 3; k++) {
            du[k] = (a[k] * (c[2].v - c[0].v) - b[k] * (c[1].v - c[0].v)) / det;
        }
        has_du = dot(du, du) < 200.0f * 200.0f;
    }
    for (y = ((int)y0 + g_step - 1) / g_step * g_step; (float)y <= y1; y += g_step) {
        for (x = ((int)x0 + g_step - 1) / g_step * g_step; (float)x <= x1; x += g_step) {
    for (y = ((int)y0 + g_step - 1) / g_step * g_step; (float)y <= y1; y += g_step) {
        for (x = ((int)x0 + g_step - 1) / g_step * g_step; (float)x <= x1; x += g_step) {
            const float cx = ((float)x + 0.5f - 0.5f * (float)W) / fy, cy = (0.5f * (float)H - (float)y - 0.5f) / fy;
            float ray[3], z, p[3], r[3], d20, d21, u1, u2, down, st, tt;
            int px = 0;

            for (k = 0; k < 3; k++) {
                ray[k] = v->f[k] + cx * v->r[k] + cy * v->u[k];
            }
            down = dot(n, ray);
            if (down == 0.0f) {
                continue;
            }
            z = -plane / down;          /* (along the camera's way: ray has 1 of it) */
            if (z < nearest || z >= depth[y * W + x]) {
            if (z < nearest || z >= depth[y * W + x]) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                p[k] = v->eye[k] + z * ray[k];
                r[k] = p[k] - w[0][k];
            }
            d20 = dot(r, a);
            d21 = dot(r, b);
            u1 = (d11 * d20 - d01 * d21) / den;
            u2 = (d00 * d21 - d01 * d20) / den;
            if (u1 < 0.0f || u2 < 0.0f || u1 + u2 > 1.0f) {
                continue;
            }
            st = c[0].u + u1 * (c[1].u - c[0].u) + u2 * (c[2].u - c[0].u);
            tt = c[0].v + u1 * (c[1].v - c[0].v) + u2 * (c[2].v - c[0].v);
            if (back) {
                if (z < g_through_far && (t == NULL || !clear_pixel(t, st, tt, &px))) {
                    depth[y * W + x] = z;
                }
                continue;
            }
            if (t != NULL && clear_pixel(t, st, tt, &px)) {
                continue;
            }
            if (!drawn(v, p, n, c[0].a, st, du, has_du)) {
                if (g_through && c[0].a == 0 && fabsf(n[1]) > 0.25f * sqrtf(dot(n, n)) && z < g_back[y * W + x]) {
                    g_back[y * W + x] = z;  /* a hillside the clearance leaves out: a hole in it */
                }
                continue;
            }
            if (z < NEAR) {             /* the camera's near plane cuts it away: a hole in the ground */
                g_back[y * W + x] = z < g_back[y * W + x] ? z : g_back[y * W + x];
                continue;
            }
            depth[y * W + x] = z;
            if (back) {
                if (z < g_through_far && (t == NULL || !clear_pixel(t, st, tt, &px))) {
                    depth[y * W + x] = z;
                }
                continue;
            }
            if (t != NULL && clear_pixel(t, st, tt, &px)) {
                continue;
            }
            if (!drawn(v, p, n, c[0].a, st, du, has_du)) {
                if (g_through && c[0].a == 0 && fabsf(n[1]) > 0.25f * sqrtf(dot(n, n)) && z < g_back[y * W + x]) {
                    g_back[y * W + x] = z;  /* a hillside the clearance leaves out: a hole in it */
                }
                continue;
            }
            if (z < NEAR) {             /* the camera's near plane cuts it away: a hole in the ground */
                g_back[y * W + x] = z < g_back[y * W + x] ? z : g_back[y * W + x];
                continue;
            }
            depth[y * W + x] = z;
            if (g_paint) {
                unsigned char *o = &g_rgb[(y * W + x) * 3];

                o[0] = (unsigned char)((t != NULL ? t->rgba[px] : 255) * c[0].r / 255);
                o[1] = (unsigned char)((t != NULL ? t->rgba[px + 1] : 255) * c[0].g / 255);
                o[2] = (unsigned char)((t != NULL ? t->rgba[px + 2] : 255) * c[0].b / 255);
            }
        }
    }
}

/* The triangles that can stand between a camera of the battle and a Pokemon: their first corners, by draw (all of
 * them for a picture). */
static unsigned *g_near;
static unsigned g_nnear;

static void near_ones(const BmapScene *s)
{
    unsigned i, j;
    const int all = getenv("BMAP_VIEWS_DIR") != NULL || getenv("BMAP_VIEWS_THROUGH") != NULL;
    const int all = getenv("BMAP_VIEWS_DIR") != NULL || getenv("BMAP_VIEWS_THROUGH") != NULL;
    int q;

    g_nnear = 0;
    g_near = (unsigned *)realloc(g_near, (s->nv / 3u * 2u + 2u) * sizeof *g_near);
    for (i = 0; g_near != NULL && i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        for (j = d->first; j + 2 < d->first + d->count && j + 2 < s->nv; j += 3) {
            const BmapVertex *c = &s->v[j];
            float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f;

            for (q = 0; q < 3; q++) {
                x0 = c[q].x < x0 ? c[q].x : x0;
                x1 = c[q].x > x1 ? c[q].x : x1;
                z0 = c[q].z < z0 ? c[q].z : z0;
                z1 = c[q].z > z1 ? c[q].z : z1;
            }
            if (d->billboard || all || (x0 < 25.0f && x1 > -20.0f && z0 < 45.0f && z1 > -25.0f)) {
                g_near[g_nnear * 2u] = i;
                g_near[g_nnear++ * 2u + 1u] = j;
            }
        }
    }
}

static void draw_map(const View *v, const BmapScene *s)
{
    unsigned t;
    int k, q;

    g_steep = getenv("BMAP_VIEWS_HILLS_OUT") != NULL ? 0.7f : BMAP_STEEP(s);
    for (k = 0; k < W * H; k++) {
        g_depth[k] = 1e30f;
        g_back[k] = 1e30f;
    g_steep = getenv("BMAP_VIEWS_HILLS_OUT") != NULL ? 0.7f : BMAP_STEEP(s);
    for (k = 0; k < W * H; k++) {
        g_depth[k] = 1e30f;
        g_back[k] = 1e30f;
        g_rgb[k * 3] = 150;
        g_rgb[k * 3 + 1] = 200;
        g_rgb[k * 3 + 2] = 255;
    }
    for (t = 0; t < g_nnear; t++) {
        const BmapDraw *d = &s->d[g_near[t * 2u]];
        const BmapVertex *c = &s->v[g_near[t * 2u + 1u]];
        float w[3][3];

        if (d->grass || d->leafy || d->alpha < 16 || c[0].y < -900.0f) {
            continue;                   /* (what a Pokemon stands in; what one sees through) */
        }
        for (q = 0; q < 3; q++) {
            w[q][0] = c[q].x;
            w[q][1] = c[q].y;
            w[q][2] = c[q].z;
            if (d->billboard) {         /* (turned to the camera about its pivot; 2: upright) */
                const float ox = c[q].x - d->pivot[0], oy = c[q].y - d->pivot[1], oz = c[q].z - d->pivot[2];

                for (k = 0; k < 3; k++) {
                    const float up = d->billboard == 2 ? (k == 1 ? 1.0f : 0.0f) : v->u[k];

                    w[q][k] = d->pivot[k] + ox * v->r[k] + oy * up - oz * v->f[k];
                }
            }
        }
        triangle(v, s, d, c, (const float (*)[3])w);
    }
}

/* A Pokemon's figure: how many of all Pokemon (fronts, then backs; their first pose) fill a cell of FIG_CELL sprite
 * pixels, in hundredths, from the feet up and across the Pokemon's place.  Counted from the game's own pictures. */
#define FIG_W 16
#define FIG_H 12
#define FIG_CELL 8.0f
static const unsigned char k_share[2][FIG_H][FIG_W] = {
    {
        { 0, 0, 0, 0, 2, 9, 24, 38, 39, 34, 19, 5, 1, 0, 0, 0 },
        { 0, 0, 1, 2, 7, 19, 47, 70, 71, 59, 35, 14, 4, 0, 0, 0 },
        { 0, 0, 1, 3, 10, 27, 59, 84, 85, 69, 42, 21, 6, 1, 0, 0 },
        { 0, 0, 0, 3, 12, 32, 62, 88, 87, 68, 43, 22, 7, 1, 0, 0 },
        { 0, 0, 0, 4, 12, 31, 59, 79, 77, 59, 37, 20, 7, 1, 0, 0 },
        { 0, 0, 1, 3, 11, 26, 47, 60, 58, 44, 30, 15, 6, 1, 0, 0 },
        { 0, 0, 0, 3, 9, 19, 33, 42, 40, 31, 20, 11, 4, 1, 0, 0 },
        { 0, 0, 0, 2, 6, 12, 20, 24, 23, 17, 12, 7, 3, 1, 0, 0 },
        { 0, 0, 0, 1, 4, 7, 8, 10, 9, 7, 6, 5, 2, 1, 0, 0 },
        { 0, 0, 0, 1, 2, 2, 3, 3, 3, 2, 3, 3, 2, 1, 0, 0 },
        { 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0 },
    },
    {
        { 0, 0, 0, 1, 5, 15, 33, 43, 43, 32, 12, 3, 1, 0, 0, 0 },
        { 0, 0, 1, 4, 14, 34, 60, 72, 72, 51, 22, 9, 3, 0, 0, 0 },
        { 0, 0, 1, 5, 17, 38, 65, 84, 85, 64, 31, 13, 5, 1, 0, 0 },
        { 0, 0, 1, 5, 16, 38, 65, 85, 89, 67, 37, 14, 5, 1, 0, 0 },
        { 0, 0, 1, 4, 14, 32, 53, 73, 80, 63, 34, 14, 4, 1, 0, 0 },
        { 0, 0, 1, 4, 12, 25, 40, 56, 62, 50, 30, 14, 4, 1, 0, 0 },
        { 0, 0, 0, 3, 8, 17, 28, 38, 42, 36, 21, 10, 3, 1, 0, 0 },
        { 0, 0, 0, 2, 5, 11, 15, 21, 25, 22, 14, 7, 3, 1, 0, 0 },
        { 0, 0, 0, 1, 3, 5, 6, 9, 11, 10, 7, 5, 2, 1, 0, 0 },
        { 0, 0, 0, 1, 2, 3, 2, 4, 4, 3, 3, 3, 2, 0, 0, 0 },
        { 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    },
};
static float g_share[2][FIG_H][FIG_W];

/* The table above, or one Pokemon's own from the file BMAP_VIEWS_ONE (lines "one SIDE ROW COLUMN SHARE"). */
static void load_share(void)
{
    static int done;
    const char *path = getenv("BMAP_VIEWS_ONE");
    FILE *f = path != NULL && !done ? fopen(path, "r") : NULL;
    char line[80];
    int b, y, x;
    float v;

    for (b = 0; !done && b < 2; b++) {
        for (y = 0; y < FIG_H; y++) {
            for (x = 0; x < FIG_W; x++) {
                g_share[b][y][x] = f != NULL ? 0.0f : 0.01f * (float)k_share[b][y][x];
            }
        }
    }
    done = 1;
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        if (sscanf(line, "one %d %d %d %f", &b, &y, &x, &v) == 4 && b >= 0 && b < 2 && y >= 0 && y < FIG_H && x >= 0 && x < FIG_W) {
            g_share[b][y][x] = v;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* Where the figure stands on the screen: `box` its left, top, right and bottom, `at` its place (the feet, sunk in
 * water); returns the pixels of the screen for one of its own. */
static float figure(const View *v, const float p[3], float size, int own, int water, float at[2], float box[4])
{
    const float fy = 0.5f * (float)H * FOV_COS / FOV_SIN;
    const float q[3] = { p[0] - v->eye[0], p[1] - v->eye[1], p[2] - v->eye[2] };
    const float z = dot(q, v->f) > NEAR ? dot(q, v->f) : NEAR;
    /* (its size in the room: a DS line at `size`, its slot's depth before the command camera, two for the own side's back) */
    const float px = (own ? 2.0f : 1.0f) * size * (2.0f * FOV_SIN / FOV_COS / 192.0f) / z * fy;

    at[0] = 0.5f * (float)W + dot(q, v->r) / z * fy;
    at[1] = 0.5f * (float)H - dot(q, v->u) / z * fy + (water ? SUNK * FIGURE_PX * px : 0.0f);
    box[0] = at[0] - 0.5f * FIG_W * FIG_CELL * px;
    box[1] = at[1] - FIG_H * FIG_CELL * px;
    box[2] = at[0] + 0.5f * FIG_W * FIG_CELL * px;
    box[3] = at[1];
    return px;
}

/* The part of the Pokemon at p (its feet) the map covers, 0 to 1, and where its picture leaves the screen, `off`.
 * In water it stands lower by SUNK of its height, and what is under the surface counts neither way (../../engine/world/
 * sunk/rule.h: a walker's 0.34 to 0.52, a swimmer's 0.22 to 0.60). */
static float covered(const View *v, const float p[3], float size, int own, int water, float *off)
{
    const float q[3] = { p[0] - v->eye[0], p[1] - v->eye[1], p[2] - v->eye[2] };
    const float z = dot(q, v->f);
    float o[2], b[4], n = 0.0f, hid = 0.0f, out = 0.0f;
    const float px = figure(v, p, size, own, water, o, b), surface = o[1] - (water ? SUNK * FIGURE_PX * px : 0.0f);
    int x, y;

    for (y = (int)floorf(b[1]); y <= (int)b[3]; y++) {
        for (x = (int)floorf(b[0]); x <= (int)b[2]; x++) {
            const int ix = (int)floorf(((float)x + 0.5f - b[0]) / (FIG_CELL * px)), iy = (int)floorf((o[1] - (float)y - 0.5f) / (FIG_CELL * px));
            const float w = ix >= 0 && ix < FIG_W && iy >= 0 && iy < FIG_H ? g_share[own][iy][ix] : 0.0f;

            if (z < NEAR || w <= 0.0f || (water && (float)y + 0.5f > surface)) {
                continue;
            }
            n += w;
            if (x < 0 || y < 0 || x >= W || y >= H) {
                out += w;
                continue;
            }
            hid += g_depth[y * W + x] < z - IN_FRONT ? w : 0.0f;
            if (g_paint) {
                unsigned char *c = &g_rgb[(y * W + x) * 3];
                const int h = g_depth[y * W + x] < z - IN_FRONT;
                const float a = 0.6f * w;

                c[0] = (unsigned char)((1.0f - a) * (float)c[0] + a * (h ? 255.0f : own ? 80.0f : 255.0f));
                c[1] = (unsigned char)((1.0f - a) * (float)c[1] + a * (h ? 0.0f : own ? 255.0f : 220.0f));
                c[2] = (unsigned char)((1.0f - a) * (float)c[2] + a * (h ? 0.0f : 40.0f));
            }
        }
    }
    *off = n > 0.0f ? out / n : 1.0f;
    return n - out > 0.0f ? hid / (n - out) : 1.0f;
}

/* How many of the feet, the middle and the head of the Pokemon at p the map hides on its middle line, 0 to 3. */
static int middle_hidden(const View *v, const float p[3], int side)
{
    static const float up[3] = { 0.2f, 1.4f, 2.8f };    /* (the search's 0.6, 1.8 and 3.2 over a ground at 0.4) */
    const float fy = 0.5f * (float)H * FOV_COS / FOV_SIN;
    int i, n = 0;

    for (i = 0; i < 3; i++) {
        const float q[3] = { p[0] - v->eye[0] + 1.5f * (float)side * v->r[0], p[1] + up[i] - v->eye[1],
                             p[2] - v->eye[2] + 1.5f * (float)side * v->r[2] };
        const float z = dot(q, v->f);
        const int x = (int)(0.5f * (float)W + dot(q, v->r) / z * fy), y = (int)(0.5f * (float)H - dot(q, v->u) / z * fy);

        n += x >= 0 && y >= 0 && x < W && y < H && g_depth[y * W + x] < z - IN_FRONT;
    }
    return n;
}

static int g_mid[2][3];                 /* from the first camera: each side's first Pokemon, its middle line and its two sides */

static void write_ppm(const char *dir, const char *name)
{
    char path[600];
    FILE *f;

    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (f != NULL) {
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        fwrite(g_rgb, 1, sizeof g_rgb, f);
        fclose(f);
    }
}

/* What the map hides on the placed scene: of each Pokemon, h[0] from the camera the picker calls the
 * command camera, h[1] the most from where the camera waits while the player chooses (each Pokemon's own menu camera
 * in a double or triple), h[2] the most from any place of the idle camera, h[3] the mean over them, h[4] from
 * the intro's camera. */
static int measure(const BmapScene *s, int rule, float h[5][6], const char *name)
{
    static float idle[IDLE_MAX][2][3];
    static int n_idle = -1;
    const char *dir = getenv("BMAP_VIEWS_DIR");
    static const float k_cam[2][2][3] = {
        { { 6.7f, 6.7f, 17.3f }, { 0.0f, 2.6f, 0.0f } }, { { 16.7f, 7.7f, 33.3f }, { 6.0f, 4.6f, 16.0f } },
    };
    /* (the menus', by the rule: the effect scripts a/0/6/7, 14 to 20, and the choice of a target) */
    static const float k_menu[4][4][2][3] = {
        { { { 5.7f, 5.2f, 17.3f }, { -1.0f, 1.1f, 0.0f } } },
        { { { 2.7f, 5.2f, 17.3f }, { -4.0f, 1.1f, 0.0f } }, { { 7.7f, 5.2f, 17.3f }, { 1.0f, 1.1f, 0.0f } },
          { { 8.7f, 7.7f, 23.8f }, { 2.0f, 3.6f, 6.5f } } },
        { { { 0.7f, 5.2f, 17.3f }, { -6.0f, 1.1f, 0.0f } }, { { 5.7f, 5.2f, 17.3f }, { -1.0f, 1.1f, 0.0f } },
          { { 9.7f, 5.2f, 17.3f }, { 3.0f, 1.1f, 0.0f } }, { { 8.7f, 7.7f, 23.8f }, { 2.0f, 3.6f, 6.5f } } },
        { { { 8.7f, 7.7f, 27.3f }, { 2.0f, 3.6f, 10.0f } } },
    };
    static const int k_nmenu[4] = { 1, 3, 4, 1 };
    const int nm = k_nmenu[rule];
    float at[6][3], size[6];
    const int n = slots(rule, at);
    View v;
    int i, c, water[6];

    if (n_idle < 0 && getenv("BMAP_VIEWS_IDLE") == NULL) {
        n_idle = 0;                 /* (the idle camera only when asked for) */
    }
    if (n_idle < 0) {
        BcamFrame *fr = NULL;
        int nf = 0;

        n_idle = 0;
        if (bcam_sim_run(BCAM_IDLE, -1, 0, 1, &fr, &nf) == 0) {
            const int step = nf / 12 > 0 ? nf / 12 : 1;

            for (i = 0; getenv("BMAP_VIEWS_IDLE") != NULL && i < nf; i += 10) {
                fprintf(stderr, "idle %d %.2f %.2f %.2f at %.2f %.2f %.2f\n", i, (double)fr[i].eye[0], (double)fr[i].eye[1],
                        (double)fr[i].eye[2], (double)fr[i].target[0], (double)fr[i].target[1], (double)fr[i].target[2]);
            }
            for (i = 0; i < nf && n_idle < IDLE_MAX; i += step) {
                memcpy(idle[n_idle][0], fr[i].eye, sizeof idle[0][0]);
                memcpy(idle[n_idle++][1], fr[i].target, sizeof idle[0][1]);
            }
            free(fr);
        }
        fprintf(stderr, "views: %d frames of the idle camera, %d taken\n", nf, n_idle);
        for (i = 0; i < n_idle; i++) {
            fprintf(stderr, "views: idle eye %.2f %.2f %.2f at %.2f %.2f %.2f\n", (double)idle[i][0][0], (double)idle[i][0][1],
                    (double)idle[i][0][2], (double)idle[i][1][0], (double)idle[i][1][1], (double)idle[i][1][2]);
        }
    }
    memset(h, 0, 5 * sizeof h[0]);
    memset(&v, 0, sizeof v);
    v.n_out = bmap_place_trees(s, v.out, OUT_MAX);
    for (i = 0; i < n; i++) {
        const float k = s->place_k, ca = cosf(s->place_a), sa = sinf(s->place_a);
        float mx, mz;

        size[i] = bmap_view_depth(k_cam[0][0], k_cam[0][1], at[i]);     /* (before the foe is brought nearer) */
        if (i >= n / 2) {           /* (the slots of the foe's side move by the same: sdk/battle_view.c, slot_delta) */
            at[i][1] += s->foe_dy;
            at[i][2] -= s->foe_dz;
        }
        mx = s->place_x + (ca * at[i][0] + sa * (at[i][2] - BMAP_SLOT_Z)) / k;
        mz = s->place_z + (-sa * at[i][0] + ca * (at[i][2] - BMAP_SLOT_Z)) / k;
        water[i] = bmap_tile(s, mx, mz) == BMAP_TILE_WATER;
        v.mid[0] += at[i][0] / (float)n;
        v.mid[1] += at[i][1] / (float)n;
        v.mid[2] += at[i][2] / (float)n;
        memcpy(g_stood[i], at[i], sizeof g_stood[0]);
        g_nstood = i + 1;
        memcpy(g_stood[i], at[i], sizeof g_stood[0]);
        g_nstood = i + 1;
    }
    near_ones(s);
    load_share();
    for (c = 0; c < (getenv("BMAP_VIEWS_CAM") != NULL ? 1 : 2 + nm + n_idle); c++) {
        const float (*cam)[3] = c < 2 ? k_cam[c] : c < 2 + nm ? k_menu[rule][c - 2] : idle[c - 2 - nm];
        float eye[3], target[3], off, near = 1e30f;

        memcpy(eye, cam[0], sizeof eye);
        memcpy(target, cam[1], sizeof target);
        if (c == 0 && getenv("BMAP_VIEWS_CAM") != NULL) {   /* (another camera, "ex ey ez tx ty tz") */
            (void)sscanf(getenv("BMAP_VIEWS_CAM"), "%f %f %f %f %f %f", &eye[0], &eye[1], &eye[2], &target[0], &target[1], &target[2]);
        }
        bmap_battle_camera(eye, target, s);
        look(&v, eye, target);
        for (i = 0; i < n; i++) {
            const float q[3] = { at[i][0] - eye[0], at[i][1] - eye[1], at[i][2] - eye[2] };
            const float l = sqrtf(dot(q, q));

            near = l < near ? l : near;
        }
        v.ball = 0.5f * near;
        g_paint = dir != NULL && (c == 0 || (c >= 2 && c < 2 + nm) || (c >= 2 + nm && getenv("BMAP_VIEWS_ALL") != NULL));
        g_box[0] = g_box[1] = g_paint ? 0 : 9999;
        g_box[2] = g_paint ? W : 0;
        g_box[3] = g_paint ? H : 0;
        for (i = 0; !g_paint && i < n; i++) {
            float o[2], b[4];

            figure(&v, at[i], size[i], i < n / 2, water[i], o, b);
            g_box[0] = (int)b[0] - 2 < g_box[0] ? (int)b[0] - 2 : g_box[0];
            g_box[1] = (int)b[1] - 2 < g_box[1] ? (int)b[1] - 2 : g_box[1];
            g_box[2] = (int)b[2] + 3 > g_box[2] ? (int)b[2] + 3 : g_box[2];
            g_box[3] = (int)b[3] + 3 > g_box[3] ? (int)b[3] + 3 : g_box[3];
        }
        g_box[0] = g_box[0] < 0 ? 0 : g_box[0];
        g_box[1] = g_box[1] < 0 ? 0 : g_box[1];
        g_box[2] = g_box[2] > W ? W : g_box[2];
        g_box[3] = g_box[3] > H ? H : g_box[3];
        draw_map(&v, s);
        for (i = 0; i < n; i++) {
            const float x = covered(&v, at[i], size[i], i < n / 2, water[i], &off);
            const int to = c == 0 ? 0 : c == 1 ? 4 : c < 2 + nm ? 1 : 2;

            h[to][i] = x > h[to][i] ? x : h[to][i];
            h[3][i] += c >= 2 + nm ? x / (float)n_idle : 0.0f;
        }
        for (i = 0; c == 0 && i < 6; i++) {
            g_mid[i / 3][i % 3] = middle_hidden(&v, at[i / 3 * (n / 2)], i % 3 == 0 ? 0 : i % 3 == 1 ? -1 : 1);
        }
        if (g_paint) {
            char one[140];

            snprintf(one, sizeof one, "%s%s%d", name, c == 0 ? "" : c < 2 + nm ? "_menu" : "_", c == 0 ? 0 : c < 2 + nm ? c - 2 : c - 2 - nm);
            write_ppm(dir, one);
            if (c >= 2 + nm) {
                fprintf(stderr, "views: %s eye %.2f %.2f %.2f hidden %.2f %.2f\n", one, (double)eye[0], (double)eye[1], (double)eye[2],
                        (double)h[3][0] * n_idle, (double)h[3][1] * n_idle);
            }
        }
    }
    return n;
}

/* The idle moves' cameras inside a hill: the largest share of the picture that looks through the back of the ground
 * (a face that looks up, seen from under it, nearer than what is drawn and at most BMAP_VIEWS_THROUGH from the
 * camera: the far side of a roof or a tree's crown shows to nobody), through a face the near plane cuts away, or at
 * nothing where the camera looks down, or through a slope that the camera's clearance leaves out; its frame, and the
 * mean.  Every 24th frame is looked at, and every fourth one round those that look through. */
#define THROUGH_STEP 24
#define THROUGH_FINE 4

/* The last picture's visible fault: its empty share, and the cut edges as a share of its width.  A back is not drawn, so a camera
 * inside a rock shows the room as if the rock were not there: no fault.  A cut edge is where a slope's drawn side ends in the
 * air at its own back, with something farther away behind. */
static float g_cut, g_empty;

static int cut_edge(int k, int j)
{
    return !(g_back[j] < g_depth[j] - 0.05f) && g_depth[j] < 1e20f && fabsf(g_depth[j] - g_back[k]) < 0.5f + 0.08f * g_back[k] &&
           g_depth[k] > 1.25f * g_depth[j] + 1.0f;
}

static float through_at(const BmapScene *s, View *v, const BcamFrame *fr)
{
    float eye[3], target[3];
    int k, seen = 0, empty = 0, edge = 0;
    const float fy = 0.5f * (float)H / (FOV_SIN / FOV_COS);
    float near = 1e30f;

    memcpy(eye, fr->eye, sizeof eye);
    memcpy(target, fr->target, sizeof target);
    bmap_battle_camera(eye, target, s);
    look(v, eye, target);
    memset(v->mid, 0, sizeof v->mid);
    for (k = 0; k < g_nstood; k++) {
        const float q[3] = { g_stood[k][0] - eye[0], g_stood[k][1] - eye[1], g_stood[k][2] - eye[2] };

        near = sqrtf(dot(q, q)) < near ? sqrtf(dot(q, q)) : near;
        v->mid[0] += g_stood[k][0] / (float)g_nstood;
        v->mid[1] += g_stood[k][1] / (float)g_nstood;
        v->mid[2] += g_stood[k][2] / (float)g_nstood;
    }
    v->ball = g_nstood > 0 ? 0.5f * near : 0.0f;
    draw_map(v, s);
    for (k = 0; k < W * H; k++) {
        const float down = v->f[1] + (0.5f * (float)H - (float)(k / W) - 0.5f) / fy * v->u[1];

        if (k / W % g_step != 0 || k % W % g_step != 0) {
            continue;
        }
        if (g_back[k] < g_depth[k] - 0.05f || (g_depth[k] > 1e20f && down < -0.12f)) {
            seen++;
            if (!(g_back[k] < g_depth[k] - 0.05f)) {
                empty++;
            } else {
                edge += (k % W >= g_step && cut_edge(k, k - g_step)) || (k % W + g_step < W && cut_edge(k, k + g_step)) ||
                        (k / W >= g_step && cut_edge(k, k - g_step * W)) || (k / W + g_step < H && cut_edge(k, k + g_step * W));
            }
            g_rgb[k * 3] = 255;
            g_rgb[k * 3 + 1] = (unsigned char)(g_rgb[k * 3 + 1] / 2);
            g_rgb[k * 3 + 2] = (unsigned char)(g_rgb[k * 3 + 2] / 2);
        }
    }
    g_empty = (float)(empty * g_step * g_step) / (float)(W * H);
    g_cut = g_empty + (float)(edge * g_step) / (float)W;
    return (float)(seen * g_step * g_step) / (float)(W * H);
}

static float g_cut_mean, g_cut_most, g_empty_mean;
static int g_cut_frame;

static float through(const BmapScene *s, const char *name, int *frame, float *mean)
{
    static BcamFrame *fr;
    static int nf = -1;
    const char *dir = getenv("BMAP_VIEWS_DIR");
    float most = 0.0f, before = 0.0f, now;
    View v;
    int i, k, n = 0;

    g_step = 4;
    if (getenv("BMAP_VIEWS_THROUGH") != NULL && atof(getenv("BMAP_VIEWS_THROUGH")) > 1.0) {
        g_through_far = (float)atof(getenv("BMAP_VIEWS_THROUGH"));
    }
    if (nf < 0 && bcam_sim_run(BCAM_IDLE, -1, 0, 1, &fr, &nf) != 0) {
        nf = 0;
    }
    *frame = g_cut_frame = -1;
    *mean = g_cut_mean = g_empty_mean = g_cut_most = 0.0f;
    memset(&v, 0, sizeof v);
    v.n_out = bmap_place_trees(s, v.out, OUT_MAX);
    g_through = 1;
    g_box[0] = g_box[1] = 0;
    g_box[2] = W;
    g_box[3] = H;
    for (i = 0; i < nf; i += THROUGH_STEP, n++, before = now) {
        now = through_at(s, &v, &fr[i]);
        *mean += now;
        g_cut_mean += g_cut;
        g_empty_mean += g_empty;
        if (g_cut > g_cut_most) {
            g_cut_most = g_cut;
            g_cut_frame = i;
        }
        if (now > most) {
            most = now;
            *frame = i;
        }
        if ((now <= 0.0f && before <= 0.0f) || getenv("BMAP_VIEWS_COARSE") != NULL) {
            continue;
        }
        for (k = i - THROUGH_STEP + THROUGH_FINE; k < i; k += THROUGH_FINE) {
            const float one = k > 0 ? through_at(s, &v, &fr[k]) : 0.0f;

            if (one > most) {
                most = one;
                *frame = k;
            }
            if (k > 0 && g_cut > g_cut_most) {
                g_cut_most = g_cut;
                g_cut_frame = k;
            }
        }
    }
    *mean /= n > 0 ? (float)n : 1.0f;
    g_cut_mean /= n > 0 ? (float)n : 1.0f;
    g_empty_mean /= n > 0 ? (float)n : 1.0f;
    g_step = 1;
    g_paint = dir != NULL;
    if (dir != NULL && getenv("BMAP_VIEWS_FILM") != NULL) {     /* every so many frames as a picture */
        const int every = atoi(getenv("BMAP_VIEWS_FILM"));

        for (i = 0; every > 0 && i < nf; i += every) {
            char one[140];

            through_at(s, &v, &fr[i]);
            snprintf(one, sizeof one, "%s_f%05d", name, i);
            write_ppm(dir, one);
        }
    }
    if (g_cut_frame >= 0) {
        (void)through_at(s, &v, &fr[g_cut_frame]);
    }
    if (dir != NULL && g_cut_frame >= 0) {
        char one[140];

        snprintf(one, sizeof one, "%s_through", name);
        write_ppm(dir, one);
    }
    g_through = g_paint = 0;
    return most;
}

/* The idle moves' cameras inside a hill: the largest share of the picture that looks through the back of the ground
 * (a face that looks up, seen from under it, nearer than what is drawn and at most BMAP_VIEWS_THROUGH from the
 * camera: the far side of a roof or a tree's crown shows to nobody), through a face the near plane cuts away, or at
 * nothing where the camera looks down, or through a slope that the camera's clearance leaves out; its frame, and the
 * mean.  Every 24th frame is looked at, and every fourth one round those that look through. */
#define THROUGH_STEP 24
#define THROUGH_FINE 4

/* The last picture's visible fault: its empty share, and the cut edges as a share of its width.  A back is not drawn, so a camera
 * inside a rock shows the room as if the rock were not there: no fault.  A cut edge is where a slope's drawn side ends in the
 * air at its own back, with something farther away behind. */
static float g_cut, g_empty;

static int cut_edge(int k, int j)
{
    return !(g_back[j] < g_depth[j] - 0.05f) && g_depth[j] < 1e20f && fabsf(g_depth[j] - g_back[k]) < 0.5f + 0.08f * g_back[k] &&
           g_depth[k] > 1.25f * g_depth[j] + 1.0f;
}

static float through_at(const BmapScene *s, View *v, const BcamFrame *fr)
{
    float eye[3], target[3];
    int k, seen = 0, empty = 0, edge = 0;
    const float fy = 0.5f * (float)H / (FOV_SIN / FOV_COS);
    float near = 1e30f;

    memcpy(eye, fr->eye, sizeof eye);
    memcpy(target, fr->target, sizeof target);
    bmap_battle_camera(eye, target, s);
    look(v, eye, target);
    memset(v->mid, 0, sizeof v->mid);
    for (k = 0; k < g_nstood; k++) {
        const float q[3] = { g_stood[k][0] - eye[0], g_stood[k][1] - eye[1], g_stood[k][2] - eye[2] };

        near = sqrtf(dot(q, q)) < near ? sqrtf(dot(q, q)) : near;
        v->mid[0] += g_stood[k][0] / (float)g_nstood;
        v->mid[1] += g_stood[k][1] / (float)g_nstood;
        v->mid[2] += g_stood[k][2] / (float)g_nstood;
    }
    v->ball = g_nstood > 0 ? 0.5f * near : 0.0f;
    draw_map(v, s);
    for (k = 0; k < W * H; k++) {
        const float down = v->f[1] + (0.5f * (float)H - (float)(k / W) - 0.5f) / fy * v->u[1];

        if (k / W % g_step != 0 || k % W % g_step != 0) {
            continue;
        }
        if (g_back[k] < g_depth[k] - 0.05f || (g_depth[k] > 1e20f && down < -0.12f)) {
            seen++;
            if (!(g_back[k] < g_depth[k] - 0.05f)) {
                empty++;
            } else {
                edge += (k % W >= g_step && cut_edge(k, k - g_step)) || (k % W + g_step < W && cut_edge(k, k + g_step)) ||
                        (k / W >= g_step && cut_edge(k, k - g_step * W)) || (k / W + g_step < H && cut_edge(k, k + g_step * W));
            }
            g_rgb[k * 3] = 255;
            g_rgb[k * 3 + 1] = (unsigned char)(g_rgb[k * 3 + 1] / 2);
            g_rgb[k * 3 + 2] = (unsigned char)(g_rgb[k * 3 + 2] / 2);
        }
    }
    g_empty = (float)(empty * g_step * g_step) / (float)(W * H);
    g_cut = g_empty + (float)(edge * g_step) / (float)W;
    return (float)(seen * g_step * g_step) / (float)(W * H);
}

static float g_cut_mean, g_cut_most, g_empty_mean;
static int g_cut_frame;

static float through(const BmapScene *s, const char *name, int *frame, float *mean)
{
    static BcamFrame *fr;
    static int nf = -1;
    const char *dir = getenv("BMAP_VIEWS_DIR");
    float most = 0.0f, before = 0.0f, now;
    View v;
    int i, k, n = 0;

    g_step = 4;
    if (getenv("BMAP_VIEWS_THROUGH") != NULL && atof(getenv("BMAP_VIEWS_THROUGH")) > 1.0) {
        g_through_far = (float)atof(getenv("BMAP_VIEWS_THROUGH"));
    }
    if (nf < 0 && bcam_sim_run(BCAM_IDLE, -1, 0, 1, &fr, &nf) != 0) {
        nf = 0;
    }
    *frame = g_cut_frame = -1;
    *mean = g_cut_mean = g_empty_mean = g_cut_most = 0.0f;
    memset(&v, 0, sizeof v);
    v.n_out = bmap_place_trees(s, v.out, OUT_MAX);
    g_through = 1;
    g_box[0] = g_box[1] = 0;
    g_box[2] = W;
    g_box[3] = H;
    for (i = 0; i < nf; i += THROUGH_STEP, n++, before = now) {
        now = through_at(s, &v, &fr[i]);
        *mean += now;
        g_cut_mean += g_cut;
        g_empty_mean += g_empty;
        if (g_cut > g_cut_most) {
            g_cut_most = g_cut;
            g_cut_frame = i;
        }
        if (now > most) {
            most = now;
            *frame = i;
        }
        if ((now <= 0.0f && before <= 0.0f) || getenv("BMAP_VIEWS_COARSE") != NULL) {
            continue;
        }
        for (k = i - THROUGH_STEP + THROUGH_FINE; k < i; k += THROUGH_FINE) {
            const float one = k > 0 ? through_at(s, &v, &fr[k]) : 0.0f;

            if (one > most) {
                most = one;
                *frame = k;
            }
            if (k > 0 && g_cut > g_cut_most) {
                g_cut_most = g_cut;
                g_cut_frame = k;
            }
        }
    }
    *mean /= n > 0 ? (float)n : 1.0f;
    g_cut_mean /= n > 0 ? (float)n : 1.0f;
    g_empty_mean /= n > 0 ? (float)n : 1.0f;
    g_step = 1;
    g_paint = dir != NULL;
    if (dir != NULL && getenv("BMAP_VIEWS_FILM") != NULL) {     /* every so many frames as a picture */
        const int every = atoi(getenv("BMAP_VIEWS_FILM"));

        for (i = 0; every > 0 && i < nf; i += every) {
            char one[140];

            through_at(s, &v, &fr[i]);
            snprintf(one, sizeof one, "%s_f%05d", name, i);
            write_ppm(dir, one);
        }
    }
    if (g_cut_frame >= 0) {
        (void)through_at(s, &v, &fr[g_cut_frame]);
    }
    if (dir != NULL && g_cut_frame >= 0) {
        char one[140];

        snprintf(one, sizeof one, "%s_through", name);
        write_ppm(dir, one);
    }
    g_through = g_paint = 0;
    return most;
}

static unsigned facing_of(float deg)
{
    return (unsigned)(fmod((double)deg + 360.0, 360.0) * 65536.0 / 360.0 + 0.5) & 0xFFFFu;
}

/* The row and view the game takes (sdk/battle_view.c job_spec, a wild battle or a trainer met on its line). */
static int row_of(unsigned zone, int trainer, float x, float z, unsigned facing)
{
    int row = bmap_spots_find(zone, trainer, x, z);

    if (row < 0 && trainer) {
        row = bmap_spots_find_trainer(zone, 0, x, z);
    }
    return row < 0 ? -1 : bmap_spots_pick_view(row, x, z, facing);
}

static int g_have;
static BmapScene g_base;

static int base_for(unsigned zone, float x, float z, int season, int hour)
{
    static unsigned bz;
    static float cx, cz;
    static int bs, bh;

    if (g_have && bz == zone && bs == season && bh == hour && (x - cx) * (x - cx) + (z - cz) * (z - cz) < 200.0f * 200.0f) {
        return 1;
    }
    if (g_have) {
        bmap_free(&g_base);
        g_have = 0;
    }
    bmap_set_rider(x, z, 0.0f, 0);
    if (bmap_build(&g_base, zone, x, z, season, hour, 0) != 0) {
        return 0;
    }
    g_have = 1;
    bz = zone;
    cx = x;
    cz = z;
    bs = season;
    bh = hour;
    return 1;
}

static void list_tiles(unsigned zone, const int b[4])
{
    int x, z;

    for (z = b[1]; z <= b[3]; z++) {
        for (x = b[0]; x <= b[2]; x++) {
            const float mx = (float)x * 16.0f + 8.0f, mz = (float)z * 16.0f + 8.0f;
            float y = -999.0f;
            int row;

            if (!base_for(zone, mx, mz, 1, 18)) {
                continue;
            }
            row = bmap_spots_find(zone, 0, mx, mz);
            (void)bmap_tile_height(&g_base, mx, mz, &y);
            printf("tile %u %d %d class %d wild %d y %.1f row %s\n", zone, x, z, bmap_tile(&g_base, mx, mz),
                   bmap_tile_encounter(&g_base, mx, mz) != 0, (double)y, row >= 0 ? bmap_spots_get(row)->id : "none");
        }
    }
}

/* the measured views ask the map which side of the waterline a place is on */
static int water_at(const void *map, float x, float z, float y)
{
    return bmap_water_at((const BmapScene *)map, x, z, y);
}

/* the measured views ask the map which side of the waterline a place is on */
static int water_at(const void *map, float x, float z, float y)
{
    return bmap_water_at((const BmapScene *)map, x, z, y);
}

static int g_fixed;                      /* the place as given, no search ("at") */

static void one_place(unsigned zone, float x, float z, float deg, int trainer, int mode, int season, int hour)
{
    static const char *const k_rule[4] = { "single", "double", "triple", "rotation" };
    char name[96];
    BmapScene placed;
    BmapPlaceSpec sp;
    const BmapSpot *r;
    float y, h[5][6], where[5], m[32];
    int nm, row, n, i, k;
    clock_t t0, t1;
    double ms;

    if (!base_for(zone, x, z, season, hour)) {
        printf("%u %.0f %.0f %.0f no map\n", zone, (double)x, (double)z, (double)deg);
        return;
    }
    row = row_of(zone, trainer, x, z, facing_of(deg));
    r = bmap_spots_get(row);
    bmap_spots_spec(r, x, z, facing_of(deg), &sp);
    if (!g_fixed && mode == 0 && getenv("BMAP_NO_MEASURED") == NULL) {     /* as the game does (sdk/battle_view.c, job_spec) */
        const int has = bmap_tile_height(&g_base, x, z, &y);

        (void)bmap_views_apply(r, x, has, y, z, facing_of(deg), water_at, &g_base, &sp);
    }
    if (!g_fixed && mode == 0 && getenv("BMAP_NO_MEASURED") == NULL) {     /* as the game does (sdk/battle_view.c, job_spec) */
        const int has = bmap_tile_height(&g_base, x, z, &y);

        (void)bmap_views_apply(r, x, has, y, z, facing_of(deg), water_at, &g_base, &sp);
    }
    if (g_fixed) {                  /* (the row's own cameras and distance, the place as given) */
        sp.px = x;
        sp.pz = z;
        sp.facing = facing_of(deg);
        sp.reach = -1;
        sp.turn = sp.no_back = sp.has_rect = sp.has_area = sp.by_player = sp.sight = 0;
        sp.spot_floor = getenv("BMAP_VIEWS_AUTO") == NULL;
    }
    sp.doubles = mode;
    if (bmap_tile_height(&g_base, x, z, &y)) {
        bmap_set_ref(&g_base, y);
    } else {
        bmap_clear_ref(&g_base);
    }
    if (!g_base.prepared) {
        bmap_place_prepare(&g_base, 0);
    }
    if (bmap_copy(&placed, &g_base) != 0) {
        return;
    }
    t0 = clock();
    bmap_place_where(&placed, &sp, where);
    ms = 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC;
    bmap_place_spec(&placed, &sp);
    nm = bmap_place_near_measured(m, 32);
    t1 = clock();
    snprintf(name, sizeof name, "%u_%.0f_%.0f_%.0f_%c", zone, (double)x, (double)z, (double)deg, trainer ? 't' : 'w');
    n = measure(&placed, mode, h, name);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "views: placed in %.0f ms, measured in %.0f ms (%u triangles)\n", 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC,
                1000.0 * (double)(clock() - t1) / CLOCKS_PER_SEC, placed.nv / 3u);
    }
    printf("%u %.0f %.0f %.0f %s %s row %s:%d ok %d mode %d out %d ground %s at %.0f %.0f %.1f dy %.2f apart %.1f ms %.0f", zone, (double)x, (double)z,
           (double)deg, trainer ? "trainer" : "wild", k_rule[mode], r != NULL ? r->id : "none", r != NULL ? r->view : -1,
           r != NULL ? r->ok : -1, r != NULL ? r->mode : -1, placed.outdoors,
           bmap_tile(&g_base, x, z) == BMAP_TILE_WATER ? "water" : bmap_tile_encounter(&g_base, x, z) ? "wild" : "plain", (double)placed.place_x, (double)placed.place_z,
           (double)placed.place_a * 180.0 / 3.14159265358979323846, (double)placed.foe_dy, 17.0 + (double)placed.foe_dz, ms);
    for (k = 0; k < 5; k++) {
        static const char *const cam[5] = { "start", "menu", "idle", "mean", "intro" };

        printf(" %s", cam[k]);
        for (i = 0; i < n; i++) {
            printf(" %.0f", 100.0 * (double)h[k][i]);
        }
    }
    if (getenv("BMAP_VIEWS_THROUGH") != NULL) {
        int at_frame;
        float mean;
        const float most = through(&placed, name, &at_frame, &mean);

        printf(" through %.4f %d %.4f cut %.4f %d %.4f empty %.4f", (double)most, at_frame, (double)mean, (double)g_cut_most, g_cut_frame, (double)g_cut_mean, (double)g_empty_mean);
    }
    if (getenv("BMAP_VIEWS_THROUGH") != NULL) {
        int at_frame;
        float mean;
        const float most = through(&placed, name, &at_frame, &mean);

        printf(" through %.4f %d %.4f cut %.4f %d %.4f empty %.4f", (double)most, at_frame, (double)mean, (double)g_cut_most, g_cut_frame, (double)g_cut_mean, (double)g_empty_mean);
    }
    printf(" lines %d %d %d %d %d %d", g_mid[0][0], g_mid[0][1], g_mid[0][2], g_mid[1][0], g_mid[1][1], g_mid[1][2]);
    if (nm >= 14) {
        printf(" picker cmd %.0f intro %.0f lens %.0f near %d", (double)m[10], (double)m[11], (double)m[12], nm > 15);
    }
    putchar('\n');
    fflush(stdout);
    bmap_free(&placed);
}

static int row_named(const char *id)
{
    int i;

    for (i = 0; i < bmap_spots_count(); i++) {
        if (strcmp(bmap_spots_get(i)->id, id) == 0 && bmap_spots_get(i)->view == 0) {
            return i;
        }
    }
    return -1;
}

/* "area ID N": up to N tiles of the wild area `ID` where wild Pokemon appear, spread over it, each with four facings. */
static void area_places(const char *id, int want)
{
    const int at = row_named(id);
    const BmapSpot r = at >= 0 ? *bmap_spots_get(at) : (BmapSpot){ 0 };
    static short tile[256 * 256][2];
    int n = 0, x, z, d, k;

    if (at < 0 || !base_for(r.zone, (float)(r.rx0 + r.rx1) * 8.0f + 8.0f, (float)(r.rz0 + r.rz1) * 8.0f + 8.0f, 1, 13)) {
        return;
    }
    for (z = r.rz0; z <= r.rz1; z++) {
        for (x = r.rx0; x <= r.rx1 && n < 256 * 256; x++) {
            const float mx = (float)x * 16.0f + 8.0f, mz = (float)z * 16.0f + 8.0f;

            if (bmap_tile_encounter(&g_base, mx, mz) && bmap_tile(&g_base, mx, mz) != BMAP_TILE_BLOCKED) {
                tile[n][0] = (short)x;
                tile[n++][1] = (short)z;
            }
        }
    }
    want = n < want ? n : want;
    for (k = 0; k < want; k++) {
        const short *t = tile[(2 * k + 1) * n / (2 * want)];

        for (d = 0; d < 360; d += 90) {
            one_place(r.zone, (float)t[0] * 16.0f + 8.0f, (float)t[1] * 16.0f + 8.0f, (float)d, 0, 0, 1, 13);
            if (r.doubles == 1) {
                one_place(r.zone, (float)t[0] * 16.0f + 8.0f, (float)t[1] * 16.0f + 8.0f, (float)d, 0, 1, 1, 13);
            }
        }
    }
    printf("area %s tiles %d taken %d out %d\n", id, n, want, g_have ? g_base.outdoors : -1);
}

/* "line ID": the tiles a trainer meets the player on, as far as it sees: the first, the middle and the last. */
static void line_places(const char *id, int mode)
{
    static const int dv[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    static const float face[4] = { 180.0f, 0.0f, 270.0f, 90.0f };    /* (the player looks back at the trainer) */
    const int at = row_named(id);
    const BmapSpot r = at >= 0 ? *bmap_spots_get(at) : (BmapSpot){ 0 };
    const int dir = r.dir >= 0 && r.dir < 4 ? r.dir : 1, far = r.range > 0 ? r.range : 1;
    int k, last = 0;

    for (k = 0; at >= 0 && k < 3; k++) {
        const int t = k == 0 ? 1 : k == 1 ? (1 + far) / 2 : far;
        const float mx = (float)(r.tx + t * dv[dir][0]) * 16.0f + 8.0f, mz = (float)(r.tz + t * dv[dir][1]) * 16.0f + 8.0f;

        if (t == last || !base_for(r.zone, mx, mz, 1, 13) || bmap_tile(&g_base, mx, mz) == BMAP_TILE_BLOCKED) {
            continue;
        }
        last = t;
        one_place(r.zone, mx, mz, face[dir], 1, mode, 1, 13);
    }
}

/* "every": where each view of each row stands, to the last bit, as its own place and facing ask for it: what a change
 * of the search must not move. */
static void every_view(void)
{
    int i, d;

    for (i = 0; i < bmap_spots_count(); i++) {
        const BmapSpot r = *bmap_spots_get(i);
        const float x = r.px, z = r.pz;

        if (!base_for(r.zone, x, z, 1, 13)) {
            printf("every %s view %d no map\n", r.id, r.view);
            continue;
        }
        for (d = 0; d < 4; d++) {
            BmapPlaceSpec sp;
            BmapScene placed;
            float y;

            bmap_spots_spec(&r, x, z, (unsigned)d * 0x4000u, &sp);
            sp.doubles = r.doubles == 1;
            if (bmap_tile_height(&g_base, x, z, &y)) {
                bmap_set_ref(&g_base, y);
            } else {
                bmap_clear_ref(&g_base);
            }
            if (!g_base.prepared) {
                bmap_place_prepare(&g_base, 0);
            }
            if (bmap_copy(&placed, &g_base) != 0) {
                continue;
            }
            bmap_place_spec(&placed, &sp);
            printf("every %s view %d mode %d ok %d facing %d at %a %a %a dy %a dz %a ground %a %a\n", r.id, r.view, r.mode, r.ok, d,
                   (double)placed.place_x, (double)placed.place_z, (double)placed.place_a, (double)placed.foe_dy,
                   (double)placed.foe_dz, (double)placed.place_g[0], (double)placed.place_g[1]);
            bmap_free(&placed);
            if (r.mode == BMAP_SPOT_FIXED) {
                break;              /* (a fixed view asks for no facing) */
            }
        }
        fflush(stdout);
    }
}

int spots_views_report(const char *file)
{
    static const char *const k_rule[4] = { "single", "double", "triple", "rotation" };
    FILE *f = fopen(file, "r");
    char line[256];

    if (f == NULL) {
        printf("cannot read %s\n", file);
        return 1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char kind[16] = "wild", rule[16] = "single", id[64];
        float x, z, deg;
        unsigned zone;
        int season = 1, hour = 18, i, b[4], mode = 0;

        g_fixed = strncmp(line, "at ", 3) == 0;      /* ("at " before a place: the battle right there) */
        if (g_fixed) {
            memmove(line, line + 3, strlen(line + 3) + 1);
        }
        if (strncmp(line, "every", 5) == 0) {
            every_view();
        } else if (sscanf(line, "tiles %u %d %d %d %d", &zone, &b[0], &b[1], &b[2], &b[3]) == 5) {
            list_tiles(zone, b);
        } else if (sscanf(line, "area %63s %d", id, &i) == 2) {
            area_places(id, i);
        } else if (sscanf(line, "line %63s %15s", id, rule) >= 1) {
            for (i = 0; i < 4; i++) {
                mode = strcmp(rule, k_rule[i]) == 0 ? i : mode;
            }
            line_places(id, mode);
        } else if (sscanf(line, "%u %f %f %f %15s %15s %d %d", &zone, &x, &z, &deg, kind, rule, &season, &hour) >= 4) {
            for (i = 0; i < 4; i++) {
                mode = strcmp(rule, k_rule[i]) == 0 ? i : mode;
            }
            one_place(zone, x, z, deg, kind[0] == 't', mode, season, hour);
        }
        fflush(stdout);
    }
    fclose(f);
    return 0;
}

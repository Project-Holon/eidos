/*
 * games/bw2/world/sweep.c -- every battle place of the spot table built and
 * placed one after another, and what a battle there would show measured (the
 * live step `spots`, games/bw2/debug.c).
 *
 *     spots FILE [FIRST [LAST [SEASON [HOUR]]]]
 *
 * Runs on a thread of its own while the player stands still in the field, so
 * the field must not build maps ahead (EIDOS_BMAP_NO_AHEAD=1,
 * EIDOS_BMAP_NO_WARM=1).  FILE gets a line a place, written before the next
 * one starts: the last line without its numbers is the place that crashed.
 * FILE.rgb gets a small picture a place (W x H, three bytes a pixel): the
 * command menu's camera over the placed map, drawn here with a depth buffer,
 * the two Pokemon as boxes, without the trees, objects and walls the battle
 * leaves out (the renderers' rules: BD_TREES_OUT and the camera's clearance,
 * engine/platform/plat_gl3d.c).  The columns:
 *
 *   index, id, label, 0 or bmap_build's fault, milliseconds
 *   void     the part of the picture no surface covers, in percent
 *   own, foe the part of a Pokemon's box a surface stands before, percent: the
 *            worst one of the side, all places of the battle's rule counted
 *   lens     the part of the picture covered by something within 4 units of
 *            the camera, percent
 *   wall     1: a Pokemon of yours stands on a blocked tile, 2: a foe does, 3 both
 *   step     the two grounds' difference (battle units)
 *   moved    tiles from the player's place, and the turn in degrees
 *   rule     0 single, 1 double, 2 triple, 3 rotation; how far the foe stands back
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bmap.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "plat_thread.h"

#include "sweep.h"

#define W 320
#define H 180
#define TAN_HALF 0.231f                 /* the battle camera's 13 degrees up and down */
#define NEAR_Z 0.5f
#define GROUND 0.4f                     /* the battle floor (place/place.h) */
#define OWN_Z 7.0f                      /* the own Pokemon of a single battle: the place's point */
#define MIDDLE 1.8f                     /* a Pokemon's middle over its feet */
#define MAX_SPOTS 2048

extern const float k_bmap_cmd_eye[3];
extern const float k_bmap_cmd_target[3];
extern const float k_bmap_slots[4][6][2];       /* place/sight.c: the places of a rule, the player's side first */
extern const int k_bmap_nslots[4];
extern int ov012_EVENT_TRAINER_GetBattleType(int trainer);

typedef struct Cam {
    float eye[3], r[3], u[3], f[3], sx, sy;
} Cam;

static struct {
    char file[200];
    unsigned first, last, season, hour;
    int busy;
} g_sweep;

static unsigned char g_rule[MAX_SPOTS];         /* each row's rule, read on the game's own thread */
static float g_z[W * H];
static unsigned char g_rgb[W * H * 3], g_hit[W * H];

static void cam_make(Cam *c, const float eye[3], const float at[3])
{
    float n;
    int i;

    for (i = 0; i < 3; i++) {
        c->eye[i] = eye[i];
        c->f[i] = at[i] - eye[i];
    }
    n = sqrtf(c->f[0] * c->f[0] + c->f[1] * c->f[1] + c->f[2] * c->f[2]);
    for (i = 0; i < 3; i++) {
        c->f[i] /= n;
    }
    n = sqrtf(c->f[0] * c->f[0] + c->f[2] * c->f[2]);
    c->r[0] = -c->f[2] / n;
    c->r[1] = 0.0f;
    c->r[2] = c->f[0] / n;
    c->u[0] = c->r[1] * c->f[2] - c->r[2] * c->f[1];
    c->u[1] = c->r[2] * c->f[0] - c->r[0] * c->f[2];
    c->u[2] = c->r[0] * c->f[1] - c->r[1] * c->f[0];
    c->sy = (float)H * 0.5f / TAN_HALF;
    c->sx = c->sy;
}

/* p in the camera's axes: right, up, ahead. */
static void cam_point(const Cam *c, const float p[3], float o[3])
{
    float d[3] = { p[0] - c->eye[0], p[1] - c->eye[1], p[2] - c->eye[2] };

    o[0] = d[0] * c->r[0] + d[1] * c->r[1] + d[2] * c->r[2];
    o[1] = d[0] * c->u[0] + d[1] * c->u[1] + d[2] * c->u[2];
    o[2] = d[0] * c->f[0] + d[1] * c->f[1] + d[2] * c->f[2];
}

typedef struct Corner {
    float p[3], u, v, l[3], w[3];       /* the camera's axes, the picture, the light, the battle's place */
} Corner;

/* What the battle at the placed scene leaves out: its trees and objects, and the walls at the camera. */
#define OUT_MAX 26u                     /* (sdk/battle_view.c TREES_KEPT) */
static struct {
    float out[OUT_MAX][4], eye[3], mid[3], r;
    unsigned n;
} g_gone;

/* A triangle's part of the rules: its tag, its face, and the picture's one repeat along it. */
typedef struct Face {
    float tag, n[3], ln, du[3], half, sd[2];
    int level, wall, spans;
} Face;

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void face_make(Face *f, const Corner t[3], float tag, int textured)
{
    float a[3], b[3], e[3], m[3], du1, dv1, du2, dv2, det, edge;
    int i;

    memset(f, 0, sizeof *f);
    f->tag = tag;
    for (i = 0; i < 3; i++) {
        a[i] = t[1].w[i] - t[0].w[i];
        b[i] = t[2].w[i] - t[0].w[i];
        e[i] = g_gone.eye[i] - t[0].w[i];
        m[i] = g_gone.mid[i] - t[0].w[i];
    }
    f->n[0] = a[1] * b[2] - a[2] * b[1];
    f->n[1] = a[2] * b[0] - a[0] * b[2];
    f->n[2] = a[0] * b[1] - a[1] * b[0];
    f->ln = sqrtf(dot3(f->n, f->n));
    f->level = fabsf(f->n[1]) > 0.7f * f->ln;
    edge = dot3(f->n, e);
    f->wall = edge * dot3(f->n, m) < 0.0f;
    du1 = t[1].u - t[0].u;
    dv1 = t[1].v - t[0].v;
    du2 = t[2].u - t[0].u;
    dv2 = t[2].v - t[0].v;
    det = du1 * dv2 - du2 * dv1;
    if (textured && !f->level && fabsf(det) > 1e-12f) {
        for (i = 0; i < 3; i++) {
            f->du[i] = (a[i] * dv2 - b[i] * dv1) / det;
        }
        if (dot3(f->du, f->du) < 200.0f * 200.0f) {
            f->spans = 1;
            f->half = 0.5f * sqrtf(f->du[0] * f->du[0] + f->du[2] * f->du[2]);
            if (f->half > 1e-6f) {
                f->sd[0] = f->du[0] / (2.0f * f->half);
                f->sd[1] = f->du[2] / (2.0f * f->half);
            }
        }
    }
}

/* Is the point w of the face (its picture's u there) left out of the battle? */
static int gone(const Face *f, const float w[3], float u)
{
    unsigned i;

    if (f->tag > 0.5f) {
        const float to = f->spans ? floorf(u) + 0.5f - u : 0.0f;
        const float cx = w[0] + f->du[0] * to, cz = w[2] + f->du[2] * to;

        for (i = 0; i < g_gone.n; i++) {
            const float *o = g_gone.out[i];
            float rx = cx - o[0], rz = cz - o[2], al, d;

            if (f->tag > 254.5f && hypotf(w[0] - o[0], w[2] - o[2]) < -o[3] + 1.5f) {
                return 1;               /* (the canopy round a tree that is out) */
            }
            if (fabsf(f->tag - o[1]) >= 0.5f) {
                continue;
            }
            al = rx * f->sd[0] + rz * f->sd[1];
            d = hypotf(fmaxf(fabsf(al) - f->half, 0.0f), hypotf(rx - al * f->sd[0], rz - al * f->sd[1]));
            if (d < (f->level ? 40.0f : -o[3])) {
                return 1;
            }
        }
        return 0;
    }
    if (f->ln > 1e-9f) {
        const float e[3] = { g_gone.eye[0] - w[0], g_gone.eye[1] - w[1], g_gone.eye[2] - w[2] };
        const float far = sqrtf(dot3(e, e));
        const int edge_on = fabsf(dot3(f->n, e)) < 0.35f * f->ln * far;
        const int flat = fabsf(f->n[1]) >= 0.7f * f->ln;

        return far < g_gone.r && (flat ? edge_on && w[1] > g_gone.mid[1] + 1.5f : f->wall || edge_on);
    }
    return 0;
}

static void fill(const Cam *c, const Corner t[3], const BmapTexture *tex, int soft, const Face *f)
{
    float x[3], y[3], w[3], area;
    int x0, x1, y0, y1, i, px, py;

    for (i = 0; i < 3; i++) {
        w[i] = 1.0f / t[i].p[2];
        x[i] = (float)W * 0.5f + t[i].p[0] * w[i] * c->sx;
        y[i] = (float)H * 0.5f - t[i].p[1] * w[i] * c->sy;
    }
    area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (fabsf(area) < 1e-6f) {
        return;
    }
    x0 = (int)floorf(fmaxf(0.0f, fminf(x[0], fminf(x[1], x[2]))));
    y0 = (int)floorf(fmaxf(0.0f, fminf(y[0], fminf(y[1], y[2]))));
    x1 = (int)ceilf(fminf((float)(W - 1), fmaxf(x[0], fmaxf(x[1], x[2]))));
    y1 = (int)ceilf(fminf((float)(H - 1), fmaxf(y[0], fmaxf(y[1], y[2]))));
    for (py = y0; py <= y1; py++) {
        for (px = x0; px <= x1; px++) {
            float X = (float)px + 0.5f, Y = (float)py + 0.5f;
            float b1 = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / area;
            float b2 = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / area;
            float b0 = 1.0f - b1 - b2, q, z, col[3], at_w[3];
            int at = py * W + px;

            if (b0 < 0.0f || b1 < 0.0f || b2 < 0.0f) {
                continue;
            }
            q = b0 * w[0] + b1 * w[1] + b2 * w[2];
            z = 1.0f / q;
            if (z >= g_z[at]) {
                continue;
            }
            for (i = 0; i < 3; i++) {
                col[i] = (b0 * w[0] * t[0].l[i] + b1 * w[1] * t[1].l[i] + b2 * w[2] * t[2].l[i]) * z;
                at_w[i] = (b0 * w[0] * t[0].w[i] + b1 * w[1] * t[1].w[i] + b2 * w[2] * t[2].w[i]) * z;
            }
            if (gone(f, at_w, (b0 * w[0] * t[0].u + b1 * w[1] * t[1].u + b2 * w[2] * t[2].u) * z)) {
                continue;
            }
            if (tex != NULL && tex->rgba != NULL) {
                float u = (b0 * w[0] * t[0].u + b1 * w[1] * t[1].u + b2 * w[2] * t[2].u) * z;
                float v = (b0 * w[0] * t[0].v + b1 * w[1] * t[1].v + b2 * w[2] * t[2].v) * z;
                int iu = (int)floorf(u * (float)tex->w), iv = (int)floorf(v * (float)tex->h), n;
                const unsigned char *p;

                n = (int)floorf((float)iu / (float)tex->w);
                if (!tex->repeat_s) {
                    iu = iu < 0 ? 0 : iu >= tex->w ? tex->w - 1 : iu;
                } else {
                    iu -= n * tex->w;
                    iu = tex->flip_s && (n & 1) ? tex->w - 1 - iu : iu;
                }
                n = (int)floorf((float)iv / (float)tex->h);
                if (!tex->repeat_t) {
                    iv = iv < 0 ? 0 : iv >= tex->h ? tex->h - 1 : iv;
                } else {
                    iv -= n * tex->h;
                    iv = tex->flip_t && (n & 1) ? tex->h - 1 - iv : iv;
                }
                p = tex->rgba + 4 * (iv * tex->w + iu);
                if (p[3] < 128u) {
                    continue;
                }
                for (i = 0; i < 3; i++) {
                    col[i] *= (float)p[i] / 255.0f;
                }
            }
            g_hit[at] = 1;
            if (!soft) {
                g_z[at] = z;
            }
            for (i = 0; i < 3; i++) {
                float k = soft ? 0.5f * (float)g_rgb[3 * at + i] + 0.5f * col[i] : col[i];

                g_rgb[3 * at + i] = (unsigned char)(k > 255.0f ? 255.0f : k);
            }
        }
    }
}

static Corner between(const Corner *a, const Corner *b)
{
    float t = (NEAR_Z - a->p[2]) / (b->p[2] - a->p[2]);
    Corner o;
    int i;

    for (i = 0; i < 3; i++) {
        o.p[i] = a->p[i] + (b->p[i] - a->p[i]) * t;
        o.l[i] = a->l[i] + (b->l[i] - a->l[i]) * t;
        o.w[i] = a->w[i] + (b->w[i] - a->w[i]) * t;
    }
    o.u = a->u + (b->u - a->u) * t;
    o.v = a->v + (b->v - a->v) * t;
    return o;
}

static void triangle(const Cam *c, const Corner t[3], const BmapTexture *tex, int soft, float tag)
{
    Corner o[4], tri[3];
    Face f;
    int i, n = 0;

    face_make(&f, t, tag, tex != NULL);

    for (i = 0; i < 3; i++) {
        const Corner *a = &t[i], *b = &t[(i + 1) % 3];

        if (a->p[2] >= NEAR_Z) {
            o[n++] = *a;
        }
        if ((a->p[2] >= NEAR_Z) != (b->p[2] >= NEAR_Z)) {
            o[n++] = between(a, b);
        }
    }
    for (i = 1; i + 1 < n; i++) {
        tri[0] = o[0];
        tri[1] = o[i];
        tri[2] = o[i + 1];
        fill(c, tri, tex, soft, &f);
    }
}

/* The placed scene, the grass that stands before the Pokemon left out (it is meant to). */
static void draw_scene(const BmapScene *s, const Cam *c)
{
    unsigned d, j;
    int pass, i;

    for (i = 0; i < W * H; i++) {
        g_z[i] = 1e30f;
        g_hit[i] = 0;
        g_rgb[3 * i] = 255;             /* (no surface: magenta) */
        g_rgb[3 * i + 1] = 0;
        g_rgb[3 * i + 2] = 255;
    }
    for (pass = 0; pass < 2; pass++) {
        for (d = 0; d < s->nd; d++) {
            const BmapDraw *dr = &s->d[d];
            const BmapTexture *tex = dr->tex >= 0 && (unsigned)dr->tex < s->nt ? &s->t[dr->tex] : NULL;
            float bx = 1.0f, bz = 0.0f;

            if ((dr->translucent != 0) != (pass == 1) || dr->grass || dr->leafy || dr->first + dr->count > s->nv) {
                continue;
            }
            if (dr->billboard == 1 || dr->billboard == 2) {
                float ex = c->eye[0] - dr->pivot[0], ez = c->eye[2] - dr->pivot[2], n = sqrtf(ex * ex + ez * ez);

                if (n > 0.01f) {
                    bx = ez / n;
                    bz = ex / n;
                }
            }
            for (j = dr->first; j + 2 < dr->first + dr->count; j += 3) {
                Corner t[3];
                int behind = 0;

                for (i = 0; i < 3; i++) {
                    const BmapVertex *v = &s->v[j + (unsigned)i];
                    float p[3] = { v->x, v->y, v->z };

                    if (bz != 0.0f || bx != 1.0f) {
                        float x = v->x - dr->pivot[0], z = v->z - dr->pivot[2];

                        p[0] = dr->pivot[0] + bx * x + bz * z;
                        p[2] = dr->pivot[2] - bz * x + bx * z;
                    }
                    memcpy(t[i].w, p, sizeof p);
                    cam_point(c, p, t[i].p);
                    behind += t[i].p[2] < NEAR_Z;
                    t[i].u = v->u;
                    t[i].v = v->v;
                    t[i].l[0] = (float)v->r;
                    t[i].l[1] = (float)v->g;
                    t[i].l[2] = (float)v->b;
                }
                if (behind == 3) {
                    continue;
                }
                if (dr->cull == 1 || dr->cull == 2) {
                    float ax = t[1].p[0] - t[0].p[0], ay = t[1].p[1] - t[0].p[1], az = t[1].p[2] - t[0].p[2];
                    float ex = t[2].p[0] - t[0].p[0], ey = t[2].p[1] - t[0].p[1], ez = t[2].p[2] - t[0].p[2];
                    float side = (ay * ez - az * ey) * t[0].p[0] + (az * ex - ax * ez) * t[0].p[1]
                                 - (ax * ey - ay * ex) * -t[0].p[2];

                    /* (the camera's axes have ahead for z, a left-handed set: the normal's sign turns round) */
                    if ((dr->cull == 1) == (side < 0.0f)) {
                        continue;
                    }
                }
                triangle(c, t, tex, pass, (float)s->v[j].a);
            }
        }
    }
}

/* The trees, objects and walls out of the battle whose rule is `rule`, seen from the eye: battle_view.c's
 * camera_clearance with the camera at rest. */
static void gone_make(const BmapScene *s, const float eye[3], int rule)
{
    float nearest = 1e30f;
    int m, i, n = k_bmap_nslots[rule];

    memset(&g_gone, 0, sizeof g_gone);
    memcpy(g_gone.eye, eye, sizeof g_gone.eye);
    for (m = 0; m < n; m++) {
        const int foe = m >= n / 2;
        const float p[3] = { k_bmap_slots[rule][m][0], GROUND + MIDDLE + (foe ? s->foe_dy : 0.0f),
                             k_bmap_slots[rule][m][1] - (foe ? s->foe_dz : 0.0f) };
        float d[3];

        for (i = 0; i < 3; i++) {
            d[i] = p[i] - eye[i];
            g_gone.mid[i] += p[i] / (float)n;
        }
        nearest = fminf(nearest, sqrtf(dot3(d, d)));
    }
    g_gone.r = 0.5f * nearest;
    g_gone.n = bmap_place_trees(s, g_gone.out, OUT_MAX);
}

/* The part of a Pokemon's box (its middle at the foot x, y, z) a surface stands before, in percent; its outline drawn. */
static float covered(const Cam *c, float x, float y, float z, float wide, float tall, const unsigned char col[3])
{
    float foot[3] = { x, y, z }, o[3];
    int x0, x1, y0, y1, px, py, n = 0, hid = 0;

    cam_point(c, foot, o);
    if (o[2] < NEAR_Z) {
        return 100.0f;
    }
    x0 = (int)((float)W * 0.5f + (o[0] - wide * 0.5f) / o[2] * c->sx);
    x1 = (int)((float)W * 0.5f + (o[0] + wide * 0.5f) / o[2] * c->sx);
    y1 = (int)((float)H * 0.5f - o[1] / o[2] * c->sy);
    y0 = (int)((float)H * 0.5f - (o[1] + tall) / o[2] * c->sy);
    for (py = y0 < 0 ? 0 : y0; py < y1 && py < H; py++) {
        for (px = x0 < 0 ? 0 : x0; px < x1 && px < W; px++) {
            int at = py * W + px;

            /* (the feet stand in the ground's own picture: its lowest sixth is not counted) */
            if (py < y1 - (y1 - y0) / 6) {
                n++;
                hid += g_z[at] < o[2] - 0.5f;
            }
            if (px == x0 || px == x1 - 1 || py == y0 || py == y1 - 1) {
                memcpy(&g_rgb[3 * at], col, 3);
            }
        }
    }
    return n > 0 ? 100.0f * (float)hid / (float)n : 0.0f;
}

/* The tile's class under the battle point (x, z) of the placed scene. */
static int tile_at(const BmapScene *s, float x, float z)
{
    float X = x / s->place_k, Z = (z - OWN_Z) / s->place_k, ca = cosf(s->place_a), sa = sinf(s->place_a);

    return bmap_tile(s, s->place_x + ca * X + sa * Z, s->place_z - sa * X + ca * Z);
}

static void one(const BmapSpot *r, unsigned i, FILE *out, FILE *pic)
{
    static const unsigned char blue[3] = { 40, 90, 255 }, red[3] = { 255, 60, 40 };
    BmapScene *base = (BmapScene *)calloc(1, sizeof *base), *s = (BmapScene *)calloc(1, sizeof *s);
    BmapPlaceSpec sp;
    Cam c;
    float eye[3], at[3], y, part[2] = { 0.0f, 0.0f }, dx, dz, turn;
    unsigned gap = 0, lens = 0, k;
    int rc, wall = 0, rule = i < MAX_SPOTS ? g_rule[i] : 0, m;
    clock_t t0 = clock();

    fprintf(out, "%u\t%s\t%s", i, r->id, r->label);
    fflush(out);
    if (base == NULL || s == NULL) {
        fprintf(out, "\t-99\n");
        free(base);
        free(s);
        return;
    }
    bmap_set_wfbc(NULL);
    bmap_set_field_matrix(NULL);
    bmap_set_rider(r->px, r->pz, 0.0f, 0);
    bmap_set_weather(-1);
    rc = bmap_build(base, r->zone, r->px, r->pz, (int)g_sweep.season, (int)g_sweep.hour, 0);
    memset(g_rgb, 0, sizeof g_rgb);
    if (rc != 0) {
        fprintf(out, "\t%d\n", rc);
        fwrite(g_rgb, 1, sizeof g_rgb, pic);
        free(base);
        free(s);
        return;
    }
    if (bmap_tile_height(base, r->px, r->pz, &y)) {
        bmap_set_ref(base, y);
    }
    bmap_take(s, base);
    bmap_spots_spec(r, r->px, r->pz, (unsigned)(r->pf * 65536 / 360) & 0xFFFFu, &sp);
    sp.doubles = rule;
    bmap_place_spec(s, &sp);
    memcpy(eye, k_bmap_cmd_eye, sizeof eye);
    memcpy(at, k_bmap_cmd_target, sizeof at);
    bmap_battle_camera(eye, at, s);
    cam_make(&c, eye, at);
    gone_make(s, eye, rule);
    draw_scene(s, &c);
    for (k = 0; k < W * H; k++) {
        gap += !g_hit[k];
        lens += g_z[k] < 4.0f;
    }
    for (m = 0; m < k_bmap_nslots[rule]; m++) {
        const int foe = m >= k_bmap_nslots[rule] / 2;
        const float x = k_bmap_slots[rule][m][0], z = k_bmap_slots[rule][m][1] - (foe ? s->foe_dz : 0.0f);
        const float hid = covered(&c, x, GROUND + (foe ? s->foe_dy : 0.0f), z, 3.6f, 3.6f, foe ? red : blue);

        part[foe] = hid > part[foe] ? hid : part[foe];
        wall |= tile_at(s, x, z) == BMAP_TILE_BLOCKED ? 1 << foe : 0;
    }
    dx = (s->place_x - r->px) / 16.0f;
    dz = (s->place_z - r->pz) / 16.0f;
    turn = fmodf(s->place_a * 57.29578f - (float)r->pf + 900.0f, 360.0f) - 180.0f;
    fprintf(out, "\t0\t%.0f\t%.1f\t%.0f\t%.0f\t%.1f\t%d\t%.2f\t%.1f\t%.0f\t%d\t%.1f\n",
            1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC, 100.0 * gap / (W * H), (double)part[0], (double)part[1],
            100.0 * lens / (W * H), wall, (double)((s->place_g[1] - s->place_g[0]) * s->place_k),
            (double)sqrtf(dx * dx + dz * dz), (double)turn, rule, (double)s->foe_dz);
    fwrite(g_rgb, 1, sizeof g_rgb, pic);
    bmap_free(s);
    bmap_free(base);
    free(s);
    free(base);
}

static void sweep_main(void *arg)
{
    char name[220];
    FILE *out, *pic;
    unsigned i;

    (void)arg;
    snprintf(name, sizeof name, "%s.rgb", g_sweep.file);
    out = fopen(g_sweep.file, g_sweep.first > 0 ? "a" : "w");
    pic = fopen(name, g_sweep.first > 0 ? "ab" : "wb");
    if (out != NULL && pic != NULL) {
        for (i = g_sweep.first; i < (unsigned)bmap_spots_count() && i <= g_sweep.last; i++) {
            const BmapSpot *r = bmap_spots_get((int)i);

            if (r != NULL && r->view == 0) {
                one(r, i, out, pic);
                fflush(out);
                fflush(pic);
            }
        }
        fprintf(out, "done\n");
    }
    if (out != NULL) {
        fclose(out);
    }
    if (pic != NULL) {
        fclose(pic);
    }
    printf("live: the places are through\n");
    g_sweep.busy = 0;
}

void bw2_spots_sweep(const char *s)
{
    unsigned first = 0, last = 0xFFFFFFFFu, season = 0, hour = 12;
    int i;

    if (g_sweep.busy || sscanf(s, "%199s %u %u %u %u", g_sweep.file, &first, &last, &season, &hour) < 1) {
        printf("live: spots: a sweep is running, or no file\n");
        return;
    }
    g_sweep.first = first;
    g_sweep.last = last;
    g_sweep.season = season;
    g_sweep.hour = hour;
    for (i = 0; i < bmap_spots_count() && i < MAX_SPOTS; i++) {
        const BmapSpot *r = bmap_spots_get(i);
        int rule = r != NULL && r->trainer_id >= 0 ? ov012_EVENT_TRAINER_GetBattleType(r->trainer_id) : 0;

        g_rule[i] = (unsigned char)(rule == 0 && r != NULL ? (r->doubles != 0) : rule > 0 && rule <= 3 ? rule : 0);
    }
    g_sweep.busy = 1;
    if (bw_thread_start(sweep_main, NULL) == NULL) {
        g_sweep.busy = 0;
        printf("live: spots: no thread\n");
    }
}

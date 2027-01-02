/*
 * engine/world/still.c -- a built map drawn into a picture by the processor,
 * with a depth buffer.
 */

#include <math.h>
#include <string.h>

#include "bmap_place.h"
#include "still.h"

#define NEAR_Z 0.5f
#define MIDDLE 1.8f                     /* a Pokemon's middle over its feet */

extern const float k_bmap_slots[4][6][2];       /* place/sight.c: the places of a rule, the player's side first */
extern const int k_bmap_nslots[4];

void still_cam(StillCam *c, const StillPic *pic, const float eye[3], const float at[3], float tan_half)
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
    c->sy = (float)pic->h * 0.5f / tan_half;
    c->sx = c->sy;
}

/* p in the camera's axes: right, up, ahead. */
void still_point(const StillCam *c, const float p[3], float o[3])
{
    float d[3] = { p[0] - c->eye[0], p[1] - c->eye[1], p[2] - c->eye[2] };

    o[0] = d[0] * c->r[0] + d[1] * c->r[1] + d[2] * c->r[2];
    o[1] = d[0] * c->u[0] + d[1] * c->u[1] + d[2] * c->u[2];
    o[2] = d[0] * c->f[0] + d[1] * c->f[1] + d[2] * c->f[2];
}

typedef struct Corner {
    float p[3], u, v, l[3], w[3];       /* the camera's axes, the picture, the light, the battle's place */
} Corner;

typedef struct Draw {
    const StillCam *cam;
    const StillPic *pic;
    const StillOut *out;
} Draw;

/* A triangle's part of the rules: its tag, its face, and the picture's one repeat along it. */
typedef struct Face {
    float tag, n[3], ln, du[3], half, sd[2];
    int level, wall, spans;
} Face;

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void face_make(Face *f, const StillOut *out, const Corner t[3], float tag, int textured)
{
    float a[3], b[3], e[3], m[3], du1, dv1, du2, dv2, det, edge;
    int i;

    memset(f, 0, sizeof *f);
    f->tag = tag;
    for (i = 0; i < 3; i++) {
        a[i] = t[1].w[i] - t[0].w[i];
        b[i] = t[2].w[i] - t[0].w[i];
        e[i] = out->eye[i] - t[0].w[i];
        m[i] = out->mid[i] - t[0].w[i];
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
static int gone(const Face *f, const StillOut *out, const float w[3], float u)
{
    unsigned i;

    if (f->tag > 0.5f) {
        const float to = f->spans ? floorf(u) + 0.5f - u : 0.0f;
        const float cx = w[0] + f->du[0] * to, cz = w[2] + f->du[2] * to;

        for (i = 0; i < out->n; i++) {
            const float *o = out->out[i];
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
        const float e[3] = { out->eye[0] - w[0], out->eye[1] - w[1], out->eye[2] - w[2] };
        const float far = sqrtf(dot3(e, e));
        const int edge_on = fabsf(dot3(f->n, e)) < 0.35f * f->ln * far;
        const int flat = fabsf(f->n[1]) >= 0.7f * f->ln;

        return far < out->r && (flat ? edge_on && w[1] > out->mid[1] + 1.5f : f->wall || edge_on);
    }
    return 0;
}

static void fill(const Draw *g, const Corner t[3], const BmapTexture *tex, float soft, const Face *f)
{
    const StillCam *c = g->cam;
    const int W = g->pic->w, H = g->pic->h;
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
            if (z >= g->pic->z[at]) {
                continue;
            }
            for (i = 0; i < 3; i++) {
                col[i] = (b0 * w[0] * t[0].l[i] + b1 * w[1] * t[1].l[i] + b2 * w[2] * t[2].l[i]) * z;
                at_w[i] = (b0 * w[0] * t[0].w[i] + b1 * w[1] * t[1].w[i] + b2 * w[2] * t[2].w[i]) * z;
            }
            if (g->out != NULL && gone(f, g->out, at_w, (b0 * w[0] * t[0].u + b1 * w[1] * t[1].u + b2 * w[2] * t[2].u) * z)) {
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
            if (g->pic->hit != NULL) {
                g->pic->hit[at] = 1;
            }
            if (soft <= 0.0f) {
                g->pic->z[at] = z;
            }
            for (i = 0; i < 3; i++) {
                unsigned char *o = &g->pic->rgb[3 * at + i];
                const float k = soft > 0.0f ? (1.0f - soft) * (float)*o + soft * col[i] : col[i];

                *o = (unsigned char)(k > 255.0f ? 255.0f : k);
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

static void triangle(const Draw *g, const Corner t[3], const BmapTexture *tex, float soft, float tag)
{
    Corner o[4], tri[3];
    Face f;
    int i, n = 0;

    memset(&f, 0, sizeof f);
    if (g->out != NULL) {
        face_make(&f, g->out, t, tag, tex != NULL);
    }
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
        fill(g, tri, tex, soft, &f);
    }
}

void still_draw(const BmapScene *s, const StillCam *c, const StillPic *p, const StillOut *out, int grass)
{
    const Draw g = { c, p, out };
    unsigned d, j;
    int pass, i;

    for (i = 0; i < p->w * p->h; i++) {
        p->z[i] = 1e30f;
    }
    if (p->hit != NULL) {
        memset(p->hit, 0, (size_t)p->w * (size_t)p->h);
    }
    for (pass = 0; pass < 2; pass++) {
        for (d = 0; d < s->nd; d++) {
            const BmapDraw *dr = &s->d[d];
            const BmapTexture *tex = dr->tex >= 0 && (unsigned)dr->tex < s->nt ? &s->t[dr->tex] : NULL;
            float bx = 1.0f, bz = 0.0f;

            if ((dr->translucent != 0) != (pass == 1) || (!grass && (dr->grass || dr->leafy)) || dr->first + dr->count > s->nv) {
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
                    still_point(c, p, t[i].p);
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
                triangle(&g, t, tex, pass ? (grass ? (float)dr->alpha / 31.0f : 0.5f) : 0.0f, (float)s->v[j].a);
            }
        }
    }
}

/* The trees, objects and walls out of the battle whose rule is `rule`, seen from the eye: battle_view.c's
 * camera_clearance with the camera at rest. */
void still_out(StillOut *out, const BmapScene *s, const float eye[3], int rule)
{
    float nearest = 1e30f;
    int m, i, n = k_bmap_nslots[rule];

    memset(out, 0, sizeof *out);
    memcpy(out->eye, eye, sizeof out->eye);
    for (m = 0; m < n; m++) {
        const int foe = m >= n / 2;
        const float p[3] = { k_bmap_slots[rule][m][0], STILL_GROUND + MIDDLE + (foe ? s->foe_dy : 0.0f),
                             k_bmap_slots[rule][m][1] - (foe ? s->foe_dz : 0.0f) };
        float d[3];

        for (i = 0; i < 3; i++) {
            d[i] = p[i] - eye[i];
            out->mid[i] += p[i] / (float)n;
        }
        nearest = fminf(nearest, sqrtf(dot3(d, d)));
    }
    out->r = 0.5f * nearest;
    out->n = bmap_place_trees(s, out->out, STILL_OUT_MAX);
}

/*
 * sdk/battle_sprites.c -- a battle's sprites in the frame's 3D picture
 * (sdk/battle_sprites.h).
 */

#include <math.h>
#include <string.h>

#include "battle_sprites.h"

#define SPRITE_BOX 32               /* the part of the OBJs taken around one  */

/*
 * The part of a sprite polygon its texture fills (alpha above 0), on screen
 * (NDC): the texels' box in s, t, carried to the screen by the affine map
 * the polygon's first three corners give (a sprite cell is a parallelogram,
 * so the map is exact).  0 when the polygon shows no texel.
 */
static int poly_opaque(const G3dSnapshot *s, uint32_t pi, float *x0, float *y0, float *x1, float *y1)
{
    const G3dPoly *p = &s->polys[pi];
    const G3dVertex *v[4];
    const G3dSnapTex *t;
    float px[3], py[3], ps[3], pt[3], det, ax, bx, ay, by;
    int smin, smax, tmin, tmax, os0 = 1 << 30, os1 = -1, ot0 = 1 << 30, ot1 = -1, x, y, k;
    uint32_t j;

    if (p->count < 3 || s->poly_tex == NULL || s->poly_tex[pi] < 0) {
        return 0;
    }
    t = &s->tex[s->poly_tex[pi]];
    for (j = 0; j < p->count && j < 4u; j++) {
        v[j] = &s->verts[s->idx[p->first + j]];
        if (v[j]->w <= 0) {
            return 0;
        }
    }
    for (k = 0; k < 3; k++) {
        px[k] = (float)v[k]->x / (float)v[k]->w;
        py[k] = (float)v[k]->y / (float)v[k]->w;
        ps[k] = (float)v[k]->s / 16.0f;
        pt[k] = (float)v[k]->t / 16.0f;
    }
    det = (ps[1] - ps[0]) * (pt[2] - pt[0]) - (ps[2] - ps[0]) * (pt[1] - pt[0]);
    if (det > -1e-6f && det < 1e-6f) {
        return 0;
    }
    smin = smax = (int)ps[0];
    tmin = tmax = (int)pt[0];
    for (j = 0; j < p->count && j < 4u; j++) {
        int sv = v[j]->s / 16, tv = v[j]->t / 16;

        smin = sv < smin ? sv : smin;
        smax = sv > smax ? sv : smax;
        tmin = tv < tmin ? tv : tmin;
        tmax = tv > tmax ? tv : tmax;
    }
    if (smin < 0 || tmin < 0 || smax > (int)t->w || tmax > (int)t->h || t->rgba == NULL) {
        return 0;
    }
    for (y = tmin; y < tmax; y++) {
        for (x = smin; x < smax; x++) {
            if (t->rgba[((size_t)y * t->w + (size_t)x) * 4u + 3u] != 0) {
                os0 = x < os0 ? x : os0;
                os1 = x > os1 ? x : os1;
                ot0 = y < ot0 ? y : ot0;
                ot1 = y > ot1 ? y : ot1;
            }
        }
    }
    if (os1 < 0) {
        return 0;
    }
    /* screen = P0 + a (s - s0) + b (t - t0), per axis */
    ax = ((px[1] - px[0]) * (pt[2] - pt[0]) - (px[2] - px[0]) * (pt[1] - pt[0])) / det;
    bx = ((ps[1] - ps[0]) * (px[2] - px[0]) - (ps[2] - ps[0]) * (px[1] - px[0])) / det;
    ay = ((py[1] - py[0]) * (pt[2] - pt[0]) - (py[2] - py[0]) * (pt[1] - pt[0])) / det;
    by = ((ps[1] - ps[0]) * (py[2] - py[0]) - (ps[2] - ps[0]) * (py[1] - py[0])) / det;
    for (k = 0; k < 4; k++) {
        float cs = (float)((k & 1) ? os1 + 1 : os0) - ps[0], ct = (float)((k & 2) ? ot1 + 1 : ot0) - pt[0];
        float sx = px[0] + ax * cs + bx * ct, sy = py[0] + ay * cs + by * ct;

        *x0 = sx < *x0 ? sx : *x0;
        *x1 = sx > *x1 ? sx : *x1;
        *y0 = sy < *y0 ? sy : *y0;
        *y1 = sy > *y1 ? sy : *y1;
    }
    return 1;
}

int bw_battle_sprite_box(const G3dSnapshot *s, uint32_t sprite_tex, uint32_t pltt, float box[4])
{
    const uint32_t tex = (sprite_tex >> 3) & 0xFFFFu;
    float x0 = 2.0f, y0 = 2.0f, x1 = -2.0f, y1 = -2.0f;
    uint32_t i;

    if (sprite_tex == 0xFFFFFFFFu) {
        return 0;
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];

        if ((p->teximage & 0xFFFFu) != tex || (p->pltt_base != (pltt >> 4) && p->pltt_base != (pltt >> 3))) {
            continue;
        }
        (void)poly_opaque(s, i, &x0, &y0, &x1, &y1);
    }
    if (x1 <= x0 || y1 <= y0) {
        return 0;
    }
    box[0] = (x0 + 1.0f) * 0.5f;
    box[1] = (1.0f - y1) * 0.5f;
    box[2] = (x1 + 1.0f) * 0.5f;
    box[3] = (1.0f - y0) * 0.5f;
    return 1;
}

/* A point's clip coordinates under the frame's camera (the game's own
 * projection, the view's widening on x and y). */
void bw_battle_lens_project(const BwBattleLens *lens, const float p[3], float kx, float ky, float out[4])
{
    float f[3], sd[3], u[3], d[3], l, cot, xv, yv, zf, n = lens->znear, fr = lens->zfar;
    int i;

    for (i = 0; i < 3; i++) {
        f[i] = lens->target[i] - lens->eye[i];
        d[i] = p[i] - lens->eye[i];
    }
    l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (i = 0; i < 3; i++) {
        f[i] /= l > 1e-6f ? l : 1.0f;
    }
    sd[0] = f[1] * lens->up[2] - f[2] * lens->up[1];
    sd[1] = f[2] * lens->up[0] - f[0] * lens->up[2];
    sd[2] = f[0] * lens->up[1] - f[1] * lens->up[0];
    l = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
    for (i = 0; i < 3; i++) {
        sd[i] /= l > 1e-6f ? l : 1.0f;
    }
    u[0] = sd[1] * f[2] - sd[2] * f[1];
    u[1] = sd[2] * f[0] - sd[0] * f[2];
    u[2] = sd[0] * f[1] - sd[1] * f[0];
    xv = d[0] * sd[0] + d[1] * sd[1] + d[2] * sd[2];
    yv = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    zf = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    cot = lens->fcos / lens->fsin;
    out[0] = cot / lens->aspect * xv * kx;
    out[1] = cot * yv * ky;
    out[2] = (fr + n) / (fr - n) * zf - 2.0f * fr * n / (fr - n);
    out[3] = zf;
}

int bw_battle_effect_sprite(const BwBattleLens *lens, const float (*place)[4], uint32_t n, int px, int py,
                            const uint8_t *objs, BwEffectSprite *on)
{
    static uint8_t img[SPRITE_BOX * SPRITE_BOX * 4];
    const int x0 = px - SPRITE_BOX / 2, y0 = py - SPRITE_BOX / 2;
    float best = 1e30f, at[4] = { 0, 0, 0, 1 }, kx, ky;
    int x, y, any = 0, low = 0;
    uint32_t k;
    s32 q[4][4], kxf, kyf;

    for (y = 0; y < SPRITE_BOX; y++) {
        for (x = 0; x < SPRITE_BOX; x++) {
            uint8_t *o = img + (y * SPRITE_BOX + x) * 4;
            const int X = x0 + x, Y = y0 + y;

            if (X < 0 || Y < 0 || X >= 256 || Y >= 192 || objs[(Y * 256 + X) * 4 + 3] == 0) {
                memset(o, 0, 4);
                continue;
            }
            memcpy(o, objs + (Y * 256 + X) * 4, 4);
            o[3] = 255;
            any = 1;
            low = y + 1;
        }
    }
    if (!any) {
        return 0;
    }
    g3d_hw_view_scale(&kxf, &kyf);
    kx = (float)kxf / 4096.0f;
    ky = (float)kyf / 4096.0f;
    /* the depth: the Pokemon whose place is nearest on screen */
    on->x = ((float)px - 128.0f) / 128.0f * kx;
    on->y = (96.0f - (float)py) / 96.0f * ky;
    on->ky = ky;
    on->low = low - SPRITE_BOX / 2;
    on->beside = 0;
    for (k = 0; k < n; k++) {
        float c[4], dx, dy;

        bw_battle_lens_project(lens, place[k], kx, ky, c);
        if (c[3] <= 0.05f) {
            continue;
        }
        dx = c[0] / c[3] - on->x;
        dy = c[1] / c[3] - on->y;
        if (dx * dx + dy * dy < best) {
            best = dx * dx + dy * dy;
            on->beside = k;
            memcpy(at, c, sizeof at);
        }
    }
    if (best >= 1e30f) {
        return 0;
    }
    for (k = 0; k < 4; k++) {
        const float nx = ((float)(x0 + ((k == 1 || k == 2) ? SPRITE_BOX : 0)) - 128.0f) / 128.0f * kx;
        const float ny = (96.0f - (float)(y0 + (k >= 2 ? SPRITE_BOX : 0))) / 96.0f * ky;

        q[k][0] = (s32)(nx * at[3] * 4096.0f);
        q[k][1] = (s32)(ny * at[3] * 4096.0f);
        q[k][2] = (s32)(at[2] * 4096.0f);
        q[k][3] = (s32)(at[3] * 4096.0f);
    }
    return g3d_hw_snapshot_add_quad(q, img, SPRITE_BOX, SPRITE_BOX) == 0;
}

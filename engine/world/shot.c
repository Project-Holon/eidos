/*
 * engine/world/shot.c -- a built map as a frame for the renderer (shot.h).
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bmap_place.h"
#include "shadow_names.h"
#include "shot.h"
#include "still.h"

#define NEAR_Z 1.0f
#define FAR_Z  2048.0f
#define ONE    4096.0f
#define SPRITE_BOX 12.0f                /* how tall a Pokemon's box is (sdk/battle_view.c, capture) */

#define ATTR(alpha, id) ((u32)(alpha) << 16 | (u32)(id) << 24 | 0xC0u)
#define TEX_CUT (3u << 26 | 1u << 29)   /* a palette with a clear colour: a picture with holes */
#define TEX_WHOLE (3u << 26)

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Shot *shot_new(const float eye[3], const float at[3], float tan_half, float aspect)
{
    Shot *q = (Shot *)calloc(1, sizeof *q);
    StillPic pic = { 2, 2, NULL, NULL, NULL };
    StillCam c;

    if (q == NULL) {
        return NULL;
    }
    still_cam(&c, &pic, eye, at, tan_half);
    memcpy(q->eye, eye, sizeof q->eye);
    memcpy(q->r, c.r, sizeof q->r);
    memcpy(q->u, c.u, sizeof q->u);
    memcpy(q->f, c.f, sizeof q->f);
    q->my = 1.0f / tan_half;
    q->mx = q->my / aspect;
    q->snap.disp3dcnt = 1u | 1u << 3;   /* textures and blending */
    q->snap.clear_depth = 0x7FFFu;
    q->snap.cap_sx = 4096;
    return q;
}

void shot_free(Shot *q)
{
    if (q != NULL) {
        free(q->snap.verts);
        free(q->snap.idx);
        free(q->snap.polys);
        free(q->snap.poly_tex);
        free(q->snap.tex);
        free(q);
    }
}

void shot_point(const Shot *q, const float p[3], float o[3])
{
    const float d[3] = { p[0] - q->eye[0], p[1] - q->eye[1], p[2] - q->eye[2] };

    o[0] = dot3(d, q->r);
    o[1] = dot3(d, q->u);
    o[2] = dot3(d, q->f);
}

void shot_world(const Shot *q, float world[3][4])
{
    int i;

    for (i = 0; i < 3; i++) {
        world[i][0] = q->r[i] / q->mx;
        world[i][1] = q->u[i] / q->my;
        world[i][2] = q->f[i];
        world[i][3] = q->eye[i];
    }
}

static int grow(void **p, u32 *cap, u32 need, size_t each)
{
    u32 n = *cap != 0u ? *cap : 256u;
    void *q;

    if (need <= *cap) {
        return 0;
    }
    while (n < need) {
        n *= 2u;
    }
    q = realloc(*p, (size_t)n * each);
    if (q == NULL) {
        return -1;
    }
    *p = q;
    *cap = n;
    return 0;
}

/* Room for one more polygon of n corners. */
static G3dVertex *polygon(Shot *q, u32 n, u32 attr, u32 teximage, u32 pltt, u32 tag, s32 tex)
{
    G3dSnapshot *s = &q->snap;
    u32 cap = s->cap_polys, k;
    G3dPoly *p;

    if (grow((void **)&s->verts, &s->cap_verts, s->n_verts + n, sizeof *s->verts) != 0
        || grow((void **)&s->idx, &s->cap_idx, s->n_idx + n, sizeof *s->idx) != 0
        || grow((void **)&s->poly_tex, &cap, s->n_polys + 1u, sizeof *s->poly_tex) != 0
        || grow((void **)&s->polys, &s->cap_polys, s->n_polys + 1u, sizeof *s->polys) != 0) {
        q->bad = 1;
        return NULL;
    }
    p = &s->polys[s->n_polys];
    p->first = s->n_idx;
    p->count = n;
    p->attr = attr;
    p->teximage = teximage;
    p->pltt_base = pltt;
    p->tag = tag;
    s->poly_tex[s->n_polys++] = tex;
    for (k = 0; k < n; k++) {
        s->idx[s->n_idx++] = s->n_verts + k;
    }
    s->n_verts += n;
    memset(&s->verts[s->n_verts - n], 0, n * sizeof *s->verts);
    return &s->verts[s->n_verts - n];
}

static s32 texture(Shot *q, const u8 *rgba, u32 w, u32 h, u64 content)
{
    G3dSnapshot *s = &q->snap;
    G3dSnapTex *t;
    u32 i;

    if (grow((void **)&s->tex, &s->cap_tex, s->n_tex + 1u, sizeof *s->tex) != 0) {
        q->bad = 1;
        return -1;
    }
    t = &s->tex[s->n_tex];
    memset(t, 0, sizeof *t);
    t->w = w;
    t->h = h;
    t->rgba = (u8 *)rgba;
    t->content = content;
    t->borrowed = 1;
    for (i = 0; i < w * h && !t->partial; i++) {
        t->partial = rgba[4u * i + 3u] > 7u && rgba[4u * i + 3u] < 248u;
    }
    return (s32)s->n_tex++;
}

static u64 sum_of(const u8 *p, size_t n)
{
    u64 h = 1469598103934665603ull;
    size_t i;

    for (i = 0; i < n; i++) {
        h = (h ^ p[i]) * 1099511628211ull;
    }
    return h | 1u;
}

/* A corner from the camera's axes to the frame. */
static void corner(const Shot *q, G3dVertex *v, const float o[3], float s, float t, const u8 rgb[3])
{
    v->x = (s32)lroundf(o[0] * q->mx * ONE);
    v->y = (s32)lroundf(o[1] * q->my * ONE);
    v->z = (s32)lroundf((o[2] * (FAR_Z + NEAR_Z) - 2.0f * FAR_Z * NEAR_Z) / (FAR_Z - NEAR_Z) * ONE);
    v->w = (s32)lroundf(o[2] * ONE);
    v->s = (s32)lroundf(s * 16.0f);
    v->t = (s32)lroundf(t * 16.0f);
    v->r = rgb[0];
    v->g = rgb[1];
    v->b = rgb[2];
}

void shot_quad(Shot *q, const float at[4][3], const u8 *rgba, u32 w, u32 h, u32 alpha, u32 id, const u32 key[2], u32 tag, int near_)
{
    static const u8 white[3] = { 255, 255, 255 };
    const s32 tex = texture(q, rgba, w, h, sum_of(rgba, (size_t)w * h * 4u));
    G3dVertex *v = tex < 0 ? NULL : polygon(q, 4u, ATTR(alpha, id), TEX_CUT | (key != NULL ? key[0] >> 3 & 0xFFFFu : 0u),
                                            key != NULL ? key[1] >> 4 : 0u, tag, tex);
    u32 k;

    for (k = 0; v != NULL && k < 4u; k++) {
        float o[3];

        shot_point(q, at[k], o);
        corner(q, &v[k], o, k == 2u || k == 3u ? (float)w : 0.0f, k == 1u || k == 2u ? (float)h : 0.0f, white);
        if (near_) {
            v[k].z = (s32)(-0.98f * (float)v[k].w);
        }
    }
}

/* ------------------------------------------------------------------ */
/* A battle                                                            */
/* ------------------------------------------------------------------ */

void shot_battle(Shot *q, const BmapScene *s)
{
    static u32 gens;                    /* (one shot at a time: the map's builder is one, card.h) */
    G3dBackdrop *b = &q->snap.backdrop;
    StillOut out;
    u32 i;

    b->valid = 1;
    memcpy(b->eye, q->eye, sizeof b->eye);
    memcpy(b->rest_eye, q->eye, sizeof b->rest_eye);
    for (i = 0; i < 3u; i++) {
        b->target[i] = q->eye[i] + 16.0f * q->f[i];
    }
    b->up[1] = 1.0f;
    b->fovy_cos = 1.0f / sqrtf(1.0f + 1.0f / (q->my * q->my));
    b->fovy_sin = b->fovy_cos / q->my;
    b->aspect = q->my / q->mx;
    b->znear = NEAR_Z;
    b->zfar = FAR_Z;
    b->scene = s;
    b->scene_gen = 0xC0000000u | ++gens;
    memcpy(b->sky, s->clear, sizeof b->sky);
    still_out(&out, s, q->eye, 0);
    memcpy(b->clear[0], q->eye, sizeof q->eye);
    b->clear[0][3] = out.r;
    memcpy(b->clear[1], out.out, out.n * sizeof out.out[0]);
    b->n_clear = 1u + out.n;
    b->still_ms = 1u;                   /* (pictures of one place are alike in all but what they were asked for) */
}

void shot_stands(Shot *q, const float at[3], const u32 key[2])
{
    G3dBackdrop *b = &q->snap.backdrop;
    const u32 i = b->n_poke++;

    memcpy(b->poke[i], at, 3 * sizeof at[0]);
    b->poke[i][3] = SPRITE_BOX;
    b->rest[i] = at[1];
    memcpy(b->home[i], at, 3 * sizeof at[0]);
    memcpy(b->key[i], key, sizeof b->key[i]);
}

/* ------------------------------------------------------------------ */
/* The field                                                           */
/* ------------------------------------------------------------------ */

/* What the field says of a polygon by the names in its model (sdk/field_sun.c), here by the scene's. */
static u32 tag_of(const BmapDraw *d, const BmapTexture *t)
{
    const char *name = t != NULL ? t->name : "";

    if (d->painted == 1u || says_shadow(name)) {
        return G3D_TAG_MAP | G3D_TAG_PAINTED;
    }
    return G3D_TAG_MAP | (d->painted == 2u || tree_foot(name) ? G3D_TAG_ROOTED
                          : d->painted == 3u || leaves_aloft(name) || tuft_top(name) ? G3D_TAG_ALOFT
                          : tuft_sheet(name) ? G3D_TAG_TUFT : leaf_sheet(name) ? G3D_TAG_LEAVES : 0u);
}

/* A triangle that neither shows nor shades what does: off the picture by more than its own height's width. */
static int far_off(const Shot *q, const float o[3][3])
{
    const float more = 1.5f;
    int side, i;

    for (side = 0; side < 4; side++) {
        int n = 0;

        for (i = 0; i < 3; i++) {
            const float v = side < 2 ? o[i][0] * q->mx : o[i][1] * q->my;

            n += (side & 1) != 0 ? v > more * o[i][2] : v < -more * o[i][2];
        }
        if (n == 3) {
            return 1;
        }
    }
    return 0;
}

void shot_painted(Shot *q)
{
    u32 i;

    for (i = 0; q->snap.sun.valid && i < q->snap.n_polys; i++) {
        G3dPoly *p = &q->snap.polys[i];

        if ((p->tag & G3D_TAG_PAINTED) != 0u && (p->attr >> 24 & 0x3Fu) != 0u) {     /* (0: shot_field's opaque ones) */
            p->attr = (p->attr & ~((u32)0x1F << 16)) | (u32)((float)(p->attr >> 16 & 0x1Fu) * q->snap.sun.painted + 0.5f) << 16;
        }
    }
}

void shot_field(Shot *q, const BmapScene *s)
{
    s32 *slot = (s32 *)malloc((s->nt + 1u) * sizeof *slot);
    unsigned d, j, i;
    int pass;

    if (slot == NULL) {
        q->bad = 1;
        return;
    }
    q->snap.clear_color = 31u << 16 | (u32)(s->clear[0] >> 3) | (u32)(s->clear[1] >> 3) << 5 | (u32)(s->clear[2] >> 3) << 10;
    for (i = 0; i <= s->nt; i++) {
        slot[i] = -1;
    }
    for (pass = 0; pass < 2; pass++) {
        for (d = 0; d < s->nd; d++) {
            const BmapDraw *dr = &s->d[d];
            const BmapTexture *t = dr->tex >= 0 && (unsigned)dr->tex < s->nt && s->t[dr->tex].rgba != NULL ? &s->t[dr->tex] : NULL;
            const u32 tag = tag_of(dr, t), id = pass != 0 ? 1u + d % 60u : 0u;
            const u32 image = t == NULL ? 0u : (dr->holes ? TEX_CUT : TEX_WHOLE) | (u32)(t->repeat_s != 0) << 16
                                               | (u32)(t->repeat_t != 0) << 17 | (u32)(t->flip_s != 0) << 18 | (u32)(t->flip_t != 0) << 19;
            float bx = 1.0f, bz = 0.0f;

            if ((dr->translucent != 0) != (pass == 1) || dr->alpha == 0u || dr->first + dr->count > s->nv) {
                continue;
            }
            if (dr->billboard == 1 || dr->billboard == 2) {
                const float ex = q->eye[0] - dr->pivot[0], ez = q->eye[2] - dr->pivot[2], n = sqrtf(ex * ex + ez * ez);

                if (n > 0.01f) {
                    bx = ez / n;
                    bz = ex / n;
                }
            }
            for (j = dr->first; j + 2u < dr->first + dr->count; j += 3u) {
                float o[3][3];
                G3dVertex *v;

                for (i = 0; i < 3u; i++) {
                    const BmapVertex *a = &s->v[j + i];
                    float p[3] = { a->x, a->y, a->z };

                    if (dr->billboard == 1 || dr->billboard == 2) {
                        const float x = a->x - dr->pivot[0], z = a->z - dr->pivot[2];

                        p[0] = dr->pivot[0] + bx * x + bz * z;
                        p[2] = dr->pivot[2] - bz * x + bx * z;
                    }
                    shot_point(q, p, o[i]);
                }
                /* (the field's camera is high over everything: nothing reaches it) */
                if (o[0][2] < NEAR_Z || o[1][2] < NEAR_Z || o[2][2] < NEAR_Z || far_off(q, (const float (*)[3])o)) {
                    continue;
                }
                if (dr->cull == 1 || dr->cull == 2) {
                    const float ax = o[1][0] - o[0][0], ay = o[1][1] - o[0][1], az = o[1][2] - o[0][2];
                    const float ex = o[2][0] - o[0][0], ey = o[2][1] - o[0][1], ez = o[2][2] - o[0][2];
                    const float side = (ay * ez - az * ey) * o[0][0] + (az * ex - ax * ez) * o[0][1] + (ax * ey - ay * ex) * o[0][2];

                    if ((dr->cull == 1) == (side < 0.0f)) {
                        continue;       /* (as still_draw) */
                    }
                }
                if (t != NULL && slot[dr->tex] < 0) {
                    slot[dr->tex] = texture(q, t->rgba, (u32)t->w, (u32)t->h,
                                            s->tex_key != NULL && s->tex_key[dr->tex] != 0u ? s->tex_key[dr->tex]
                                                                                           : sum_of(t->rgba, (size_t)t->w * (size_t)t->h * 4u));
                }
                v = polygon(q, 3u, ATTR(dr->alpha, id), image, 0u, tag, t != NULL ? slot[dr->tex] : -1);
                for (i = 0; v != NULL && i < 3u; i++) {
                    const BmapVertex *a = &s->v[j + i];
                    const u8 rgb[3] = { a->r, a->g, a->b };

                    corner(q, &v[i], o[i], t != NULL ? a->u * (float)t->w : 0.0f, t != NULL ? a->v * (float)t->h : 0.0f, rgb);
                }
            }
        }
    }
    free(slot);
}

/*
 * engine/platform/plat_sun.c -- the shadows of a frame's sun or moon, for every presenter (plat_sun.h).
 *
 * What casts: the map with its buildings, the placed objects and the people, as far as they are opaque.  A person is
 * one upright picture that turns with the camera, so its shadow would be a thin line whenever the light came from the
 * side: here the picture is stood up at the person's feet and turned to the light instead.
 *
 * What is shaded: any surface of the map that the light reaches, by the angle of its polygon.  One that faces away
 * keeps the shading its artist painted.  A person is shaded as one upright board at the feet, a little toward the
 * light, so nobody is shaded by their own picture.
 *
 * The view from the light covers the part of the map the camera shows, between two heights round the camera's target
 * and up to a distance, and moves in whole texels, so a shadow's edge does not crawl as the camera walks.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "g3d.h"
#include "plat_g3d.h"
#include "plat_sun.h"

#define BELOW 48.0f         /* the heights under and over the camera's target the view covers, in units */
#define ABOVE 96.0f
#define FAR_VIEW 2.2f       /* how far it goes: this many times the target's distance */
#define SIZE_STEP 32.0f     /* the view's half width goes in steps of this */
#define DEPTH_HALF 1024.0f  /* how far along the light things may stand from the middle */
#define LIFT 1.5f           /* a shaded place is looked up this far off its surface */
#define TOWARD 1.0f         /* ... and this far toward the light */
#define FLAT_DROP 2.0f      /* a level polygon casts from this much lower: the pictures of pebbles and tufts that lie
                             * just over the ground do not shade it, nor the ground itself */
#define FLAT 0.985f          /* a surface leans by its normal's height: from here on it is flat, */
#define SLOPED 0.7f          /* ... from here on it can be walked, and has the shadow of what stands on it, */
#define STEEP 0.35f          /* ... and under this it is a wall, which has a shadow at its foot */
#define SUNK 32.0f           /* the drawn ground is looked for this far under a person's feet */
#define BURIED 1.6f          /* the game draws a person this much under the height they stand at */
#define OVER 2.5f            /* a floor may be drawn this far over the feet (Nacrene City's terrace: 1) */
#define FACING_FROM 0.10f   /* the surface's turn to the light: from where it can be shaded, */
#define FACING_TO 0.25f     /* ... and where wholly */

typedef struct { float x, y, z; } V3;

static V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static V3 add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V3 sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 mul(V3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float len(V3 a) { return sqrtf(dot(a, a)); }
static V3 unit(V3 a) { const float l = len(a); return l > 0.0f ? mul(a, 1.0f / l) : a; }

/* The light's view: a place's u, v (-1..1) and depth. */
typedef struct {
    V3 light, right, up;
    float cu, cv, cd, hu, hv;           /* the middle, and half its sides */
} LightView;

static V3 world_of(const G3dSun *sun, float x, float y, float w)
{
    const float (*m)[4] = sun->world;

    return v3(m[0][0] * x + m[0][1] * y + m[0][2] * w + m[0][3], m[1][0] * x + m[1][1] * y + m[1][2] * w + m[1][3],
              m[2][0] * x + m[2][1] * y + m[2][2] * w + m[2][3]);
}

static void light_view(LightView *l, const G3dSun *sun)
{
    const V3 eye = v3(sun->eye[0], sun->eye[1], sun->eye[2]), target = v3(sun->target[0], sun->target[1], sun->target[2]);
    const float reach = len(sub(target, eye)) * FAR_VIEW;
    float u0 = 0.0f, u1 = 0.0f, v0 = 0.0f, v1 = 0.0f, texel;
    int i, k, n = 0;

    l->light = v3(sun->dir[0], sun->dir[1], sun->dir[2]);
    l->right = unit(cross(v3(0.0f, 1.0f, 0.0f), l->light));
    l->up = cross(l->light, l->right);
    for (i = 0; i < 4; i++) {           /* the picture's corners, from the eye out */
        const float x = (i & 1) ? 1.0f : -1.0f, y = (i & 2) ? 1.0f : -1.0f;
        const float (*m)[4] = sun->world;
        const V3 ray = unit(v3(m[0][0] * x + m[0][1] * y + m[0][2], m[1][0] * x + m[1][1] * y + m[1][2],
                               m[2][0] * x + m[2][1] * y + m[2][2]));

        for (k = 0; k < 2; k++) {
            const float level = target.y + (k ? ABOVE : -BELOW);
            float t = ray.y != 0.0f ? (level - eye.y) / ray.y : -1.0f;
            V3 p;
            float u, v;

            if (t < 0.0f || t > reach) {
                t = reach;
            }
            p = add(eye, mul(ray, t));
            u = dot(p, l->right);
            v = dot(p, l->up);
            u0 = n == 0 || u < u0 ? u : u0;
            u1 = n == 0 || u > u1 ? u : u1;
            v0 = n == 0 || v < v0 ? v : v0;
            v1 = n == 0 || v > v1 ? v : v1;
            n++;
        }
    }
    l->hu = ceilf((u1 - u0) * 0.5f / SIZE_STEP + 0.25f) * SIZE_STEP;
    l->hv = ceilf((v1 - v0) * 0.5f / SIZE_STEP + 0.25f) * SIZE_STEP;
    texel = 2.0f * l->hu / (float)SUN_MAP_SIZE;
    l->cu = floorf((u0 + u1) * 0.5f / texel) * texel;
    texel = 2.0f * l->hv / (float)SUN_MAP_SIZE;
    l->cv = floorf((v0 + v1) * 0.5f / texel) * texel;
    l->cd = dot(target, l->light);
}

/* u, v and depth, -1..1; the depth grows away from the light */
static void in_view(const LightView *l, V3 p, float out[3])
{
    out[0] = (dot(p, l->right) - l->cu) / l->hu;
    out[1] = (dot(p, l->up) - l->cv) / l->hv;
    out[2] = (l->cd - dot(p, l->light)) / DEPTH_HALF;
}

static int room(void **p, unsigned *cap, unsigned need, size_t elem)
{
    unsigned c = *cap ? *cap : 1024u;
    void *n;

    if (need <= *cap) {
        return 0;
    }
    while (c < need) {
        c *= 2u;
    }
    n = realloc(*p, (size_t)c * elem);
    if (n == NULL) {
        return -1;
    }
    *p = n;
    *cap = c;
    return 0;
}

/* A polygon that stops the light: opaque, whatever its texture leaves out. */
static int casts(const G3dPoly *p)
{
    const u32 kind = p->tag & G3D_TAG_KIND;

    return (kind == G3D_TAG_MAP || kind == G3D_TAG_OBJECT || kind == G3D_TAG_BOARD)
           && (p->tag & G3D_TAG_ALOFT) == 0u && gpu_poly_drawn(p)
           && (p->attr == 0u || G3D_ATTR_ALPHA(p->attr) >= 31u);
}

/* A polygon whose picture has holes: leaves, a rail, a fence. */
static int cut_out(const G3dPoly *p)
{
    const u32 fmt = G3D_TEX_FORMAT(p->teximage);

    return fmt == G3D_TEXFMT_COMP || (fmt >= G3D_TEXFMT_PAL4 && fmt <= G3D_TEXFMT_PAL256 && (p->teximage >> 29 & 1u) != 0u);
}

/* A person's reflection, on the bottom of the water: the game marks it by turning its board upside down
 * (FLDEFF_REFLECT_UpdateActor).  It stops no light. */
static int reflected(const G3dSnapshot *s, const G3dPoly *p)
{
    return s->verts[s->idx[p->first]].t > s->verts[s->idx[p->first + 1u]].t;
}

static int add_cast(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const V3 *at, int free)
{
    static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
    const G3dPoly *p = &s->polys[i];
    const s32 slot = s->poly_tex[i];
    const int wrap = (int)((p->teximage >> 16) & 15u);
    const unsigned n = (p->count - 2u) * 3u;
    float rng[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, v[4][3];
    unsigned k;
    SunRun *r;

    for (k = 0; k < p->count; k++) {
        in_view(l, at[k], v[k]);
    }
    /* wholly beside the view: nothing in the picture lies in its shadow */
    for (k = 0; k < 2u; k++) {
        unsigned q, lo = 0, hi = 0;

        for (q = 0; q < p->count; q++) {
            lo += v[q][k] < -1.0f;
            hi += v[q][k] > 1.0f;
        }
        if (lo == p->count || hi == p->count) {
            return 0;
        }
    }
    if (room((void **)&f->cast, &f->cap_cast, f->n_cast + n, SUN_CAST_FLOATS * sizeof(float)) != 0
        || room((void **)&f->run, &f->cap_run, f->n_run + 1u, sizeof(SunRun)) != 0) {
        return -1;
    }
    for (k = 0; k < p->count; k++) {
        const G3dVertex *q = &s->verts[s->idx[p->first + k]];
        const float vs = (float)q->s, vt = (float)q->t;

        rng[0] = k == 0 || vs < rng[0] ? vs : rng[0];
        rng[1] = k == 0 || vt < rng[1] ? vt : rng[1];
        rng[2] = k == 0 || vs > rng[2] ? vs : rng[2];
        rng[3] = k == 0 || vt > rng[3] ? vt : rng[3];
    }
    r = f->n_run > 0u ? &f->run[f->n_run - 1u] : NULL;
    if (r == NULL || r->slot != slot || r->wrap != wrap || r->free != free) {
        r = &f->run[f->n_run++];
        r->slot = slot;
        r->wrap = wrap;
        r->free = free;
        r->first = f->n_cast;
        r->count = 0;
    }
    for (k = 0; k < n; k++) {
        const G3dVertex *q = &s->verts[s->idx[p->first + fan[k]]];
        float *o = f->cast + (size_t)f->n_cast * SUN_CAST_FLOATS;

        memcpy(o, v[fan[k]], 3u * sizeof(float));
        o[3] = (float)q->s;
        o[4] = (float)q->t;
        memcpy(o + 5, rng, sizeof rng);
        f->n_cast++;
    }
    r->count += n;
    return 0;
}

/* The person's foot on the ground as it is drawn.  Some maps draw their ground lower than the height people stand at
 * (White Forest 8 units, streets of Castelia City 4 to 8), and the eye does not see it, but a shadow cast from the feet
 * would lie beside them there.  So the foot is taken along the line of sight to the first ground or water under it: the
 * same place in the picture.  `drop` is how much lower it is; the height of a jump is no part of it. */
static V3 on_ground(const G3dSnapshot *s, V3 eye, V3 foot, float *drop)
{
    const V3 ray = sub(foot, eye);
    float best = SUNK, up = 0.0f;
    unsigned i, k;

    for (i = 0; i < s->sun.n_up; i++) {
        if (fabsf(s->sun.up[i][0] - foot.x) < 2.0f && fabsf(s->sun.up[i][1] - foot.z) < 4.0f) {
            up = s->sun.up[i][2];
        }
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        V3 at[4], nrm;
        float t, d;

        if ((p->tag & G3D_TAG_KIND) != G3D_TAG_MAP || (p->tag & G3D_TAG_PAINTED) != 0u || (p->count != 3u && p->count != 4u)
            || !gpu_poly_drawn(p)) {
            continue;
        }
        for (k = 0; k < p->count; k++) {
            const G3dVertex *q = &s->verts[s->idx[p->first + k]];

            at[k] = world_of(&s->sun, (float)q->x / 4096.0f, (float)q->y / 4096.0f, (float)q->w / 4096.0f);
        }
        nrm = unit(cross(sub(at[1], at[0]), sub(at[2], at[0])));
        if (fabsf(nrm.y) < SLOPED || dot(nrm, ray) == 0.0f) {
            continue;
        }
        t = dot(nrm, sub(at[0], foot)) / dot(nrm, ray);
        d = -ray.y * t;
        if (d < -BURIED - OVER || d >= best) {
            continue;
        }
        {
            const V3 hit = add(foot, mul(ray, t));
            unsigned over = 0, under = 0;

            for (k = 0; k < p->count; k++) {
                const V3 a = at[k], b = at[(k + 1u) % p->count];
                const float side = (b.x - a.x) * (hit.z - a.z) - (b.z - a.z) * (hit.x - a.x);

                over += side > 0.0f;
                under += side < 0.0f;
            }
            if (over == 0u || under == 0u) {
                best = d;
            }
        }
    }
    /* (none: a bridge's gap, the edge of the map) */
    best = best < SUNK ? best + BURIED - up : 0.0f;
    *drop = best > 0.25f ? best : 0.0f;
    return ray.y != 0.0f ? add(foot, mul(ray, *drop / -ray.y)) : foot;
}

/* The other picture of the person of board i, NULL: they have one only. */
static const G3dSide *side_of(const G3dSnapshot *s, unsigned i)
{
    const u32 nth = s->polys[i].tag >> G3D_TAG_NTH;
    u32 k;

    for (k = 0; nth != 0u && k < s->sun.n_side; k++) {
        if (s->sun.side[k].nth == nth) {
            return &s->sun.side[k];
        }
    }
    return NULL;
}

/* The body of a person for the light.
 *
 * The game has flat pictures of them, one to a side, and the light comes from anywhere.  Two of the pictures, at the same
 * step of the walk, make a body: the one drawn says how wide it is at each height, the one from the person's side how
 * deep.  Each foot is then where it is seen, and the shadow starts there, whatever way the light falls.  Who has one
 * picture only is as deep as wide.
 *
 * From the knees up the body is thinner along the light than it is: the big round head of the pictures would hide the
 * rest of the shadow, and with it whose it is.  Its outline as the light sees it stays the same. */
#define BODY_THIN 0.3f                  /* what is left of it that way, */
#define BODY_FEET 3.0f                  /* ... from full at this height, */
#define BODY_KNEES 8.0f                 /* ... to that at this one, texels */
#define BODY_SIDE 64u                   /* the widest and highest picture that is made one of, texels */
#define BODY_ROUND 0.29f                /* what is cut off the corners seen from above, as a share of the narrower side */
#define BODY_BACK 2.5f                  /* the lowest foot drawn stands this far before the body's middle, texels */

/* The solid texels of a picture w x h: a bit each, the lowest solid row first.  Gives the rows, *under: how many empty
 * ones it has below. */
static unsigned solid_rows(const G3dSnapTex *tex, int s0, int t0, int ds, int dt, unsigned w, unsigned h, u64 *row, unsigned *under)
{
    unsigned n = 0, x, y;

    *under = 0;
    for (y = 0; y < h; y++) {
        const int t = t0 + dt * (int)(h - 1u - y);
        u64 bits = 0;

        for (x = 0; x < w; x++) {
            const int u = s0 + ds * (int)x;

            if (u >= 0 && t >= 0 && (u32)u < tex->w && (u32)t < tex->h && tex->rgba[((size_t)t * tex->w + (size_t)u) * 4u + 3u] >= 128u) {
                bits |= (u64)1 << x;
            }
        }
        if (n == 0u && bits == 0u) {
            ++*under;
        } else {
            row[n++] = bits;
        }
    }
    while (n > 0u && row[n - 1u] == 0u) {
        n--;
    }
    return n;
}

/* The next run of set bits from *at on: 1 and its ends, 0: none. */
static int next_run(u64 bits, unsigned w, unsigned *at, float ends[2])
{
    unsigned x = *at;

    while (x < w && (bits >> x & 1u) == 0u) {
        x++;
    }
    if (x >= w) {
        return 0;
    }
    ends[0] = (float)x;
    while (x < w && (bits >> x & 1u) != 0u) {
        x++;
    }
    ends[1] = (float)x;
    *at = x;
    return 1;
}

static void cast_corner(SunFrame *f, const LightView *l, V3 p)
{
    float *o = f->cast + (size_t)f->n_cast++ * SUN_CAST_FLOATS;

    in_view(l, p, o);
    memset(o + 3, 0, (SUN_CAST_FLOATS - 3u) * sizeof(float));
}

/* An upright block, a..b along `right` and c..d along `back`, its corners cut: the faces the light falls on. */
static int cast_block(SunFrame *f, const LightView *l, V3 at, V3 right, V3 back, const float x[2], const float z[2], float y0, float y1, float thin)
{
    const float cut = BODY_ROUND * fminf(x[1] - x[0], z[1] - z[0]);
    const float px[8] = { x[0] + cut, x[1] - cut, x[1], x[1], x[1] - cut, x[0] + cut, x[0], x[0] };
    const float pz[8] = { z[0], z[0], z[0] + cut, z[1] - cut, z[1], z[1], z[1] - cut, z[0] + cut };
    const V3 way = unit(v3(l->light.x, 0.0f, l->light.z));
    V3 lo[8], hi[8];
    unsigned k, first;
    SunRun *r;

    if (room((void **)&f->cast, &f->cap_cast, f->n_cast + 66u, SUN_CAST_FLOATS * sizeof(float)) != 0
        || room((void **)&f->run, &f->cap_run, f->n_run + 1u, sizeof(SunRun)) != 0) {
        return -1;
    }
    r = f->n_run > 0u ? &f->run[f->n_run - 1u] : NULL;
    if (r == NULL || r->slot != -1 || r->wrap != 0 || !r->free) {
        r = &f->run[f->n_run++];
        r->slot = -1;
        r->wrap = 0;
        r->free = 1;
        r->first = f->n_cast;
        r->count = 0;
    }
    first = f->n_cast;
    for (k = 0; k < 8u; k++) {
        V3 q = add(mul(right, px[k]), mul(back, pz[k]));

        q = sub(q, mul(way, dot(q, way) * (1.0f - thin)));
        lo[k] = add(at, add(q, v3(0.0f, y0, 0.0f)));
        hi[k] = add(lo[k], v3(0.0f, y1 - y0, 0.0f));
    }
    for (k = 1; k < 7u; k++) {
        cast_corner(f, l, hi[0]);
        cast_corner(f, l, hi[k]);
        cast_corner(f, l, hi[k + 1u]);
    }
    for (k = 0; k < 8u; k++) {
        const unsigned q = (k + 1u) % 8u;
        const V3 out = add(mul(right, pz[q] - pz[k]), mul(back, px[k] - px[q]));

        if (dot(out, l->light) > 0.0f) {    /* (thinner along the light, a face stays on the side it is) */
            cast_corner(f, l, lo[k]);
            cast_corner(f, l, lo[q]);
            cast_corner(f, l, hi[q]);
            cast_corner(f, l, lo[k]);
            cast_corner(f, l, hi[q]);
            cast_corner(f, l, hi[k]);
        }
    }
    r->count += f->n_cast - first;
    return 0;
}

/* Casts the body of board i, whose corners are `at` and whose foot is on the ground at `foot`.  1: done, 0: it has no
 * picture that can be made one of, -1: no memory. */
static int cast_body(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const V3 *at, V3 foot, V3 eye)
{
    const G3dPoly *p = &s->polys[i];
    const G3dVertex *tl = &s->verts[s->idx[p->first]], *br = &s->verts[s->idx[p->first + 2u]];
    const int s0 = tl->s / 16, s1 = br->s / 16, t0 = tl->t / 16, t1 = br->t / 16;
    const unsigned w = (unsigned)abs(s1 - s0), h = (unsigned)abs(t1 - t0);
    const float wide = len(sub(at[2], at[1])) / (float)(w != 0u ? w : 1u), high = len(sub(at[0], at[1])) / (float)(h != 0u ? h : 1u);
    const V3 right = unit(sub(at[2], at[1])), rise = mul(unit(sub(at[0], at[1])), high);
    const G3dSide *side = side_of(s, i);
    u64 seen[BODY_SIDE], deep[BODY_SIDE];
    unsigned n, m, under, y, top, dw = w;
    V3 back = v3(-right.z, 0.0f, right.x), ray, base;

    if (w == 0u || h == 0u || w > BODY_SIDE || h > BODY_SIDE || s->poly_tex[i] < 0) {
        return 0;
    }
    n = solid_rows(&s->tex[s->poly_tex[i]], s1 > s0 ? s0 : s0 - 1, t1 > t0 ? t0 : t0 - 1, s1 > s0 ? 1 : -1, t1 > t0 ? 1 : -1, w, h, seen, &under);
    if (n == 0u) {
        return 1;                       /* (an empty picture) */
    }
    if (dot(back, sub(eye, foot)) > 0.0f) {
        back = mul(back, -1.0f);
    }
    /* where the lowest texels that show stand on the ground, on the line of sight */
    base = add(foot, mul(rise, (float)under));
    ray = sub(base, eye);
    if (ray.y < 0.0f) {
        base = add(base, mul(ray, (foot.y - base.y) / ray.y));
    }
    m = 0;
    if (side != NULL && side->w <= BODY_SIDE && side->h <= BODY_SIDE) {
        const int fx = side->flip & 1u, fy = side->flip >> 1 & 1u;

        dw = side->w;
        m = solid_rows(&s->tex[side->tex >= 0 ? side->tex : s->poly_tex[i]], side->s + (fx ? side->w - 1 : 0), side->t + (fy ? side->h - 1 : 0),
                       fx ? -1 : 1, fy ? -1 : 1, side->w, side->h, deep, &under);
    }
    if (m == 0u) {
        dw = w;
        m = n;
        memcpy(deep, seen, sizeof deep);
    }
    base = add(add(base, mul(back, BODY_BACK * wide)), mul(l->light, TOWARD));
    for (y = 0; y < n; y = top) {
        const u64 d = deep[y < m ? y : m - 1u];
        const float up = ((float)y - BODY_FEET) / (BODY_KNEES - BODY_FEET);
        const float thin = up <= 0.0f ? 1.0f : up >= 1.0f ? BODY_THIN : 1.0f + (BODY_THIN - 1.0f) * up;
        unsigned a = 0;
        float x[2];

        for (top = y + 1u; top < n && (float)y >= BODY_KNEES && seen[top] == seen[y] && deep[top < m ? top : m - 1u] == d; top++) {
        }
        while (next_run(seen[y], w, &a, x)) {
            unsigned c = 0;
            float z[2];

            x[0] = (x[0] - 0.5f * (float)w) * wide;
            x[1] = (x[1] - 0.5f * (float)w) * wide;
            while (next_run(d, dw, &c, z)) {
                z[0] = (z[0] - 0.5f * (float)dw) * wide;
                z[1] = (z[1] - 0.5f * (float)dw) * wide;
                if (cast_block(f, l, base, right, back, x, z, (float)y * high, (float)top * high, thin) != 0) {
                    return -1;
                }
            }
        }
    }
    return 1;
}

int sun_frame(SunFrame *f, const G3dSnapshot *s)
{
    static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
    const G3dSun *sun = &s->sun;
    LightView l;
    V3 eye, flat, side;
    unsigned i, k, n = 0;
    static unsigned frames;
    const int trace = getenv("EIDOS_SUN_TRACE") != NULL && ++frames % 20u == 1u;

    if (f->have && f->serial == s->serial) {
        return 0;
    }
    f->have = 1;
    f->serial = s->serial;
    f->on = 0;
    f->n_recv = f->n_cast = f->n_run = 0;
    if (!sun->valid || (sun->strength <= 0.0f && sun->painted >= 1.0f) || s->backdrop.valid) {
        return 0;
    }
    light_view(&l, sun);
    eye = v3(sun->eye[0], sun->eye[1], sun->eye[2]);
    flat = unit(v3(l.light.x, 0.0f, l.light.z));        /* toward the light along the ground */
    side = v3(flat.z, 0.0f, -flat.x);                   /* its right hand: a board turned to the light runs along it */
    for (i = 0; i < s->n_polys; i++) {
        n += s->polys[i].count == 3u || s->polys[i].count == 4u ? (s->polys[i].count - 2u) * 3u : 0u;
    }
    if (room((void **)&f->recv, &f->cap_recv, n, SUN_RECV_FLOATS * sizeof(float)) != 0) {
        return 0;
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        const u32 kind = p->tag & G3D_TAG_KIND;
        V3 at[4], look[4], world[4];
        float take = 0.0f, uv[4][3];
        int level = 0, footed = 0;

        if (p->count != 3u && p->count != 4u) {
            continue;
        }
        n = (p->count - 2u) * 3u;
        for (k = 0; k < p->count; k++) {
            const G3dVertex *q = &s->verts[s->idx[p->first + k]];

            at[k] = world_of(sun, (float)q->x / 4096.0f, (float)q->y / 4096.0f, (float)q->w / 4096.0f);
            look[k] = at[k];
            world[k] = at[k];
        }
        if (kind == G3D_TAG_MAP || kind == G3D_TAG_OBJECT) {
            V3 nrm = unit(cross(sub(at[1], at[0]), sub(at[2], at[0])));
            float face;
            int slope;

            if (dot(nrm, sub(eye, at[0])) < 0.0f) {
                nrm = mul(nrm, -1.0f);  /* (the side the camera sees) */
            }
            face = (dot(nrm, l.light) - FACING_FROM) / (FACING_TO - FACING_FROM);
            take = face < 0.0f ? 0.0f : face > 1.0f ? 1.0f : face;
            level = nrm.y > 0.9f;
            footed = level || (nrm.y > SLOPED && !cut_out(p));
            slope = nrm.y > STEEP && nrm.y < FLAT;
            if (level) {                /* the ground: shaded whole, looked up where it is */
                take = 1.0f;
            } else if (cut_out(p)) {
                take = 0.0f;            /* leaves stand through each other: a shade on them would show the planes */
            }
            for (k = 0; k < p->count; k++) {
                look[k] = level ? add(at[k], mul(l.light, TOWARD))
                                : add(at[k], add(mul(nrm, LIFT), mul(l.light, TOWARD)));
            }
            if (casts(p)) {
                if (level) {
                    for (k = 0; k < p->count; k++) {
                        at[k].y -= FLAT_DROP;
                    }
                }
                if (add_cast(f, s, i, &l, at, slope) != 0) {
                    return 0;
                }
            }
        } else if ((kind == G3D_TAG_BOARD || kind == G3D_TAG_GROUND) && p->count == 4u) {
            /* BILLBOARD_Draw's order: top left, bottom left, bottom right, top right */
            float drop;
            const V3 foot = on_ground(s, eye, mul(add(at[1], at[2]), 0.5f), &drop);
            const float w = len(sub(at[2], at[1])), h = len(sub(at[0], at[1]));
            const float ahead = w * 0.5f + 2.0f;
            const V3 top = v3(0.0f, h, 0.0f);
            /* with the light behind the person the board shows it its back: left stays left */
            const float half = dot(side, sub(at[2], at[1])) < 0.0f ? -0.5f * w : 0.5f * w;
            const int person = kind == G3D_TAG_BOARD && casts(p) && !reflected(s, p);
            int body = 0;

            if (person && (body = cast_body(f, s, i, &l, at, foot, eye)) < 0) {
                return 0;
            }
            if (trace) {
                fprintf(stderr, "sun: board %ux%u at %.1f %.1f %.1f, the ground %.2f lower\n", (unsigned)(w + 0.5f), (unsigned)(h + 0.5f),
                        (double)foot.x, (double)foot.y, (double)foot.z, (double)drop);
            }
            take = 1.0f;
            for (k = 0; k < 4u; k++) {
                const V3 base = add(foot, mul(flat, ahead));

                look[k] = k == 0u || k == 3u ? add(base, top) : base;
                at[k] = add(foot, mul(side, k < 2u ? -half : half));
                at[k] = k == 0u || k == 3u ? add(at[k], top) : at[k];
                /* (nearer the light by what a shaded place is looked up off its surface: the same shadow, from the
                 * very feet on) */
                at[k] = add(at[k], mul(l.light, TOWARD));
            }
            if (person && !body && add_cast(f, s, i, &l, at, 1) != 0) {
                return 0;
            }
        }
        for (k = 0; k < p->count; k++) {
            in_view(&l, look[k], uv[k]);
        }
        for (k = 0; k < n; k++) {
            float *o = f->recv + (size_t)f->n_recv++ * SUN_RECV_FLOATS;

            o[0] = uv[fan[k]][0] * 0.5f + 0.5f;
            o[1] = uv[fan[k]][1] * 0.5f + 0.5f;
            o[2] = uv[fan[k]][2] * 0.5f + 0.5f;
            o[4] = world[fan[k]].x;
            o[5] = world[fan[k]].z;
            o[3] = take + (level ? 2.0f : 0.0f) + (footed ? 8.0f : 0.0f) + ((p->tag & G3D_TAG_ROOTED) != 0u ? 4.0f : 0.0f);
        }
    }
    f->shade[0] = sun->tint[0];
    f->shade[1] = sun->tint[1];
    f->shade[2] = sun->tint[2];
    f->shade[3] = sun->strength;
    f->lit[0] = sun->lit[0];
    f->lit[1] = sun->lit[1];
    f->lit[2] = sun->lit[2];
    f->lit[3] = sun->foot;
    f->painted = sun->painted;
    f->unit[0] = 1.0f / (2.0f * l.hu);
    f->unit[1] = 1.0f / (2.0f * l.hv);
    f->unit[2] = 1.0f / (2.0f * DEPTH_HALF);
    f->unit[3] = l.light.y;
    memcpy(f->edge, sun->edge, sizeof f->edge);
    f->faint[0] = sun->faint[0];
    f->faint[1] = sun->faint[1];
    f->map[0][0] = l.right.x * f->unit[0];
    f->map[0][1] = l.up.x * f->unit[1];
    f->map[0][2] = -l.light.x * f->unit[2];
    f->map[1][0] = l.right.z * f->unit[0];
    f->map[1][1] = l.up.z * f->unit[1];
    f->map[1][2] = -l.light.z * f->unit[2];
    f->on = 1;
    if (trace) {
        fprintf(stderr, "sun: %u vertices, %u that cast in %u draws; the light sees %.0f by %.0f units\n",
                f->n_recv, f->n_cast, f->n_run, (double)(2.0f * l.hu), (double)(2.0f * l.hv));
    }
    return 1;
}

void sun_frame_free(SunFrame *f)
{
    free(f->recv);
    free(f->cast);
    free(f->run);
    memset(f, 0, sizeof *f);
}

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

#include "bmap.h"
#include "bmap_place.h"
#include "g3d.h"
#include "plat_g3d.h"
#include "plat_sun.h"
#include "../world/sunk/sunk.h"

#define BELOW 48.0f         /* the heights under and over the camera's target the view covers, in units */
#define ABOVE 96.0f
#define FAR_VIEW 2.2f       /* how far it goes: this many times the target's distance */
#define SIZE_STEP 32.0f     /* the view's half width goes in steps of this */
#define DEPTH_HALF 1024.0f  /* how far along the light things may stand from the middle */
#define LIFT 1.5f           /* a shaded place is looked up this far off its surface */
#define TOWARD 1.0f         /* ... and this far toward the light */
#define TUFT_HIGH 6.0f       /* the tall grass's lower sheet hangs this far over the ground: a tuft casts from the ground
                             * the eye sees it on (as on_ground), TUFT_CAST along the light, and from TUFT_TALL over it */
#define TUFT_CAST 2.0f
#define TUFT_TALL 4.0f
#define FLAT_DROP 4.0f      /* a level polygon casts from this much lower: the pictures of pebbles and tufts that lie
                             * just over the ground do not shade it, nor the ground itself, nor a street that runs on
                             * under the edge of a plaza (Castelia City's lies 3 units over its street) */
#define STAND_MAX 5.5f      /* ground drawn up to this much under the height people stand at is shaded as if it lay there */
#define SLOPED 0.7f          /* a surface leans by its normal's height: from here on it can be walked */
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

int sun_light(void)
{
    static int light = -1;

    if (light < 0) {
        const char *v = getenv("EIDOS_LIGHT_SHADOWS");

        /* (as option_row reads it, engine/platform/settings.c) */
        light = v != NULL && v[0] != '0';
    }
    return light;
}

/* The light's view: a place's u, v (-1..1) and depth. */
typedef struct {
    V3 light, right, up;
    float cu, cv, cd, hu, hv, hd;       /* the middle, and half its sides */
} LightView;

static V3 world_of(const G3dSun *sun, float x, float y, float w)
{
    const float (*m)[4] = sun->world;

    return v3(m[0][0] * x + m[0][1] * y + m[0][2] * w + m[0][3], m[1][0] * x + m[1][1] * y + m[1][2] * w + m[1][3],
              m[2][0] * x + m[2][1] * y + m[2][2] * w + m[2][3]);
}

static void light_axes(LightView *l, const G3dSun *sun)
{
    l->light = v3(sun->dir[0], sun->dir[1], sun->dir[2]);
    l->right = unit(cross(v3(0.0f, 1.0f, 0.0f), l->light));
    l->up = cross(l->light, l->right);
}

/* The view's middle and half its sides, from the ends of what it covers: in steps, so it moves in whole texels. */
static void light_ends(LightView *l, float u0, float u1, float v0, float v1)
{
    float texel;

    l->hu = ceilf((u1 - u0) * 0.5f / SIZE_STEP + 0.25f) * SIZE_STEP;
    l->hv = ceilf((v1 - v0) * 0.5f / SIZE_STEP + 0.25f) * SIZE_STEP;
    texel = 2.0f * l->hu / (float)SUN_MAP_SIZE;
    l->cu = floorf((u0 + u1) * 0.5f / texel) * texel;
    texel = 2.0f * l->hv / (float)SUN_MAP_SIZE;
    l->cv = floorf((v0 + v1) * 0.5f / texel) * texel;
}

static void light_view(LightView *l, const G3dSun *sun)
{
    const V3 eye = v3(sun->eye[0], sun->eye[1], sun->eye[2]), target = v3(sun->target[0], sun->target[1], sun->target[2]);
    const float reach = len(sub(target, eye)) * FAR_VIEW;
    float u0 = 0.0f, u1 = 0.0f, v0 = 0.0f, v1 = 0.0f;
    int i, k, n = 0;

    light_axes(l, sun);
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
    light_ends(l, u0, u1, v0, v1);
    l->cd = dot(target, l->light);
    l->hd = DEPTH_HALF;
}

/* u, v and depth, -1..1; the depth grows away from the light */
static void in_view(const LightView *l, V3 p, float out[3])
{
    out[0] = (dot(p, l->right) - l->cu) / l->hu;
    out[1] = (dot(p, l->up) - l->cv) / l->hv;
    out[2] = (l->cd - dot(p, l->light)) / l->hd;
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
/* (A tree's root is a level plate on the ground, and hangs some units over it at many trees (Route 19): its shadow lay
 * beside the trunk, on the side of the light.  On the ground it would lie under the plate.) */
static int casts(const G3dPoly *p)
{
    const u32 kind = p->tag & G3D_TAG_KIND;

    return (kind == G3D_TAG_MAP || kind == G3D_TAG_OBJECT || kind == G3D_TAG_BOARD)
           && (p->tag & (G3D_TAG_ALOFT | G3D_TAG_ROOTED)) == 0u && gpu_poly_drawn(p)
           && (p->attr == 0u || G3D_ATTR_ALPHA(p->attr) >= 31u);
}

/* A polygon whose picture has holes: leaves, a rail, a fence. */
static int cut_out(const G3dPoly *p)
{
    const u32 fmt = G3D_TEX_FORMAT(p->teximage);

    return fmt == G3D_TEXFMT_COMP || (fmt >= G3D_TEXFMT_PAL4 && fmt <= G3D_TEXFMT_PAL256 && (p->teximage >> 29 & 1u) != 0u);
}

/* A polygon with no hole anywhere: its picture need not be looked at. */
static int solid(const G3dPoly *p, unsigned alpha)
{
    const u32 fmt = G3D_TEX_FORMAT(p->teximage);

    return alpha >= 31u && fmt >= G3D_TEXFMT_PAL4 && fmt <= G3D_TEXFMT_PAL256 && !cut_out(p);
}

/* A person's reflection, on the bottom of the water: the game marks it by turning its board upside down
 * (FLDEFF_REFLECT_UpdateActor).  It stops no light. */
static int reflected(const G3dSnapshot *s, const G3dPoly *p)
{
    return s->verts[s->idx[p->first]].t > s->verts[s->idx[p->first + 1u]].t;
}

static int add_cast(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const V3 *at)
{
    static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
    const G3dPoly *p = &s->polys[i];
    const unsigned n = (p->count - 2u) * 3u, alpha = p->attr == 0u ? 31u : G3D_ATTR_ALPHA(p->attr);
    const int whole = solid(p, alpha);
    const s32 slot = whole ? -1 : s->poly_tex[i];
    const int wrap = whole ? 0 : (int)((p->teximage >> 16) & 15u);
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
    if (r == NULL || r->slot != slot || r->wrap != wrap || r->alpha != alpha) {
        r = &f->run[f->n_run++];
        r->slot = slot;
        r->wrap = wrap;
        r->alpha = alpha;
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

/* A corner's place in the light's view, and how much and as what it is shaded. */
static void put_recv(SunFrame *f, const float uv[3], float mark, V3 world)
{
    float *o = f->recv + (size_t)f->n_recv++ * SUN_RECV_FLOATS;

    o[0] = uv[0] * 0.5f + 0.5f;
    o[1] = uv[1] * 0.5f + 0.5f;
    o[2] = uv[2] * 0.5f + 0.5f;
    o[3] = mark;
    o[4] = world.x;
    o[5] = world.z;
}

static void take_light(SunFrame *f, const G3dSun *sun)
{
    memcpy(f->shade, sun->tint, sizeof sun->tint);
    f->shade[3] = sun->strength;
    memcpy(f->lit, sun->lit, sizeof sun->lit);
    f->lit[3] = 0.0f;
    f->painted = sun->painted;
    memcpy(f->edge, sun->edge, sizeof f->edge);
    f->faint[0] = sun->faint[0];
    f->faint[1] = sun->faint[1];
}

/* The shader's measures of a view; mx and mz: a unit along the map's x and z. */
static void take_view(const LightView *l, V3 mx, V3 mz, float size[4], float map[2][3])
{
    size[0] = 1.0f / (2.0f * l->hu);
    size[1] = 1.0f / (2.0f * l->hv);
    size[2] = 1.0f / (2.0f * l->hd);
    size[3] = l->light.y;
    map[0][0] = dot(l->right, mx) * size[0];
    map[0][1] = dot(l->up, mx) * size[1];
    map[0][2] = -dot(l->light, mx) * size[2];
    map[1][0] = dot(l->right, mz) * size[0];
    map[1][1] = dot(l->up, mz) * size[1];
    map[1][2] = -dot(l->light, mz) * size[2];
}

/*
 * How much higher than it is drawn a place of the ground is looked up in the light's view.  Some maps lay their ground in
 * sheets, one a little over the other, all of them for people who stand at one height (Castelia City: the street 5 units
 * under it, the plaza 2, the ring round the fountain at it).  Each by its own height, a shadow would break at a sheet's
 * edge; so all of them take it at the height people stand at (raised()).  `known`: 0 where the map gives none.
 */
static float under_stand(const G3dSun *sun, V3 at, int *known)
{
    const s32 x = (s32)floorf(at.x / 16.0f) - sun->stand_x, z = (s32)floorf(at.z / 16.0f) - sun->stand_z;
    float d;

    *known = x >= 0 && z >= 0 && x < G3D_STAND && z < G3D_STAND && sun->stand[z][x] != G3D_NO_STAND;
    if (!*known) {
        return 0.0f;
    }
    d = (float)sun->stand[z][x] / 16.0f - at.y;
    return d > 0.0f && d <= STAND_MAX ? d : 0.0f;
}

/* The place `up` over `at` that the camera sees at the same spot of the screen: a sheet that lies lower is also drawn
 * lower down, and straight over it the shadow would still break at the edge. */
static V3 raised(V3 eye, V3 at, float up)
{
    return up > 0.0f && eye.y > at.y + 2.0f * up ? add(at, mul(sub(eye, at), up / (eye.y - at.y))) : at;
}

/* The same for each corner of a level polygon, looked for a little inside it (a corner lies on the edge of a tile).  One
 * whose tile is not known goes by one that is. */
static void corners_under(const G3dSun *sun, const V3 *at, unsigned n, float *lift)
{
    V3 mid = v3(0.0f, 0.0f, 0.0f);
    float some = 0.0f;
    int known[4];
    unsigned k;

    for (k = 0; k < n; k++) {
        mid = add(mid, mul(at[k], 1.0f / (float)n));
    }
    for (k = 0; k < n; k++) {
        const V3 in = sub(mid, at[k]);
        const float l = len(in);

        lift[k] = under_stand(sun, l > 1.0f ? add(at[k], mul(in, 1.0f / l)) : mid, &known[k]);
        some = known[k] ? lift[k] : some;
    }
    for (k = 0; k < n; k++) {
        lift[k] = known[k] ? lift[k] : some;
    }
}

static V3 of(const float v[3]) { return v3(v[0], v[1], v[2]); }

/* The frame's polygons of the map a person can stand on. */
static void find_floors(SunFrame *f, const G3dSnapshot *s)
{
    unsigned i, k;

    f->n_floor = 0;
    if (room((void **)&f->floor, &f->cap_floor, s->n_polys, sizeof(SunFloor)) != 0) {
        return;
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        SunFloor *o = &f->floor[f->n_floor];
        V3 at[4], nrm;

        if ((p->tag & G3D_TAG_KIND) != G3D_TAG_MAP || (p->tag & G3D_TAG_PAINTED) != 0u || (p->count != 3u && p->count != 4u)
            || !gpu_poly_drawn(p)) {
            continue;
        }
        for (k = 0; k < p->count; k++) {
            const G3dVertex *q = &s->verts[s->idx[p->first + k]];

            at[k] = world_of(&s->sun, (float)q->x / 4096.0f, (float)q->y / 4096.0f, (float)q->w / 4096.0f);
            memcpy(o->at[k], &at[k], sizeof o->at[k]);
            o->lo[0] = k == 0u ? at[k].x : fminf(o->lo[0], at[k].x);
            o->hi[0] = k == 0u ? at[k].x : fmaxf(o->hi[0], at[k].x);
            o->lo[1] = k == 0u ? at[k].z : fminf(o->lo[1], at[k].z);
            o->hi[1] = k == 0u ? at[k].z : fmaxf(o->hi[1], at[k].z);
        }
        nrm = unit(cross(sub(at[1], at[0]), sub(at[2], at[0])));
        if (fabsf(nrm.y) < SLOPED) {
            continue;
        }
        memcpy(o->nrm, &nrm, sizeof o->nrm);
        o->count = p->count;
        f->n_floor++;
    }
}

/* The person's foot on the ground as it is drawn.  Some maps draw their ground lower than the height people stand at
 * (White Forest 8 units, streets of Castelia City 4 to 8), and the eye does not see it, but a shadow cast from the feet
 * would lie beside them there.  So the foot is taken along the line of sight to the first ground or water under it: the
 * same place in the picture.  `drop` is how much lower it is; the height of a jump is no part of it. */
static V3 on_ground(SunFrame *f, const G3dSnapshot *s, V3 eye, V3 foot, float *drop)
{
    const V3 ray = sub(foot, eye);
    /* (where along x and z a ground in reach can be met) */
    const float down = ray.y != 0.0f ? -1.0f / ray.y : 0.0f, near_ = (-BURIED - OVER) * down, far_ = SUNK * down;
    const float x0 = foot.x + fminf(ray.x * near_, ray.x * far_), x1 = foot.x + fmaxf(ray.x * near_, ray.x * far_);
    const float z0 = foot.z + fminf(ray.z * near_, ray.z * far_), z1 = foot.z + fmaxf(ray.z * near_, ray.z * far_);
    float best = SUNK, up = 0.0f;
    unsigned i, k;

    for (i = 0; i < s->sun.n_up; i++) {
        if (fabsf(s->sun.up[i][0] - foot.x) < 2.0f && fabsf(s->sun.up[i][1] - foot.z) < 4.0f) {
            up = s->sun.up[i][2];
        }
    }
    if (!f->floors) {
        f->floors = 1;
        find_floors(f, s);
    }
    for (i = 0; i < f->n_floor; i++) {
        const SunFloor *p = &f->floor[i];
        const V3 nrm = of(p->nrm);
        float t, d;

        if (p->lo[0] > x1 + 0.5f || p->hi[0] < x0 - 0.5f || p->lo[1] > z1 + 0.5f || p->hi[1] < z0 - 0.5f || dot(nrm, ray) == 0.0f) {
            continue;
        }
        t = dot(nrm, sub(of(p->at[0]), foot)) / dot(nrm, ray);
        d = -ray.y * t;
        if (d < -BURIED - OVER || d >= best) {
            continue;
        }
        {
            const V3 hit = add(foot, mul(ray, t));
            unsigned over = 0, under = 0;

            for (k = 0; k < p->count; k++) {
                const V3 a = of(p->at[k]), b = of(p->at[(k + 1u) % p->count]);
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
    if (r == NULL || r->slot != -1 || r->wrap != 0 || r->alpha != 31u) {
        r = &f->run[f->n_run++];
        r->slot = -1;
        r->wrap = 0;
        r->alpha = 31u;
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

/* The room for the corners of the frame's polygons (as fans); 0 when there is. */
static int recv_room(SunFrame *f, const G3dSnapshot *s)
{
    unsigned i, n = 0;

    for (i = 0; i < s->n_polys; i++) {
        n += s->polys[i].count == 3u || s->polys[i].count == 4u ? (s->polys[i].count - 2u) * 3u : 0u;
    }
    return room((void **)&f->recv, &f->cap_recv, n, SUN_RECV_FLOATS * sizeof(float));
}

/* The way a board turned to the light runs along the ground, `flat` being the way to the light; `right`: the right hand
 * of who looks at it.  With the light behind it the board shows the light its back: left stays left. */
static V3 board_side(V3 flat, V3 right)
{
    const V3 side = v3(flat.z, 0.0f, -flat.x);

    return dot(side, right) < 0.0f ? mul(side, -1.0f) : side;
}

int sun_frame(SunFrame *f, const G3dSnapshot *s)
{
    static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
    const G3dSun *sun = &s->sun;
    static unsigned frames;
    const int trace = getenv("EIDOS_SUN_TRACE") != NULL && ++frames % 20u == 1u;
    LightView l;
    V3 eye, flat;
    unsigned i, k, n;

    if (f->have && f->serial == s->serial) {
        return 0;
    }
    f->have = 1;
    f->serial = s->serial;
    f->on = 0;
    f->n_recv = f->n_cast = f->n_run = 0;
    f->floors = 0;
    if (!sun->valid || (sun->strength <= 0.0f && sun->painted >= 1.0f) || s->backdrop.valid) {
        return 0;
    }
    light_view(&l, sun);
    eye = v3(sun->eye[0], sun->eye[1], sun->eye[2]);
    flat = unit(v3(l.light.x, 0.0f, l.light.z));        /* toward the light along the ground */
    if (recv_room(f, s) != 0) {
        return 0;
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        const u32 kind = p->tag & G3D_TAG_KIND;
        V3 at[4], look[4], world[4];
        float take = 0.0f, uv[4][3], lift[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        int level = 0;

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

            if (dot(nrm, sub(eye, at[0])) < 0.0f) {
                nrm = mul(nrm, -1.0f);  /* (the side the camera sees) */
            }
            face = (dot(nrm, l.light) - FACING_FROM) / (FACING_TO - FACING_FROM);
            take = face < 0.0f ? 0.0f : face > 1.0f ? 1.0f : face;
            level = nrm.y > 0.9f;
            if (level) {                /* the ground: shaded whole, looked up where it is */
                take = (p->tag & G3D_TAG_LEAVES) != 0u ? 0.0f : 1.0f;
            } else if (cut_out(p)) {
                take = 0.0f;            /* leaves stand through each other: a shade on them would show the planes */
            }
            if (level) {
                corners_under(sun, at, p->count, lift);
            }
            for (k = 0; k < p->count; k++) {
                look[k] = level ? add(raised(eye, at[k], lift[k]), mul(l.light, TOWARD))
                                : add(at[k], add(mul(nrm, LIFT), mul(l.light, TOWARD)));
            }
            if (casts(p)) {
                if ((p->tag & G3D_TAG_TUFT) != 0u && level && eye.y > at[0].y + 1.0f) {
                    V3 foot[4];

                    for (k = 0; k < p->count; k++) {
                        const V3 ray = sub(at[k], eye);

                        int known;

                        at[k] = add(at[k], mul(ray, TUFT_HIGH / -ray.y));
                        at[k] = raised(eye, at[k], under_stand(sun, at[k], &known));
                        foot[k] = add(at[k], mul(l.light, TUFT_CAST));
                        at[k].y += TUFT_TALL;
                    }
                    if (add_cast(f, s, i, &l, foot) != 0) {
                        return 0;
                    }
                } else if (level) {
                    for (k = 0; k < p->count; k++) {
                        at[k].y -= FLAT_DROP;
                    }
                }
                if (add_cast(f, s, i, &l, at) != 0) {
                    return 0;
                }
            }
        } else if ((kind == G3D_TAG_BOARD || kind == G3D_TAG_GROUND) && p->count == 4u) {
            /* BILLBOARD_Draw's order: top left, bottom left, bottom right, top right */
            float drop;
            int known;
            const V3 drawn = on_ground(f, s, eye, mul(add(at[1], at[2]), 0.5f), &drop);
            const V3 foot = raised(eye, drawn, under_stand(sun, drawn, &known));
            const float w = len(sub(at[2], at[1])), h = len(sub(at[0], at[1]));
            const float ahead = w * 0.5f + 2.0f;
            const V3 top = v3(0.0f, h, 0.0f), side = board_side(flat, sub(at[2], at[1]));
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
                at[k] = add(foot, mul(side, k < 2u ? -0.5f * w : 0.5f * w));
                at[k] = k == 0u || k == 3u ? add(at[k], top) : at[k];
                /* (nearer the light by what a shaded place is looked up off its surface: the same shadow, from the
                 * very feet on) */
                at[k] = add(at[k], mul(l.light, TOWARD));
            }
            if (person && !body && add_cast(f, s, i, &l, at) != 0) {
                return 0;
            }
        }
        for (k = 0; k < p->count; k++) {
            in_view(&l, look[k], uv[k]);
        }
        for (k = 0; k < n; k++) {
            const float mark = take + (level ? 2.0f : 0.0f) + ((p->tag & G3D_TAG_ROOTED) != 0u ? 4.0f : 0.0f);

            put_recv(f, uv[fan[k]], mark, world[fan[k]]);
        }
    }
    take_light(f, sun);
    take_view(&l, v3(1.0f, 0.0f, 0.0f), v3(0.0f, 0.0f, 1.0f), f->unit, f->map);
    f->on = 1;
    if (trace) {
        fprintf(stderr, "sun: %u vertices, %u that cast in %u draws; the light sees %.0f by %.0f units\n",
                f->n_recv, f->n_cast, f->n_run, (double)(2.0f * l.hu), (double)(2.0f * l.hv));
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* A battle on the real map                                            */
/* ------------------------------------------------------------------ */

/* The boxes round the battle, in its own units: the ends along x and z (the Pokemon stand at z 7 and about -9 and the
 * cameras between z 5 and 33, looking toward -z), then the heights under and over its ground, in the map's units.  The
 * last box is the whole scene, as far as the cameras see. */
static const float k_box[2][4] = { { -40.0f, -55.0f, 40.0f, 25.0f }, { -130.0f, -190.0f, 130.0f, 70.0f } };
/* The right hand of the battle's camera at rest along x and z (eye 6.7 6.7 17.3, target 0 2.6 0): one for a whole
 * battle, so that a move of the camera turns no shadow round. */
static const float k_right[2] = { 0.932f, -0.361f };
/* A picture shows one foot before the other, and the shadow must lie under them all: it starts behind the lowest, by this
 * many units of the map when it falls to the side, FEET_TURN more when it falls toward the camera and as many less when it
 * falls away. */
#define FEET_BACK 4.0f
#define FEET_TURN 2.0f
/* A Pokemon's or trainer's shadow is made as the game makes it in a battle: its own picture laid flat behind it, turned a
 * little and as long as it is high.  Cast along the light, a flat picture seen by the low camera is a strip or a round
 * patch at most hours.  The light turns it by up to LAID_TURN to either side, lays it before or behind the feet, and
 * makes it longer once its own shadows are longer than what casts them. */
#define LAID_TURN 0.49f                 /* 28 degrees */
/* The sheet that casts it lies this high over the feet, along the light, and only ground less than twice that far under the
 * sheet has the shadow (k_fsb's sun_laid): not the bottom of the water they stand on, nor what lies under a ledge. */
#define LAID_HIGH 12.0f
/* A sprite is one flat picture, so the edge of a shadow on it would be a straight line right across it.  All of it has the
 * light of the ground at its slot, but for what is lower than this: the tall grass, pebbles and fences it stands in or beside.
 * It is looked up on the light's way to that ground, this high up: what is higher shades both alike, what is lower the ground
 * alone.  The slot's, as the camera at rest sees it, so neither a lunge past the edge of a house's shadow nor the camera's
 * moves switch it on and off. */
#define SHADE_HIGH 16.0f
/* ... and it stands on half a tile each way of the ground (k_fs3's sun_stood).  The feet are seen 8 units behind the slot and are
 * the front of that ground, so its middle lies this far behind the slot.  At the edge of a shadow the sprite is as much in it
 * as the ground it stands on. */
#define STOOD_BACK 16.0f
#define BOX_BELOW 64.0f
#define BOX_ABOVE 128.0f
#define SEEN 512.0f

static void battle_box(LightView *l, const G3dSun *sun, V3 lo, V3 hi)
{
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, d0 = 1e30f, d1 = -1e30f;
    int i;

    light_axes(l, sun);
    for (i = 0; i < 8; i++) {
        const V3 p = v3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        const float u = dot(p, l->right), v = dot(p, l->up), d = dot(p, l->light);

        u0 = fminf(u0, u); u1 = fmaxf(u1, u);
        v0 = fminf(v0, v); v1 = fmaxf(v1, v);
        d0 = fminf(d0, d); d1 = fmaxf(d1, d);
    }
    light_ends(l, u0, u1, v0, v1);
    l->cd = 0.5f * (d0 + d1);
    l->hd = 0.5f * (d1 - d0) + 0.5f * DEPTH_HALF;
}

static void box_rows(const LightView *l, float k, float row[3][4])
{
    const V3 axis[3] = { l->right, l->up, mul(l->light, -1.0f) };
    const float half[3] = { l->hu, l->hv, l->hd }, mid[3] = { l->cu, l->cv, -l->cd };
    int i;

    for (i = 0; i < 3; i++) {           /* (p / k . axis - mid) / half, from -1..1 to 0..1 */
        row[i][0] = axis[i].x * 0.5f / (k * half[i]);
        row[i][1] = axis[i].y * 0.5f / (k * half[i]);
        row[i][2] = axis[i].z * 0.5f / (k * half[i]);
        row[i][3] = 0.5f - 0.5f * mid[i] / half[i];
    }
}

/* One Pokemon or trainer of the frame: where its corners are over its place, in the map's units, by its picture on the
 * screen.  Its polygons lie flat before the camera at the depth of its place, so a step on the screen is a step beside
 * and over that place, and its shadow is laid out from there (Laid).  One that jumps, sinks, shrinks or fades is all in
 * the polygons and the place themselves. */
typedef struct {
    int on;
    V3 place;
    float drop;                         /* how much lower the ground under it is drawn */
    float cx, cy, ux, uy;               /* its place on the screen, and a unit there */
    V3 shade;                           /* where it takes the map's shade (its own shadow is not in there) */
} Stand;

static void corner(const Stand *t, const G3dVertex *q, float *x, float *y)
{
    const float w = (float)q->w;

    *x = ((float)q->x / w - t->cx) / t->ux;
    *y = ((float)q->y / w - t->cy) / t->uy;
}

/* The highest level ground or water of the scene under a place (battle space), as it is drawn, from a little over it down
 * to SUNK units; how far under it that is, in units, 0: none there, or as good as at the feet. */
static float under(const BmapScene *sc, const float (*bound)[4], float x, float y, float z)
{
    const float k = sc->place_k, top = y + 2.0f * k;
    float best = y - SUNK * k;
    int found = 0;
    unsigned i, j, e;

    for (i = 0; bound != NULL && i < sc->nd; i++) {
        const BmapDraw *d = &sc->d[i];
        const float *b = bound[i], dx = x - b[0], dz = z - b[2];

        if (d->painted == 1u || d->grass || d->leafy || d->billboard != 0 || d->alpha == 0u || b[3] > 1e29f
            || dx * dx + dz * dz > b[3] * b[3] || b[1] - b[3] > top || b[1] + b[3] < best || d->first + d->count > sc->nv) {
            continue;
        }
        for (j = 0; j + 2u < d->count; j += 3u) {
            const BmapVertex *v = &sc->v[d->first + j];
            float side[3], area, h;

            for (e = 0; e < 3u; e++) {
                const BmapVertex *p = &v[e], *q = &v[(e + 1u) % 3u];

                side[e] = (q->x - p->x) * (z - p->z) - (q->z - p->z) * (x - p->x);
            }
            if (!((side[0] >= 0.0f && side[1] >= 0.0f && side[2] >= 0.0f) || (side[0] <= 0.0f && side[1] <= 0.0f && side[2] <= 0.0f))) {
                continue;
            }
            area = side[0] + side[1] + side[2];
            if (area == 0.0f) {
                continue;
            }
            h = (side[1] * v[0].y + side[2] * v[1].y + side[0] * v[2].y) / area;
            if (h > best && h <= top) {
                const V3 n = unit(cross(v3(v[1].x - v[0].x, v[1].y - v[0].y, v[1].z - v[0].z),
                                        v3(v[2].x - v[0].x, v[2].y - v[0].y, v[2].z - v[0].z)));

                if (fabsf(n.y) >= SLOPED) {
                    best = h;
                    found = 1;
                }
            }
        }
    }
    return found && y - best > 0.25f * k ? (y - best) / k : 0.0f;
}

/* How a frame's shadows lie: a unit across the picture and a unit up it, on the ground. */
typedef struct {
    V3 across, up;
} Laid;

static Laid lay(const V3 dir, const V3 flat)
{
    const V3 right = v3(k_right[0], 0.0f, k_right[1]), back = v3(k_right[1], 0.0f, -k_right[0]);
    const float turn = -LAID_TURN * dot(flat, right), c = cosf(turn), s = sinf(turn), way = dot(flat, back) > 0.0f ? -1.0f : 1.0f;
    const float length = fmaxf(hypotf(dir.x, dir.z) / fmaxf(dir.y, 0.01f), 1.0f);
    Laid o;

    o.across = add(mul(right, c), mul(back, -way * s));
    o.up = mul(add(mul(right, s), mul(back, way * c)), length);
    return o;
}

/* How much lower the ground under a place is drawn, looked for again only when the place or the scene is another. */
static float lower(SunGround *g, const G3dBackdrop *b, const float (*bound)[4], float x, float y, float z)
{
    const float at[3] = { x, y, z };

    if (g->scene_gen != b->scene_gen || memcmp(g->at, at, sizeof g->at) != 0) {
        g->scene_gen = b->scene_gen;
        memcpy(g->at, at, sizeof g->at);
        g->drop = under((const BmapScene *)b->scene, bound, x, y, z);
    }
    return g->drop;
}

/* Where a place is seen to stand: on the ground as it is drawn, `drop` units lower, along the line of sight (as on_ground). */
static V3 seen_at(V3 place, float drop, V3 eye)
{
    const V3 ray = sub(place, eye);

    return drop > 0.0f && ray.y < 0.0f ? add(place, mul(ray, drop / -ray.y)) : place;
}

static void stand_up(SunFrame *f, Stand stand[G3D_BACKDROP_SPRITES], const G3dSnapshot *s, const float (*bound)[4], float k, V3 flat,
                     V3 light)
{
    const G3dBackdrop *b = &s->backdrop;
    float r[4][4], kx, ky;
    const V3 eye = mul(v3(b->eye[0], b->eye[1], b->eye[2]), 1.0f / k);
    const V3 rest_eye = mul(v3(b->rest_eye[0], b->rest_eye[1], b->rest_eye[2]), 1.0f / k);
    V3 away, home;
    unsigned i, j;

    bd_matrix(b, r);
    kx = sqrtf(r[0][0] * r[0][0] + r[0][1] * r[0][1] + r[0][2] * r[0][2]);
    ky = sqrtf(r[1][0] * r[1][0] + r[1][1] * r[1][1] + r[1][2] * r[1][2]);
    away = unit(v3(b->target[0] - b->eye[0], 0.0f, b->target[2] - b->eye[2]));
    for (i = 0; i < G3D_BACKDROP_SPRITES; i++) {
        Stand *t = &stand[i];
        float c[4];

        memset(t, 0, sizeof *t);
        if (i >= b->n_poke || b->poke[i][3] < 0.0f || b->key[i][0] == 0xFFFFFFFFu) {
            continue;                   /* (the player's trainer before the camera stands nowhere on the map) */
        }
        for (j = 0; j < 4u; j++) {
            c[j] = r[j][0] * b->poke[i][0] + r[j][1] * b->poke[i][1] + r[j][2] * b->poke[i][2] + r[j][3];
        }
        if (c[3] < b->znear) {
            continue;
        }
        t->on = 1;
        t->place = add(mul(v3(b->poke[i][0], b->poke[i][1], b->poke[i][2]), 1.0f / k), mul(away, FEET_BACK + FEET_TURN * dot(away, flat)));
        home = mul(v3(b->home[i][0], b->home[i][1], b->home[i][2]), 1.0f / k);
        home = seen_at(home, lower(&f->home[i], b, bound, b->home[i][0], b->home[i][1], b->home[i][2]), rest_eye);
        home = add(home, mul(unit(v3(home.x - rest_eye.x, 0.0f, home.z - rest_eye.z)), STOOD_BACK));
        t->shade = add(home, mul(light, SHADE_HIGH / fmaxf(light.y, 0.01f)));
        t->cx = c[0] / c[3];
        t->cy = c[1] / c[3];
        t->ux = kx / c[3] * k;
        t->uy = ky / c[3] * k;
        /* (a jump stays one) */
        t->drop = lower(&f->ground[i], b, bound, b->poke[i][0], b->rest[i], b->poke[i][2]);
        t->place = seen_at(t->place, t->drop, eye);
    }
}

/* A battle's ball as the light sees it: its picture turned to face the light, at the place of its polygon.  A particle of
 * the game's has its own depth.  The one that falls and lies is moved over the screen alone, so its depth is found: at
 * first that of the particle it takes over from, and once it lies the ground's at its lowest point.  While both are there
 * the particle alone casts. */
static int ball_faces(SunFrame *f, const G3dSnapshot *s, const Stand *stand, unsigned i, const LightView *l, float k, V3 side, V3 at[4])
{
    const G3dBackdrop *b = &s->backdrop;
    const G3dPoly *p = &s->polys[i];
    float r[4][4], kx, ky, x = 0.0f, y = 0.0f, w = 0.0f;
    V3 eye, along, over, ahead, mid, up;
    unsigned j;

    bd_matrix(b, r);
    kx = sqrtf(r[0][0] * r[0][0] + r[0][1] * r[0][1] + r[0][2] * r[0][2]);
    ky = sqrtf(r[1][0] * r[1][0] + r[1][1] * r[1][1] + r[1][2] * r[1][2]);
    eye = v3(b->eye[0], b->eye[1], b->eye[2]);
    along = mul(v3(r[0][0], r[0][1], r[0][2]), 1.0f / (kx * kx));
    over = mul(v3(r[1][0], r[1][1], r[1][2]), 1.0f / (ky * ky));
    ahead = v3(r[3][0], r[3][1], r[3][2]);
    for (j = 0; j < 4u; j++) {
        const G3dVertex *q = &s->verts[s->idx[p->first + j]];

        if (q->w <= 0) {
            return 0;
        }
        x += 0.25f * (float)q->x / (float)q->w;
        y += 0.25f * (float)q->y / (float)q->w;
        w += 0.25f * (float)q->w / 4096.0f;
    }
    if (p->tag >> G3D_TAG_NTH == 0u) {
        f->ball = w;
    } else if (s->sun.ball.on && s->sun.ball.poke < G3D_BACKDROP_SPRITES) {
        const unsigned n = s->sun.ball.poke;
        const V3 ray = add(ahead, add(mul(along, s->sun.ball.lies[0]), mul(over, s->sun.ball.lies[1])));
        const float ground = b->rest[n] - stand[n].drop * k;

        w = f->ball > 0.0f ? f->ball : w;
        if (ray.y < 0.0f && ground < eye.y) {
            w += ((ground - eye.y) / ray.y - w) * s->sun.ball.fallen;
        }
    }
    mid = mul(add(eye, mul(add(ahead, add(mul(along, x), mul(over, y))), w)), 1.0f / k);
    up = unit(cross(side, l->light));
    up = up.y < 0.0f ? mul(up, -1.0f) : up;
    for (j = 0; j < 4u; j++) {
        const G3dVertex *q = &s->verts[s->idx[p->first + j]];
        const float dx = ((float)q->x / (float)q->w - x) * w / (kx * k), dy = ((float)q->y / (float)q->w - y) * w / (ky * k);

        at[j] = add(add(mid, mul(l->light, TOWARD)), add(mul(side, dx), mul(up, dy)));
    }
    return 1;
}

/* How the picture of polygon i, whose corners the light sees at `at`, lies in its view (SunFrame.thrown). */
static void ball_cast(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const V3 at[4])
{
    const G3dPoly *p = &s->polys[i];
    SunBall *o = &f->thrown;
    float v[4][3], st[4][2], du[2], dv[2], det;
    unsigned j, k;

    for (j = 0; j < 4u; j++) {
        const G3dVertex *q = &s->verts[s->idx[p->first + j]];

        in_view(l, at[j], v[j]);
        for (k = 0; k < 3u; k++) {
            v[j][k] = v[j][k] * 0.5f + 0.5f;
        }
        st[j][0] = (float)q->s / 16.0f;
        st[j][1] = (float)q->t / 16.0f;
        for (k = 0; k < 2u; k++) {
            o->ends[k] = j == 0u ? st[j][k] : fminf(o->ends[k], st[j][k]);
            o->ends[k + 2u] = j == 0u ? st[j][k] : fmaxf(o->ends[k + 2u], st[j][k]);
        }
    }
    for (k = 0; k < 2u; k++) {
        du[k] = v[k + 1u][0] - v[0][0];
        dv[k] = v[k + 1u][1] - v[0][1];
    }
    det = du[0] * dv[1] - du[1] * dv[0];
    if (s->poly_tex[i] < 0 || det == 0.0f) {
        return;
    }
    for (k = 0; k < 2u; k++) {
        const float a = st[1][k] - st[0][k], b = st[2][k] - st[0][k];

        o->st[k][0] = (a * dv[1] - b * dv[0]) / det;
        o->st[k][1] = (b * du[0] - a * du[1]) / det;
        o->st[k][2] = st[0][k] - o->st[k][0] * v[0][0] - o->st[k][1] * v[0][1];
    }
    o->slot = s->poly_tex[i];
    o->how[0] = v[0][2];
    o->how[1] = (p->attr == 0u ? 31.0f : (float)G3D_ATTR_ALPHA(p->attr)) / 31.0f;
    o->how[2] = f->edge[3] > 0.0f ? f->edge[0] : 0.0f;
    o->how[3] = hypotf(o->st[0][0] * f->unit[0], o->st[0][1] * f->unit[1]);
    o->on++;
}

/* The shadow of a sprite that stands under the surface: of what is over it alone, from the surface on (sunk.h).  The
 * polygon is cut at that line, and its shadow starts on the ground right there, not where its hidden feet would throw it. */
static int sunk_cast(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const Stand *t, const Laid *laid, V3 over, float low)
{
    const G3dPoly *p = &s->polys[i];
    G3dVertex v[8];
    G3dSnapshot one = *s;
    G3dPoly poly = *p;
    V3 at[8];
    u32 idx[8];
    s32 slot = s->poly_tex[i];
    const V3 from = add(add(t->place, over), v3(0.0f, low, 0.0f));
    unsigned j, n = 0;

    for (j = 0; j < p->count; j++) {
        const G3dVertex *a = &s->verts[s->idx[p->first + j]], *b = &s->verts[s->idx[p->first + (j + 1u) % p->count]];
        float ax, ay, bx, by;

        corner(t, a, &ax, &ay);
        corner(t, b, &bx, &by);
        if (ay >= low) {
            v[n] = *a;
            at[n++] = add(from, add(mul(laid->across, ax), mul(laid->up, ay - low)));
        }
        if ((ay >= low) != (by >= low)) {
            const float q = (low - ay) / (by - ay);

            v[n] = *a;
            v[n].s = (s32)((float)a->s + ((float)b->s - (float)a->s) * q);
            v[n].t = (s32)((float)a->t + ((float)b->t - (float)a->t) * q);
            at[n++] = add(from, mul(laid->across, ax + (bx - ax) * q));
        }
    }
    if (n < 3u) {
        return 0;
    }
    one.polys = &poly;
    one.verts = v;
    one.idx = idx;
    one.poly_tex = &slot;
    one.n_polys = 1;
    poly.first = 0;
    for (j = 0; j < n; j++) {
        idx[j] = j;
    }
    poly.count = n > 4u ? 4u : n;
    if (add_cast(f, &one, 0, l, at) != 0) {
        return -1;
    }
    if (n > 4u) {                       /* (five corners: the last piece) */
        idx[1] = 3u;
        idx[2] = 4u;
        at[1] = at[3];
        at[2] = at[4];
        poly.count = 3u;
        return add_cast(f, &one, 0, l, at);
    }
    return 0;
}

/* ... and of a picture whose depth is known: a part farther back goes under higher up, so each cell of its sheet (sunk.h)
 * is cut at its own line.  One before the body still starts at the body's: its shadow does not run toward the camera. */
static int sunk_cast_cells(SunFrame *f, const G3dSnapshot *s, unsigned i, const LightView *l, const Stand *t, const Laid *laid, V3 over, float low,
                           const SunkLine *under, float texel)
{
    static const unsigned char k_at[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };     /* (top left, bottom left, bottom right, top right) */
    const G3dPoly *p = &s->polys[i];
    const G3dVertex *a = &s->verts[s->idx[p->first]], *b = &s->verts[s->idx[p->first + 1u]], *d = &s->verts[s->idx[p->first + 3u]];
    const s32 side[2] = { d->s - a->s, b->t - a->t };
    const int cell = 8 * 16;
    G3dVertex v[4];
    G3dSnapshot one = *s;
    G3dPoly poly = *p;
    u32 idx[4] = { 0, 1, 2, 3 };
    s32 slot = s->poly_tex[i];
    int x, y, x0, x1, y0, y1, j;

    if (p->count != 4u || side[0] == 0 || side[1] == 0) {
        return sunk_cast(f, s, i, l, t, laid, over, low);
    }
    one.polys = &poly;
    one.verts = v;
    one.idx = idx;
    one.poly_tex = &slot;
    one.n_polys = 1;
    poly.first = 0;
    x0 = side[0] > 0 ? a->s : d->s;
    x1 = side[0] > 0 ? d->s : a->s;
    y0 = side[1] > 0 ? a->t : b->t;
    y1 = side[1] > 0 ? b->t : a->t;
    for (y = y0 / cell; y0 >= 0 && y * cell < y1; y++) {
        for (x = x0 / cell; x0 >= 0 && x * cell < x1; x++) {
            const int e[2][2] = { { x * cell > x0 ? x * cell : x0, (x + 1) * cell < x1 ? (x + 1) * cell : x1 },
                                  { y * cell > y0 ? y * cell : y0, (y + 1) * cell < y1 ? (y + 1) * cell : y1 } };
            const int level = x < 32 && y < 16 ? under->deep[y * 32 + x] : 0;

            if (level == 0) {
                continue;
            }
            for (j = 0; j < 4; j++) {
                const s32 vs = e[0][k_at[j][0]], vt = e[1][k_at[j][1]];
                const float q = (float)(vs - a->s) / (float)side[0], w = (float)(vt - a->t) / (float)side[1];

                v[j] = *a;
                v[j].s = vs;
                v[j].t = vt;
                v[j].x = (s32)((float)a->x + (float)(d->x - a->x) * q + (float)(b->x - a->x) * w);
                v[j].y = (s32)((float)a->y + (float)(d->y - a->y) * q + (float)(b->y - a->y) * w);
            }
            if (sunk_cast(f, &one, 0, l, t, laid, over, low + fmaxf(-under->slope * sunk_forward(level), 0.0f) * texel) != 0) {
                return -1;
            }
        }
    }
    return 0;
}

int sun_battle_frame(SunFrame *f, const G3dSnapshot *s, const float (*bound)[4], const float reach[6])
{
    static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
    const G3dSun *sun = &s->sun;
    const G3dBackdrop *b = &s->backdrop;
    const BmapScene *sc = (const BmapScene *)b->scene;
    Stand stand[G3D_BACKDROP_SPRITES];
    LightView l[SUN_BOXES];
    float k, ca, sa;
    V3 flat, side, over;
    Laid laid;
    unsigned i, j, n;
    int flies = 0;                      /* (the ball is a particle of the game's) */

    if (f->have && f->serial == s->serial) {
        return 0;
    }
    f->thrown.on = 0;
    f->have = 1;
    f->serial = s->serial;
    f->on = 0;
    f->n_recv = f->n_cast = f->n_run = 0;
    f->floors = 0;
    if (!sun->valid || (sun->strength <= 0.0f && sun->painted >= 1.0f) || !b->valid || sc == NULL || sc->place_k <= 0.0f || recv_room(f, s) != 0) {
        return 0;
    }
    k = sc->place_k;
    ca = cosf(sc->place_a);
    sa = sinf(sc->place_a);
    take_light(f, sun);
    memcpy(f->dir, sun->dir, sizeof f->dir);
    f->scale = k;
    for (i = 0; i < SUN_BOXES; i++) {
        const float whole[4] = { fmaxf(reach[0], -SEEN), fmaxf(reach[2], -SEEN), fminf(reach[3], SEEN), fminf(reach[5], SEEN) };
        const float *e = i < 2u ? k_box[i] : whole;

        battle_box(&l[i], sun, v3(e[0] / k, -BOX_BELOW, e[1] / k), v3(e[2] / k, BOX_ABOVE, e[3] / k));
        box_rows(&l[i], k, f->box[i].row);
        take_view(&l[i], v3(ca, 0.0f, sa), v3(-sa, 0.0f, ca), f->box[i].unit, f->box[i].map);
    }
    memcpy(f->unit, f->box[0].unit, sizeof f->unit);
    memcpy(f->map, f->box[0].map, sizeof f->map);
    /* battle to map (place/place.c, the other way round); the squares of the map start at whole units */
    f->to_map[0][0] = ca / k;
    f->to_map[0][1] = sa / k;
    f->to_map[0][2] = fmodf(sc->place_x, 1.0f) - sa * BMAP_SLOT_Z / k;
    f->to_map[1][0] = -sa / k;
    f->to_map[1][1] = ca / k;
    f->to_map[1][2] = fmodf(sc->place_z, 1.0f) - ca * BMAP_SLOT_Z / k;

    flat = unit(v3(sun->dir[0], 0.0f, sun->dir[2]));
    stand_up(f, stand, s, bound, k, flat, l[0].light);
    side = board_side(flat, v3(k_right[0], 0.0f, k_right[1]));
    laid = lay(l[0].light, flat);
    over = mul(l[0].light, LAID_HIGH / fmaxf(l[0].light.y, 0.01f));
    for (i = 0; i < s->n_polys; i++) {
        flies |= s->polys[i].tag == G3D_TAG_BALL && gpu_poly_drawn(&s->polys[i]);
    }
    if (!flies && !sun->ball.on) {
        f->ball = 0.0f;
    }
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        V3 at[4], look[4];
        float uv[4][3] = { { 0.0f } }, take = 0.0f;
        int of;

        if (p->count != 3u && p->count != 4u) {
            continue;
        }
        n = (p->count - 2u) * 3u;
        of = bd_sprite_of(b, p);
        memset(look, 0, sizeof look);
        if (of >= 0 && stand[of].on) {
            const Stand *t = &stand[of];

            take = 1.0f;
            for (j = 0; j < p->count; j++) {
                const G3dVertex *q = &s->verts[s->idx[p->first + j]];
                float x, y;

                if (q->w <= 0) {
                    take = 0.0f;
                    break;
                }
                corner(t, q, &x, &y);
                at[j] = add(add(t->place, over), add(mul(laid.across, x), mul(laid.up, y)));
                look[j] = t->shade;
                in_view(&l[0], look[j], uv[j]);
            }
            {
                const SunkLine *under = sunk_line_of(b->key[of][0], b->key[of][1]);

                if (under != NULL && take > 0.0f) {
                    Stand on = *t;
                    Laid from = laid;

                    if (!under->feet) {         /* (no foot before the other: all along the body where it goes in) */
                        const V3 away = unit(v3(b->target[0] - b->eye[0], 0.0f, b->target[2] - b->eye[2]));
                        const V3 look = v3(b->target[0] - b->eye[0], b->target[1] - b->eye[1], b->target[2] - b->eye[2]);
                        /* (as far behind the line as the heap of snow or sand hides, and a texel) */
                        const float behind = (fmaxf(-under->clear, 0.0f) + 1.0f) * under->unit / k / fmaxf(fabsf(unit(look).y), 0.12f);

                        on.place = add(on.place, mul(away, behind - FEET_BACK - FEET_TURN * dot(away, flat)));
                        from.across = v3(k_right[0], 0.0f, k_right[1]);
                    }
                    if (gpu_poly_drawn(p)) {
                        const float low = (under->at[1] - b->poke[of][1]) / k;

                        if ((under->deep != NULL ? sunk_cast_cells(f, s, i, &l[0], &on, &from, over, low, under, under->unit / k)
                                                 : sunk_cast(f, s, i, &l[0], &on, &from, over, low)) != 0) {
                            return 0;
                        }
                    }
                } else if (take > 0.0f && gpu_poly_drawn(p) && add_cast(f, s, i, &l[0], at) != 0) {
                    return 0;
                }
            }
        } else if ((p->tag & G3D_TAG_KIND) == G3D_TAG_BALL && p->count == 4u && gpu_poly_drawn(p)
                   && (p->tag >> G3D_TAG_NTH == 0u || !flies) && ball_faces(f, s, stand, i, &l[0], k, side, at)) {
            ball_cast(f, s, i, &l[0], at);
        }
        for (j = 0; j < n; j++) {
            put_recv(f, uv[fan[j]], take > 0.0f ? take + 8.0f : take, look[fan[j]]);
        }
    }
    f->on = 1;
    if (getenv("EIDOS_SUN_TRACE") != NULL) {
        static unsigned frames;

        for (i = 0; frames % 60u == 0u && i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
            fprintf(stderr, "sun: battle sprite %u %s at %.2f %.2f %.2f, its slot %.2f, the ground %.2f units lower\n", i,
                    stand[i].on ? "stands" : "is left out", (double)b->poke[i][0], (double)b->poke[i][1], (double)b->poke[i][2],
                    (double)b->rest[i], (double)stand[i].drop);
        }
        frames++;
    }
    return 1;
}

void sun_frame_free(SunFrame *f)
{
    free(f->recv);
    free(f->cast);
    free(f->run);
    free(f->floor);
    memset(f, 0, sizeof *f);
}

/*
 * engine/platform/plat_g3d.c -- what the two 3D presenters share (plat_g3d.h).
 */
#include "plat_g3d.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bmap_place.h"
#include "g3d.h"
#include "plat_thread.h"

const char *gpu_env(int which)
{
    static const char *const names[GPU_ENV_COUNT] = {
        "EIDOS_ANIM_HOLD", "BMAP_FRONT_TINT", "EIDOS_EDGE", "EIDOS_EDGE_WIDTH", "EIDOS_HIDE_SPRITES", "EIDOS_GL_ES"
    };
    static const char *val[GPU_ENV_COUNT];
    static unsigned char done[GPU_ENV_COUNT];

    if (!done[which]) {
        val[which] = getenv(names[which]);
        done[which] = 1;
    }
    return val[which];
}

void gpu_slow(const char *what, unsigned long long *t)
{
    static int on = -1;
    const unsigned long long now = bw_clock_ns();

    if (on < 0) {
        on = getenv("EIDOS_SLOW_LOG") != NULL;
    }
    if (on && now - *t > 2000000ull) {
        fprintf(stderr, "slow: %s %.1f ms\n", what, (double)(now - *t) / 1e6);
    }
    *t = now;
}

u8 gpu_c5to8(u32 v)
{
    v &= 31u;
    return (u8)((v << 3) | (v >> 2));
}

unsigned gpu_tex_key(const G3dSnapTex *t)
{
    unsigned h = 2166136261u;
    size_t i, n = (size_t)t->w * t->h * 4u;
    const u32 *w = (const u32 *)t->rgba;

    h = (h ^ t->w) * 16777619u;
    h = (h ^ t->h) * 16777619u;
    if (t->content != 0) {
        /* the snapshot knows what the texels came from: no need to read them */
        h = (h ^ (unsigned)t->content) * 16777619u;
        h = (h ^ (unsigned)(t->content >> 32)) * 16777619u;
        return h != 0 ? h : 1u;
    }
    for (i = 0; t->rgba != NULL && i < n / 4u; i++) {
        h = (h ^ w[i]) * 16777619u;
    }
    return h != 0 ? h : 1u;
}

unsigned gpu_tex_find(const unsigned *keys, unsigned n, const G3dSnapshot *s, unsigned i)
{
    const unsigned key = gpu_tex_key(&s->tex[i]);
    unsigned j;

    for (j = 0; j < n; j++) {
        /* (a slot that holds its own texture keeps it: the frame can have the same one twice) */
        if (keys[j] == key && j != i && !(j < s->n_tex && gpu_tex_key(&s->tex[j]) == key)) {
            return j;
        }
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* The map's see-through parts                                         */
/* ------------------------------------------------------------------ */

void bd_pieces_free(BdPieces *p)
{
    free(p->piece);
    free(p->order);
    free(p->dist);
    free(p->tmp);
    free(p->idx);
    free(p->at);
    free(p->bound);
    memset(p, 0, sizeof *p);
}

void bd_pieces_make(BdPieces *p, const BmapScene *sc)
{
    unsigned i, n = 0, cap = 0, verts = 0;

    bd_pieces_free(p);
    p->bound = sc->nd > 0 ? (BdBound *)malloc(sc->nd * sizeof *p->bound) : NULL;
    if (p->bound != NULL) {
        /* (BdBound is four floats: the scene's own when its placing made them, bmap.h) */
        if (sc->bound != NULL && sc->n_bound == sc->nd) {
            memcpy(p->bound, sc->bound, sc->nd * sizeof *p->bound);
        } else {
            bmap_draw_bounds(sc, (float (*)[4])p->bound);
        }
    }
    for (i = 0; i < sc->nd; i++) {
        const BmapDraw *d = &sc->d[i];
        unsigned a, e;

        if (!d->translucent || d->count == 0 || d->first + d->count > sc->nv) {
            continue;
        }
        for (a = d->first; a < d->first + d->count; a = e) {
            BdPiece *pc;
            unsigned j;

            /* one triangle (an object can be both near and far), or the
             * whole draw when only its soft edges blend */
            e = BD_SOFT_ONLY(d) ? d->first + d->count / 3u * 3u : a + 3;
            if (e > d->first + d->count || e == a) {
                break;              /* a draw whose count is not whole triangles */
            }
            if (n == cap) {
                unsigned ncap = cap ? cap * 2 : 64;
                BdPiece *np = (BdPiece *)realloc(p->piece, ncap * sizeof *np);

                if (np == NULL) {
                    break;
                }
                p->piece = np;
                cap = ncap;
            }
            pc = &p->piece[n++];
            pc->draw = i;
            pc->first = a;
            pc->count = e - a;
            pc->mid[0] = pc->mid[1] = pc->mid[2] = 0.0f;
            for (j = a; j < e; j++) {
                pc->mid[0] += sc->v[j].x / (float)(e - a);
                pc->mid[1] += sc->v[j].y / (float)(e - a);
                pc->mid[2] += sc->v[j].z / (float)(e - a);
            }
            verts += pc->count;
        }
    }
    cap = n > 0 ? n : 1;
    p->n_piece = n;
    p->order = (unsigned *)malloc(cap * sizeof *p->order);
    p->dist = (float *)malloc(cap * sizeof *p->dist);
    p->tmp = (unsigned *)malloc(cap * 3u * sizeof *p->tmp);
    p->idx = (unsigned *)malloc((verts > 0 ? verts : 1) * sizeof *p->idx);
    p->at = (unsigned *)malloc(cap * sizeof *p->at);
    if (p->order == NULL || p->dist == NULL || p->tmp == NULL || p->idx == NULL || p->at == NULL) {
        p->n_piece = 0;
    }
}

/*
 * The pieces' order, far to near: `order` filled with 0..n-1 by `dist`, largest first (equal ones in the scene's
 * order).  A radix sort in three passes of 11 bits over the floats' own bits, which for distances (never negative)
 * are in the floats' order.  The camera's every move sorts them all again, and the C library's qsort, a compare
 * call at a time, took most of a slow machine's frame.  `tmp` holds 3n.
 */
static void far_first(unsigned *order, const float *dist, unsigned n, unsigned *tmp)
{
    static u32 count[3][2048];
    unsigned *key = tmp, *from = tmp + n, *to = tmp + 2u * (size_t)n;
    unsigned i, p;

    memset(count, 0, sizeof count);
    for (i = 0; i < n; i++) {
        u32 k;

        memcpy(&k, &dist[i], sizeof k);
        k = ~k;                         /* (largest first) */
        key[i] = k;
        count[0][k & 2047u]++;
        count[1][(k >> 11) & 2047u]++;
        count[2][k >> 22]++;
        from[i] = i;
    }
    for (p = 0; p < 3u; p++) {
        const unsigned shift = p * 11u;
        u32 at = 0;
        unsigned *t;

        for (i = 0; i < 2048u; i++) {
            const u32 c = count[p][i];

            count[p][i] = at;
            at += c;
        }
        for (i = 0; i < n; i++) {
            const unsigned e = from[i];

            to[count[p][(key[e] >> shift) & 2047u]++] = e;
        }
        t = from;
        from = to;
        to = t;
    }
    memcpy(order, from, n * sizeof *order);
}

int bd_pieces_sort(BdPieces *p, const float eye[3])
{
    unsigned i, k;

    if (p->n_piece == 0 || (p->ok && p->eye[0] == eye[0] && p->eye[1] == eye[1] && p->eye[2] == eye[2])) {
        return 0;
    }
    for (i = 0; i < p->n_piece; i++) {
        const float *m = p->piece[i].mid;
        const float dx = m[0] - eye[0], dy = m[1] - eye[1], dz = m[2] - eye[2];

        p->dist[i] = dx * dx + dy * dy + dz * dz;
    }
    far_first(p->order, p->dist, p->n_piece, p->tmp);
    p->n_idx = 0;
    for (i = 0; i < p->n_piece; i++) {
        const BdPiece *pc = &p->piece[p->order[i]];

        p->at[i] = p->n_idx;
        for (k = 0; k < pc->count; k++) {
            p->idx[p->n_idx++] = pc->first + k;
        }
    }
    memcpy(p->eye, eye, sizeof p->eye);
    p->ok = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The map                                                             */
/* ------------------------------------------------------------------ */

static void vcross(const float *a, const float *b, float *o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static float vdot(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void bd_vnorm(float *v)
{
    float l = sqrtf(vdot(v, v));

    if (l > 1e-6f) {
        v[0] /= l; v[1] /= l; v[2] /= l;
    }
}

void bd_matrix(const G3dBackdrop *b, float r[4][4])
{
    float f[3], rt[3], u[3], t, m0, m5, a, c, ex, ey, ef, kx, ky;
    fx32 kxf, kyf;
    int i;

    g3d_mtx_view_scale(&kxf, &kyf);
    kx = (float)kxf / 4096.0f;
    ky = (float)kyf / 4096.0f;
    for (i = 0; i < 3; i++) {
        f[i] = b->target[i] - b->eye[i];
    }
    bd_vnorm(f);
    vcross(f, b->up, rt);
    bd_vnorm(rt);
    vcross(rt, f, u);
    t = b->fovy_sin / b->fovy_cos;
    m5 = 1.0f / t;
    m0 = m5 / b->aspect;
    a = -(b->zfar + b->znear) / (b->zfar - b->znear);
    c = -2.0f * b->zfar * b->znear / (b->zfar - b->znear);
    ex = vdot(rt, b->eye);
    ey = vdot(u, b->eye);
    ef = vdot(f, b->eye);
    for (i = 0; i < 3; i++) {
        r[0][i] = m0 * kx * rt[i];
        r[1][i] = m5 * ky * u[i];
        r[2][i] = -a * f[i];
        r[3][i] = f[i];
    }
    r[0][3] = -m0 * kx * ex;
    r[1][3] = -m5 * ky * ey;
    r[2][3] = a * ef + c;
    r[3][3] = -ef;
}

static unsigned long long g_anim_frames;        /* (bd_anim_frames; 0: by the clock) */

void bd_anim_frames(unsigned long long frames)
{
    g_anim_frames = frames;
}

void bd_view(BdView *v, const G3dBackdrop *b, const BdPieces *p, int pass, unsigned long long ms)
{
    unsigned i;

    memset(v, 0, sizeof *v);
    v->b = b;
    v->sc = (const BmapScene *)b->scene;
    v->p = p;
    if (g_anim_frames != 0u) {
        ms = (g_anim_frames * 1000u + 59u) / 60u;       /* (rounded up, so that a step of the animations is two frames) */
    }
    v->ms = gpu_env(GPU_ENV_ANIM_HOLD) != NULL ? 0u : b->still_ms != 0u ? b->still_ms : ms;
    bd_matrix(b, v->r);
    for (i = 0; i < 3; i++) {
        v->fwd[i] = b->target[i] - b->eye[i];
    }
    bd_vnorm(v->fwd);
    v->box[0] = v->box[1] = -1.0f;
    v->box[2] = v->box[3] = 1.0f;
    v->leaf_back = pass == BD_LEAVES_BACK;
    v->leaf_fix = pass == BD_LEAVES || v->leaf_back;
    v->front = v->leaf_fix || pass == BD_BACK ? 0 : b->front_only ? 1 : 3;
    if (v->leaf_fix) {
        /* the leaves the rule moves in depth for this frame's camera and sprites */
        BmapLeafView lv;

        memset(&lv, 0, sizeof lv);
        memcpy(lv.eye, b->eye, sizeof lv.eye);
        memcpy(lv.target, b->target, sizeof lv.target);
        lv.znear = b->znear;
        lv.np = b->n_poke < G3D_BACKDROP_SPRITES ? b->n_poke : G3D_BACKDROP_SPRITES;
        lv.np = lv.np < BMAP_LEAF_SPRITES ? lv.np : BMAP_LEAF_SPRITES;
        for (i = 0; i < lv.np; i++) {
            memcpy(lv.poke[i], b->poke[i], sizeof lv.poke[i]);
            lv.covered[i] = b->key[i][0] != 0xFFFFFFFFu;
        }
        v->leaf = bmap_leaf_plan(v->sc, b->scene_gen, &lv, (const float (*)[4])v->r, &v->n_leaf);
    }
}

void bd_fog(const BdView *v, float k[4], float k2[4], float colour[4])
{
    const BmapScene *sc = v->sc;

    memset(k, 0, 4 * sizeof *k);
    memset(k2, 0, 4 * sizeof *k2);
    memset(colour, 0, 4 * sizeof *colour);
    if (sc->fog_on && sc->fog_end > sc->fog_start
        && (sc->fog_k[0] != 0.0f || sc->fog_k[1] != 0.0f || sc->fog_k[2] != 0.0f)) {
        bmap_fog_k(sc, v->b->eye, v->fwd, k);
        bmap_fog_k2(sc, v->b->eye, v->fwd, k2);
        colour[0] = (float)sc->fog[0] / 255.0f;
        colour[1] = (float)sc->fog[1] / 255.0f;
        colour[2] = (float)sc->fog[2] / 255.0f;
        colour[3] = sc->fog_curve > 0.0f ? 1.0f + sc->fog_curve : 1.0f;
    }
}

int bd_sky(const BdView *v, float u[3], float w[3], float sky[4], float *alpha)
{
    const BmapScene *sc = v->sc;

    if (v->front || v->leaf_fix || v->b->front_only || sc->sky_count == 0u || sc->sky_first + sc->sky_count > sc->nv
        || sc->sky_tex < 0 || (unsigned)sc->sky_tex >= sc->nt) {
        return 0;
    }
    bmap_sky_uv(sc, u, w);
    if (gpu_env(GPU_ENV_ANIM_HOLD) != NULL) {       /* (the clouds' drift by the clock stands still too) */
        u[2] = sc->sky_u[2] - floorf(sc->sky_u[2]);
    }
    sky[0] = 1.0f;
    sky[1] = sc->sky_h * (sc->place_k > 0.0f ? sc->place_k : BMAP_PLACE_K);
    sky[2] = 0.0f;
    sky[3] = sc->sky_tilt;
    *alpha = 26.0f / 31.0f;
    return 1;
}

/* The game draws its sprites without the map's depth, so the map would never
 * hide a Pokemon: the parts of the map between the camera and one are drawn
 * again, and the depth over the Pokemon's boxes is cleared first, so those
 * parts hide one another in the right order (a hedge before the ground
 * behind it). */
int bd_front_box(BdView *v, int w, int h, float rect[4])
{
    const G3dBackdrop *b = v->b;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    unsigned i, c;

    if (v->leaf_fix) {
        v->box[0] = v->box[1] = 2.0f;           /* (none: no draw reaches it) */
        v->box[2] = v->box[3] = -2.0f;
    }
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const float hgt = fabsf(b->poke[i][3]);
        float d[3], l, side[3], sl;

        for (c = 0; c < 3; c++) {
            d[c] = b->poke[i][c] - b->eye[c];
        }
        l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l < 1e-3f) {
            continue;
        }
        side[0] = -(d[2] / l);
        side[1] = 0.0f;
        side[2] = d[0] / l;
        sl = sqrtf(side[0] * side[0] + side[2] * side[2]);
        if (sl < 1e-3f) {
            continue;
        }
        side[0] /= sl;
        side[2] /= sl;
        for (c = 0; c < 4; c++) {
            const float sx = (c & 1) ? 0.47f * hgt : -0.47f * hgt, uy = (c & 2) ? hgt : -1.0f;
            float p[3], cl[4];
            int k;

            p[0] = b->poke[i][0] + side[0] * sx;
            p[1] = b->poke[i][1] + uy;
            p[2] = b->poke[i][2] + side[2] * sx;
            for (k = 0; k < 4; k++) {
                cl[k] = v->r[k][0] * p[0] + v->r[k][1] * p[1] + v->r[k][2] * p[2] + v->r[k][3];
            }
            if (cl[3] < 0.05f) {
                x0 = y0 = -1e9f;            /* behind the camera: the whole frame */
                x1 = y1 = 1e9f;
                continue;
            }
            x0 = fminf(x0, cl[0] / cl[3]);
            x1 = fmaxf(x1, cl[0] / cl[3]);
            y0 = fminf(y0, cl[1] / cl[3]);
            y1 = fmaxf(y1, cl[1] / cl[3]);
        }
    }
    if (x1 < x0) {
        return 0;
    }
    x0 = fmaxf(x0, -1.0f);
    y0 = fmaxf(y0, -1.0f);
    x1 = fminf(x1, 1.0f);
    y1 = fminf(y1, 1.0f);
    if (x1 <= x0 || y1 <= y0 || w < 1 || h < 1) {
        return 0;
    }
    rect[0] = x0;
    rect[1] = y0;
    rect[2] = x1;
    rect[3] = y1;
    if (v->leaf_fix) {
        /* (the presenters clear up to two pixels more at the right and the top) */
        v->box[0] = x0 - 8.0f / (float)w;
        v->box[1] = y0 - 8.0f / (float)h;
        v->box[2] = x1 + 12.0f / (float)w;
        v->box[3] = y1 + 12.0f / (float)h;
    }
    return 1;
}

int bd_first_pass(const BdView *v)
{
    return v->front == 3 ? 1 : 0;
}

int bd_last_pass(const BdView *v)
{
    return v->leaf_fix ? 0 : 1;
}

/* The streaks of a river (its picture kawa_nose) hang 8 units over the water on the map: the field's high camera does
 * not show it, a low one saw them cross the body of what swims there.  With a sprite in the water they are a part of
 * the water: drawn after the solid map without a depth of their own, and never laid over a sprite again. */
int bd_streaks(const BmapScene *sc, const BmapDraw *d)
{
    return d->tex >= 0 && (unsigned)d->tex < sc->nt && sunk_in_water() && strncmp(sc->t[d->tex].name, "kawa_nose", 9) == 0;
}

int bd_next(const BdView *v, BdWalk *w, BdStep *s)
{
    static const float same[6] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    const BmapScene *sc = v->sc;
    const BdPieces *p = v->p;
    const int sorted = w->pass == 1 && p->n_piece > 0 && p->ok;
    const unsigned n = sorted ? p->n_piece : w->pass == 0 && sunk_in_water() ? 2u * sc->nd : sc->nd;

    while (w->i < n) {
        const unsigned i = w->i;
        const BmapDraw *d;
        unsigned di = i;

        if (sorted) {
            const BdPiece *pc = &p->piece[p->order[i]];
            unsigned end = i + 1u;

            /* the next triangles in the order that come from the same
             * draw (the same texture and state): one call for all */
            di = pc->draw;
            while (end < n && p->piece[p->order[end]].draw == di) {
                end++;
            }
            w->i = end;
            s->first = p->at[i];
            s->count = (end < n ? p->at[end] : p->n_idx) - p->at[i];
            d = &sc->d[di];
        } else {
            w->i = i + 1u;
            di = i % sc->nd;
            d = &sc->d[di];
            s->first = d->first;
            s->count = d->count;
        }
        if (bd_streaks(sc, d) ? v->front != 0 || i < sc->nd : !sorted && i >= sc->nd) {
            continue;                   /* (the second round of the solid pass: the streaks alone) */
        }
        /* the surf mount while the Pokemon surfed on is out itself */
        if ((d->mount && bmap_mount_hidden()) || (v->skip_leafy && d->leafy) || (v->leaf_back && !d->leafy)) {
            continue;
        }
        if (p->bound != NULL && di < sc->nd) {
            const BdBound *bb = &p->bound[di];
            const float depth = v->fwd[0] * (bb->c[0] - v->b->eye[0]) + v->fwd[1] * (bb->c[1] - v->b->eye[1])
                                + v->fwd[2] * (bb->c[2] - v->b->eye[2]);

            if (depth < -bb->r) {
                w->behind++;
                continue;
            }
            if (!d->bob && bmap_view_misses((const float (*)[4])v->r, v->box, bb->c, bb->r)) {
                w->beside++;
                continue;
            }
        }
        /* the depth pass also takes the solid texels of a draw whose
         * soft edges blend later */
        if (((d->translucent != 0) != (w->pass == 1) && !(w->pass == 0 && d->translucent && BD_SOFT_ONLY(d)))
            || s->count == 0 || d->alpha == 0 || (!sorted && d->first + d->count > sc->nv)) {
            continue;
        }
        s->d = d;
        s->sorted = sorted;
        s->cull = d->cull == 0 ? 0 : d->cull == 1 ? 1 : 2;
        s->tex = d->tex >= 0 && (unsigned)d->tex < sc->nt ? d->tex : -1;
        if (d->patanim != 0 && d->patanim <= sc->npat && sc->pat[d->patanim - 1].frames > 0) {
            const BmapPatAnim *pa = &sc->pat[d->patanim - 1];
            const int t = pa->tex[(unsigned)(v->ms * pa->rate / 1000u) % pa->frames];

            s->tex = t >= 0 && (unsigned)t < sc->nt ? t : s->tex;
        }
        s->uv = same;
        if (d->uvanim != 0 && d->uvanim <= sc->nuva && sc->uva[d->uvanim - 1].frames > 0) {
            /* the field moves its animations a frame each time it runs (30 a second) */
            const BmapUvAnim *ua = &sc->uva[d->uvanim - 1];

            s->uv = ua->m + (size_t)((unsigned)(v->ms * 30u / 1000u) % ua->frames) * 6u;
        }
        s->billboard = d->billboard == 3 ? 0 : d->billboard;    /* (3: placed as one, never turned) */
        /* a moving object rises and falls as its animation does in the field (30 frames a second) */
        s->lift = d->bob && sc->bob_n > 0u ? sc->place_k * sc->bob_y[(v->ms * 30u / 1000u) % sc->bob_n] : 0.0f;
        s->alpha = (float)d->alpha / 31.0f;
        if (w->pass == 0) {
            s->cut = d->translucent ? BD_CORE_CUT : 0.5f;
            s->cut_hi = 2.0f;
        } else {
            s->cut = 0.02f;
            s->cut_hi = BD_SOFT_ONLY(d) ? BD_CORE_CUT : 2.0f;
        }
        s->leaves = v->leaf_fix && d->leafy;
        return 1;
    }
    return 0;
}

/* BD_LEAVES: the draw at its own depth, but a leaf the rule lays under a
 * sprite whole at that depth alone, and a leaf it lays over a sprite a second
 * time whole at that depth.  BD_LEAVES_BACK (after the sprites): only the
 * leaves laid under a sprite, at their own depth again: what the game draws
 * after its sprites (their shadows) is hidden under them as under any leaf. */
void bd_leaves(const BdView *v, const BdStep *s, BdLeafDraw draw, void *ctx)
{
    const BmapDraw *d = s->d;
    const BmapLeafItem *it = v->leaf;
    const unsigned l1 = d->leaf0 + d->nleaf, end = s->first + s->count;
    unsigned k = it != NULL ? bmap_leaf_seek(it, v->n_leaf, d->leaf0) : 0u, run0 = s->first;

    for (; it != NULL && k < v->n_leaf && it[k].leaf < l1; k++) {
        const BmapLeaf *lf = &v->sc->leaf[it[k].leaf];

        if (lf->count == 0u || lf->first < run0 || lf->first + lf->count > end) {
            continue;
        }
        if (it[k].under) {
            if (v->leaf_back) {
                draw(ctx, lf->first, lf->count, -1.0f);
                continue;
            }
            if (lf->first > run0) {
                draw(ctx, run0, lf->first - run0, -1.0f);
            }
            run0 = lf->first + lf->count;
        } else if (v->leaf_back) {
            continue;
        }
        draw(ctx, lf->first, lf->count, it[k].at);
    }
    if (!v->leaf_back && end > run0) {
        draw(ctx, run0, end - run0, -1.0f);
    }
}

/* The depth each sprite's polygons write: the depth of its place along the
 * camera's line of sight (0.3 units nearer, so the ground at its feet stays
 * behind it), the near plane for one with a negative height (the player's own
 * trainer: nothing of the map in front of it).  `r` is the backdrop's matrix;
 * the depth is the depth buffer's (0..1 from GL's -1..1). */
void bd_sprite_depths(const G3dBackdrop *b, const float r[4][4], float out[G3D_BACKDROP_SPRITES])
{
    float fwd[3], l;
    unsigned i, k;

    for (k = 0; k < 3; k++) {
        fwd[k] = b->target[k] - b->eye[k];
    }
    l = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    for (i = 0; i < G3D_BACKDROP_SPRITES; i++) {
        float d, p[3], c[4];

        out[i] = 0.0f;
        if (i >= b->n_poke || l < 1e-6f || b->key[i][0] == 0xFFFFFFFFu) {
            continue;
        }
        if (b->poke[i][3] < 0.0f) {
            out[i] = 1e-6f;
            continue;
        }
        d = ((b->poke[i][0] - b->eye[0]) * fwd[0] + (b->poke[i][1] - b->eye[1]) * fwd[1] +
             (b->poke[i][2] - b->eye[2]) * fwd[2]) / l - 0.3f;
        if (d < b->znear * 1.01f) {
            out[i] = 1e-6f;
            continue;
        }
        for (k = 0; k < 3; k++) {
            p[k] = b->eye[k] + fwd[k] / l * d;
        }
        for (k = 0; k < 4; k++) {
            c[k] = r[k][0] * p[0] + r[k][1] * p[1] + r[k][2] * p[2] + r[k][3];
        }
        out[i] = c[3] > 1e-6f ? 0.5f * (c[2] / c[3]) + 0.5f : 1e-6f;
        out[i] = out[i] < 1e-6f ? 1e-6f : out[i] > 1.0f ? 1.0f : out[i];
    }
}

/* By its texture and palette, as the battle lists them (bw_battle_view's
 * snapshot_hook). */
int bd_sprite_of(const G3dBackdrop *b, const G3dPoly *p)
{
    unsigned i;

    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const u32 tex = b->key[i][0], pl = b->key[i][1];

        if (tex != 0xFFFFFFFFu && (p->teximage & 0xFFFFu) == ((tex >> 3) & 0xFFFFu) &&
            (p->pltt_base == (pl >> 4) || p->pltt_base == (pl >> 3))) {
            return (int)i;
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The game's polygons                                                 */
/* ------------------------------------------------------------------ */

int gpu_poly_drawn(const G3dPoly *p)
{
    const u32 attr = p->attr != 0 ? p->attr : G3D_ATTR_WHEN_0;

    return p->count >= 3u && p->count <= 4u && G3D_ATTR_ALPHA(attr) != 0
           && G3D_ATTR_MODE(attr) != G3D_POLY_MODE_SHADOW;
}

int gpu_own_depth(const G3dSnapshot *s, int backdrop)
{
    return !s->wbuffer && !(backdrop && s->backdrop.n_poke > 0);
}

void gpu_runs_begin(GpuRuns *q, const G3dSnapshot *s, int backdrop, const u8 *verts_of, int own_depth)
{
    const G3dBackdrop *b = &s->backdrop;
    const BmapScene *sc = (const BmapScene *)b->scene;

    memset(q, 0, sizeof *q);
    q->s = s;
    q->backdrop = backdrop && b->n_poke > 0;
    q->verts_of = verts_of;
    q->own_depth = own_depth;
    /* (the spot editor's views, front_only, take the rule in a pass of their own) */
    q->leaf_on = q->backdrop && bmap_leaf_rule() && !b->front_only && sc != NULL && sc->n_leaf > 0u && sc->leaf != NULL;
    if (q->leaf_on) {
        BdView v;

        bd_view(&v, b, NULL, BD_LEAVES, 0);     /* (the plan is kept for the pass itself) */
        q->leaf_moves = v.n_leaf > 0u;
    }
    /* (no backdrop sprites, whose polygons take more state than the three below) */
    q->same_ok = !q->backdrop;
    if (q->backdrop) {
        float r[4][4];

        bd_matrix(b, r);
        bd_sprite_depths(b, (const float (*)[4])r, q->sz);
    }
}

/* The state of polygon i, drawn with texture `slot`; `k` is its sprite or -1. */
static void run_of(GpuRuns *q, const G3dPoly *p, u32 attr, s32 slot, int k, GpuRun *c)
{
    const G3dSnapshot *s = q->s;
    const u32 mode = G3D_ATTR_MODE(attr), a5 = G3D_ATTR_ALPHA(attr), ti = p->teximage;

    memset(c, 0, sizeof *c);
    c->deq = G3D_ATTR_DEPTH_EQ(attr) != 0;
    c->mask = (a5 >= 31u) || G3D_ATTR_XLU_DEPTH(attr);
    c->xlu_depth = G3D_ATTR_XLU_DEPTH(attr) != 0;
    c->mode = mode == G3D_POLY_MODE_DECAL ? 1 : mode == G3D_POLY_MODE_TOON ? 2 : 0;
    c->toon = mode == G3D_POLY_MODE_TOON;
    c->a5 = (int)a5;
    c->front = G3D_ATTR_FRONT(attr) != 0;
    c->back = G3D_ATTR_BACK(attr) != 0;
    c->textured = slot >= 0 && (s->disp3dcnt & 1u);
    c->slot = c->textured ? slot : -1;
    c->wrap = c->textured ? (int)(G3D_TEX_REPEAT_S(ti) | (G3D_TEX_REPEAT_T(ti) << 1)
                                  | (G3D_TEX_FLIP_S(ti) << 2) | (G3D_TEX_FLIP_T(ti) << 3)) : 0;
    c->id = (int)G3D_ATTR_ID(attr);
    c->two_pass = a5 >= 31u && c->textured && s->tex[slot].partial;
    c->fog = G3D_ATTR_FOG(attr) != 0;
    if (k >= 0) {
        const G3dBackdrop *b = &s->backdrop;
        const BmapScene *sc = (const BmapScene *)b->scene;

        if (sc != NULL && sc->fog_sprites) {
            /* (the setting Extras > Weather haze: the sprite takes the fog of its place) */
            float fw[3];
            int j;

            for (j = 0; j < 3; j++) {
                fw[j] = b->target[j] - b->eye[j];
            }
            bd_vnorm(fw);
            c->sfog = bmap_fog_at(sc, b->eye, fw, b->poke[k]);
        }
        if (!q->own_depth) {
            if (!q->zr_set[k]) {                /* (the sprite's first cell this frame: its own depth) */
                const G3dVertex *v0 = &s->verts[s->idx[p->first]];

                q->zr[k] = v0->w != 0 ? 0.5f * ((float)v0->z / (float)v0->w) + 0.5f : 0.0f;
                q->zr_set[k] = 1;
            }
            c->zo = q->sz[k];
            c->zref = q->zr[k];
        }
    }
}

int gpu_runs_next(GpuRuns *q)
{
    const G3dSnapshot *s = q->s;

    if (q->have) {                      /* the polygon that ended the last run begins this one */
        q->run = q->cur;
        q->first = q->cur_first;
        q->verts = q->cur_verts;
        q->have = 0;
        q->seen = 1;
    }
    for (; q->i < s->n_polys; q->i++) {
        const G3dPoly *p = &s->polys[q->i];
        const s32 slot = s->poly_tex[q->i];
        u32 attr = p->attr, verts;
        int k = -1;

        if (p->count < 3u || p->count > 4u) {
            continue;
        }
        verts = q->verts_of != NULL ? q->verts_of[q->i] : (p->count - 2u) * 3u;
        if (verts == 0u) {
            continue;                   /* (clipped away) */
        }
        if (!gpu_poly_drawn(p)) {
            q->at += verts;
            continue;
        }
        if (attr == 0) {
            attr = G3D_ATTR_WHEN_0;
        }
        if (q->same_ok && q->seen && attr == q->same_attr && p->teximage == q->same_ti && slot == q->same_slot
            && q->first + q->verts == q->at) {
            /* the state of the polygon just added to the run again:
             * without backdrop sprites it depends on these three alone */
            q->verts += verts;
            q->at += verts;
            continue;
        }
        if (q->backdrop) {
            k = bd_sprite_of(&s->backdrop, p);
            if (q->leaf_on && !q->leaf_moves && (q->leaf_state == 1 || (k >= 0 && !q->drew))) {
                /* No leaf moves: the pass would lay the solid map's depth
                 * again as it is, and the one after the sprites would lay
                 * nothing.  (A polygon of the game before its first sprite
                 * wrote depth the pass takes away, so then it runs.) */
                q->leaf_on = 0;
            }
            q->drew |= k < 0;
            if (q->leaf_on && ((k >= 0 && q->leaf_state == 0) || (k < 0 && q->leaf_state == 1))) {
                /* the game's first sprite, or the first polygon after them */
                if (q->seen) {
                    q->seen = 0;
                    return GPU_RUNS_DRAW;
                }
                q->leaf_state++;
                q->pass = q->leaf_state == 1 ? BD_LEAVES : BD_LEAVES_BACK;
                return GPU_RUNS_LEAVES;
            }
            if (k >= 0 && gpu_env(GPU_ENV_HIDE_SPRITES) != NULL) {      /* (research: the map alone, to compare) */
                q->at += verts;
                continue;
            }
        }
        run_of(q, p, attr, slot, k, &q->cur);
        q->same_attr = attr;
        q->same_ti = p->teximage;
        q->same_slot = slot;
        if (q->seen && q->first + q->verts == q->at && memcmp(&q->run, &q->cur, sizeof q->run) == 0) {
            q->verts += verts;
            q->at += verts;
            continue;
        }
        if (q->seen) {
            /* the run before it; the next call starts with this polygon */
            q->cur_first = q->at;
            q->cur_verts = verts;
            q->have = 1;
            q->at += verts;
            q->i++;
            q->seen = 0;
            return GPU_RUNS_DRAW;
        }
        q->run = q->cur;
        q->first = q->at;
        q->verts = verts;
        q->seen = 1;
        q->at += verts;
    }
    if (q->seen) {
        q->seen = 0;
        return GPU_RUNS_DRAW;
    }
    return GPU_RUNS_END;
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

void gpu_clear_of(const G3dSnapshot *s, int backdrop, GpuClear *c)
{
    const u32 cc = s->clear_color, cd = s->clear_depth & 0x7FFFu;
    u32 alpha = ((cc >> 16) & 0x1Fu) * 255u / 31u;
    u8 rgb[3];
    int i;

    for (i = 0; i < 3; i++) {
        rgb[i] = gpu_c5to8(cc >> (5 * i));
    }
    if (backdrop) {
        /* the sky beyond the map; opaque, the 2D layers are behind it
         * (front_only: only the front pass shows) */
        alpha = s->backdrop.front_only ? 0u : 255u;
        memcpy(rgb, s->backdrop.sky, sizeof rgb);
    }
    for (i = 0; i < 3; i++) {
        c->rgba[i] = (float)rgb[i] / 255.f * (float)alpha / 255.f;
    }
    c->rgba[3] = (float)alpha / 255.f;
    c->id = ((cc >> 24) & 0x3Fu) | ((cc & 0x8000u) ? 0x40u : 0u);
    c->depth = s->wbuffer ? (double)cd / 32768.0 : cd == 0x7FFFu ? 1.0 : (double)cd / 32767.0;
}

void gpu_edge_of(int w, int edge_mode, int *step, int *variant)
{
    const char *e = gpu_env(GPU_ENV_EDGE), *ew = gpu_env(GPU_ENV_EDGE_WIDTH);

    *step = w / 256;
    *variant = edge_mode == 1 ? 1 : 3;
    if (e != NULL && e[0] >= '0' && e[0] <= '7') {
        *variant = e[0] - '0';
    }
    if (*variant == 5) {
        *step = (*step + 1) / 2;
    }
    if (ew != NULL && atoi(ew) > 0) {
        *step = atoi(ew) + 1;
    }
    *step = *step < 1 ? 1 : *step;
}

void gpu_fog_of(const G3dSnapshot *s, float *offset, float *step)
{
    const u32 shift = (s->disp3dcnt >> 8) & 0xFu;

    *offset = (float)(s->fog_offset & 0x7FFFu);
    *step = shift > 10u ? 0.f : (float)(0x400u >> shift);
}

void gpu_unpremultiply(const unsigned char *raw, unsigned char *out, int w, int h, int flip)
{
    /* c * 255 / a, rounded, for every alpha and colour */
    static unsigned char table[256][256];
    static int ready;
    int x, y;

    if (!ready) {
        unsigned a, c;

        for (a = 1; a < 256u; a++) {
            for (c = 0; c < 256u; c++) {
                unsigned v = (c * 255u + a / 2u) / a;

                table[a][c] = (unsigned char)(v > 255u ? 255u : v);
            }
        }
        ready = 1;
    }
    for (y = 0; y < h; y++) {
        const unsigned char *s = raw + (size_t)(flip ? h - 1 - y : y) * (size_t)w * 4u;
        unsigned char *d = out + (size_t)y * (size_t)w * 4u;

        for (x = 0; x < w; x++, s += 4, d += 4) {
            const unsigned a = s[3];

            if (a == 255u) {
                memcpy(d, s, 4u);
            } else if (a == 0) {
                memset(d, 0, 4u);
            } else {
                d[0] = table[a][s[0]];
                d[1] = table[a][s[1]];
                d[2] = table[a][s[2]];
                d[3] = (unsigned char)a;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The shadows of a battle's map                                       */
/* ------------------------------------------------------------------ */

int gpu_sun_sort(const BmapDraw *d, int pass)
{
    const int sort = d->tall > 0.0f ? 3 : d->grass || d->leafy ? 1 : d->holes || d->billboard ? 2 : 0;

    return sort | (pass == 1 && (d->painted == 1u || d->painted == 2u)) << 4;
}

void gpu_sun_reach(const BdPieces *p, const BmapScene *sc, unsigned gen, float r[6], unsigned *of)
{
    unsigned i, k;

    if (*of == gen && r[0] < r[3]) {
        return;
    }
    *of = gen;
    for (k = 0; k < 3u; k++) {
        r[k] = 0.0f;
        r[3u + k] = 1.0f;
    }
    for (i = 0; p->bound != NULL && i < sc->nd; i++) {
        const BdBound *q = &p->bound[i];

        for (k = 0; q->r < 1e29f && k < 3u; k++) {
            r[k] = fminf(r[k], q->c[k] - q->r);
            r[3u + k] = fmaxf(r[3u + k], q->c[k] + q->r);
        }
    }
}

void gpu_sun_cast_now(GpuSunCast *now, const G3dBackdrop *b, const float dir[3])
{
    unsigned i;

    memset(now, 0, sizeof *now);
    now->scene = b->scene;
    now->gen = b->scene_gen;
    now->mount = bmap_mount_hidden();
    memcpy(now->dir, dir, sizeof now->dir);
    for (i = 0; i < b->n_clear && i < G3D_BACKDROP_CLEAR; i++) {
        if (b->clear[i][3] < 0.0f) {
            memcpy(now->out[now->n_out++], b->clear[i], sizeof now->out[0]);
        }
    }
}

int gpu_sun_casts(const BmapScene *sc, const BmapDraw *d, const GpuSunCast *c)
{
    return d->count != 0u && d->first + d->count <= sc->nv && d->alpha >= 31u && (d->painted & 1u) == 0u
           && !(d->uvanim != 0u && d->holes) && !(d->mount && c->mount);
}

/* ------------------------------------------------------------------ */
/* The sunk sprites (sunk.h)                                           */
/* ------------------------------------------------------------------ */

/* The line on the screen (pixels: a x + b y + c, over 0 behind it) where the game's own shadow of a sunk sprite starts, and
 * the picture that shadow is drawn with: the sprite's texture with another palette than its own. */
static void sunk_cast_line(const G3dSnapshot *s, const float (*r)[4], const SunkLine *l, int w, int h, float out[3], int *slot)
{
    const G3dBackdrop *b = &s->backdrop;
    float q[3][2], unit;
    unsigned i, j, k;

    out[0] = out[1] = out[2] = 0.0f;
    *slot = -1;
    if (!l->cast) {
        return;
    }
    for (i = 0; i < 3u; i++) {
        float c[4], p[3];

        for (k = 0; k < 3u; k++) {
            p[k] = l->from[k] + (i == 1u ? l->side[k] : i == 2u ? l->back[k] : 0.0f);
        }
        for (j = 0; j < 4u; j++) {
            c[j] = r[j][0] * p[0] + r[j][1] * p[1] + r[j][2] * p[2] + r[j][3];
        }
        if (c[3] < b->znear) {
            return;
        }
        q[i][0] = (c[0] / c[3] * 0.5f + 0.5f) * (float)w;
        q[i][1] = (c[1] / c[3] * 0.5f + 0.5f) * (float)h;
    }
    out[0] = q[0][1] - q[1][1];
    out[1] = q[1][0] - q[0][0];
    out[2] = -(out[0] * q[0][0] + out[1] * q[0][1]);
    unit = (out[0] * q[2][0] + out[1] * q[2][1] + out[2]) * l->cast_texel;       /* (in texels of the shadow) */
    for (k = 0; k < 3u; k++) {
        out[k] = unit != 0.0f ? out[k] / unit : 0.0f;
    }
    for (i = 0; i < s->n_polys && *slot < 0; i++) {
        if ((s->polys[i].teximage & 0xFFFFu) == ((l->key[0] >> 3) & 0xFFFFu) && bd_sprite_of(b, &s->polys[i]) < 0) {
            *slot = (int)s->poly_tex[i];
        }
    }
}

unsigned gpu_sunk_lines(const G3dSnapshot *s, int w, int h, GpuSunk out[G3D_BACKDROP_SPRITES])
{
    const G3dBackdrop *b = &s->backdrop;
    float r[4][4], z[G3D_BACKDROP_SPRITES], zn[G3D_BACKDROP_SPRITES];
    G3dBackdrop near_ = *b;
    unsigned i, k, n_sunk = 0;

    bd_matrix(b, r);
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const SunkLine *l = sunk_line_of(b->key[i][0], b->key[i][1]);
        float f[3], n = 0.0f;

        if (l == NULL) {
            continue;
        }
        for (k = 0; k < 3u; k++) {
            f[k] = b->eye[k] - b->target[k];
            n += f[k] * f[k];
        }
        for (k = 0; k < 3u; k++) {      /* (the line lies `arc` texels lower on the screen: that much ground before it) */
            near_.poke[i][k] += f[k] / sqrtf(n) * (l->dip + 1.5f) * l->unit / fmaxf(fabsf(f[1]) / sqrtf(n), 0.12f);
        }
    }
    bd_sprite_depths(b, (const float (*)[4])r, z);
    bd_sprite_depths(&near_, (const float (*)[4])r, zn);
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const SunkLine *l = sunk_line_of(b->key[i][0], b->key[i][1]);
        float c[4];

        if (l == NULL) {
            continue;
        }
        for (k = 0; k < 4u; k++) {
            c[k] = r[k][0] * l->at[0] + r[k][1] * l->at[1] + r[k][2] * l->at[2] + r[k][3];
        }
        if (c[3] < b->znear) {
            continue;
        }
        out[n_sunk].zo = z[i];
        out[n_sunk].z = zn[i];
        out[n_sunk].v[0] = (c[0] / c[3] * 0.5f + 0.5f) * (float)w;
        out[n_sunk].v[1] = (c[1] / c[3] * 0.5f + 0.5f) * (float)h;
        out[n_sunk].v[2] = l->unit * b->fovy_cos / b->fovy_sin / c[3] * 0.5f * (float)h;
        /* (how much nearer the surface is a pixel lower: what is under it is seen on it, the same all over) */
        out[n_sunk].v[3] = 0.0f;
        {
            const float gx = b->eye[0] - b->target[0], gz = b->eye[2] - b->target[2], gl = sqrtf(gx * gx + gz * gz);
            float c2[4], dy;

            for (k = 0; k < 4u && gl > 1e-4f; k++) {
                c2[k] = c[k] + (r[k][0] * gx + r[k][2] * gz) / gl;
            }
            dy = gl > 1e-4f && c2[3] > b->znear ? (c[1] / c[3] - c2[1] / c2[3]) * 0.5f * (float)h : 0.0f;
            if (dy > 0.5f) {
                out[n_sunk].v[3] = (c[2] / c[3] - c2[2] / c2[3]) * 0.5f / dy;
            }
        }
        memset(out[n_sunk].loose, 0, sizeof out[n_sunk].loose);
        for (k = 0; k < (unsigned)l->n_loose && k < 4u; k++) {
            memcpy(out[n_sunk].loose[k], l->loose[k], sizeof l->loose[k]);
        }
        memcpy(out[n_sunk].foot, l->foot, sizeof l->foot);
        out[n_sunk].n_foot = l->feet ? l->n_foot : -1;
        out[n_sunk].deep = l->deep;
        out[n_sunk].edge = l->deep != NULL ? l->edge : NULL;
        out[n_sunk].slope = l->deep != NULL ? l->slope : 0.0f;
        sunk_cast_line(s, (const float (*)[4])r, l, w, h, out[n_sunk].cast, &out[n_sunk].slot);
        out[n_sunk].v[4] = l->mid;
        out[n_sunk].v[5] = l->half;
        out[n_sunk].v[6] = l->arc;
        out[n_sunk].v[7] = l->clear;
        out[n_sunk].v[8] = l->wave;
        out[n_sunk].v[9] = l->clock;
        n_sunk++;
    }
    return n_sunk;
}

void gpu_sunk_over(const GpuSunk *q, unsigned n, float v[8][3][4], float deeper[8], float edge[8][16])
{
    unsigned i, k;

    memset(v, 0, 8 * sizeof v[0]);
    memset(deeper, 0, 8 * sizeof deeper[0]);
    for (i = 0; i < n && i < 8u; i++) {
        const float *l = q[i].v;

        v[i][0][0] = l[0];
        v[i][0][1] = l[1];
        v[i][0][2] = l[3] > 0.0f ? l[2] : 0.0f;
        v[i][0][3] = q[i].zo;
        v[i][1][0] = l[4];
        v[i][1][1] = l[5];
        v[i][1][2] = l[6];
        v[i][1][3] = l[7] < 0.0f ? -l[7] : 0.0f;
        v[i][2][0] = l[8];
        v[i][2][1] = l[9];
        v[i][2][2] = l[7] > 0.0f ? 1.0f : 0.0f;
        deeper[i] = l[3];
    }
    for (i = 0; i < 8u; i++) {
        for (k = 0; k < 16u; k++) {
            const signed char *e = i < n && q[i].edge != NULL ? q[i].edge + 64 + 8u * k : NULL;
            unsigned j, bits = 0;

            for (j = 0; j < 4u; j++) {
                const int low = e == NULL ? SUNK_NO_EDGE : e[2u * j] < e[2u * j + 1u] ? e[2u * j] : e[2u * j + 1u];

                bits |= (low == SUNK_NO_EDGE ? 63u : low < -40 ? 0u : low > 22 ? 62u : (unsigned)(low + 40)) << 6u * j;
            }
            edge[i][k] = (float)bits;
        }
    }
}

void gpu_sunk_cells(const unsigned char cell[SUNK_CELLS], float v[SUNK_CELLS / 4])
{
    unsigned i;

    for (i = 0; i < SUNK_CELLS / 4u; i++) {
        v[i] = (float)(cell[4u * i] | cell[4u * i + 1u] << 6 | cell[4u * i + 2u] << 12 | cell[4u * i + 3u] << 18);
    }
}

int gpu_sunk_quads(const G3dBackdrop *b, int w, int h, int under, const SunFrame *l, float *vtx)
{
    static const int fan[6] = { 0, 1, 2, 0, 2, 3 };
    const SunkFrame *f = sunk_frame();
    float r[4][4];
    int i, j, k, n = 0;

    bd_matrix(b, r);
    for (i = 0; i < f->n_quad; i++) {
        const SunkQuad *q = &f->quad[i];
        float lie[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        if (q->under != under) {
            continue;
        }
        if (l != NULL && q->lie[3] > 0.0f) {
            for (k = 0; k < 3; k++) {
                const float *row = l->box[0].row[k];

                lie[k] = row[3];
                for (j = 0; j < 3; j++) {       /* (two units toward the light: off the ground it lies on) */
                    lie[k] += row[j] * (q->lie[j] + 2.0f * l->scale * l->dir[j]);
                }
            }
            lie[3] = lie[0] > 0.0f && lie[0] < 1.0f && lie[1] > 0.0f && lie[1] < 1.0f ? 1.0f : 0.0f;
        }
        for (j = 0; j < 6; j++) {
            const int c = fan[j];
            float *o = &vtx[(size_t)n * 14u], z[2];

            for (k = 0; k < 4; k++) {
                o[k] = r[k][0] * q->at[c][0] + r[k][1] * q->at[c][1] + r[k][2] * q->at[c][2] + r[k][3];
            }
            for (k = 0; k < 2; k++) {
                z[k] = o[2 + k] + q->nearer * (r[2 + k][0] * q->way[0] + r[2 + k][1] * q->way[1] + r[2 + k][2] * q->way[2]);
            }
            if (o[3] > b->znear) {      /* (whole pixels: two pieces side by side meet with no seam) */
                o[0] = (floorf((o[0] / o[3] * 0.5f + 0.5f) * (float)w + 0.5f) / (float)w * 2.0f - 1.0f) * o[3];
                o[1] = (floorf((o[1] / o[3] * 0.5f + 0.5f) * (float)h + 0.5f) / (float)h * 2.0f - 1.0f) * o[3];
            }
            o[2] = z[1] > b->znear ? z[0] / z[1] * o[3] : -o[3];
            o[4] = q->st[c][0];
            o[5] = q->st[c][1];
            memcpy(o + 6, q->rgba, 4 * sizeof(float));
            memcpy(o + 10, lie, sizeof lie);
            n++;
        }
    }
    return n;
}

int gpu_sunk_next(int under, GpuSunkDraw *q)
{
    const SunkFrame *f = sunk_frame();

    q->first += q->count;
    q->count = 0;
    for (; q->i < f->n_quad; q->i++) {
        const SunkQuad *a = &f->quad[q->i];

        if (a->under != under) {
            continue;
        }
        if (q->count != 0 && q->of != a->pic) {
            return 1;
        }
        q->of = a->pic;
        q->pic = a->pic % GPU_SUNK_PICS;
        q->count += 6;
    }
    return q->count != 0;
}

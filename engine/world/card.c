/*
 * engine/world/card.c -- a place's field and its battle, each as one small
 * still picture (card.h).  The game's own renderer draws them (shot.h,
 * engine/g3d/picture.h), so their light and their shadows are the game's.
 * Where it cannot (the Vita, a renderer with no real maps), still.c does, and
 * there are no shadows.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bmap.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "bmap_mips.h"
#include "card.h"
#include "game_numbers.h"
#include "port.h"
#include "../g3d/g3d.h"
#include "../g3d/picture.h"
#include "plat_thread.h"
#include "shot.h"
#include "still.h"

#define WEAK __attribute__((weak))

#define FINE 2                          /* drawn at twice the size, then brought down */
#define DS_ROWS 192.0f

/* The field's usual camera (its record: distance 237, 53.2 degrees down, 20 degrees from the middle to the top). */
#define FIELD_FAR  237.0f
#define FIELD_DOWN 0.9288f
#define FIELD_LOOK 4.0f                 /* it looks at the player this far over the ground */
#define FIELD_TAN  0.36397f

#define HERO_SIZE  28.0f                /* the board the game stands the player on, and how far before the place */
#define HERO_FORE  1.2f
#define HERO_UP    12.0f                /* (still.c only) its middle over the picture's, dots of the DS */

#define BATTLE_TAN 0.231f               /* the battle's 13 degrees */
#define OWN_X 0.5f
#define OWN_Z 7.0f
#define FOE_X 0.3f
#define FOE_Z (-10.0f)
/* The shadow the game itself lays under a Pokemon (aletheia arm9 mcss.c, ov094 btlv_mcss.c): its outline in black, 15 of 31
 * dark, from a foot a little to the left of its place and behind it, turned a 32nd of a circle, and laid down but for
 * the 1.8 degrees that keep it over a real map (sdk/battle_view.c, SHADOW_ROT_X).  Its code draws a battle's own sprites
 * and nothing else, so its numbers are here.  (The few species with numbers of their own are not on a card.) */
static const float k_flat_foot[3] = { -0.25f, 0.0f, -0.375f };
#define FLAT_TURN  0.19635f             /* 0x0800 of 0x10000 */
#define FLAT_LEAN  0.03068f             /* 0xC140 - 0xC000 */
#define FLAT_ALPHA 15u

/* The round shadow the game lays under a person in the field (aletheia ov021 fldeff_shadow.c): the picture of member 0x2F of
 * its field effects, eight units to each side of the person's place and one over the ground, 19 of 31 dark.  Its first row lies nearest
 * to the camera (BILLBOARD_Draw). */
#define ROUND_MEMBER 0x2Fu
#define ROUND_HALF   8.0f
#define ROUND_OVER   1.0f
#define ROUND_ALPHA  19u

#define OWN_SIZE 2.0f                   /* the game draws the player's Pokemon at twice its dots */

/* Where the camera rests while the command menu is open (both pairs of games). */
static const float k_menu_eye[3] = { 5.7f, 5.2f, 17.3f };
static const float k_menu_target[3] = { -1.0f, 1.1f, 0.0f };

/* sdk/field_sun.c; Black 2 has none, and its battles the game's own shadows. */
extern void eidos_sun_picture(G3dSun *l, int look, unsigned zone, unsigned season, float hour, int battle, float turn) WEAK;
/* sdk/battle_shade.c: a program without it has the sprites as the game draws them, on a card as in its battles. */
extern int eidos_shade_picture(unsigned species, int back, int female, unsigned tick, const float dir[3], float strength, float hour[2][3], int glow,
                               const volatile int *stop, int w, int h, unsigned char *rgba) WEAK;

void world_card_hero(const WorldCard *k, float *row, float *dot)
{
    *row = (float)k->h / 2.0f - HERO_UP * (float)k->h / DS_ROWS;
    *dot = (float)k->h / DS_ROWS;
}

/* Its box of opaque dots. */
static int figure_box(const WorldCardFigure *f, int *x0, int *x1, int *y1)
{
    int x, y;

    *x0 = f->w;
    *x1 = *y1 = -1;
    for (y = 0; f->rgba != NULL && y < f->h; y++) {
        for (x = 0; x < f->w; x++) {
            if (f->rgba[4 * (y * f->w + x) + 3] >= 128) {
                *x0 = x < *x0 ? x : *x0;
                *x1 = x > *x1 ? x : *x1;
                *y1 = y;
            }
        }
    }
    return *x1 >= 0;
}

/* The figure at `dot` points a dot, its own point (ox, oy) at (cx, cy); what is nearer than `z` hides it. */
static void figure(const StillPic *p, const WorldCardFigure *f, float cx, float cy, float ox, float oy, float dot, float z)
{
    const float x0 = cx - ox * dot, y0 = cy - oy * dot;
    int x, y;

    for (y = (int)y0 < 0 ? 0 : (int)y0; y < p->h && (float)y < y0 + (float)f->h * dot; y++) {
        for (x = (int)x0 < 0 ? 0 : (int)x0; x < p->w && (float)x < x0 + (float)f->w * dot; x++) {
            const int sx = (int)floorf(((float)x + 0.5f - x0) / dot), sy = (int)floorf(((float)y + 0.5f - y0) / dot);

            if (sx >= 0 && sy >= 0 && sx < f->w && sy < f->h && f->rgba[4 * (sy * f->w + sx) + 3] >= 128
                && p->z[y * p->w + x] >= z) {
                memcpy(&p->rgb[3 * (y * p->w + x)], &f->rgba[4 * (sy * f->w + sx)], 3);
            }
        }
    }
}

/* (still.c only) A Pokemon that stands at `at`, in the size the battle gives it (bmap_mon_size). */
static void battler(const StillPic *p, const StillCam *c, const WorldCardFigure *f, const float at[3], const float slot[3],
                    float size)
{
    float o[3], dot, x, y;
    int x0, x1, y1;

    if (!figure_box(f, &x0, &x1, &y1)) {
        return;
    }
    still_point(c, at, o);
    if (o[2] <= 1.0f) {
        return;
    }
    dot = size * bmap_mon_size(slot) * (2.0f * BATTLE_TAN / DS_ROWS) / o[2] * c->sy;
    x = (float)p->w * 0.5f + o[0] / o[2] * c->sx;
    y = (float)p->h * 0.5f - o[1] / o[2] * c->sy;
    figure(p, f, x, y, (float)(x0 + x1 + 1) / 2.0f, (float)(y1 + 1), dot, o[2]);
}

/* The drawing at FINE times the size, each picture's dot the mean of what it stands for. */
static unsigned char *brought_down(const StillPic *p)
{
    const int w = p->w / FINE, h = p->h / FINE;
    unsigned char *out = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
    int x, y, i, a, b;

    for (y = 0; out != NULL && y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char *o = &out[4 * (y * w + x)];

            for (i = 0; i < 3; i++) {
                unsigned sum = 0;

                for (b = 0; b < FINE; b++) {
                    for (a = 0; a < FINE; a++) {
                        sum += p->rgb[3 * ((y * FINE + b) * p->w + x * FINE + a) + i];
                    }
                }
                o[i] = (unsigned char)(sum / (FINE * FINE));
            }
            o[3] = 255;
        }
    }
    return out;
}

/* A clear sky, where no surface is. */
static void sky(const StillPic *p)
{
    int i;

    for (i = 0; i < p->w * p->h; i++) {
        p->rgb[3 * i] = 150;
        p->rgb[3 * i + 1] = 196;
        p->rgb[3 * i + 2] = 232;
    }
}

/* ------------------------------------------------------------------ */
/* By the game's renderer                                              */
/* ------------------------------------------------------------------ */

/* The shot into p.rgb.  0 when it is there. */
static int taken(const WorldCard *k, Shot *q, const StillPic *p)
{
    const size_t n = (size_t)p->w * (size_t)p->h;
    unsigned char *out = q->bad ? NULL : (unsigned char *)malloc(n * 4u);
    int rc = -1;
    size_t i;

    if (out != NULL && g3d_picture_draw(&q->snap, p->w, p->h, out, &k->stop) == 0) {
        for (i = 0; i < n; i++) {
            memcpy(&p->rgb[3u * i], &out[4u * i], 3);
        }
        rc = 0;
    }
    free(out);
    return rc;
}

/* The light of the card's hour, l->eye and the rest of the camera's given. */
static void sunlight(const WorldCard *k, G3dSun *l, int battle, float turn)
{
    if (eidos_sun_picture != NULL) {
        eidos_sun_picture(l, k->shadows - 1, k->zone, (unsigned)k->season, k->sun > 0.0f ? k->sun : (float)k->hour + 0.5f, battle, turn);
    }
}

/* The heights people stand at round the place (G3dSun.stand). */
static void stands(const BmapScene *s, G3dSun *l)
{
    int x, z;

    l->stand_x = (s32)floorf(l->target[0] / 16.0f) - G3D_STAND / 2;
    l->stand_z = (s32)floorf(l->target[2] / 16.0f) - G3D_STAND / 2;
    for (z = 0; z < G3D_STAND; z++) {
        for (x = 0; x < G3D_STAND; x++) {
            float y = 0.0f;

            l->stand[z][x] = bmap_tile_height(s, (float)((l->stand_x + x) * 16 + 8), (float)((l->stand_z + z) * 16 + 8), &y)
                             && fabsf(y) < 2000.0f ? (s16)(y * 16.0f) : G3D_NO_STAND;
        }
    }
}

/* A figure's corners (shot_quad): `dot` units a dot, its own point (ox, oy) at `at`, along `right` and `up`. */
static void corners(float to[4][3], const WorldCardFigure *f, const float at[3], const float right[3], const float up[3],
                    float ox, float oy, float dot)
{
    int i, j;

    for (i = 0; i < 4; i++) {
        const float x = ((i >= 2 ? (float)f->w : 0.0f) - ox) * dot, y = (oy - (i == 1 || i == 2 ? (float)f->h : 0.0f)) * dot;

        for (j = 0; j < 3; j++) {
            to[i][j] = at[j] + right[j] * x + up[j] * y;
        }
    }
}

/* The picture of the round shadow; t->rgba NULL: there is none. */
static void round_picture(G3dTexture *t)
{
    BwArcFile arc;
    G3dTex0 tex;
    const u8 *block;
    u32 size = 0;
    long n;
    u8 *file;

    memset(t, 0, sizeof *t);
    if (bw_arc_open(&arc, GAME_FIELD_EFFECTS) != 0) {
        return;
    }
    n = ROUND_MEMBER < arc.count ? bw_arc_member_size(&arc, ROUND_MEMBER) : -1;
    file = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
    if (file != NULL && bw_arc_read_member(&arc, ROUND_MEMBER, file, (u32)n) == n
        && (block = g3d_container_block(file, (u32)n, "TEX0", &size)) != NULL && g3d_tex0_parse(&tex, block, size) == 0
        && g3d_tex0_decode(&tex, 0, t) != 0) {
        memset(t, 0, sizeof *t);
    }
    bw_arc_close(&arc);
    free(file);
}

/* A person at a place, the nth board of the picture (from 1). */
static void person(Shot *q, const WorldCardFigure *f, float x, float ground, float z, u32 nth, int near_)
{
    const float stand[3] = { x, ground, z + HERO_FORE };
    const u32 key[2] = { 0x8000u * nth, 0x1000u * nth };
    float to[4][3];

    if (f->rgba != NULL) {
        corners(to, f, stand, q->r, q->u, (float)f->w / 2.0f, (float)f->h, HERO_SIZE / (float)f->h);
        shot_quad(q, (const float (*)[3])to, f->rgba, (u32)f->w, (u32)f->h, 31u, 0u, key, G3D_TAG_BOARD | nth << G3D_TAG_NTH, near_);
    }
}

/* ... and the game's round shadow under them. */
static void round_under(Shot *q, const G3dTexture *t, float x, float ground, float z)
{
    const float x0 = x - ROUND_HALF, x1 = x + ROUND_HALF, z0 = z - ROUND_HALF, z1 = z + ROUND_HALF, y = ground + ROUND_OVER;
    const float flat[4][3] = { { x0, y, z1 }, { x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 } };

    if (t->rgba != NULL) {
        shot_quad(q, flat, t->rgba, t->width, t->height, ROUND_ALPHA, 2u, NULL, 0u, 0);
    }
}

static int field_shot(const WorldCard *k, const BmapScene *s, const StillPic *p, const float eye[3], const float at[3], float ground)
{
    Shot *q = shot_new(eye, at, FIELD_TAN, (float)p->w / (float)p->h);
    G3dTexture under = { 0 };
    int rc;

    if (q == NULL) {
        return -1;
    }
    shot_field(q, s);
    person(q, &k->hero, k->px, ground, k->pz, 1u, 1);
    if (s->outdoors) {
        G3dSun *l = &q->snap.sun;

        memcpy(l->eye, eye, sizeof l->eye);
        memcpy(l->target, at, sizeof l->target);
        shot_world(q, l->world);
        stands(s, l);
        sunlight(k, l, 0, 0.0f);
        shot_painted(q);
    }
    if (!q->snap.sun.valid && k->hero.rgba != NULL) {
        round_picture(&under);
        round_under(q, &under, k->px, ground, k->pz);
    }
    rc = taken(k, q, p);
    g3d_texture_free(&under);
    shot_free(q);
    return rc;
}

/* A figure in black. */
static unsigned char *outline(const WorldCardFigure *f)
{
    const size_t n = (size_t)f->w * (size_t)f->h;
    unsigned char *o = (unsigned char *)calloc(n, 4u);
    size_t i;

    for (i = 0; o != NULL && i < n; i++) {
        o[4u * i + 3u] = f->rgba[4u * i + 3u] >= 128 ? 255 : 0;
    }
    return o;
}

static int battle_shot(WorldCard *k, BmapScene *s, const StillPic *p, const float eye[3], const float at[3],
                       const float place[2][3], const float slot[2][3], float tan_half, u32 *gen)
{
    const WorldCardFigure *f[2] = { &k->foe, &k->own };
    unsigned char *black[2] = { NULL, NULL };
    Shot *q = shot_new(eye, at, tan_half, (float)p->w / (float)p->h);
    G3dSun *l;
    int i, j, rc;

    if (q == NULL) {
        return -1;
    }
    l = &q->snap.sun;
    shot_battle(q, s);
    if (gen != NULL && *gen != 0u) {
        q->snap.backdrop.scene_gen = *gen;      /* (the same map again: the renderer has it) */
    } else if (gen != NULL) {
        *gen = q->snap.backdrop.scene_gen;
    }
    if (s->outdoors) {
        memcpy(l->eye, eye, sizeof l->eye);
        memcpy(l->target, at, sizeof l->target);
        sunlight(k, l, 1, s->place_a);
    }
    for (i = 0; i < 2; i++) {
        const float dot = (i == 1 ? OWN_SIZE : 1.0f) * bmap_mon_size(slot[i]) * 2.0f * BATTLE_TAN / DS_ROWS;
        const u32 key[2] = { 0x8000u * (u32)(i + 1), 0x1000u * (u32)(i + 1) };
        float to[4][3], ox, oy;
        int x0, x1, y1;

        if (!figure_box(f[i], &x0, &x1, &y1)) {
            continue;
        }
        if (l->valid && f[i]->species != 0 && eidos_shade_picture != NULL) {
            (void)eidos_shade_picture((unsigned)f[i]->species, f[i]->back, f[i]->female, f[i]->tick, l->dir, l->strength, s->hour, k->glow - 1,
                                      &k->stop, f[i]->w, f[i]->h, f[i]->rgba);
        }
        ox = (float)(x0 + x1 + 1) / 2.0f;
        oy = (float)(f[i]->ground > 0 ? f[i]->ground : y1 + 1);
        shot_stands(q, place[i], key);
        corners(to, f[i], place[i], q->r, q->u, ox, oy, dot);
        shot_quad(q, (const float (*)[3])to, f[i]->rgba, (u32)f[i]->w, (u32)f[i]->h, 31u, 0u, key, 0u, 0);
        if (!l->valid && (black[i] = outline(f[i])) != NULL) {
            const float c = cosf(FLAT_TURN), sn = sinf(FLAT_TURN), rise = sinf(FLAT_LEAN), back = -cosf(FLAT_LEAN);
            const float right[3] = { c, sn * rise, sn * back }, up[3] = { -sn, c * rise, c * back };
            float foot[3];

            for (j = 0; j < 3; j++) {
                foot[j] = place[i][j] + k_flat_foot[j];
            }
            corners(to, f[i], foot, right, up, ox, oy, dot);
            shot_quad(q, (const float (*)[3])to, black[i], (u32)f[i]->w, (u32)f[i]->h, FLAT_ALPHA, 1u, NULL, 0u, 0);
        }
    }
    rc = taken(k, q, p);
    shot_free(q);
    free(black[0]);
    free(black[1]);
    return rc;
}

/* ------------------------------------------------------------------ */

static void field_picture(WorldCard *k, const BmapScene *s, const StillPic *p, float ground)
{
    const float at[3] = { k->px, ground + FIELD_LOOK, k->pz };
    const float eye[3] = { k->px, ground + FIELD_FAR * sinf(FIELD_DOWN), k->pz + FIELD_FAR * cosf(FIELD_DOWN) };
    StillCam c;
    float row, dot;

    if (!g3d_picture_can() || field_shot(k, s, p, eye, at, ground) != 0) {
        if (k->stop) {
            return;
        }
        sky(p);
        still_cam(&c, p, eye, at, FIELD_TAN);
        still_draw(s, &c, p, NULL, 1);
        if (k->hero.rgba != NULL) {
            world_card_hero(k, &row, &dot);
            row *= FINE;
            dot *= FINE;
            figure(p, &k->hero, (float)p->w / 2.0f, row, (float)k->hero.w / 2.0f, (float)k->hero.h / 2.0f, dot, 0.0f);
        }
    }
    k->field = brought_down(p);
}

/* As the renderer has it behind a window (engine/platform/plat_gl.c, one_blur): thirteen dots a 180th of the picture's
 * height apart, across and then down, and darker. */
#define BLUR_TAPS 6
#define BLUR_TINT 0.45f
static unsigned char *blurred(const unsigned char *from, int w, int h)
{
    const float step = (float)h / 180.0f;
    float weight[BLUR_TAPS + 1], all = 0.0f, part[2 * BLUR_TAPS + 1];
    int at[2 * BLUR_TAPS + 1], pass, x, y, i, j;
    unsigned char *half = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
    unsigned char *out = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);

    if (half == NULL || out == NULL) {
        free(half);
        free(out);
        return NULL;
    }
    for (i = 0; i <= BLUR_TAPS; i++) {
        weight[i] = expf(-(float)(i * i) / 18.0f);
        all += i == 0 ? weight[i] : 2.0f * weight[i];
    }
    for (i = 0; i <= 2 * BLUR_TAPS; i++) {
        const float d = (float)(i - BLUR_TAPS) * step;

        at[i] = (int)floorf(d);         /* between this dot and the next one */
        part[i] = d - floorf(d);
    }
    for (pass = 0; pass < 2; pass++) {
        const unsigned char *src = pass == 0 ? from : half;
        unsigned char *dst = pass == 0 ? half : out;
        const int n = pass == 0 ? w : h, stride = pass == 0 ? 4 : 4 * w;
        const float scale = (pass == 0 ? 1.0f : BLUR_TINT) / all;

        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                const int here = pass == 0 ? x : y;
                const unsigned char *line = pass == 0 ? src + 4 * y * w : src + 4 * x;
                float sum[3] = { 0.0f, 0.0f, 0.0f };

                for (i = 0; i <= 2 * BLUR_TAPS; i++) {
                    const int a = here + at[i] < 0 ? 0 : here + at[i] > n - 1 ? n - 1 : here + at[i];
                    const int b = here + at[i] + 1 < 0 ? 0 : here + at[i] + 1 > n - 1 ? n - 1 : here + at[i] + 1;
                    const float m = weight[i < BLUR_TAPS ? BLUR_TAPS - i : i - BLUR_TAPS];

                    for (j = 0; j < 3; j++) {
                        sum[j] += m * ((float)line[a * stride + j] * (1.0f - part[i]) + (float)line[b * stride + j] * part[i]);
                    }
                }
                for (j = 0; j < 3; j++) {
                    dst[4 * (y * w + x) + j] = (unsigned char)(sum[j] * scale + 0.5f);
                }
                dst[4 * (y * w + x) + 3] = 255;
            }
        }
    }
    free(half);
    return out;
}

/* The map placed for the battle, and its camera and the two places (the foe's, the own). */
static void battle_place(const WorldCard *k, BmapScene *s, float eye[3], float at[3], float place[2][3], const float slot[2][3])
{
    const unsigned facing = (unsigned)(k->facing * 65536 / 360) & 0xFFFFu;
    const int row = bmap_spots_find(k->zone, 0, k->px, k->pz);
    BmapPlaceSpec sp;

    bmap_spots_spec(row >= 0 ? bmap_spots_get(row) : NULL, k->px, k->pz, facing, &sp);
    sp.doubles = 0;
    bmap_place_spec(s, &sp);
    if ((s->bound = (float (*)[4])malloc((s->nd > 0u ? s->nd : 1u) * sizeof *s->bound)) != NULL) {
        bmap_draw_bounds(s, s->bound);  /* (else the renderer makes them, in one of the game's frames) */
        s->n_bound = s->nd;
    }
    memcpy(eye, k_menu_eye, sizeof k_menu_eye);
    memcpy(at, k_menu_target, sizeof k_menu_target);
    bmap_battle_camera(eye, at, s);
    memcpy(place, slot, 2u * sizeof place[0]);
    place[0][1] += s->foe_dy;
    place[0][2] -= s->foe_dz;
}

static const float k_slot[2][3] = { { FOE_X, STILL_GROUND, FOE_Z }, { OWN_X, STILL_GROUND, OWN_Z } };

static void battle_picture(WorldCard *k, BmapScene *s, const StillPic *p)
{
    const float (*const slot)[3] = k_slot;
    StillCam c;
    StillOut out;
    float eye[3], at[3], place[2][3];       /* the foe, the own */

    battle_place(k, s, eye, at, place, slot);
    if (!g3d_picture_can() || battle_shot(k, s, p, eye, at, (const float (*)[3])place, slot, BATTLE_TAN, NULL) != 0) {
        if (k->stop) {
            return;
        }
        sky(p);
        still_cam(&c, p, eye, at, BATTLE_TAN);
        still_out(&out, s, eye, 0);
        still_draw(s, &c, p, &out, 1);
        battler(p, &c, &k->foe, place[0], slot[0], 1.0f);
        battler(p, &c, &k->own, place[1], slot[1], OWN_SIZE);
    }
    k->battle = brought_down(p);
}

int world_card_draw(WorldCard *k)
{
    BmapScene *base = (BmapScene *)calloc(1, sizeof *base), *s = (BmapScene *)calloc(1, sizeof *s);
    const int fw = (k->w + 2 * k->side) * FINE, h = k->h * FINE;
    StillPic p = { fw, h, NULL, NULL, NULL };
    float y = 0.0f;
    int rc = -1;

    p.z = (float *)malloc((size_t)fw * (size_t)h * sizeof *p.z);
    p.rgb = (unsigned char *)malloc((size_t)fw * (size_t)h * 3u);
    if (base != NULL && s != NULL && p.z != NULL && p.rgb != NULL && !k->stop) {
        bmap_live_set(0xFFFFFFFFu, NULL, 0);
        bmap_set_wfbc(NULL);
        bmap_set_field_matrix(NULL);
        bmap_set_rider(0.0f, 0.0f, 0.0f, 0);
        bmap_set_weather(-1);
        if (bmap_build(base, k->zone, k->px, k->pz, k->season, k->hour, 30) == 0) {
            if (bmap_tile_height(base, k->px, k->pz, &y)) {
                bmap_set_ref(base, y);
            }
            if (!k->stop && g3d_picture_can()) {
                bmap_scene_mips(base);
            }
            if (!k->stop) {
                field_picture(k, base, &p, y);
            }
            if (!k->stop && k->want_blurred && k->field != NULL) {
                k->blurred = blurred(k->field, k->w + 2 * k->side, k->h);
            }
            bmap_take(s, base);
            if (!k->stop) {
                p.w = k->w * FINE;
                battle_picture(k, s, &p);
            }
            bmap_free(s);
            rc = k->field != NULL && k->battle != NULL && (!k->want_blurred || k->blurred != NULL) ? 0 : -1;
        }
        bmap_free(base);
    }
    free(p.z);
    free(p.rgb);
    free(base);
    free(s);
    return rc;
}

/* ------------------------------------------------------------------ */
/* The shadow page                                                     */
/* ------------------------------------------------------------------ */

#define NIGHT 23
#define LAMP_ROOM 1.28f                 /* the picture of the one with the flame is so much higher than it */

/* One battle at the placed scene: the figures' own dots stay as they are. */
static unsigned char *battle_view(const WorldCard *of, BmapScene *s, const StillPic *p, const float eye[3], const float at[3],
                                  const float place[2][3], float tan_half, u32 *gen)
{
    WorldCard k = *of;
    unsigned char *out = NULL;
    WorldCardFigure *const f[2] = { &k.foe, &k.own };
    int i;

    for (i = 0; i < 2; i++) {
        const size_t n = (size_t)f[i]->w * (size_t)f[i]->h * 4u;
        unsigned char *dots = f[i]->rgba != NULL ? (unsigned char *)malloc(n) : NULL;

        if (dots != NULL) {
            memcpy(dots, f[i]->rgba, n);
        }
        f[i]->rgba = dots;
    }
    if (battle_shot(&k, s, p, eye, at, place, k_slot, tan_half, gen) == 0) {
        out = brought_down(p);
    }
    free(k.foe.rgba);
    free(k.own.rgba);
    return out;
}

static int all_of(unsigned char *const *p, int n)
{
    int i;

    for (i = 0; i < n && p[i] != NULL; i++) {
    }
    return i == n;
}

/* The place of the battles, at `hour`.  `base` goes last: the pictures are its. */
typedef struct { BmapScene base, s; } FightMap;
static void fight_free(FightMap *m)
{
    if (m != NULL) {
        bmap_free(&m->s);
        bmap_free(&m->base);
        free(m);
    }
}

static FightMap *fight_map(const WorldLight *k, unsigned zone, float x, float z, int hour)
{
    FightMap *m = k->stop ? NULL : (FightMap *)calloc(1, sizeof *m);
    float y = 0.0f;

    if (m == NULL || bmap_build(&m->base, zone, x, z, k->season, hour, 30) != 0) {
        free(m);
        return NULL;
    }
    if (bmap_tile_height(&m->base, x, z, &y)) {
        bmap_set_ref(&m->base, y);
    }
    bmap_scene_mips(&m->base);
    bmap_take(&m->s, &m->base);
    return m;
}

static void battle_made(WorldLight *k, const WorldCard *of, const StillPic *p, int n)
{
    const WorldFight *const w = &k->fight[n];
    FightMap *m = fight_map(k, w->zone, w->x, w->z, of->hour);
    WorldCard c = *of;
    unsigned char *out[WORLD_LOOKS] = { NULL };
    float eye[3], at[3], place[2][3];
    u32 gen = 0u;
    int i;

    c.zone = w->zone;
    c.px = w->x;
    c.pz = w->z;
    c.facing = w->facing;
    c.own = w->own;
    c.foe = w->foe;
    c.sun = w->sun;
    if (m != NULL) {
        battle_place(&c, &m->s, eye, at, place, k_slot);
    }
    for (i = 0; i < WORLD_LOOKS && m != NULL && !k->stop; i++) {
        c.shadows = 1 + i;
        out[i] = battle_view(&c, &m->s, p, eye, at, (const float (*)[3])place, BATTLE_TAN, &gen);
    }
    fight_free(m);
    bw_shared_lock();
    if (all_of(out, WORLD_LOOKS)) {             /* (one that cannot be made is left out) */
        memcpy(k->battle[k->battles++], out, sizeof out);
        memset(out, 0, sizeof out);
    }
    bw_shared_unlock();
    for (i = 0; i < WORLD_LOOKS; i++) {
        free(out[i]);
    }
}

/* The first and the last row of a figure's dots. */
static int rows_of(const WorldCardFigure *f, int *top, int *end)
{
    int i, n = f->rgba != NULL ? f->w * f->h : 0;

    *top = f->h;
    *end = 0;
    for (i = 0; i < n; i++) {
        if (f->rgba[4 * i + 3] >= 128) {
            *top = i / f->w < *top ? i / f->w : *top;
            *end = i / f->w + 1;
        }
    }
    return *end > *top;
}

/* One with a flame, in its place at night, as large as the picture has room for. */
static void glow_made(WorldLight *k, const WorldCard *of, StillPic *p, int n)
{
    const WorldFight *const w = &k->lamp[n];
    FightMap *m = fight_map(k, w->zone, w->x, w->z, NIGHT);
    unsigned char *out[2] = { NULL, NULL };
    WorldCard c = *of;
    float eye[3], at[3], place[2][3];
    u32 gen = 0u;
    int i, top, end;

    p->w = k->glow_w * FINE;
    p->h = k->glow_h * FINE;
    c.zone = w->zone;
    c.px = w->x;
    c.pz = w->z;
    c.facing = w->facing;
    c.sun = 0.0f;
    c.shadows = 1;
    c.foe = w->foe;
    memset(&c.own, 0, sizeof c.own);
    if (m != NULL && rows_of(&c.foe, &top, &end)) {
        const float dot = bmap_mon_size(k_slot[0]) * 2.0f * BATTLE_TAN / DS_ROWS, tall = (float)(end - top) * dot;
        float d[3], far_;

        c.hour = NIGHT;
        battle_place(&c, &m->s, eye, at, place, k_slot);
        memcpy(at, place[0], sizeof at);
        at[1] += tall * 0.53f + (c.foe.ground > 0 ? (float)(c.foe.ground - end) * dot : 0.0f);
        for (i = 0; i < 3; i++) {
            d[i] = eye[i] - at[i];
        }
        far_ = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (i = 0; i < 2 && !k->stop; i++) {
            c.glow = i == 0 ? 1 : 3;
            out[i] = battle_view(&c, &m->s, p, eye, at, (const float (*)[3])place, tall * LAMP_ROOM / (2.0f * far_), &gen);
        }
    }
    fight_free(m);
    bw_shared_lock();
    if (all_of(out, 2)) {
        memcpy(k->glow[k->glows++], out, sizeof out);
        memset(out, 0, sizeof out);
    }
    bw_shared_unlock();
    free(out[0]);
    free(out[1]);
    p->w = k->w * FINE;
    p->h = k->h * FINE;
}

/* The next three of the sun's way.  0, or -1. */
static int light_step(WorldLight *k, WorldCard *c, Shot *q[WORLD_LOOKS], const StillPic *p, int step)
{
    unsigned char *out[WORLD_LOOKS] = { NULL };
    int i, n;

    c->sun = k->from + (k->to - k->from) * (float)step / (float)(k->steps > 1 ? k->steps - 1 : 1);
    for (i = 0; i < WORLD_LOOKS && !k->stop; i++) {
        c->shadows = 1 + i;
        sunlight(c, &q[i]->snap.sun, 0, 0.0f);
        if (k->made == 0) {
            shot_painted(q[i]);         /* (once: the sky is clear all day) */
        }
        if (taken(c, q[i], p) == 0) {
            out[i] = brought_down(p);
        }
    }
    if (!all_of(out, WORLD_LOOKS)) {
        for (i = 0; i < WORLD_LOOKS; i++) {
            free(out[i]);
        }
        return -1;
    }
    bw_shared_lock();
    n = (k->made + 1) % WORLD_KEPT;     /* (the page shows the last two it took) */
    for (i = 0; i < WORLD_LOOKS; i++) {
        unsigned char *const old = k->field[n][i];

        k->field[n][i] = out[i];
        out[i] = old;
    }
    k->step = step;
    k->made++;
    bw_shared_unlock();
    for (i = 0; i < WORLD_LOOKS; i++) {
        free(out[i]);
    }
    return 0;
}

/* Until the page has taken the newest three (and, after the last of them, asks for the morning).  The next step. */
static int light_wait(WorldLight *k, int step)
{
    int go = 0;

    while (!go && !k->stop) {
        bw_shared_lock();
        go = k->taken == k->made && (step + 1 < k->steps || k->again);
        if (go && k->again) {
            k->again = 0;
            step = -1;
        }
        bw_shared_unlock();
        if (!go) {
            bw_beside_nap(4);
        }
    }
    return step + 1;
}

int world_light_run(WorldLight *k)
{
    BmapScene *base = (BmapScene *)calloc(1, sizeof *base);
    StillPic p = { k->w * FINE, k->h * FINE, NULL, NULL, NULL };
    const size_t dots = (size_t)(k->w * k->h > k->glow_w * k->glow_h ? k->w * k->h : k->glow_w * k->glow_h) * FINE * FINE;
    Shot *q[WORLD_LOOKS] = { NULL };
    G3dTexture under = { 0 };
    WorldCard c;
    float y = 0.0f, oy = 0.0f;
    int i, step, rc = -1;

    memset(&c, 0, sizeof c);
    c.zone = k->zone;
    c.season = k->season;
    c.hour = 12;
    p.rgb = (unsigned char *)malloc(dots * 3u);
    if (base == NULL || p.rgb == NULL || !g3d_picture_can() || k->stop) {
        goto out;
    }
    bmap_live_set(0xFFFFFFFFu, NULL, 0);
    bmap_set_wfbc(NULL);
    bmap_set_field_matrix(NULL);
    bmap_set_rider(0.0f, 0.0f, 0.0f, 0);
    bmap_set_weather(-1);
    if (bmap_build(base, k->zone, k->px, k->pz, k->season, c.hour, 30) != 0) {
        goto out;
    }
    if (bmap_tile_height(base, k->px, k->pz, &y)) {
        bmap_set_ref(base, y);
    }
    if (!bmap_tile_height(base, k->other_x, k->other_z, &oy)) {
        oy = y;
    }
    bmap_scene_mips(base);
    round_picture(&under);
    {
        const float at[3] = { (k->px + k->other_x) / 2.0f, y + FIELD_LOOK, (k->pz + k->other_z) / 2.0f };
        const float eye[3] = { at[0], y + FIELD_FAR * sinf(FIELD_DOWN), at[2] + FIELD_FAR * cosf(FIELD_DOWN) };

        for (i = 0; i < WORLD_LOOKS && !k->stop; i++) {
            q[i] = shot_new(eye, at, FIELD_TAN * k->tall, (float)k->w / (float)k->h);
            if (q[i] == NULL) {
                goto done;
            }
            shot_field(q[i], base);
            person(q[i], &k->hero, k->px, y, k->pz, 1u, 0);
            person(q[i], &k->other, k->other_x, oy, k->other_z, 2u, 0);
            if (base->outdoors) {
                G3dSun *l = &q[i]->snap.sun;

                memcpy(l->eye, eye, sizeof l->eye);
                memcpy(l->target, at, sizeof l->target);
                shot_world(q[i], l->world);
                stands(base, l);
            }
            if (i == 2) {
                round_under(q[i], &under, k->px, y, k->pz);
                round_under(q[i], &under, k->other_x, oy, k->other_z);
            }
        }
    }
    if (k->stop || light_step(k, &c, q, &p, 0) != 0) {
        goto done;
    }
    rc = 0;
    /* (the pictures of the field's shots are its map's: that one stays to the end) */
    for (i = 0; i < WORLD_FIGHTS || i < WORLD_LAMPS; i++) {
        if (i < k->n_fight && !k->stop) {
            battle_made(k, &c, &p, i);
        }
        if (i < k->n_lamp && !k->stop && eidos_shade_picture != NULL) {
            glow_made(k, &c, &p, i);
        }
    }
    for (step = light_wait(k, 0); !k->stop; step = light_wait(k, step)) {
        if (light_step(k, &c, q, &p, step) != 0) {
            break;
        }
    }
done:
    for (i = 0; i < WORLD_LOOKS; i++) {
        shot_free(q[i]);
    }
    bmap_free(base);
out:
    g3d_texture_free(&under);
    free(p.rgb);
    free(base);
    return rc;
}

void world_light_free(WorldLight *k)
{
    int i, j;

    free(k->hero.rgba);
    free(k->other.rgba);
    for (i = 0; i < WORLD_FIGHTS; i++) {
        free(k->fight[i].own.rgba);
        free(k->fight[i].foe.rgba);
        for (j = 0; j < WORLD_LOOKS; j++) {
            free(k->battle[i][j]);
        }
    }
    for (i = 0; i < WORLD_LAMPS; i++) {
        free(k->lamp[i].foe.rgba);
        free(k->glow[i][0]);
        free(k->glow[i][1]);
    }
    for (i = 0; i < WORLD_LOOKS * WORLD_KEPT; i++) {
        free(k->field[i / WORLD_LOOKS][i % WORLD_LOOKS]);
    }
}

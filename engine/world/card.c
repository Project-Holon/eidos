/*
 * engine/world/card.c -- a place's field and its battle, each as one small
 * still picture (card.h).
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bmap.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "card.h"
#include "still.h"

#define FINE 2                          /* drawn at twice the size, then brought down */
#define DS_ROWS 192.0f

/* The field's usual camera (its record: distance 237, 53.2 degrees down, 20 degrees from the middle to the top). */
#define FIELD_FAR  237.0f
#define FIELD_DOWN 0.9288f
#define FIELD_TAN  0.36397f

#define HERO_UP    9.5f                 /* its picture stands on its place, dots of the DS */

#define BATTLE_TAN 0.231f               /* the battle's 13 degrees */
#define OWN_X 0.5f
#define OWN_Z 7.0f
#define FOE_X 0.3f
#define FOE_Z (-10.0f)
#define OWN_SIZE 2.0f                   /* the game draws the player's Pokemon at twice its dots */

/* Where the camera rests while the command menu is open (both pairs of games). */
static const float k_menu_eye[3] = { 5.7f, 5.2f, 17.3f };
static const float k_menu_target[3] = { -1.0f, 1.1f, 0.0f };

void world_card_hero(const WorldCard *k, float *row, float *dot)
{
    *row = (float)k->h / 2.0f - HERO_UP * (float)k->h / DS_ROWS;
    *dot = (float)k->h / DS_ROWS;
}

static void ground_shade(const StillPic *p, float cx, float cy, float rx, float ry)
{
    int x, y, i;

    for (y = (int)(cy - ry); y <= (int)(cy + ry); y++) {
        for (x = (int)(cx - rx); x <= (int)(cx + rx); x++) {
            const float dx = ((float)x + 0.5f - cx) / rx, dy = ((float)y + 0.5f - cy) / ry, d = dx * dx + dy * dy;

            if (x < 0 || y < 0 || x >= p->w || y >= p->h || d >= 1.0f) {
                continue;
            }
            for (i = 0; i < 3; i++) {
                unsigned char *o = &p->rgb[3 * (y * p->w + x) + i];

                *o = (unsigned char)((float)*o * (d < 0.6f ? 0.62f : 0.62f + 0.38f * (d - 0.6f) / 0.4f));
            }
        }
    }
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

/* A Pokemon that stands at `at`, in the size the battle gives it (bmap_mon_size). */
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
    ground_shade(p, x, y - 1.5f * dot, (float)(x1 - x0) * 0.52f * dot, (float)(x1 - x0) * 0.16f * dot);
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

static void field_picture(WorldCard *k, const BmapScene *s, const StillPic *p, float ground)
{
    const float at[3] = { k->px, ground, k->pz };
    const float eye[3] = { at[0], at[1] + FIELD_FAR * sinf(FIELD_DOWN), at[2] + FIELD_FAR * cosf(FIELD_DOWN) };
    StillCam c;
    float row, dot;

    sky(p);
    still_cam(&c, p, eye, at, FIELD_TAN);
    still_draw(s, &c, p, NULL, 1);
    if (k->hero.rgba != NULL) {
        world_card_hero(k, &row, &dot);
        row *= FINE;
        dot *= FINE;
        ground_shade(p, (float)p->w / 2.0f, row + 13.0f * dot, 7.0f * dot, 3.0f * dot);
        figure(p, &k->hero, (float)p->w / 2.0f, row, (float)k->hero.w / 2.0f, (float)k->hero.h / 2.0f, dot, 0.0f);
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

static void battle_picture(WorldCard *k, BmapScene *s, const StillPic *p)
{
    const unsigned facing = (unsigned)(k->facing * 65536 / 360) & 0xFFFFu;
    const int row = bmap_spots_find(k->zone, 0, k->px, k->pz);
    const float own[3] = { OWN_X, STILL_GROUND, OWN_Z }, slot[3] = { FOE_X, STILL_GROUND, FOE_Z };
    BmapPlaceSpec sp;
    StillCam c;
    StillOut out;
    float eye[3], at[3], foe[3];

    bmap_spots_spec(row >= 0 ? bmap_spots_get(row) : NULL, k->px, k->pz, facing, &sp);
    sp.doubles = 0;
    bmap_place_spec(s, &sp);
    memcpy(eye, k_menu_eye, sizeof eye);
    memcpy(at, k_menu_target, sizeof at);
    bmap_battle_camera(eye, at, s);
    foe[0] = FOE_X;
    foe[1] = STILL_GROUND + s->foe_dy;
    foe[2] = FOE_Z - s->foe_dz;
    sky(p);
    still_cam(&c, p, eye, at, BATTLE_TAN);
    still_out(&out, s, eye, 0);
    still_draw(s, &c, p, &out, 1);
    battler(p, &c, &k->foe, foe, slot, 1.0f);
    battler(p, &c, &k->own, own, own, OWN_SIZE);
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
        if (bmap_build(base, k->zone, k->px, k->pz, k->season, k->hour, 0) == 0) {
            if (bmap_tile_height(base, k->px, k->pz, &y)) {
                bmap_set_ref(base, y);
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

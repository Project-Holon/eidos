/*
 * engine/world/shade/reader.c -- a finished sheet, drawn: the sprite's own palette in light and shade.
 *
 * The colours are the palette's (a shiny one's, a faded one's, a player's look), so nothing here depends on which they
 * are.  The hour's colour comes from the map the sprite stands on (engine/world/map/light.c).
 */

#include <math.h>
#include <string.h>

#include "shade.h"

typedef struct Look { float col[3], lit[3], half[3], dark[3]; } Look;

/* A pen in one row of the palette. */
static void look_of(const ShadePen *p, const ShadeLight *l, const u16 *pal, Look *o)
{
    static const float k_deep[3] = { 0.82f, 0.82f, 0.86f }, k_line[3] = { 0.8f, 0.8f, 0.84f };
    const float share = fminf(1.0f, 0.5f + 0.7f * l->strength);
    int c;

    for (c = 0; c < 3; c++) {
        const float lit = (float)(pal[p->lit] >> (c * 5) & 31u) * 255.0f / 31.0f;
        const float drawn = (float)(pal[p->dark] >> (c * 5) & 31u) * 255.0f / 31.0f;
        const float dark = lit + (drawn - lit) * share;
        float v = lit;

        switch (p->how) {
        case SHADE_HALF:
            v = (lit + dark) / 2.0f;
            break;
        case SHADE_DARK:
            v = dark;
            break;
        case SHADE_DEEP:
            v = dark * k_deep[c];
            break;
        case SHADE_LINE:
            v = lit * k_line[c];
            break;
        default:
            break;
        }
        o->lit[c] = lit;
        o->half[c] = (lit + dark) / 2.0f;
        o->dark[c] = dark;
        if (p->light < SHADE_OF_ITS_OWN) {
            v *= l->hour[p->light][c];
        }
        o->col[c] = fminf(255.0f, floorf(v + 0.5f));
    }
}

/* A lit colour `now` with the flame's light on it: it fills in what the hour takes away. */
static float lamp(float now, float own, float hue, float t)
{
    const float full = own + 18.0f * hue * (1.0f - fminf(own / 110.0f, 1.0f));

    return now + fmaxf(0.0f, full - now) * fminf(hue * t, 1.0f);
}

/* The flame on a texel, `reach` of whose rings light it in full: there the shade takes the lit tone, with the flame's own
 * colour a little on both.  In the next two rings the deepest shade is only as dark as the middle one.  So the sun's edges
 * end where they meet a ring, and no two tones lie side by side that are not neighbours.  now: 1 the flame is all there. */
static void lamp_on(const ShadePen *p, const Look *k, const ShadeLight *l, const float hue[3], u32 glow, int reach,
                    float now, u8 *out)
{
    const int ring = (int)(glow & (SHADE_GLOW_HALF - 1u));
    const int full = ring > SHADE_GLOW_RINGS - reach, some = ring > SHADE_GLOW_RINGS - 2 - reach;
    int c;

    for (c = 0; c < 3; c++) {
        float o = k->col[c];

        if (full && (p->how != SHADE_LINE || p->light != SHADE_IN_LIGHT)) {
            const float beside = (glow & SHADE_GLOW_HALF ? k->half[c] : k->lit[c]) * l->hour[SHADE_IN_LIGHT][c];

            o += (lamp(fminf(255.0f, floorf(beside + 0.5f)), k->lit[c], hue[c], 0.12f * (float)reach) - o) * now;
        } else if (some && p->how == SHADE_DEEP) {
            o += (fminf(255.0f, floorf(k->dark[c] * l->hour[p->light][c] + 0.5f)) - o) * now;
        }
        out[c] = (u8)(fminf(255.0f, fmaxf(0.0f, o)) + 0.5f);
    }
}

unsigned shade_flame_level(const ShadeSheet *s, u32 flame)
{
    const u32 v = s->glow_most != 0u ? (flame * 4u + s->glow_most / 2u) / s->glow_most : 0u;

    return v < 4u ? v : 4u;
}

/* ---- a Pokemon, by the numbers for any place of the sun (sun_sheet.h) ---- */

/* A dot between light and shade has the middle of the two hour colours.  One with the same colour at every sun (a line, an
 * eye) has the light's. */
static float hour_at(const ShadeLight *l, int tone, int c)
{
    return tone == SUN_SHADE ? l->hour[1][c] : tone == SUN_BETWEEN ? (l->hour[0][c] + l->hour[1][c]) / 2.0f : l->hour[0][c];
}

/* The flame's light, as lamp_on: the shade of its rings takes the lit tone, and in the next two rings the middle one. */
static void sun_lamp(const ShadeSheet *s, const ShadeLight *l, const u8 (*col)[3], int pen, u32 glow, int reach, float now, u8 *out)
{
    const int ring = (int)(glow & (SHADE_GLOW_HALF - 1u)), tone = s->sun_tone[pen];
    const int full = ring > SHADE_GLOW_RINGS - reach, some = ring > SHADE_GLOW_RINGS - 2 - reach;
    const u8 *const lit = tone == SUN_FIXED ? col[pen] : col[sun_as(pen, SUN_LIT)];
    const u8 *const half = tone == SUN_FIXED ? col[pen] : col[sun_as(pen, SUN_BETWEEN)];
    int c;

    for (c = 0; c < 3; c++) {
        float o = out[c];

        if (full) {
            const float beside = (float)(glow & SHADE_GLOW_HALF ? half : lit)[c] * l->hour[0][c];

            o += (lamp(fminf(255.0f, floorf(beside + 0.5f)), (float)lit[c], s->hue[c], 0.12f * (float)reach) - o) * now;
        } else if (some && tone == SUN_SHADE) {
            o += (fminf(255.0f, floorf((float)half[c] * hour_at(l, SUN_BETWEEN, c) + 0.5f)) - o) * now;
        }
        out[c] = (u8)(fminf(255.0f, fmaxf(0.0f, o)) + 0.5f);
    }
}

static void sun_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, int reach, float now, u8 *rgba)
{
    u8 own[16][3], col[SUN_NONE][3], have[SUN_NONE];
    u32 i;
    int c;

    for (i = 0; i < 16u; i++) {
        for (c = 0; c < 3; c++) {
            own[i][c] = (u8)((float)(pal[i] >> (c * 5) & 31u) * 255.0f / 31.0f + 0.5f);
        }
    }
    memset(have, 0, sizeof have);
    for (i = 0; i < SHADE_TEXELS; i++) {
        const u32 slot = texels[i >> 1] >> ((i & 1u) * 4u) & 15u;
        const int pen = s->sun[i], itself = s->pen[s->at[i]].light == SHADE_OF_ITS_OWN;
        const u8 *v = own[slot];
        int tone = SUN_FIXED;

        if (slot == 0u) {
            continue;
        }
        if (pen != SUN_NONE) {
            const int first = pen - pen % 3;

            if (!have[first]) {
                have[first] = 1;
                for (c = 0; c < 3; c++) {
                    sun_colour(&s->sun_pen[first + c], (const uint8_t (*)[3])own, col[first + c]);
                }
            }
            v = col[pen];
            tone = s->sun_tone[pen];
        }
        for (c = 0; c < 3; c++) {
            rgba[4u * i + (u32)c] = itself ? v[c] : (u8)fminf(255.0f, floorf((float)v[c] * hour_at(l, tone, c) + 0.5f));
        }
        if (reach > 0 && now > 0.0f && pen != SUN_NONE && s->glow[i] != 0u && s->glow[i] != 255u && !itself) {
            sun_lamp(s, l, (const u8 (*)[3])col, pen, s->glow[i], reach, now, rgba + 4u * i);
        }
    }
}

void shade_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, const u8 *row, u32 flame, u8 *rgba)
{
    Look look[SHADE_ROWS][256];
    u8 have[SHADE_ROWS];
    const float far_ = l->dark * l->glow, now = fminf(1.0f, sqrtf((float)shade_flame_level(s, flame) / 4.0f) * 1.3f);
    const int reach = far_ >= 0.55f ? 3 : far_ >= 0.3f ? 2 : far_ >= 0.1f ? 1 : 0;
    u32 i, k;

    if (s->sun_pen != NULL) {
        sun_paint(s, l, texels, pal, reach, now, rgba);
        return;
    }
    memset(have, 0, sizeof have);
    for (i = 0; i < SHADE_TEXELS; i++) {
        const u32 r = row != NULL ? row[i] & (SHADE_ROWS - 1u) : 0u;
        const ShadePen *p = &s->pen[s->at[i]];
        const Look *q = &look[r][s->at[i]];

        if ((texels[i >> 1] >> ((i & 1u) * 4u) & 15u) == 0u) {
            continue;
        }
        if (!have[r]) {
            have[r] = 1;
            for (k = 0; k < s->n_pens; k++) {
                look_of(&s->pen[k], l, pal + 16u * r, &look[r][k]);
            }
        }
        if (reach > 0 && now > 0.0f && s->glow[i] != 0u && s->glow[i] != 255u && p->light < SHADE_OF_ITS_OWN) {
            lamp_on(p, q, l, s->hue, s->glow[i], reach, now, rgba + 4u * i);
        } else {
            for (k = 0; k < 3u; k++) {
                rgba[4u * i + k] = (u8)q->col[k];
            }
        }
    }
}

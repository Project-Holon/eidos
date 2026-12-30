/*
 * engine/world/shade/reader.c -- a finished sheet, drawn: the sprite's own palette in light and shade.
 *
 * The colours are the palette's (a shiny one's, a faded one's, a player's look), so nothing here depends on which they
 * are.  The hour's colour comes from the map the sprite stands on (engine/world/map/light.c).
 */

#include <math.h>
#include <string.h>

#include "shade.h"

typedef struct Look { float col[3], own[3], lit[3], half[3]; } Look;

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
        o->own[c] = p->how == SHADE_LINE ? v : lit;
        o->lit[c] = lit;
        o->half[c] = (lit + dark) / 2.0f;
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

/* The flame on a texel.  Where the sun's light falls too it only warms it.  On its side of the edge it lifts the shade:
 * the texel looks as a lit one beside it does, so that no edge of the sun's stays there.  now: how strong it burns. */
static void lamp_on(const ShadePen *p, const Look *k, const ShadeLight *l, const float hue[3], u32 glow, float now, u8 *out)
{
    const u32 v = glow & (SHADE_GLOW_HALF - 1u);
    const float t = (float)v / 255.0f * now * 0.9f, fill = fminf(1.0f, (float)SHADE_GLOW_FULL / 255.0f * now * 3.2f);
    int c;

    for (c = 0; c < 3; c++) {
        float o = k->col[c];

        if (p->light == SHADE_IN_LIGHT) {
            o = lamp(o, k->own[c], hue[c], t);
        } else if (v >= SHADE_GLOW_EDGE) {
            const float beside = (glow & SHADE_GLOW_HALF ? k->half[c] : k->lit[c]) * l->hour[SHADE_IN_LIGHT][c];

            o += (lamp(fminf(255.0f, floorf(beside + 0.5f)), k->lit[c], hue[c], t) - o) * fill;
        }
        out[c] = (u8)(fminf(255.0f, fmaxf(0.0f, o)) + 0.5f);
    }
}

unsigned shade_flame_level(const ShadeSheet *s, u32 flame)
{
    const u32 v = s->glow_most != 0u ? (flame * 4u + s->glow_most / 2u) / s->glow_most : 0u;

    return v < 4u ? v : 4u;
}

void shade_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, const u8 *row, u32 flame, u8 *rgba)
{
    Look look[SHADE_ROWS][256];
    u8 have[SHADE_ROWS];
    const float now = sqrtf((float)shade_flame_level(s, flame) / 4.0f) * l->dark / 0.32f * l->glow;
    u32 i, k;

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
        if (now > 0.0f && s->glow[i] != 0u && s->glow[i] != 255u && p->light < SHADE_OF_ITS_OWN) {
            lamp_on(p, q, l, s->hue, s->glow[i], now, rgba + 4u * i);
        } else {
            for (k = 0; k < 3u; k++) {
                rgba[4u * i + k] = (u8)q->col[k];
            }
        }
    }
}

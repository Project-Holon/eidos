/*
 * engine/world/shade/reader.c -- a finished sheet, drawn: the sprite's own palette in light and shade.
 *
 * The colours are the palette's (a shiny one's, a faded one's, a player's look), so nothing here depends on which they
 * are.  The hour's colour comes from the map the sprite stands on (engine/world/map/light.c).
 */

#include <math.h>
#include <string.h>

#include "shade.h"

typedef struct Look { float col[3], own[3]; } Look;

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
        if (p->light < SHADE_OF_ITS_OWN) {
            v *= l->hour[p->light][c];
        }
        o->col[c] = fminf(255.0f, floorf(v + 0.5f));
    }
}

/* The flame fills in the light that is missing: next to nothing where light already falls, much in the shade, and never
 * less than before.  `t`: how strong it is here. */
static void lamp(const ShadePen *p, const Look *k, const ShadeLight *l, const float hue[3], float t, u8 *out)
{
    static const float k_luma[3] = { 0.2126f, 0.7152f, 0.0722f };
    const int shade = p->light == SHADE_IN_SHADE;
    float o[3], y = 0.0f, lit = 0.0f, most;
    int c;

    t *= shade ? 3.2f : 0.9f;
    for (c = 0; c < 3; c++) {
        const float now = k->col[c], own = k->own[c];
        const float full = own + 45.0f * hue[c] * (1.0f - fminf(own / 110.0f, 1.0f)) * (shade ? 1.0f : 0.4f);
        const float beside = own * l->hour[SHADE_IN_LIGHT][c];

        o[c] = now + fmaxf(0.0f, full - now) * fminf(hue[c] * t, 1.0f);
        y += o[c] * k_luma[c];
        lit += (beside + fmaxf(0.0f, full - beside) * fminf(hue[c] * t * 0.28f, 1.0f)) * k_luma[c];
    }
    /* the shade never gets brighter than the lit side beside it */
    most = shade && y > lit * 0.96f ? lit * 0.96f / y : 1.0f;
    for (c = 0; c < 3; c++) {
        out[c] = (u8)fminf(255.0f, fmaxf(k->col[c], o[c] * most) + 0.5f);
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
            lamp(p, q, l, s->hue, (float)s->glow[i] / 255.0f * now, rgba + 4u * i);
        } else {
            for (k = 0; k < 3u; k++) {
                rgba[4u * i + k] = (u8)q->col[k];
            }
        }
    }
}

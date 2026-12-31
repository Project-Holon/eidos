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

unsigned shade_flame_level(const ShadeSheet *s, u32 flame)
{
    const u32 v = s->glow_most != 0u ? (flame * 4u + s->glow_most / 2u) / s->glow_most : 0u;

    return v < 4u ? v : 4u;
}

/* ---- a Pokemon, by the numbers for any place of the sun (sun_sheet.h) ---- */

#define FADES  0.6f
#define SHEEN  28.0f            /* even black fur throws some light back, of 255 */
#define STEPS  12.0f            /* of the flame's light */
#define BRIGHT 2.4f             /* beside a full flame in the dark, setting 1 */

/* A dot between light and shade has the middle of the two hour colours.  One with the same colour at every sun (a line, an
 * eye) has the light's. */
static float hour_at(const ShadeLight *l, int tone, int c)
{
    return tone == SUN_SHADE ? l->hour[1][c] : tone == SUN_BETWEEN ? (l->hour[0][c] + l->hour[1][c]) / 2.0f : l->hour[0][c];
}

/* The flame's light comes on top of the moon's: both fall on the dot's own colour, each in its own.  The sum keeps its hue:
 * the nearer it comes to the brightest a colour can be, the less each further light adds, so the fall of the light over the
 * body is seen in bright colours too.  In steps, as a sprite is drawn.  own: the dot in full light, amount: what it has of
 * the flame's light, 0 to 1; rgb: in the moon's alone, and the result. */
/* (returns how much of the light is the fire's, 0..1) */
static float add_flame(const float hue[3], const u8 *own, float amount, float rgb[3])
{
    static const float k_seen[3] = { 0.30f, 0.59f, 0.11f };
    const float grey = 0.75f * fminf(hue[0], fminf(hue[1], hue[2])), moon = fmaxf(rgb[0], fmaxf(rgb[1], rgb[2])) / 255.0f;
    float most = 0.0f, was = 0.0f, is = 0.0f, sky = 0.0f, all = 0.0f, to;
    int c;

    amount = floorf(amount * sqrtf(amount) * STEPS + 0.5f) / STEPS;
    if (amount <= 0.0f) {
        return 0.0f;
    }
    for (c = 0; c < 3; c++) {
        was += k_seen[c] * rgb[c] / 255.0f;
        sky += k_seen[c] * rgb[c] / 255.0f * (1.0f - FADES * fminf(amount, 1.0f));
        /* (beside a fire the moon's light is hardly seen: else white by an orange fire would be pink) */
        rgb[c] = (rgb[c] * (1.0f - FADES * fminf(amount, 1.0f)) + amount * (hue[c] - grey) / (1.0f - grey) * ((float)own[c] + SHEEN)) / 255.0f;
        most = fmaxf(most, rgb[c]);
        all += k_seen[c] * rgb[c];
    }
    to = most > moon ? moon + (1.0f - moon) * (1.0f - expf(-(most - moon) / (1.45f - moon))) : moon;
    for (c = 0; c < 3; c++) {
        rgb[c] *= to / most;
        is += k_seen[c] * rgb[c];
    }
    /* (a deep colour on white wax may look darker than the moon's light: not by much) */
    to = is < 0.88f * was ? (0.88f * was - is) / (1.0f - is) : 0.0f;
    for (c = 0; c < 3; c++) {
        rgb[c] = 255.0f * (rgb[c] + (1.0f - rgb[c]) * to);
    }
    return all > sky ? 1.0f - sky / all : 0.0f;
}

static void sun_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, float flame, u8 *rgba)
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
        const int pen = s->sun[i], itself = s->glow[i] == 255u && l->glow > 0.0f;
        const u8 *v = own[slot];
        int tone = SUN_FIXED;
        float rgb[3], fire = itself ? 1.0f : 0.0f;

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
            if (!itself) {              /* (what glows has the drawing's own colour, with Glow off it is shaded as all else) */
                v = col[pen];
                tone = s->sun_tone[pen];
            }
        }
        for (c = 0; c < 3; c++) {
            rgb[c] = itself ? (float)v[c] : fminf(255.0f, floorf((float)v[c] * hour_at(l, tone, c) + 0.5f));
        }
        if (flame > 0.0f && s->glow[i] != 0u && !itself) {
            fire = add_flame(s->hue, tone == SUN_FIXED ? v : col[sun_as(pen, SUN_LIT)], (float)s->glow[i] / 255.0f * flame, rgb);
        }
        for (c = 0; c < 3; c++) {
            rgba[4u * i + (u32)c] = (u8)(rgb[c] + 0.5f);
        }
        rgba[4u * i + 3u] = (u8)(255 - (int)(fire * 7.0f + 0.5f));
    }
}

void shade_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, const u8 *row, u32 flame, u8 *rgba)
{
    Look look[SHADE_ROWS][256];
    u8 have[SHADE_ROWS];
    u32 i, k;

    if (s->sun_pen != NULL) {
        /* (the darker the hour, the more of the flame's light is seen) */
        sun_paint(s, l, texels, pal, BRIGHT * l->dark * l->glow * fminf(1.0f, sqrtf((float)shade_flame_level(s, flame) / 4.0f) * 1.3f), rgba);
        return;
    }
    memset(have, 0, sizeof have);
    for (i = 0; i < SHADE_TEXELS; i++) {
        const u32 r = row != NULL ? row[i] & (SHADE_ROWS - 1u) : 0u;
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
        for (k = 0; k < 3u; k++) {
            rgba[4u * i + k] = (u8)q->col[k];
        }
    }
}

/*
 * engine/world/shade/sun_sheet.c -- a Pokemon's sheet under any light, out of assets/battle-sun.dat.
 *
 * The file has a table of all sprites and a packed record for each.  Only the table and the records of the sprites in
 * the battle are read: a record is handed to sun_shade.c as a file of its own with one sprite.
 */
#include "sun_sheet.h"

#include <stdlib.h>
#include <string.h>

#include "inflate.h"

#define HEAD  20u                   /* sun_shade.h: the file's head, and a sprite's line in its table */
#define ENTRY 28u
#define SIDES_MOST 4096u
#define PACK_MOST  0x400000u

/* The battle's camera stands 21.170 degrees to the side; the numbers are for a sun told from where it looks. */
static const double k_side_c = 0.9325107792262433, k_side_s = 0.3611421418594967;

struct ShadeSun {
    SunSide *side;
    void *mem;
};

static ShadeSunRead g_read;

void shade_sun_source(ShadeSunRead read)
{
    g_read = read;
}

static u32 r32(const u8 *p)
{
    return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

static void w32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* The sprite's record as a file with this one sprite, *n bytes (free it). */
static u8 *cut_out(u64 files_sum, u32 colours_sum, u32 *n)
{
    u8 head[HEAD], *table, *one = NULL;
    const u8 *e;
    SunFile f;
    int at;

    if (g_read == NULL || g_read(0, head, HEAD) != 0 || memcmp(head, "BWSUN\0\1\0", 8) != 0 || r32(head + 8) == 0u
        || r32(head + 8) > SIDES_MOST || (table = (u8 *)malloc(HEAD + r32(head + 8) * ENTRY)) == NULL) {
        return NULL;
    }
    memcpy(table, head, HEAD);
    f.p = table;
    f.sides = r32(head + 8);
    f.size = HEAD + f.sides * ENTRY;
    if (g_read(HEAD, table + HEAD, f.sides * ENTRY) == 0 && (at = sun_find(&f, files_sum, colours_sum)) >= 0) {
        e = table + HEAD + (u32)at * ENTRY;
        *n = HEAD + ENTRY + r32(e + 20);
        if (r32(e + 20) <= PACK_MOST && (one = (u8 *)malloc(*n)) != NULL) {
            memcpy(one, head, HEAD);
            memcpy(one + HEAD, e, ENTRY);
            if (g_read(r32(e + 12), one + HEAD + ENTRY, r32(e + 20)) != 0) {
                free(one);
                one = NULL;
            } else {
                w32(one + 8, 1u);
                w32(one + 12, *n);
                w32(one + HEAD + 12, HEAD + ENTRY);
                w32(one + 16, bw_crc32(0, one + HEAD, *n - HEAD));
            }
        }
    }
    free(table);
    return one;
}

ShadeSun *shade_sun_new(const ShadeFiles *files, const u8 *texels)
{
    ShadeSun *s = (ShadeSun *)calloc(1, sizeof *s);
    u8 *one = NULL;
    size_t size;
    SunFile f;
    u32 n = 0;

    if (s == NULL || files->f[SHADE_PALETTE].p == NULL
        || (one = cut_out(shade_files_sum(files), shade_colours_sum(files), &n)) == NULL || sun_open(&f, one, n) != SUN_OK
        || (size = sun_side_size(&f, 0)) == 0 || (s->mem = malloc(size)) == NULL
        || sun_side(&s->side, &f, 0, texels, s->mem, size) != SUN_OK) {
        shade_sun_free(s);
        s = NULL;
    }
    free(one);                      /* (everything of it is unpacked) */
    return s;
}

void shade_sun_free(ShadeSun *s)
{
    if (s != NULL) {
        free(s->mem);
        free(s);
    }
}

int shade_sun_poses(const ShadeSun *s)
{
    return sun_poses(s->side) != 0;
}

void shade_sun_facing(const ShadeSun *s, float (*face)[3])
{
    sun_facing(s->side, face);
}

void shade_sun_light(ShadeSun *s, const float d[3], u64 pose, ShadeSheet *sheet)
{
    const double to[3] = { d[0] * k_side_c - d[2] * k_side_s, d[1], d[0] * k_side_s + d[2] * k_side_c };
    int i, n;

    if (sun_poses(s->side)) {
        sun_pose(s->side, pose);
    }
    sun_light(s->side, to, sheet->sun);
    n = sun_pens(s->side, &sheet->sun_pen);
    for (i = 0; i < n; i++) {
        sheet->sun_tone[i] = (u8)sun_tone(s->side, i);
    }
}

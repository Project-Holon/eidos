/*
 * sdk/ow_sprites.c -- the field's overworld sprites a mod gives as PNG
 * pictures (sdk/ow_sprites.h, docs/game-tables.md "overworld.txt").
 *
 * A sprite file of a/0/4/9 is a BTX0 whose TEX0 block holds one texture a
 * frame (all the same size, 16 colours, 4 bits a texel) and one or two
 * palettes of 16 colours.  Colour 0 is always see-through: BILLBOARD_Draw
 * sets it in G3_TexImageParam whatever the texture's own bit 29 says (some
 * files, Cheren's among them, have that bit clear).  A line's
 * sprite is a copy of its template's file with the texels of every frame
 * and the first palette's colours taken from the PNG; the names, the frame
 * count, the frame size and the second palette stay the template's, so the
 * field loads it as it loads the template.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ow_sprites.h"
#include "png.h"
#include "port.h"
#include "game_numbers.h"
#include "vfs.h"

#define ROW         0x1Cu
#define ROW_LIMIT   2341u           /* rows the field can reach: its record offset is a u16 */
#define AVATAR_ROWS (16u * GAME_AVATAR_FORMS)             /* the other players' figures' rows, added after these */
#define MOD_CODES   (BW_OW_MOD_CODE_LAST - BW_OW_MOD_CODE_FIRST + 1u)
#define MAX_FRAMES  64u

typedef struct Line {
    u32 code, like;                 /* like 0: the code's own row */
    u32 mod;                        /* bw_mod_root_at index */
    u32 line;
    const char *table;              /* the table the line stands in */
    u16 *given;                     /* the code is chosen here and told there; 0 when the line is left out */
    char png[256];
} Line;

extern void bw_follow_read(void) __attribute__((weak));     /* sdk/follow_table.c */

static Line *g_lines;
static u32 g_nlines, g_cap;
static u16 g_mod_row[MOD_CODES];    /* row + 1, 0 when the code has none */
static u32 g_builds, g_built_gen;
static int g_built;

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }
static void wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void wr32(u8 *p, u32 v) { wr16(p, v); wr16(p + 2, v >> 16); }

u32 bw_ow_sprites_builds(void)
{
    return g_builds;
}

u32 bw_ow_mod_row(u32 code)
{
    if (code < BW_OW_MOD_CODE_FIRST || code > BW_OW_MOD_CODE_LAST || g_mod_row[code - BW_OW_MOD_CODE_FIRST] == 0) {
        return 0xFFFFFFFFu;
    }
    return g_mod_row[code - BW_OW_MOD_CODE_FIRST] - 1u;
}

/* The game's own rows: FLDMMDL_ObjCodeToTableIndex's three ranges, or -1. */
static int game_row(u32 code)
{
    if (code < GAME_OBJCODE_END_0) {
        return (int)code;
    }
    if (code >= 0x1000u && code < GAME_OBJCODE_END_1000) {
        return (int)(code - 0x1000u + GAME_OBJCODE_END_0);
    }
    if (code >= 0x2000u && code < GAME_OBJCODE_END_2000) {
        return (int)(code - 0x2000u + (GAME_OBJCODE_END_1000 - 0x1000u) + GAME_OBJCODE_END_0);
    }
    return -1;
}

/* The row of `code` in a table of `rows` rows: a game code's by its range,
 * a code a mod added by the code its row holds (the last such row past the
 * game's); -1 when the table has none. */
static int row_of(const u8 *table, u32 rows, u32 code)
{
    int r = game_row(code);
    u32 i;

    if (r >= 0) {
        return (u32)r < rows && rd16(table + 4 + (u32)r * ROW) == code ? r : -1;
    }
    if (code < BW_OW_MOD_CODE_FIRST || code > BW_OW_MOD_CODE_LAST) {
        return -1;
    }
    for (i = rows; i > BW_OW_GAME_ROWS; i--) {
        if (rd16(table + 4 + (i - 1u) * ROW) == code) {
            return (int)(i - 1u);
        }
    }
    return -1;
}

/* The rows of the codes mods add, from the table as it is now. */
static void map_mod_rows(const u8 *table, u32 rows)
{
    u32 i;

    memset(g_mod_row, 0, sizeof g_mod_row);
    for (i = BW_OW_GAME_ROWS; i < rows && i < 0xFFFFu; i++) {
        u32 code = rd16(table + 4 + i * ROW);

        if (code >= BW_OW_MOD_CODE_FIRST && code <= BW_OW_MOD_CODE_LAST) {
            g_mod_row[code - BW_OW_MOD_CODE_FIRST] = (u16)(i + 1u);   /* (the last row with the code wins) */
        }
    }
}

static u8 *read_member(const char *arc_path, u32 member, u32 *size, u32 *count)
{
    BwArcFile arc;
    long n;
    u8 *buf = NULL;

    *size = 0;
    if (bw_arc_open(&arc, arc_path) != 0) {
        return NULL;
    }
    if (count != NULL) {
        *count = arc.count;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (buf = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = buf != NULL ? (u32)n : 0;
    return buf;
}

/* ------------------------------------------------------------------ */
/* The sprite file                                                      */
/* ------------------------------------------------------------------ */

typedef struct Btx {
    u32 frames, cw, ch;             /* the textures: count and size */
    u32 texel[MAX_FRAMES];          /* where each texture's texels are */
    u32 palette;                    /* where the first palette's 16 colours are */
} Btx;

/* Where a dictionary's entries start (TEX0's texture and palette lists),
 * with its count; 0 when it does not fit. */
static u32 dict_entries(const u8 *d, u32 n, u32 at, u32 *count, u32 *entry_size)
{
    u32 num, base;

    if (at + 4 > n) {
        return 0;
    }
    num = d[at + 1];
    base = at + 12u + num * 4u;
    if (base + 4 > n) {
        return 0;
    }
    *count = num;
    *entry_size = rd16(d + base);
    return base + 4 <= n && *entry_size >= 4 && base + 4 + num * *entry_size <= n ? base + 4 : 0;
}

/* The frames of a sprite file (a BTX0 with a TEX0 block of 4-bit textures
 * of one size); 0 when it is one. */
static int btx_parse(const u8 *d, u32 n, Btx *b)
{
    u32 t = 0, i, tex_dict, tex_data, pal_dict, pal_data, count, esz, ents;

    memset(b, 0, sizeof *b);
    if (n < 0x14 || memcmp(d, "BTX0", 4) != 0) {
        return -1;
    }
    t = rd32(d + 0x10);
    if (t + 0x3C > n || memcmp(d + t, "TEX0", 4) != 0) {
        return -1;
    }
    tex_dict = t + rd16(d + t + 0x0E);
    tex_data = t + rd32(d + t + 0x14);
    pal_dict = t + rd32(d + t + 0x34);
    pal_data = t + rd32(d + t + 0x38);
    if ((ents = dict_entries(d, n, tex_dict, &count, &esz)) == 0 || count == 0 || count > MAX_FRAMES) {
        return -1;
    }
    b->frames = count;
    for (i = 0; i < count; i++) {
        u32 p = rd32(d + ents + i * esz);
        u32 w = 8u << ((p >> 20) & 7u), h = 8u << ((p >> 23) & 7u), fmt = (p >> 26) & 7u;

        if (fmt != 3u || (i > 0 && (w != b->cw || h != b->ch))) {
            return -1;                  /* (16 colours, one size) */
        }
        b->cw = w;
        b->ch = h;
        b->texel[i] = tex_data + ((p & 0xFFFFu) << 3);
        if (b->texel[i] + w * h / 2u > n) {
            return -1;
        }
    }
    if ((ents = dict_entries(d, n, pal_dict, &count, &esz)) == 0 || count == 0) {
        return -1;
    }
    b->palette = pal_data + (rd16(d + ents) << 3);
    return b->palette + 32u <= n ? 0 : -1;
}

/* The PNG's frames as 4-bit colour numbers, and its 16 colours: 0 when
 * they fit the template, else -1 with the reason. */
static int png_frames(const BwPng *png, const Btx *b, u8 *cells, u16 colours[16], char *why, size_t why_len)
{
    u32 across, x, y, used = 0, i;
    u32 rgb[16];

    if (png->width % b->cw != 0 || png->height % b->ch != 0
        || (png->width / b->cw) * (png->height / b->ch) != b->frames) {
        snprintf(why, why_len, "the picture is %ux%u; it must hold the template's %u frames of %ux%u, "
                 "left to right then top to bottom", (unsigned)png->width, (unsigned)png->height,
                 (unsigned)b->frames, (unsigned)b->cw, (unsigned)b->ch);
        return -1;
    }
    across = png->width / b->cw;
    memset(colours, 0, 16 * sizeof colours[0]);
    if (png->indexed) {
        for (i = 0; i < png->colours && i < 16u; i++) {
            const u8 *c = png->palette[i];

            colours[i] = (u16)((c[0] >> 3) | (c[1] >> 3) << 5 | (c[2] >> 3) << 10);
        }
    } else {
        used = 1;                       /* (colour 0: the see-through pixels) */
    }
    for (y = 0; y < png->height; y++) {
        for (x = 0; x < png->width; x++) {
            size_t at = (size_t)y * png->width + x;
            u32 v;

            if (png->indexed) {
                v = png->index[at];
                if (v >= 16u) {
                    snprintf(why, why_len, "pixel (%u, %u) uses palette entry %u; a sprite has 16 colours (0 to 15)",
                             (unsigned)x, (unsigned)y, (unsigned)v);
                    return -1;
                }
            } else {
                const u8 *p = png->rgba + at * 4u;
                u32 c = (u32)(p[0] >> 3) | (u32)(p[1] >> 3) << 5 | (u32)(p[2] >> 3) << 10;

                if (p[3] != 0 && p[3] != 255) {
                    snprintf(why, why_len, "pixel (%u, %u) is part see-through; each pixel must be fully "
                             "see-through or not at all", (unsigned)x, (unsigned)y);
                    return -1;
                }
                if (p[3] == 0) {
                    v = 0;
                } else {
                    for (v = 1u; v < used && rgb[v] != c; v++) {
                    }
                    if (v == used) {
                        if (used == 16u) {
                            snprintf(why, why_len, "more than %u colours; save it with fewer, or as palette "
                                     "colours", 15u);
                            return -1;
                        }
                        rgb[used] = c;
                        colours[used] = (u16)c;
                        used++;
                    }
                }
            }
            {
                u32 frame = (y / b->ch) * across + x / b->cw;
                u32 in = (y % b->ch) * b->cw + x % b->cw;

                cells[frame * b->cw * b->ch + in] = (u8)v;
            }
        }
    }
    return 0;
}

/* A copy of the template file with the PNG's frames and colours, or NULL. */
static u8 *make_sprite(const u8 *tmpl, u32 n, const BwPng *png, char *why, size_t why_len)
{
    Btx b;
    u8 *cells, *out;
    u16 colours[16];
    u32 f, i;

    if (btx_parse(tmpl, n, &b) != 0) {
        snprintf(why, why_len, "the template's sprite file is not one this table can change");
        return NULL;
    }
    cells = (u8 *)malloc((size_t)b.frames * b.cw * b.ch);
    if (cells == NULL || png_frames(png, &b, cells, colours, why, why_len) != 0
        || (out = (u8 *)malloc(n)) == NULL) {
        free(cells);
        return NULL;
    }
    memcpy(out, tmpl, n);
    for (f = 0; f < b.frames; f++) {
        const u8 *c = cells + (size_t)f * b.cw * b.ch;
        u8 *t = out + b.texel[f];

        for (i = 0; i < b.cw * b.ch; i += 2) {
            t[i / 2u] = (u8)(c[i] | c[i + 1] << 4);     /* (the left texel in the low half) */
        }
    }
    for (i = 0; i < 16u; i++) {
        wr16(out + b.palette + i * 2u, colours[i]);
    }
    free(cells);
    return out;
}

static int larger(int a, int b)
{
    return a > b ? a : b;
}

static int texel(const u8 *file, const Btx *b, u32 frame, u32 x, u32 y)
{
    const u32 in = y * b->cw + x;
    const u8 t = file[b->texel[frame] + in / 2u];

    return in % 2u == 0 ? t & 15 : t >> 4;
}

#define FOOT_ROWS 4u

/* The frames of a Pokemon's picture: two from behind, two from the front, two that face left. */
int bw_ow_sprite_size(u32 code, BwOwSize *s)
{
    u32 size = 0, n = 0, f, x, y;
    u8 *table = read_member(GAME_ARC_MMDL_TABLE, 0, &size, NULL), *file = NULL;
    const int r = table != NULL && size >= 4 ? row_of(table, (size - 4u) / ROW, code) : -1;
    Btx b;
    int rc = -1;

    if (r >= 0 && table[4 + (u32)r * ROW + 2] == 1) {
        file = read_member(GAME_ARC_MMDL_PICTURES, rd16(table + 4 + (u32)r * ROW + 0x10), &n, NULL);
    }
    if (file != NULL && btx_parse(file, n, &b) == 0 && b.frames >= 6u) {
        for (f = 0; f < 4u; f++) {
            s->left[f] = s->right[f] = s->top[f] = 0;
            s->foot_left[f] = s->foot_right[f] = 0;
            s->low[f] = (int)b.ch;
        }
        for (f = 0; f < 6u; f++) {
            u32 left = b.cw, right = 0, top = b.ch, low = 0;
            int foot_left = -(int)b.cw, foot_right = foot_left;
            const u32 d = f / 2u;

            for (y = 0; y < b.ch; y++) {
                for (x = 0; x < b.cw; x++) {
                    if (texel(file, &b, f, x, y) != 0) {
                        left = x < left ? x : left;
                        right = x + 1u > right ? x + 1u : right;
                        top = y < top ? y : top;
                        low = y + 1u;
                    }
                }
            }
            if (low != 0) {
                s->left[d] = larger(s->left[d], (int)(b.cw / 2u) - (int)left);
                s->right[d] = larger(s->right[d], (int)right - (int)(b.cw / 2u));
                s->top[d] = larger(s->top[d], (int)(b.ch - top));
                s->low[d] = -larger(-s->low[d], -(int)(b.ch - low));
                for (y = low > FOOT_ROWS ? low - FOOT_ROWS : 0; y < low; y++) {
                    for (x = 0; x < b.cw; x++) {
                        if (texel(file, &b, f, x, y) != 0) {
                            foot_left = larger(foot_left, (int)(b.cw / 2u) - (int)x);
                            foot_right = larger(foot_right, (int)x + 1 - (int)(b.cw / 2u));
                        }
                    }
                }
                s->foot_left[d] += foot_left;
                s->foot_right[d] += foot_right;
            }
        }
        s->left[3] = s->right[2];       /* (to the right the left one is drawn turned over) */
        s->right[3] = s->left[2];
        s->top[3] = s->top[2];
        s->low[3] = s->low[2];
        s->foot_left[3] = s->foot_right[2];
        s->foot_right[3] = s->foot_left[2];
        rc = 0;
    }
    free(file);
    free(table);
    return rc;
}

/* The middle of row y's pixels, counted from the picture's; 0 when it has none. */
static int row_middle(const u8 *file, const Btx *b, u32 frame, u32 y, float *at)
{
    u32 x, n = 0, sum = 0;

    for (x = 0; x < b->cw; x++) {
        if (texel(file, b, frame, x, y) != 0) {
            sum += 2u * x + 1u;
            n++;
        }
    }
    *at = n != 0 ? (float)sum / (float)(2u * n) - (float)b->cw * 0.5f : 0.0f;
    return n != 0;
}

/* How wide the lowest `rows` rows of a frame are, and the lowest one (+ 1). */
static u32 foot_width(const u8 *file, const Btx *b, u32 frame, u32 rows, u32 *low)
{
    u32 left = b->cw, right = 0, x, y;

    for (*low = b->ch; *low > 0; --*low) {
        for (x = 0; x < b->cw && texel(file, b, frame, x, *low - 1u) == 0; x++) {
        }
        if (x < b->cw) {
            break;
        }
    }
    for (y = *low > rows ? *low - rows : 0; y < *low; y++) {
        for (x = 0; x < b->cw; x++) {
            if (texel(file, b, frame, x, y) != 0) {
                left = x < left ? x : left;
                right = x + 1u > right ? x + 1u : right;
            }
        }
    }
    return right > left ? right - left : 0;
}

int bw_ow_sprite_feet(u32 code, float *foot, float *wide, float *deep)
{
    enum { FRONT = 2, SIDE = 4 };
    u32 size = 0, n = 0, low, other, i;
    u8 *table = read_member(GAME_ARC_MMDL_TABLE, 0, &size, NULL), *file = NULL;
    const int r = table != NULL && size >= 4 ? row_of(table, (size - 4u) / ROW, code) : -1;
    float at[2];
    Btx b;
    int rc = -1;

    *foot = *wide = *deep = 0.0f;
    if (r >= 0 && table[4 + (u32)r * ROW + 2] == 1) {
        file = read_member(GAME_ARC_MMDL_PICTURES, rd16(table + 4 + (u32)r * ROW + 0x10), &n, NULL);
    }
    if (file != NULL && btx_parse(file, n, &b) == 0 && b.frames >= 6u) {
        *deep = (float)foot_width(file, &b, SIDE, 4, &low) * 0.875f;
        (void)foot_width(file, &b, FRONT + 1, 5, &other);
        *wide = (float)foot_width(file, &b, FRONT, 5, &low) * 0.875f;
        low = other > low ? other : low;
        for (i = 0; i < 2u && low >= 2u; i++) {
            if (!row_middle(file, &b, FRONT + i, low - 1u, &at[i])) {
                (void)row_middle(file, &b, FRONT + i, low - 2u, &at[i]);
            }
        }
        if (low >= 2u && at[0] * at[1] < 0.0f && fabsf(at[0] - at[1]) >= 2.0f) {
            *foot = fabsf(at[0] - at[1]) * 0.5f * 0.875f;
        }
        rc = 0;
    }
    free(file);
    free(table);
    return rc;
}

/* EIDOS_OW_EXPORT: each drawn code's sprite as DIR/<code>.png, its frames
 * left to right, colour 0 see-through. */
static void export_all(const char *dir, const u8 *table, u32 rows)
{
    u32 r, sprites = 0, done = 0;

    for (r = 0; r < rows; r++) {
        const u8 *row = table + 4 + r * ROW;
        u32 size, f, x, y;
        u8 *file, *idx, pal[16][4];
        Btx b;
        char path[1200];

        if (row[2] != 1) {
            continue;
        }
        file = read_member(GAME_ARC_MMDL_PICTURES, rd16(row + 0x10), &size, &sprites);
        if (file == NULL || btx_parse(file, size, &b) != 0
            || (idx = (u8 *)malloc((size_t)b.frames * b.cw * b.ch)) == NULL) {
            free(file);
            continue;
        }
        for (f = 0; f < b.frames; f++) {
            for (y = 0; y < b.ch; y++) {
                for (x = 0; x < b.cw; x++) {
                    u32 in = y * b.cw + x;
                    u8 t = file[b.texel[f] + in / 2u];

                    idx[(size_t)y * b.frames * b.cw + f * b.cw + x] = (u8)(in % 2u == 0 ? t & 15u : t >> 4);
                }
            }
        }
        for (f = 0; f < 16u; f++) {
            u32 c = rd16(file + b.palette + f * 2u);

            pal[f][0] = (u8)((c & 31u) << 3 | (c & 31u) >> 2);
            pal[f][1] = (u8)((c >> 5 & 31u) << 3 | (c >> 5 & 31u) >> 2);
            pal[f][2] = (u8)((c >> 10 & 31u) << 3 | (c >> 10 & 31u) >> 2);
            pal[f][3] = f == 0 ? 0 : 255;
        }
        snprintf(path, sizeof path, "%s/%04X.png", dir, (unsigned)rd16(row));
        if (bw_png_write_indexed(path, b.frames * b.cw, b.ch, idx, (const u8(*)[4])pal, 16) == 0) {
            done++;
        }
        free(idx);
        free(file);
    }
    fprintf(stderr, "eidos: overworld: %u sprites written to %s\n", (unsigned)done, dir);
}

/* ------------------------------------------------------------------ */
/* The table                                                            */
/* ------------------------------------------------------------------ */

static void put_line(const Line *l)
{
    u32 i;

    for (i = 0; i < g_nlines && l->given == NULL; i++) {
        if (g_lines[i].code == l->code && g_lines[i].given == NULL) {
            g_lines[i] = *l;            /* a later mod's line wins */
            return;
        }
    }
    if (g_nlines == g_cap) {
        u32 c = g_cap != 0 ? g_cap * 2u : 16u;
        Line *g = (Line *)realloc(g_lines, c * sizeof *g);

        if (g == NULL) {
            return;
        }
        g_lines = g;
        g_cap = c;
    }
    g_lines[g_nlines++] = *l;
}

/* eidos/tables/overworld.txt of every mod:
 * `<code> = <png> [like <code>]`. */
static void read_lines(void)
{
    u32 m;

    g_nlines = 0;
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], text[512];
        FILE *f;
        u32 n = 0;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "overworld.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(text, sizeof text, f) != NULL) {
            Line l;
            char code[24], png[256], word[8], like[24], *end;
            int k;

            n++;
            if ((end = strchr(text, '#')) != NULL) {
                *end = '\0';
            }
            memset(&l, 0, sizeof l);
            k = sscanf(text, " %23[^= \t\r\n] = %255s %7s %23s", code, png, word, like);
            if (k <= 0) {
                continue;               /* (an empty line) */
            }
            l.code = (u32)strtoul(code, &end, 0);
            if (k < 2 || *end != '\0' || (k >= 3 && (k != 4 || strcmp(word, "like") != 0))) {
                fprintf(stderr, "eidos: %s:%u: expected `<code> = <picture.png> [like <code>]`; left out\n", path,
                        (unsigned)n);
                continue;
            }
            if (k == 4) {
                l.like = (u32)strtoul(like, &end, 0);
                if (*end != '\0') {
                    fprintf(stderr, "eidos: %s:%u: `like` takes an object code; left out\n", path, (unsigned)n);
                    continue;
                }
            }
            if (strstr(png, "..") != NULL || png[0] == '/' || png[0] == '\\' || strchr(png, ':') != NULL) {
                fprintf(stderr, "eidos: %s:%u: the picture must be inside the mod's folder; left out\n", path,
                        (unsigned)n);
                continue;
            }
            l.mod = m;
            l.line = n;
            l.table = "overworld.txt";
            snprintf(l.png, sizeof l.png, "%s", png);
            put_line(&l);
        }
        fclose(f);
    }
}

void bw_ow_sprites_add(u32 mod, u32 line, const char *table, const char *png, u32 like, u16 *code)
{
    Line l;

    memset(&l, 0, sizeof l);
    l.like = like;
    l.mod = mod;
    l.line = line;
    l.table = table;
    l.given = code;
    snprintf(l.png, sizeof l.png, "%s", png);
    *code = 0;
    put_line(&l);
}

/* A new code nobody uses, from the last one down; 0 when all are taken. */
static u32 free_code(const u8 *table, u32 rows)
{
    u32 c, i;

    for (c = BW_OW_MOD_CODE_LAST; c >= BW_OW_MOD_CODE_FIRST; c--) {
        for (i = 0; i < g_nlines && g_lines[i].code != c; i++) {
        }
        if (i == g_nlines && row_of(table, rows, c) < 0) {
            return c;
        }
    }
    return 0;
}

/*
 * a/0/5/8 holds, for the kinds of zone that load their people's sprites
 * ahead (FLDMMDL_SysLoadObjCodeParamCache, read at a zone change), a u16
 * count, the codes (padded to an even count) and a copy of each code's
 * a/0/4/8 row.  The field takes the sprite of such a code from that copy,
 * so a row the table changed (a line here, or a mod's own a/0/4/8) is
 * copied into every cache that names the code.  In the game every copy is
 * the same as its row (287 of 287).
 */
static void sync_caches(const u8 *table, u32 rows)
{
    u32 count = 0, m;
    unsigned synced = 0;

    free(read_member(GAME_ARC_MMDL_KINDS, 0, &m, &count));
    for (m = 0; m < count; m++) {
        u32 size = 0, n, slots, i;
        int changed = 0;
        u8 *c = read_member(GAME_ARC_MMDL_KINDS, m, &size, NULL);

        if (c == NULL || size < 2) {
            free(c);
            continue;
        }
        n = rd16(c);
        slots = (n + 1u) / 2u * 2u;
        for (i = 0; i < n && 4u + slots * 2u + (i + 1u) * ROW <= size; i++) {
            u8 *rec = c + 4u + slots * 2u + i * ROW;
            int r = row_of(table, rows, rd16(c + 2u + i * 2u));

            if (r >= 0 && memcmp(rec, table + 4 + (u32)r * ROW, ROW) != 0) {
                memcpy(rec, table + 4 + (u32)r * ROW, ROW);
                changed = 1;
                synced++;
            }
        }
        if (changed) {
            (void)bw_vfs_mem_set("", GAME_ARC_MMDL_KINDS, m, c, size);
        }
        free(c);
    }
    if (synced > 0) {
        bw_vfs_flush_path(GAME_ARC_MMDL_KINDS);
        fprintf(stderr, "eidos: overworld: %u copies in the zones' sprite lists brought in line with the table\n",
                synced);
    }
}

void bw_ow_sprites_apply(void)
{
    u32 tsize = 0, rows, sprites = 0, added = 0, made = 0, i;
    u8 *table, *grown;
    const char *dump = getenv("EIDOS_OW_EXPORT");

    g_builds++;
    g_built = 1;
    g_built_gen = bw_data_generation();
    memset(g_mod_row, 0, sizeof g_mod_row);   /* (no mod codes until the table is read) */
    (void)bw_vfs_mem_clear("", GAME_ARC_MMDL_TABLE, BW_VFS_MEM_ALL);
    (void)bw_vfs_mem_clear("", GAME_ARC_MMDL_PICTURES, BW_VFS_MEM_ALL);
    (void)bw_vfs_mem_clear("", GAME_ARC_MMDL_KINDS, BW_VFS_MEM_ALL);
    bw_vfs_flush_path(GAME_ARC_MMDL_TABLE);
    bw_vfs_flush_path(GAME_ARC_MMDL_PICTURES);
    bw_vfs_flush_path(GAME_ARC_MMDL_KINDS);
    read_lines();
    if (bw_follow_read != NULL) {
        bw_follow_read();               /* (its pictures come as lines too) */
    }
    table = read_member(GAME_ARC_MMDL_TABLE, 0, &tsize, NULL);
    if (table == NULL || tsize < 4 + ROW) {
        free(table);
        return;
    }
    rows = (tsize - 4) / ROW;
    free(read_member(GAME_ARC_MMDL_PICTURES, 0, &i, &sprites));
    grown = g_nlines > 0 ? (u8 *)malloc(tsize + (size_t)g_nlines * ROW) : NULL;
    if (grown != NULL) {
        memcpy(grown, table, tsize);
    }
    for (i = 0; grown != NULL && i < g_nlines; i++) {
        Line *l = &g_lines[i];
        const char *root = bw_mod_root_at(l->mod);
        u32 from = l->like != 0 ? l->like : l->code;
        int own = l->given != NULL ? -1 : row_of(table, rows, l->code), src = row_of(table, rows, from);
        u32 size = 0, dest;
        u8 *tmpl, *sprite, *row;
        char where[1400], path[1200], why[200];
        BwPng png;

        (void)bw_mod_table_path(path, sizeof path, root != NULL ? root : "?", l->table);
        snprintf(where, sizeof where, "%s:%u", path, (unsigned)l->line);
        if (l->given != NULL && src >= 0 && (l->code = free_code(table, rows)) == 0) {
            fprintf(stderr, "eidos: %s: no object code is free; left out\n", where);
            continue;
        }
        if (own < 0 && l->given == NULL && (l->code < BW_OW_MOD_CODE_FIRST || l->code > BW_OW_MOD_CODE_LAST)) {
            fprintf(stderr, "eidos: %s: 0x%X is neither a game code nor a new code 0x%X to 0x%X; left out\n", where,
                    (unsigned)l->code, BW_OW_MOD_CODE_FIRST, BW_OW_MOD_CODE_LAST);
            continue;
        }
        if (own < 0 && l->like == 0) {
            fprintf(stderr, "eidos: %s: a new code needs `like <code>`, the code whose row and sprite it "
                    "starts from; left out\n", where);
            continue;
        }
        if (src < 0) {
            fprintf(stderr, "eidos: %s: there is no code 0x%X; left out\n", where, (unsigned)from);
            continue;
        }
        if (table[4 + (u32)src * ROW + 2] != 1) {
            fprintf(stderr, "eidos: %s: code 0x%X is not drawn as a flat sprite; left out\n", where, (unsigned)from);
            continue;
        }
        if (own < 0 && rows + added + AVATAR_ROWS >= ROW_LIMIT) {
            fprintf(stderr, "eidos: %s: the field holds %u codes at most; left out\n", where,
                    (unsigned)(ROW_LIMIT - AVATAR_ROWS));
            continue;
        }
        (void)bw_mod_own_path(path, sizeof path, root != NULL ? root : "", l->png);
        if (bw_png_load(path, &png, why, sizeof why) != 0) {
            fprintf(stderr, "eidos: %s: %s: %s; left out\n", where, l->png, why);
            continue;
        }
        tmpl = read_member(GAME_ARC_MMDL_PICTURES, rd16(table + 4 + (u32)src * ROW + 0x10), &size, NULL);
        sprite = tmpl != NULL ? make_sprite(tmpl, size, &png, why, sizeof why) : NULL;
        bw_png_free(&png);
        if (sprite == NULL) {
            fprintf(stderr, "eidos: %s: %s: %s; left out\n", where, l->png, tmpl != NULL ? why : "no template");
            free(tmpl);
            continue;
        }
        if (bw_vfs_mem_set("", GAME_ARC_MMDL_PICTURES, sprites + made, sprite, size) != 0) {
            free(tmpl);
            free(sprite);
            continue;
        }
        free(tmpl);
        free(sprite);
        dest = own >= 0 ? (u32)own : rows + added;
        row = grown + 4 + dest * ROW;
        memcpy(row, table + 4 + (u32)src * ROW, ROW);
        wr16(row, l->code);
        wr32(row + 0x10, sprites + made);
        made++;
        if (own < 0) {
            added++;
        }
        if (l->given != NULL) {
            *l->given = (u16)l->code;
        }
    }
    map_mod_rows(made > 0 ? grown : table, rows + added);
    sync_caches(made > 0 ? grown : table, rows + added);
    if (made > 0) {
        if (rd32(grown) == rows) {
            wr32(grown, rows + added);  /* (the table's first word is its row count) */
        }
        (void)bw_vfs_mem_set("", GAME_ARC_MMDL_TABLE, 0, grown, tsize + added * ROW);
        bw_vfs_flush_path(GAME_ARC_MMDL_TABLE);
        bw_vfs_flush_path(GAME_ARC_MMDL_PICTURES);
        fprintf(stderr, "eidos: overworld: %u sprites from the mods, %u new codes\n", (unsigned)made,
                (unsigned)added);
    }
    if (dump != NULL && dump[0] != '\0') {
        export_all(dump, made > 0 ? grown : table, rows + added);
    }
    free(grown);
    free(table);
}

void bw_ow_sprites_ready(void)
{
    if (!g_built || g_built_gen != bw_data_generation()) {
        bw_ow_sprites_apply();
    }
}

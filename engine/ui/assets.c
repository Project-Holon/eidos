/*
 * engine/ui/assets.c -- the kit's font and archive access.
 *
 * The font
 * --------
 *
 * The game's three text fonts are NFTR files in archive a/0/2/3: member 0
 * is 12x15 (labels and names), member 1 is 10x10 (small labels and hints),
 * member 2 is 11x13 (descriptions).  The container is the usual chunked
 * NITRO shape; the file header is "RTFN" on disk, then the chunks in this
 * order:
 *
 *   FNIF  the font info: the line height at +1 of the body, and at +8, +12
 *         and +16 the offsets (from the start of the member) of the CGLP,
 *         CWDH and first CMAP bodies.
 *   PLGC  (CGLP) the glyphs: cell width and height at +0 and +1, the size
 *         of one glyph record at +2 and the bits per pixel at +6; the
 *         records start at +8.  A record is three metric bytes (left
 *         bearing as a signed byte, drawn width, advance) and then the
 *         bitmap: cell_w * cell_h values of `bpp` bits, MSB first, in one
 *         continuous bit stream.  The game's fonts use 2 bits: value 1 is
 *         the letter, value 2 its shadow.
 *   HDWC  (CWDH) per glyph widths; not read: the metric bytes in each
 *         glyph record are the ones the game's own renderer uses.
 *   PAMC  (CMAP) a chain of character maps (each holds the offset of the
 *         next): method 0 maps first..last to consecutive glyphs, method 1
 *         has a table of u16 per character (0xFFFF none), method 2 a list
 *         of (character, glyph) pairs.  The characters are Unicode.
 *
 * The kit flattens the chain into one table of u16 per code point below
 * 0x10000 when the font is loaded, so a lookup while drawing is one read.
 * An earlier chunk in the chain wins over a later one, as in the game.
 *
 * Reading archives
 * ----------------
 *
 * ui_arc_member() keeps a few archives open (the port's NARC reader, which
 * goes through the mod layer) and reads one member into a new block.  A
 * font loaded from memory (ui_font_load_nftr) is used instead of the game's.
 */

#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "game_mem.h"
#include "port.h"

/* ------------------------------------------------------------------ */
/* Fonts                                                               */
/* ------------------------------------------------------------------ */

typedef struct UiFontData {
    u8  *data;              /* the whole NFTR member                       */
    u32  size;
    u16 *map;               /* code point -> glyph, 0xFFFF none            */
    int  cell_w, cell_h, cell_size, bpp;
    u32  glyph_count, glyph_off;
    int  tried;             /* a load was attempted                        */
    int  ok;
    u8   ugrave[64];        /* the small font's u-grave, made (small_fix)  */
    int  has_ugrave;
    u8   extra[4][64];      /* the port's own marks and o-tilde, made      */
    int  has_extra[4];
    u8   sign[0x28 + 8][32]; /* the small font's signs, made (small_signs) */
    u8   has_sign[0x28 + 8];
} UiFontData;

static UiFontData g_font[3];

/* sdk/vfs_narc.c: how many members the mods bring to an archive (weak: the
 * interface's tests link this file without the file layer) */
extern int bw_vfs_member_overrides(const char *rel) __attribute__((weak));

static void font_free(UiFontData *f)
{
    free(f->data);
    free(f->map);
    memset(f, 0, sizeof *f);
}

/* Parse `data` into f (f->data and f->size are the caller's to set). */
static int font_parse(UiFontData *f, const u8 *data, u32 size)
{
    u32 finf, cglp, cmap, glen, off, guard;
    u16 *map;

    if (size < 0x30 || memcmp(data, "RTFN", 4) != 0) {
        return -1;
    }
    finf = le16(data + 0x0C);
    if (finf + 0x1C > size || memcmp(data + finf, "FNIF", 4) != 0) {
        return -1;
    }
    cglp = le32(data + finf + 8 + 8);
    cmap = le32(data + finf + 8 + 16);
    if (cglp < 8 || cglp + 8 > size || memcmp(data + cglp - 8, "PLGC", 4) != 0) {
        return -1;
    }
    f->cell_w = data[cglp];
    f->cell_h = data[cglp + 1];
    f->cell_size = (int)le16(data + cglp + 2);
    f->bpp = (int)le16(data + cglp + 6);
    if (f->cell_w == 0 || f->cell_h == 0 || f->bpp != 2 ||
        f->cell_size != 3 + (f->cell_w * f->cell_h * f->bpp + 7) / 8) {
        return -1;
    }
    glen = le32(data + cglp - 4) - 8 - 8;
    f->glyph_off = cglp + 8;
    if (f->glyph_off + glen > size) {
        return -1;
    }
    f->glyph_count = glen / (u32)f->cell_size;

    map = (u16 *)malloc(0x10000u * sizeof(u16));
    if (map == NULL) {
        return -1;
    }
    memset(map, 0xFF, 0x10000u * sizeof(u16));
    off = cmap;
    for (guard = 0; off != 0 && guard < 64; guard++) {
        const u8 *b;
        u32 first, last, method, next, c;

        if (off < 8 || off + 12 > size || memcmp(data + off - 8, "PAMC", 4) != 0) {
            break;
        }
        b = data + off;
        first = le16(b);
        last = le16(b + 2);
        method = le16(b + 4);
        next = le32(b + 8);
        if (method == 0 && off + 14 <= size) {
            u32 base = le16(b + 12);
            for (c = first; c <= last; c++) {
                if (map[c] == 0xFFFF) {
                    map[c] = (u16)(base + (c - first));
                }
            }
        } else if (method == 1 && last >= first &&
                   off + 12 + (last - first + 1) * 2 <= size) {
            for (c = first; c <= last; c++) {
                u32 g = le16(b + 12 + (c - first) * 2);
                if (g != 0xFFFF && map[c] == 0xFFFF) {
                    map[c] = (u16)g;
                }
            }
        } else if (method == 2 && off + 14 <= size) {
            u32 n = le16(b + 12), i;
            if (off + 14 + n * 4 <= size) {
                for (i = 0; i < n; i++) {
                    u32 ch = le16(b + 14 + i * 4), g = le16(b + 16 + i * 4);
                    if (map[ch] == 0xFFFF) {
                        map[ch] = (u16)g;
                    }
                }
            }
        }
        off = next;
    }
    f->map = map;
    return 0;
}

/*
 * The small font (member 1) holds Greek and Cyrillic letters in some of
 * the accented Latin slots the games never print with it: O-umlaut is a
 * psi, I-circumflex an omicron, C-cedilla a theta, u-grave a zhe.  Those
 * codes take the font's own nearest letter (its capitals with an accent
 * are drawn small, as its A-umlaut and U-umlaut are, so the lower case
 * letter with the same accent stands in), and u-grave is its u-acute with
 * the accent turned round.  Its two capital Es with an accent sit one slot
 * on: the E-acute slot holds the E with a grave accent and the
 * E-circumflex slot the E with an acute one (the E-grave slot holds
 * another letter), so they move back to their codes, and E-circumflex,
 * which it lacks, takes e-circumflex.  The cartridge's font only: a font a
 * mod brings (ui_font_load_nftr, or a/0/2/3 members from a mod) keeps
 * its slots.
 */
static void small_fix(UiFontData *f, int cartridge)
{
    static const u16 sub[][2] = {
        { 0xC2, 0xE2 }, { 0xC3, 0xE3 }, { 0xC5, 'A' }, { 0xC6, 'A' }, { 0xC7, 0xE7 },
        { 0xCB, 0xEB }, { 0xCE, 0xEE }, { 0xCF, 0xEF }, { 0xD4, 0xF4 }, { 0xD5, 'O' },
        { 0xD6, 0xF6 }, { 0xD8, 'O' }, { 0xDB, 0xFB }, { 0xDD, 'Y' }, { 0xDE, 'P' },
        { 0xE5, 'a' }, { 0xE6, 'a' }, { 0xF0, 'd' }, { 0xF5, 'o' }, { 0xF8, 'o' },
        { 0xFD, 'y' }, { 0xFE, 'p' }, { 0xFF, 'y' },
    };
    u32 i, g = f->map[0xFA];
    u16 e_grave = f->map[0xC9], e_acute = f->map[0xCA];

    if (cartridge) {
        f->map[0xC8] = e_grave;
        f->map[0xC9] = e_acute;
        f->map[0xCA] = f->map[0xEA];
    }
    for (i = 0; i < sizeof sub / sizeof sub[0]; i++) {
        if (f->map[sub[i][1]] != 0xFFFF) {
            f->map[sub[i][0]] = f->map[sub[i][1]];
        }
    }
    /* u-grave: u-acute's accent rows (above the letter) mirrored */
    if (g != 0xFFFF && g < f->glyph_count && (u32)f->cell_size <= sizeof f->ugrave) {
        const u8 *rec = f->data + f->glyph_off + g * (u32)f->cell_size;
        int adv = rec[2], x, y, w = adv < f->cell_w ? adv : f->cell_w;
        u8 *bm = f->ugrave + 3;

        memcpy(f->ugrave, rec, (size_t)f->cell_size);
        for (y = 0; y < 3 && y < f->cell_h; y++) {
            int px[32];

            for (x = 0; x < f->cell_w && x < 32; x++) {
                int i2 = y * f->cell_w + x;

                px[x] = (rec[3 + (i2 * 2 >> 3)] >> (6 - ((i2 & 3) * 2))) & 3;
            }
            for (x = 0; x < f->cell_w && x < 32; x++) {
                int i2 = y * f->cell_w + x, v = x < w - 1 ? px[w - 2 - x] : px[x];

                bm[i2 * 2 >> 3] = (u8)((bm[i2 * 2 >> 3] & ~(3 << (6 - ((i2 & 3) * 2)))) | (v << (6 - ((i2 & 3) * 2))));
            }
        }
        f->has_ugrave = 1;
    }
}

/*
 * The game's texts write their own signs with the codes U+2460 to U+2487
 * (a face, the French "er" and "re", the male and female sign, PK and MN)
 * and the sky's and the cards' signs with U+2600 to U+2603 and U+2660 to
 * U+2666.  The large and the medium font have them there.  The small font
 * has lines for tables, circled numbers and marks of set theory in these
 * slots ("1er" was a 1 and a lying T).  Each one is made from the medium
 * font's: its letter pixels, at the height of the small capitals, with the small
 * font's shadow, right of and under the letter.
 */
static int sign_slot(u32 code)
{
    static const u16 more[8] = { 0x2600, 0x2601, 0x2602, 0x2603, 0x2660, 0x2663, 0x2665, 0x2666 };
    int i;

    if (code >= 0x2460u && code <= 0x2487u) {
        return (int)(code - 0x2460u);
    }
    for (i = 0; i < 8; i++) {
        if (more[i] == code) {
            return 0x28 + i;
        }
    }
    return -1;
}

static int px_get(const UiFontData *f, const u8 *bm, int x, int y);
static void px_set(const UiFontData *f, u8 *bm, int x, int y, int v);
static const u8 *glyph_rec(const UiFontData *f, u32 code);
static void ink_rows(const UiFontData *f, const u8 *bm, int *y0, int *y1);
static void font_ensure(int font);

static void small_signs(UiFontData *f)
{
    const UiFontData *from = &g_font[2];
    const u8 *cap, *own;
    int cap0, own0, last;
    u32 code;

    font_ensure(2);
    if (!from->ok || (u32)f->cell_size > sizeof f->sign[0]) {
        return;
    }
    cap = glyph_rec(from, 'H');
    own = glyph_rec(f, 'H');
    if (cap == NULL || own == NULL) {
        return;
    }
    ink_rows(from, cap + 3, &cap0, &last);
    ink_rows(f, own + 3, &own0, &last);
    for (code = 0x2460u; code <= 0x2666u; code++) {
        int k = sign_slot(code), x, y, x0 = -1, x1 = -1, y0, y1, up;
        const u8 *src;
        u8 *r;

        if (k < 0) {
            continue;
        }
        src = glyph_rec(from, code);
        if (src == NULL) {
            continue;
        }
        ink_rows(from, src + 3, &y0, &y1);
        for (x = 0; x < from->cell_w; x++) {
            for (y = 0; y < from->cell_h; y++) {
                if (px_get(from, src + 3, x, y) == 1) {
                    x0 = x0 < 0 ? x : x0;
                    x1 = x;
                }
            }
        }
        if (x0 < 0) {
            continue;
        }
        up = cap0 - own0;                       /* a capital's top on a capital's top, */
        up = up > y0 ? y0 : up;                 /* nothing cut off above */
        r = f->sign[k];
        memset(r, 0, sizeof f->sign[k]);
        r[0] = own[0];
        r[1] = (u8)(x1 - x0 + 2);
        r[2] = (u8)(own[2] - own[1] + r[1]);
        for (y = y0; y <= y1; y++) {
            for (x = x0; x <= x1; x++) {
                if (px_get(from, src + 3, x, y) == 1) {
                    px_set(f, r + 3, x - x0, y - up, 1);
                }
            }
        }
        for (y = f->cell_h - 1; y >= 0; y--) {
            for (x = f->cell_w - 1; x >= 0; x--) {
                if (px_get(f, r + 3, x, y) == 0
                    && (px_get(f, r + 3, x - 1, y) == 1 || px_get(f, r + 3, x, y - 1) == 1
                        || px_get(f, r + 3, x - 1, y - 1) == 1)) {
                    px_set(f, r + 3, x, y, 2);
                }
            }
        }
        f->has_sign[k] = 1;
    }
}

/*
 * Three marks the game's fonts lack, which the port's keyboard needs (a
 * password and its symbols), made from the font's own marks so they have
 * its strokes and its shadow:
 *
 *   U+FF07  a straight apostrophe: the font's ' (a curly one) with its top
 *           stroke run straight down to where the mark ends;
 *   U+FF02  a straight double quote: two of those, side by side, as the
 *           font's own " stands to its ';
 *   U+2022  a password's dot: a round dot one or two pixels larger than the
 *           font's full stop, at the middle of the small letters (x).
 *
 * The font's ASCII ' and " are its curly ones, and $ is the Pokedollar
 * sign (its U+FF04 is a dollar), so the keyboard labels those keys with
 * these codes.  The fonts draw a shadow below and right of a letter
 * (members 0 and 1) or all round it (member 2); a made mark follows the
 * font's full stop.
 */
#define MARK_APOS   0
#define MARK_QUOTE  1
#define MARK_DOT    2
#define MARK_OTILDE 3
#define TILDE_ROWS  3

static int px_get(const UiFontData *f, const u8 *bm, int x, int y)
{
    int i = y * f->cell_w + x;

    if (x < 0 || y < 0 || x >= f->cell_w || y >= f->cell_h) {
        return 0;
    }
    return (bm[i * 2 >> 3] >> (6 - ((i & 3) * 2))) & 3;
}

static void px_set(const UiFontData *f, u8 *bm, int x, int y, int v)
{
    int i = y * f->cell_w + x, sh = 6 - ((i & 3) * 2);

    if (x < 0 || y < 0 || x >= f->cell_w || y >= f->cell_h) {
        return;
    }
    bm[i * 2 >> 3] = (u8)((bm[i * 2 >> 3] & ~(3 << sh)) | (v << sh));
}

static const u8 *glyph_rec(const UiFontData *f, u32 code)
{
    u32 g = f->map[code];

    return g != 0xFFFF && g < f->glyph_count ? f->data + f->glyph_off + g * (u32)f->cell_size : NULL;
}

/* The small font has a-tilde and no o-tilde (small_fix stands 'o' in): its
 * o-acute, a short 'o' under an accent, with a-tilde's tilde in the accent's
 * rows. */
static void small_otilde(UiFontData *f)
{
    const u8 *o = glyph_rec(f, 0xF3), *a = glyph_rec(f, 0xE3);
    u8 *r = f->extra[MARK_OTILDE];
    int x, y;

    if ((u32)f->cell_size > sizeof f->extra[0] || o == NULL || a == NULL) {
        return;
    }
    memcpy(r, o, (size_t)f->cell_size);
    for (y = 0; y < TILDE_ROWS; y++) {
        for (x = 0; x < f->cell_w; x++) {
            px_set(f, r + 3, x, y, px_get(f, a + 3, x, y));
        }
    }
    f->has_extra[MARK_OTILDE] = 1;
}

/* The rows holding the letter (value 1) in a record: first and last, -1
 * when none. */
static void ink_rows(const UiFontData *f, const u8 *bm, int *y0, int *y1)
{
    int x, y;

    *y0 = *y1 = -1;
    for (y = 0; y < f->cell_h; y++) {
        for (x = 0; x < f->cell_w; x++) {
            if (px_get(f, bm, x, y) == 1) {
                if (*y0 < 0) {
                    *y0 = y;
                }
                *y1 = y;
            }
        }
    }
}

static void port_marks(UiFontData *f)
{
    const u8 *apos = glyph_rec(f, '\''), *stop = glyph_rec(f, '.'), *ex = glyph_rec(f, 'x');
    int x, y, y0, y1;

    if ((u32)f->cell_size > sizeof f->extra[0] || f->map == NULL) {
        return;
    }
    /* the straight apostrophe: rows above the mark as they are, its first
     * row of letter repeated down to its last, then the shadow under it */
    if (apos != NULL && f->map[0xFF07] == 0xFFFF) {
        u8 *r = f->extra[MARK_APOS], *bm = r + 3;

        memcpy(r, apos, (size_t)f->cell_size);
        ink_rows(f, apos + 3, &y0, &y1);
        if (y0 >= 0) {
            for (y = y0; y < f->cell_h; y++) {
                for (x = 0; x < f->cell_w; x++) {
                    int top = px_get(f, apos + 3, x, y0);

                    px_set(f, bm, x, y, y <= y1 ? top : (y == y1 + 1 && top != 0 ? 2 : 0));
                }
            }
            f->has_extra[MARK_APOS] = 1;
        }
    }
    /* the straight double quote: the apostrophe twice, the second one the
     * letter's width and a pixel to the right (a letter wins over a shadow) */
    if (f->has_extra[MARK_APOS] && f->map[0xFF02] == 0xFFFF) {
        const u8 *a = f->extra[MARK_APOS];
        u8 *r = f->extra[MARK_QUOTE], *bm = r + 3;
        int cx0 = -1, cx1 = -1, off;

        ink_rows(f, a + 3, &y0, &y1);
        for (x = 0; x < f->cell_w; x++) {
            if (px_get(f, a + 3, x, y0) == 1) {
                if (cx0 < 0) {
                    cx0 = x;
                }
                cx1 = x;
            }
        }
        off = cx1 - cx0 + 2;
        if (cx0 >= 0 && a[1] + off <= f->cell_w) {
            memcpy(r, a, (size_t)f->cell_size);
            for (y = 0; y < f->cell_h; y++) {
                for (x = 0; x < f->cell_w; x++) {
                    int p = px_get(f, a + 3, x, y), q = px_get(f, a + 3, x - off, y);

                    px_set(f, bm, x, y, p == 1 || q == 1 ? 1 : (p != 0 ? p : q));
                }
            }
            r[1] = (u8)(a[1] + off);
            r[2] = (u8)(a[2] + off);
            f->has_extra[MARK_QUOTE] = 1;
        }
    }
    /* the dot: a disc (4 pixels across in the two larger fonts, 3 in the
     * small one), set where the full stop is across and at the middle of x
     * down; its shadow as the full stop's */
    if (stop != NULL && ex != NULL && f->map[0x2022] == 0xFFFF) {
        static const char *const disc4[4] = { ".##.", "####", "####", ".##." };
        static const char *const disc3[3] = { ".#.", "###", ".#." };
        u8 *r = f->extra[MARK_DOT], *bm = r + 3;
        int d = f->cell_h >= 13 ? 4 : 3, sx = f->cell_w, sy0, sy1, xy0, xy1, top, round;

        ink_rows(f, stop + 3, &sy0, &sy1);
        ink_rows(f, ex + 3, &xy0, &xy1);
        for (y = 0; y < f->cell_h; y++) {
            for (x = 0; x < f->cell_w; x++) {
                if (px_get(f, stop + 3, x, y) == 1 && x < sx) {
                    sx = x;
                }
            }
        }
        if (sy0 >= 0 && xy0 >= 0 && sx < f->cell_w) {
            /* a shadow above the full stop: the font draws it all round */
            round = sy0 > 0 && px_get(f, stop + 3, sx, sy0 - 1) == 2;
            top = (xy0 + xy1 + 1) / 2 - d / 2;
            memcpy(r, stop, 3);
            memset(bm, 0, (size_t)f->cell_size - 3);
            for (y = 0; y < d; y++) {
                for (x = 0; x < d; x++) {
                    if ((d == 4 ? disc4[y][x] : disc3[y][x]) == '#') {
                        px_set(f, bm, sx + x, top + y, 1);
                    }
                }
            }
            for (y = 0; y < f->cell_h; y++) {
                for (x = 0; x < f->cell_w; x++) {
                    int n = 0, dx, dy;

                    if (px_get(f, bm, x, y) != 0) {
                        continue;
                    }
                    for (dy = -1; dy <= 1; dy++) {
                        for (dx = -1; dx <= 1; dx++) {
                            if ((round || (dx <= 0 && dy <= 0)) && px_get(f, bm, x + dx, y + dy) == 1) {
                                n = 1;
                            }
                        }
                    }
                    if (n) {
                        px_set(f, bm, x, y, 2);
                    }
                }
            }
            /* the advance: the full stop's, wider by the disc's extra width */
            r[1] = (u8)(stop[1] + d - 2);
            r[2] = (u8)(stop[2] + d - 2);
            f->has_extra[MARK_DOT] = 1;
        }
    }
}

int ui_font_load_nftr(int font, const u8 *data, u32 size)
{
    UiFontData *f;
    UiFontData tmp;
    u8 *copy;

    if (font < 0 || font > 2 || data == NULL) {
        return -1;
    }
    copy = (u8 *)malloc(size);
    if (copy == NULL) {
        return -1;
    }
    memcpy(copy, data, size);
    memset(&tmp, 0, sizeof tmp);
    if (font_parse(&tmp, copy, size) != 0) {
        free(copy);
        return -1;
    }
    f = &g_font[font];
    font_free(f);
    *f = tmp;
    f->data = copy;
    f->size = size;
    f->tried = 1;
    f->ok = 1;
    if (font == 1) {
        small_fix(f, 0);
        small_otilde(f);
    }
    port_marks(f);
    return 0;
}

static void font_ensure(int font)
{
    UiFontData *f = &g_font[font];
    u32 size = 0;
    u8 *m;

    if (f->tried) {
        return;
    }
    f->tried = 1;
    m = ui_arc_member(UI_ARC_FONT, (u32)font, &size);
    if (m == NULL) {
        return;
    }
    if (font_parse(f, m, size) == 0) {
        f->data = m;
        f->size = size;
        f->ok = 1;
        if (font == 1) {
            int cartridge = bw_vfs_member_overrides == NULL || bw_vfs_member_overrides("a/0/2/3") == 0;

            small_fix(f, cartridge);
            if (cartridge) {
                small_signs(f);
            }
            small_otilde(f);
        }
        port_marks(f);
    } else {
        free(m);
    }
}

int ui_font_glyph(int font, u32 code, UiGlyph *out)
{
    UiFontData *f;
    u32 g;
    const u8 *rec;

    if (font < 0 || font > 2) {
        return 0;
    }
    font_ensure(font);
    f = &g_font[font];
    if (!f->ok) {
        return 0;
    }
    g = code < 0x10000u ? f->map[code] : 0xFFFFu;
    if (g == 0xFFFFu) {
        /* the port's own marks (port_marks) */
        int k = code == 0xFF07u ? MARK_APOS : code == 0xFF02u ? MARK_QUOTE : code == 0x2022u ? MARK_DOT : -1;

        if (k >= 0 && f->has_extra[k]) {
            rec = f->extra[k];
            out->bearing = (int)(signed char)rec[0];
            out->adv = rec[2];
            out->cell_w = f->cell_w;
            out->cell_h = f->cell_h;
            out->bitmap = rec + 3;
            return 1;
        }
    }
    if (g == 0xFFFFu || g >= f->glyph_count) {
        g = f->map['?'];
        if (g == 0xFFFFu || g >= f->glyph_count) {
            return 0;
        }
    }
    rec = f->data + f->glyph_off + g * (u32)f->cell_size;
    if (code == 0xF9u && f->has_ugrave) {
        rec = f->ugrave;
    }
    if (font == 1) {
        int k = sign_slot(code);

        if (k >= 0 && f->has_sign[k]) {
            rec = f->sign[k];
        }
    }
    /* (only where small_fix stood the plain letter in: a mod's font may have its own) */
    if (((code == 0xF5u && g == f->map['o']) || (code == 0xD5u && g == f->map['O'])) && f->has_extra[MARK_OTILDE]) {
        rec = f->extra[MARK_OTILDE];
    }
    out->bearing = (int)(signed char)rec[0];
    out->adv = rec[2];
    out->cell_w = f->cell_w;
    out->cell_h = f->cell_h;
    out->bitmap = rec + 3;
    return 1;
}

int ui_font_fallback_adv(int font)
{
    return font == 0 ? 8 : 6;
}

/* ------------------------------------------------------------------ */
/* Archives                                                            */
/* ------------------------------------------------------------------ */

static const char *const k_arc_path[UI_ARC_COUNT] = {
    "a/0/2/3",              /* UI_ARC_FONT     */
    "a/0/2/5",              /* UI_ARC_ITEM     */
    "a/0/0/7",              /* UI_ARC_MON      */
    "a/0/1/6",              /* UI_ARC_PERSONAL */
    "a/0/3/1",              /* UI_ARC_WALK1    */
    "a/0/3/2",              /* UI_ARC_WALK2    */
    "a/0/4/0",              /* UI_ARC_CARD     */
    "a/0/7/1",              /* UI_ARC_FMENU    */
    "a/0/8/3",              /* UI_ARC_APP      */
    "a/0/8/5",              /* UI_ARC_TOWNMAP  */
    "a/0/8/6",              /* UI_ARC_TOWNINFO */
    "a/0/4/5",              /* UI_ARC_PROPS    */
    "a/0/7/8",              /* UI_ARC_SUMMARY  */
    "a/1/1/6",              /* UI_ARC_PCBOX    */
    "a/0/8/8",              /* UI_ARC_BAG      */
    "a/1/5/5",              /* UI_ARC_MAIL     */
    "a/1/1/8",              /* UI_ARC_NAMEIN   */
    "a/0/3/4",              /* UI_ARC_GIFT     */
};

static BwArcFile g_arc[UI_ARC_COUNT];
static int       g_arc_state[UI_ARC_COUNT];     /* 0 not tried, 1 open, -1 failed */

u32 ui_arc_member_size(int slot, u32 member)
{
    long n;

    if (slot < 0 || slot >= UI_ARC_COUNT) {
        return 0;
    }
    if (g_arc_state[slot] == 0) {
        g_arc_state[slot] = bw_arc_open(&g_arc[slot], k_arc_path[slot]) == 0 ? 1 : -1;
    }
    if (g_arc_state[slot] != 1 || member >= g_arc[slot].count) {
        return 0;
    }
    n = bw_arc_member_size(&g_arc[slot], member);
    return n > 0 ? (u32)n : 0u;
}

u8 *ui_arc_member(int slot, u32 member, u32 *size)
{
    long n = (long)ui_arc_member_size(slot, member);
    u8 *buf;

    if (n == 0) {
        return NULL;
    }
    buf = (u8 *)malloc((size_t)n);
    if (buf == NULL) {
        return NULL;
    }
    if (bw_arc_read_member(&g_arc[slot], member, buf, (u32)n) != n) {
        free(buf);
        return NULL;
    }
    if (size != NULL) {
        *size = (u32)n;
    }
    return buf;
}

void ui_assets_reset(void)
{
    int i;

    for (i = 0; i < 3; i++) {
        font_free(&g_font[i]);
    }
    for (i = 0; i < UI_ARC_COUNT; i++) {
        if (g_arc_state[i] == 1) {
            bw_arc_close(&g_arc[i]);
        }
        g_arc_state[i] = 0;
    }
    ui_icons_reset();
    ui_sprites_reset();
}

/* ------------------------------------------------------------------ */
/* Images                                                              */
/* ------------------------------------------------------------------ */

u8 *ui_decode_4bpp(const u8 *tiles, int tiles_w, int tiles_h,
                   const u16 *pal16, int crop_w, int crop_h)
{
    u8 *rgba;
    int x, y;

    (void)tiles_h;
    rgba = (u8 *)calloc((size_t)crop_w * (size_t)crop_h, 4);
    if (rgba == NULL) {
        return NULL;
    }
    for (y = 0; y < crop_h; y++) {
        for (x = 0; x < crop_w; x++) {
            u32 t, b;
            int v;
            u8 *d;

            t = (u32)((y >> 3) * tiles_w + (x >> 3));
            b = tiles[t * 32 + (u32)(((y & 7) * 4) + ((x & 7) >> 1))];
            v = (x & 1) ? (int)(b >> 4) : (int)(b & 15);
            if (v == 0) {
                continue;
            }
            d = rgba + ((size_t)y * (size_t)crop_w + (size_t)x) * 4;
            d[0] = (u8)(((pal16[v] & 31) * 255) / 31);
            d[1] = (u8)((((pal16[v] >> 5) & 31) * 255) / 31);
            d[2] = (u8)((((pal16[v] >> 10) & 31) * 255) / 31);
            d[3] = 255;
        }
    }
    return rgba;
}

/*
 * engine/avatar/avatar_black.c -- Black's and White's player pictures: where
 * Hilbert's and Hilda's palettes are, which of their entries each part owns,
 * and the 2D pictures in the battle front's palette.  Their masks are made
 * from the pictures (avatar_mask.c).  Black 2 and White 2 have their own:
 * games/bw2/avatar/.
 */
#include <stdlib.h>
#include <string.h>

#include "avatar.h"
#include "avatar_int.h"

/* Where each set's palette is in the cartridge: the field forms' in a/0/4/9
 * (member 6 Hilbert walking, 7 Hilbert cycling, a shade different, and 9
 * Hilda walking; every field form of a body uses one of them), the
 * battle's in the trainer blocks' own palettes (8 members a block, the
 * palette last): a/0/7/3 blocks 0 and 1 the back with the throw, a/0/7/2
 * blocks 0 and 1 the front. */
static const AvatarSetSource k_src[AVATAR_SET_COUNT] = {
    { "a/0/4/9", 6, 0 }, { "a/0/4/9", 7, 0 }, { "a/0/4/9", 9, 0 },
    { "a/0/7/3", 0 * 8 + 7, 1 }, { "a/0/7/3", 1 * 8 + 7, 1 },
    { "a/0/7/2", 0 * 8 + 7, 1 }, { "a/0/7/2", 1 * 8 + 7, 1 },
};

#define NONE 0xFF

static const AvatarSetSpec k_sets[AVATAR_SET_COUNT] = {
    /* hero field (and field_alt: the same roles) */
    { { { { NONE }, 0, { 11, 8 }, 2, 11 },
        { { 3, 4 }, 2, { NONE }, 0, 3 },
        { { NONE }, 0, { 1, 2, 8, 14 }, 4, 1 },
        { { 12, 10 }, 2, { 11 }, 1, 12 } }, 15, 8, .body = 0 },
    { { { { NONE }, 0, { 11, 8 }, 2, 11 },
        { { 3, 4 }, 2, { NONE }, 0, 3 },
        { { NONE }, 0, { 1, 2, 8, 14 }, 4, 1 },
        { { 12, 10 }, 2, { 11 }, 1, 12 } }, 15, 8, .body = 0 },
    /* heroine field */
    { { { { NONE }, 0, { 1, 2, 8 }, 3, 2 },
        { { 5, 6, 7 }, 3, { NONE }, 0, 5 },
        { { 3, 4 }, 2, { NONE }, 0, 3 },
        { { 12, 10, 11 }, 3, { NONE }, 0, 12 } }, 15, 8, .body = 1 },
    /* hero back: 1 the outline, 13 the cap's white and the Poke Ball stay */
    { { { { NONE }, 0, { 7, 11 }, 2, 7 },
        { { 15 }, 1, { NONE }, 0, 15 },
        { { NONE }, 0, { 2, 8 }, 2, 2 },
        { { 14 }, 1, { 9, 10, 12, 2, 8 }, 5, 14 } }, 1, AVATAR_NB_PANTS, .body = 0 },
    /* heroine back: 14 the outline, 5 the vest and 8 the shirt stay */
    { { { { NONE }, 0, { 6, 7, 10, 11, 12, 13 }, 6, 6 },
        { { 1, 2 }, 2, { NONE }, 0, 1 },
        { { 3, 4 }, 2, { NONE }, 0, 3 },
        { { 9 }, 1, { 10, 11, 12, 13, 6, 7 }, 6, 9 } }, 14, 5, .body = 1 },
    /* hero front */
    { { { { NONE }, 0, { 7, 8 }, 2, 8 },
        { { 1, 2 }, 2, { NONE }, 0, 2 },
        { { NONE }, 0, { 13, 14 }, 2, 13 },
        { { 10, 9 }, 2, { 7, 8 }, 2, 10 } }, 15, AVATAR_NB_NONE, .body = 0 },
    /* heroine front: 11 the outline; the lips (4, 5 in the mouth) stay */
    { { { { 2, 3 }, 2, { 1 }, 1, 2 },
        { { NONE }, 0, { 4, 5 }, 2, 5 },
        { { NONE }, 0, { 6, 12 }, 2, 6 },
        { { 10, 9, 7, 8 }, 4, { NONE }, 0, 10 } }, 11, 12, .body = 1 },
};

const AvatarGame g_avatar_game = {
    AVATAR_SET_COUNT, k_src, k_sets,
    { AVATAR_SET_HERO_FIELD, AVATAR_SET_HEROINE_FIELD }, { AVATAR_SET_HERO_FRONT, AVATAR_SET_HEROINE_FRONT },
};

/* ------------------------------------------------------------------ */
/* The 2D pictures                                                     */
/* ------------------------------------------------------------------ */

/*
 * The game draws three 2D pictures of the player in the battle front's
 * palette (the front sets):
 *   - the front's own 2D picture (a/0/7/2 member 0, 8 for Hilda, drawn with
 *     its cells): pixel for pixel the top left 80 x 80 of the front's MCSS
 *     texture (member 1, 9), the picture the front masks are made for.  As
 *     OBJs: the Hall of Fame's trainer (the Wi-Fi Club and its 2D map draw it
 *     for friends: they keep the game's colours, avatar_recolor_tile);
 *   - the intro's (a/1/7/0 member 6, 10, cells 5, 9): the same pose,
 *     redrawn in places (avatar_mask_intro).  As OBJs, in the new game's
 *     intro;
 *   - the trainer card's (a/0/4/0 characters 0x1F, screen 0x2B, 0x2C; 256
 *     colours, the front palette in row 4, 5): its own smaller drawing
 *     (avatar_mask_card).  A BG of the card (the two-screen layout); the
 *     one-screen layout's card and save screen draw it themselves
 *     (engine/ui/menus/), through avatar_recolor_tile8 too.
 */
#define PIC AVATAR_PIC

static const int k_front_set[2] = { AVATAR_SET_HERO_FRONT, AVATAR_SET_HEROINE_FRONT };

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }

/* The front's picture: the top left 80 x 80 of the 4bpp linear texture. */
static int load_front(AvatarPic *p, int body)
{
    u32 n, len, w, x, y;
    u8 *f = avatar_member("a/0/7/2", body ? 9u : 1u, &n);
    const u8 *s = f != NULL ? avatar_section(f, n, "RAHC", &len) : NULL;
    int ok = 0;

    if (s != NULL && len > 0x20) {
        w = (u32)rd16(s + 10) * 8u;
        if (w >= PIC && 0x20u + (PIC - 1u) * (w / 2u) + PIC / 2u <= len) {
            for (y = 0; y < PIC; y++) {
                for (x = 0; x < PIC; x++) {
                    u8 b = s[0x20u + y * (w / 2u) + x / 2u];

                    p->idx[y * PIC + x] = (u8)((x & 1u) ? (b >> 4) : (b & 15u));
                }
            }
            p->w = p->h = PIC;
            ok = 1;
        }
    }
    free(f);
    return ok && avatar_pal_entry0("a/0/7/2", body ? 15u : 7u, &p->entry0) == 0 ? 0 : -1;
}

/* The intro's picture: its 4bpp characters (1D) drawn with the first cell
 * of its cell bank, placed at the cell's top left (as the front's own 2D
 * picture is). */
static int load_intro(AvatarPic *p, int body)
{
    static const u8 k_size[3][4][2] = {
        { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
        { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
        { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
    };
    u32 nc, ne, lc, le, i;
    u8 *fc = avatar_member("a/1/7/0", body ? 10u : 6u, &nc);
    u8 *fe = avatar_member("a/1/7/0", body ? 9u : 5u, &ne);
    const u8 *chr = fc != NULL ? avatar_section(fc, nc, "RAHC", &lc) : NULL;
    const u8 *ceb = fe != NULL ? avatar_section(fe, ne, "KBEC", &le) : NULL;
    int ok = 0;

    memset(p->idx, 0, sizeof p->idx);
    if (chr != NULL && ceb != NULL && le >= 0x20 && lc > 0x20) {
        u32 nbanks = rd16(ceb + 8), btype = rd16(ceb + 10), boff = rd32(ceb + 12), shift = rd32(ceb + 16);
        u32 base = 8u + boff, esz = btype == 1 ? 16u : 8u, ncells, oam;
        int minx = 1 << 20, miny = 1 << 20, pass;

        if (base + 8u <= le && shift < 4) {
            ncells = rd16(ceb + base);
            oam = base + nbanks * esz + rd32(ceb + base + 4);
            ok = ncells > 0 && oam + ncells * 6u <= le;
            /* pass 0: the cell's extent; pass 1: the pixels */
            for (pass = 0; ok && pass < 2; pass++) {
                for (i = 0; i < ncells; i++) {
                    u32 a0 = rd16(ceb + oam + i * 6u), a1 = rd16(ceb + oam + i * 6u + 2u);
                    u32 a2 = rd16(ceb + oam + i * 6u + 4u), sh = a0 >> 14, sz = a1 >> 14;
                    int y = (int)(a0 & 0xFFu), x = (int)(a1 & 0x1FFu), hf = (a1 >> 12) & 1, vf = (a1 >> 13) & 1;
                    u32 w, h, t = (a2 & 0x3FFu) << shift, tx, ty;

                    if (sh > 2) {
                        ok = 0;
                        break;
                    }
                    w = k_size[sh][sz][0];
                    h = k_size[sh][sz][1];
                    y = y >= 128 ? y - 256 : y;
                    x = x >= 256 ? x - 512 : x;
                    if (pass == 0) {
                        minx = x < minx ? x : minx;
                        miny = y < miny ? y : miny;
                        continue;
                    }
                    for (ty = 0; ty < h; ty++) {
                        for (tx = 0; tx < w; tx++) {
                            u32 c = t + (ty / 8u) * (w / 8u) + tx / 8u, o = 0x20u + c * 32u + (ty % 8u) * 4u + (tx % 8u) / 2u;
                            int X = x - minx + (int)(hf ? w - 1u - tx : tx), Y = y - miny + (int)(vf ? h - 1u - ty : ty);
                            u8 v;

                            if (o >= lc || X < 0 || Y < 0 || X >= PIC || Y >= PIC) {
                                continue;
                            }
                            v = (u8)((tx & 1u) ? (chr[o] >> 4) : (chr[o] & 15u));
                            if (v != 0) {
                                p->idx[Y * PIC + X] = v;
                            }
                        }
                    }
                }
            }
        }
    }
    free(fc);
    free(fe);
    p->w = p->h = PIC;
    return ok && avatar_pal_entry0("a/1/7/0", body ? 11u : 7u, &p->entry0) == 0 ? 0 : -1;
}

/* The trainer card's picture: the 8bpp characters through the screen, cut
 * to the figure (the pixels' low four bits: the picture keeps to one
 * palette row). */
static int load_card(AvatarPic *p, int body)
{
    u32 nc, ns, lc, ls, i, sw;
    u8 *fc = avatar_member("a/0/4/0", 0x1Fu, &nc);
    u8 *fs = avatar_member("a/0/4/0", body ? 0x2Cu : 0x2Bu, &ns);
    const u8 *chr = fc != NULL ? avatar_section(fc, nc, "RAHC", &lc) : NULL;
    const u8 *scr = fs != NULL ? avatar_section(fs, ns, "NRCS", &ls) : NULL;
    u8 *full = NULL;
    int ok = 0;

    if (chr != NULL && scr != NULL && ls > 0x14 && (sw = rd16(scr + 8)) > 0 && sw <= 512u) {
        u32 tw = sw / 8u, count = (ls - 0x14u) / 2u, th = count / tw, x0 = 1u << 20, y0 = 1u << 20, x1 = 0, y1 = 0;

        full = (u8 *)calloc((size_t)(tw * 8u) * (th * 8u), 1);
        for (i = 0; full != NULL && i < tw * th; i++) {
            u32 e = rd16(scr + 0x14u + i * 2u), t = e & 0x3FFu, px, py;
            int hf = (e >> 10) & 1, vf = (e >> 11) & 1;

            if (0x20u + (t + 1u) * 64u > lc) {
                continue;
            }
            for (py = 0; py < 8u; py++) {
                for (px = 0; px < 8u; px++) {
                    u8 v = chr[0x20u + t * 64u + py * 8u + px];
                    u32 X = (i % tw) * 8u + (hf ? 7u - px : px), Y = (i / tw) * 8u + (vf ? 7u - py : py);

                    if (v != 0) {
                        full[Y * tw * 8u + X] = v;
                        x0 = X < x0 ? X : x0;
                        y0 = Y < y0 ? Y : y0;
                        x1 = X > x1 ? X : x1;
                        y1 = Y > y1 ? Y : y1;
                    }
                }
            }
        }
        /* the picture keeps the whole tiles the figure lies on (a tile of
         * the BG is then a window of it); the mask is made for the figure
         * cut to its own pixels, which the hand-made cuts are placed in */
        u32 ax0 = x0 & ~7u, ay0 = y0 & ~7u;

        if (full != NULL && x1 >= x0 && y1 >= y0 && (x1 | 7u) - ax0 < PIC && (y1 | 7u) - ay0 < PIC) {
            u32 x, y, cw = x1 - x0 + 1u, ch = y1 - y0 + 1u;
            u8 *cut = (u8 *)malloc((size_t)cw * ch), *cm = (u8 *)malloc((size_t)cw * ch);

            p->w = (int)((x1 | 7u) - ax0 + 1u);
            p->h = (int)((y1 | 7u) - ay0 + 1u);
            for (y = 0; y < (u32)p->h; y++) {
                for (x = 0; x < (u32)p->w; x++) {
                    p->idx[y * (u32)p->w + x] = (u8)(full[(ay0 + y) * tw * 8u + ax0 + x] & 15u);
                }
            }
            memset(p->mask, 0, sizeof p->mask);
            if (cut != NULL && cm != NULL) {
                for (y = 0; y < ch; y++) {
                    for (x = 0; x < cw; x++) {
                        cut[y * cw + x] = p->idx[(y0 - ay0 + y) * (u32)p->w + x0 - ax0 + x];
                    }
                }
                avatar_mask_card(k_front_set[body], cut, (int)cw, (int)ch, cm);
                for (y = 0; y < ch; y++) {
                    for (x = 0; x < cw; x++) {
                        p->mask[(y0 - ay0 + y) * (u32)p->w + x0 - ax0 + x] = cm[y * cw + x];
                    }
                }
                ok = 1;
            }
            free(cut);
            free(cm);
        }
    }
    free(full);
    free(fc);
    free(fs);
    p->entry0 = 0;
    return ok ? 0 : -1;
}

int avatar_pic_load(int kind, int body, AvatarPic *p)
{
    int ok;

    if (kind == PK_FRONT) {
        ok = load_front(p, body) == 0;
        if (ok) {
            avatar_mask(k_front_set[body], p->idx, PIC, PIC, 1, p->mask);
        }
    } else if (kind == PK_INTRO) {
        AvatarPic *f = (AvatarPic *)calloc(1, sizeof *f);

        ok = f != NULL && load_front(f, body) == 0 && load_intro(p, body) == 0;
        if (ok) {
            avatar_mask_intro(k_front_set[body], p->idx, f->idx, p->mask);
        }
        free(f);
    } else {
        ok = load_card(p, body) == 0;   /* (masked as it is read) */
    }
    return ok ? 0 : -1;
}

/*
 * engine/ui/menus/trainer_picture.c -- the player's picture, as the Trainer Card has it.
 */

#include "menus.h"

/* engine/avatar/avatar.h: the trainer in the avatar's look */
extern int avatar_recolor_tile8(const u16 pal[16], const u8 px[64], u8 rgb[64 * 3]) __attribute__((weak));

/* ---- the trainer's picture, from the card's own data ---- */

/* The card's front draws the player on a 256 colour background layer
 * (ov111 VIEWER_MAIN_LoadBgResources): the characters are a/0/4/0 member
 * 0x1F, the screen member 0x2B for the hero and 0x2C for the heroine, and
 * the figures' colours are entries 64 to 127 of the card's palettes (the
 * same in every one of members 5 to 0x14).  The figure stands inside the
 * picture window, x 160 to 239 and y 16 to 95 of the screen; colour 0 is
 * see-through. */
#define PIC_X 160
#define PIC_Y 16
#define PIC_CHARS   0x1F
#define PIC_SCREEN  0x2B
#define PIC_PALETTE 6

static u8 g_pic[PIC_W * PIC_H * 4];
int g_menu_pic_ok = -1;       /* -1 not loaded, 0 no data, 1 loaded */
int g_menu_pic_sex = -1;
u32 g_menu_pic_gen;           /* the game data the picture was read from (eidos_ui_data_generation) */
u32 g_menu_pic_look;          /* and the avatar's look (avatar_version) */
UiImage g_menu_pic_im = { PIC_W, PIC_H, g_pic };

/* The body of a section of a Nitro file, or NULL. */
static const u8 *nitro_block(const u8 *d, u32 size, const char *magic, u32 *bsize)
{
    u32 off = 16;

    while (off + 8 <= size) {
        u32 len = rd32(d, off + 4);

        if (memcmp(d + off, magic, 4) == 0 && len >= 8 && off + len <= size) {
            *bsize = len - 8;
            return d + off + 8;
        }
        if (len < 8) {
            break;
        }
        off += len;
    }
    return NULL;
}

void menu_pic_load(int sex)
{
    static u8 vidx[PIC_W * PIC_H];
    u32 cs = 0, ss = 0, ps = 0, cb, sb, pb;
    u8 *cf = ui_arc_member(UI_ARC_CARD, PIC_CHARS, &cs);
    u8 *sf = ui_arc_member(UI_ARC_CARD, PIC_SCREEN + (sex == 1), &ss);
    u8 *pf = ui_arc_member(UI_ARC_CARD, PIC_PALETTE, &ps);
    const u8 *chr = cf != NULL ? nitro_block(cf, cs, "RAHC", &cb) : NULL;
    const u8 *scr = sf != NULL ? nitro_block(sf, ss, "NRCS", &sb) : NULL;
    const u8 *pal = pf != NULL ? nitro_block(pf, ps, "TTLP", &pb) : NULL;

    g_menu_pic_ok = 0;
    g_menu_pic_sex = sex;
    g_menu_pic_gen = eidos_ui_data_generation();
    g_menu_pic_look = PIC_LOOK();
    if (chr != NULL && scr != NULL && pal != NULL && cb > 0x18 && sb > 0x0C && pb > 0x10) {
        u32 csize = rd32(chr, 0x10), ntiles, sw, x, y;
        const u8 *tiles = chr + 0x18;
        const u8 *map = scr + 0x0C;
        const u8 *cols = pal + 0x10;
        u32 ncols = rd32(pal, 0x08) / 2;

        if (csize > cb - 0x18) {
            csize = cb - 0x18;
        }
        ntiles = csize / 64;
        sw = rd16(scr, 0) / 8;
        for (y = 0; y < PIC_H; y++) {
            for (x = 0; x < PIC_W; x++) {
                u32 sx = PIC_X + x, sy = PIC_Y + y, at = (sy / 8) * sw + sx / 8;
                u32 e = at * 2 + 1 < sb - 0x0C ? rd16(map, at * 2) : 0;
                u32 t = e & 0x3FF, tx = sx & 7, ty = sy & 7, v = 0;
                u8 *d = g_pic + ((size_t)y * PIC_W + x) * 4;

                if (e & 0x400) tx = 7 - tx;
                if (e & 0x800) ty = 7 - ty;
                if (t < ntiles) {
                    v = tiles[t * 64 + ty * 8 + tx];
                }
                if (v != 0 && v < ncols) {
                    u32 c = rd16(cols, v * 2);

                    d[0] = (u8)((c & 31) * 255 / 31);
                    d[1] = (u8)(((c >> 5) & 31) * 255 / 31);
                    d[2] = (u8)(((c >> 10) & 31) * 255 / 31);
                    d[3] = 255;
                } else {
                    d[0] = d[1] = d[2] = d[3] = 0;
                }
                vidx[y * PIC_W + x] = (u8)(v < ncols ? v : 0);
            }
        }
        /* the player in the avatar's look (engine/avatar, avatar_recolor_tile8):
         * tile by tile, each in its one palette row */
        for (y = 0; avatar_recolor_tile8 != NULL && y < PIC_H; y += 8) {
            for (x = 0; x < PIC_W; x += 8) {
                u8 px[64], rgb[64 * 3];
                u16 row[16];
                u32 k, r = 16;

                for (k = 0; k < 64; k++) {
                    u32 v = vidx[(y + k / 8) * PIC_W + x + k % 8];

                    px[k] = (u8)(v & 15);
                    if (v != 0) {
                        r = r == 16 || r == v >> 4 ? v >> 4 : 17;
                    }
                }
                if (r >= 16 || r * 16 + 15 >= ncols) {
                    continue;           /* empty, or two rows */
                }
                for (k = 0; k < 16; k++) {
                    row[k] = (u16)rd16(cols, (r * 16 + k) * 2);
                }
                if (avatar_recolor_tile8(row, px, rgb)) {
                    for (k = 0; k < 64; k++) {
                        u8 *d = g_pic + ((size_t)(y + k / 8) * PIC_W + x + k % 8) * 4;

                        if (px[k] != 0) {
                            d[0] = rgb[k * 3];
                            d[1] = rgb[k * 3 + 1];
                            d[2] = rgb[k * 3 + 2];
                        }
                    }
                }
            }
        }
        g_menu_pic_ok = 1;
    }
    free(cf);
    free(sf);
    free(pf);
}

/* The picture, read when it is asked for the first time or has changed; NULL when the card has none. */
const UiImage *menu_player_picture(int sex)
{
    if (PIC_STALE(sex)) {
        menu_pic_load(sex);
    }
    return g_menu_pic_ok == 1 ? &g_menu_pic_im : NULL;
}

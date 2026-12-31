/*
 * games/bw2/avatar/sets.c -- Black 2's and White 2's player pictures: where
 * Nate's and Rosa's palettes are, and which of their entries each part takes
 * (engine/avatar/avatar_int.h; Black's are in engine/avatar/avatar_black.c).
 *
 * The palettes use every entry for several things (Nate's darkest brown is
 * hair, the edge of a hand and the sole of a shoe), so every entry here is
 * shared, and masks.c says dot by dot whose it is.
 *
 *   hair      the hair
 *   accent    "Outfit": Nate's jacket, Rosa's sleeves
 *   trousers  Nate's trousers, Rosa's culottes
 *   skin      the skin, with the edges and shadows on it
 *   visor     Nate's visor, wristband and shoes; Rosa's visor band, bow, bag,
 *             the print on her shirt and her shoes
 */
#include <stdlib.h>
#include <string.h>

#include "avatar.h"
#include "avatar_int.h"

enum { NATE_FIELD, ROSA_FIELD, NATE_BACK, ROSA_BACK, ROSA_BACK_GLOVE, NATE_FRONT, ROSA_FRONT, SETS };

/* Every field form of a body has the walking sprite's palette.  The battle's
 * backs are blocks of eight members, the palette last; the ones that catch
 * with a glove (blocks 9 and 10) have the same palette, but for one entry of
 * Rosa's.  The fronts are blocks 0 and 1, and 142 and 143 with the glove. */
static const AvatarSetSource k_src[SETS] = {
    { "a/0/4/8", 209, 0 }, { "a/0/4/8", 218, 0 },
    { "a/0/7/2", 0 * 8 + 7, 1 }, { "a/0/7/2", 1 * 8 + 7, 1 }, { "a/0/7/2", 10 * 8 + 7, 1 },
    { "a/0/7/1", 0 * 8 + 7, 1 }, { "a/0/7/1", 1 * 8 + 7, 1 },
};

/* a part's entries, all shared, and its reference shade */
#define PART(n, main, ...) { { 0 }, 0, { __VA_ARGS__ }, n, main }

#define ROSA_BACK_PARTS \
    { PART(3, 11, 10, 11, 12), PART(2, 6, 5, 6), PART(4, 7, 7, 8, 9, 10), PART(4, 1, 1, 10, 11, 12), PART(2, 3, 3, 4) }

static const AvatarSetSpec k_sets[SETS] = {
    { { PART(3, 11, 6, 8, 11), PART(3, 7, 2, 5, 7), PART(3, 14, 6, 9, 14), PART(5, 12, 6, 8, 10, 11, 12),
        PART(3, 3, 1, 3, 4) }, 15, AVATAR_NB_NONE, .body = 0 },
    { { PART(3, 2, 1, 2, 7), PART(2, 11, 11, 12), PART(5, 3, 1, 2, 3, 4, 7), PART(5, 9, 1, 2, 7, 8, 9),
        PART(4, 5, 5, 6, 11, 12) }, 15, AVATAR_NB_NONE, .body = 1 },
    { { PART(4, 15, 6, 10, 14, 15), PART(2, 8, 8, 9), PART(3, 3, 3, 4, 5), PART(5, 11, 6, 11, 12, 14, 15),
        PART(1, 13, 13) }, 1, AVATAR_NB_NONE, .body = 0, .apart = 70, .skin_floor = 60 },
    { ROSA_BACK_PARTS, 15, AVATAR_NB_NONE, .body = 1, .apart = 70, .skin_floor = 60 },
    { ROSA_BACK_PARTS, 15, AVATAR_NB_NONE, .body = 1, .apart = 70, .skin_floor = 60 },
    { { PART(2, 8, 8, 14), PART(3, 4, 4, 5, 6), PART(3, 1, 1, 12, 13), PART(4, 10, 7, 8, 9, 10), PART(2, 2, 2, 8) },
      15, AVATAR_NB_NONE, .body = 0, .apart = 70, .skin_floor = 60 },
    { { PART(2, 3, 2, 3), PART(2, 14, 13, 14), PART(3, 6, 6, 7, 8), PART(6, 10, 2, 3, 7, 8, 9, 10), PART(4, 5, 4, 5, 13, 14) },
      11, AVATAR_NB_NONE, .body = 1, .apart = 70, .skin_floor = 60 },
};

const AvatarGame g_avatar_game = {
    SETS, k_src, k_sets, { NATE_FIELD, ROSA_FIELD }, { NATE_FRONT, ROSA_FRONT },
};

/*
 * The 2D pictures.  All of them are one drawing, the standing figure at the
 * right of the front's texture, tile for tile: the Hall of Fame's, the Trainer
 * Card's (a/0/3/9, characters 36, screens 50 and 51) and the World
 * Tournament's (a/2/9/1).  The second kind is the figure with the glove.
 */
#define TEX_W 256
#define TEX_H 128
#define FIGURE_X (TEX_W - AVATAR_PIC)

int avatar_pic_load(int kind, int body, AvatarPic *p)
{
    const u32 block = (kind == PK_INTRO ? 142u : 0u) + (body ? 1u : 0u);
    u32 n, len, x, y;
    u8 *f = avatar_member("a/0/7/1", block * 8u + 1u, &n), *tex = (u8 *)malloc(2u * TEX_W * TEX_H);
    const u8 *s = f != NULL ? avatar_section(f, n, "RAHC", &len) : NULL;
    int ok = s != NULL && tex != NULL && len >= 0x20u + TEX_W * TEX_H / 2u && avatar_pal_entry0("a/0/7/1", block * 8u + 7u, &p->entry0) == 0;

    if (ok) {
        for (x = 0; x < TEX_W * TEX_H; x++) {
            tex[x] = (u8)((s[0x20u + x / 2u] >> ((x & 1u) * 4u)) & 15u);
        }
        avatar_mask(g_avatar_game.front[body], tex, TEX_W, TEX_H, 1, tex + TEX_W * TEX_H);
        for (y = 0; y < AVATAR_PIC; y++) {
            for (x = 0; x < AVATAR_PIC; x++) {
                p->idx[y * AVATAR_PIC + x] = tex[y * TEX_W + FIGURE_X + x];
                p->mask[y * AVATAR_PIC + x] = tex[TEX_W * TEX_H + y * TEX_W + FIGURE_X + x];
            }
        }
        p->w = p->h = AVATAR_PIC;
    }
    free(tex);
    free(f);
    return ok ? 0 : -1;
}

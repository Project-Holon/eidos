/*
 * engine/avatar/avatar.c -- the player's look (avatar.h): the look kept in
 * the settings, the player's palettes read from the cartridge, and the
 * recolour of one picture.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avatar.h"
#include "avatar_int.h"
#include "port.h"
#include "plat_thread.h"
#include "mp.h"                     /* a session's players see the look */

/* engine/platform/settings.h */
extern void eidos_settings_avatar(int out[5]);
extern void eidos_settings_avatar_set(const int v[5]);

/* Where each set's palette is in the cartridge: the field forms' in a/0/4/9
 * (member 6 Hilbert walking, 7 Hilbert cycling, a shade different, and 9
 * Hilda walking; every field form of a body uses one of them), the
 * battle's in the trainer blocks' own palettes (8 members a block, the
 * palette last): a/0/7/3 blocks 0 and 1 the back with the throw, a/0/7/2
 * blocks 0 and 1 the front. */
static const struct { const char *arc; u32 member; int nclr; } k_src[AVATAR_SET_COUNT] = {
    { "a/0/4/9", 6, 0 }, { "a/0/4/9", 7, 0 }, { "a/0/4/9", 9, 0 },
    { "a/0/7/3", 0 * 8 + 7, 1 }, { "a/0/7/3", 1 * 8 + 7, 1 },
    { "a/0/7/2", 0 * 8 + 7, 1 }, { "a/0/7/2", 1 * 8 + 7, 1 },
};
static u16 g_pal[AVATAR_SET_COUNT][16];
static int g_init;                     /* 0 not tried, 1 read, -1 not there */
static u32 g_version = 1;

/* Whether the game running is one of the Multiplayer screen's: a session,
 * the new game of a mode, or a save under Your games (sdk/mp.h,
 * sdk/mod_menu.h, sdk/save_slots.h; weak: the tests link without them). */
extern u32 bw_mp_player_count(void) __attribute__((weak));
extern int bw_mod_menu_mode_running(void) __attribute__((weak));
extern int bw_slots_current_hidden(void) __attribute__((weak));

static int look_shown(void)
{
    static int last = -1;
    int on = (bw_mp_player_count != NULL && bw_mp_player_count() > 0) ||
             (bw_mod_menu_mode_running != NULL && bw_mod_menu_mode_running()) ||
             (bw_slots_current_hidden != NULL && bw_slots_current_hidden());

    if (on != last) {
        if (last >= 0) {
            g_version++;            /* every picture of the player is made again */
        }
        last = on;
    }
    return on;
}

int avatar_own_look_shown(void)
{
    return look_shown();
}

u32 avatar_version(void)
{
    (void)look_shown();
    return g_version;
}

/* ------------------------------------------------------------------ */
/* The look                                                            */
/* ------------------------------------------------------------------ */

static AvatarLook clamp_look(const int v[5])
{
    AvatarLook l;

    l.body = (u8)(v[0] == 1 ? 1 : 0);
    l.hair = (u8)(v[1] > 0 && v[1] < AVATAR_HAIR_COUNT ? v[1] : 0);
    l.accent = (u8)(v[2] > 0 && v[2] < AVATAR_ACCENT_COUNT ? v[2] : 0);
    l.pants = (u8)(v[3] > 0 && v[3] < AVATAR_PANTS_COUNT ? v[3] : 0);
    l.skin = (u8)(v[4] > 0 && v[4] < AVATAR_SKIN_COUNT ? v[4] : 0);
    return l;
}

void avatar_look(AvatarLook *out)
{
    int v[5];

    eidos_settings_avatar(v);
    *out = clamp_look(v);
}

void avatar_look_now(AvatarLook *out)
{
    avatar_look(out);
    if (!look_shown()) {
        out->hair = out->accent = out->pants = out->skin = 0;
    }
}

/* avatar_look_now, and avatar_version's answer of the same moment: the 2D
 * recolours ask both for every tile, and look_shown (the save list behind
 * bw_slots_current_hidden) is the costly part, so it is asked once. */
static u32 look_now_version(AvatarLook *out)
{
    avatar_look_now(out);
    return g_version;
}

void avatar_set_look(const AvatarLook *look)
{
    int v[5];

    v[0] = look->body;
    v[1] = look->hair;
    v[2] = look->accent;
    v[3] = look->pants;
    v[4] = look->skin;
    eidos_settings_avatar_set(v);
    g_version++;                    /* every recoloured picture is made again */
    bw_mp_look_changed();           /* the other players of a session see it */
}

void avatar_look_bytes(u8 out[5])
{
    AvatarLook l;

    avatar_look(&l);
    out[0] = l.body;
    out[1] = l.hair;
    out[2] = l.accent;
    out[3] = l.pants;
    out[4] = l.skin;
}

void avatar_look_from_bytes(const u8 in[5], AvatarLook *out)
{
    int v[5], i;

    for (i = 0; i < 5; i++) {
        v[i] = in[i];
    }
    *out = clamp_look(v);
}

/* ------------------------------------------------------------------ */
/* The palettes from the cartridge                                     */
/* ------------------------------------------------------------------ */

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }

/* The first palette of a BTX0 file (its TEX0 block's palette list). */
static int btx_palette0(const u8 *d, u32 n, u16 out[16])
{
    u32 t = 0, blocks, i, info, data, num, p, esize, off;

    if (n >= 4 && memcmp(d, "TEX0", 4) != 0) {
        if (n < 0x14) {
            return -1;
        }
        blocks = rd16(d + 0x0E);
        for (i = 0, t = 0; i < blocks && 0x10 + 4 * i + 4 <= n; i++) {
            u32 o = rd32(d + 0x10 + 4 * i);

            if (o + 4 <= n && memcmp(d + o, "TEX0", 4) == 0) {
                t = o;
                break;
            }
        }
        if (t == 0) {
            return -1;
        }
    }
    if (t + 0x3C > n) {
        return -1;
    }
    info = t + rd32(d + t + 0x34);
    data = t + rd32(d + t + 0x38);
    if (info + 12 > n) {
        return -1;
    }
    num = d[info + 1];
    p = info + 12 + num * 4;
    if (num == 0 || p + 8 > n) {
        return -1;
    }
    esize = rd16(d + p);
    (void)esize;
    off = rd16(d + p + 4) << 3;
    if (data + off + 32 > n) {
        return -1;
    }
    for (i = 0; i < 16; i++) {
        out[i] = (u16)rd16(d + data + off + i * 2);
    }
    return 0;
}

/* The first 16 colours of an NCLR palette file (its TTLP block). */
static int nclr_palette0(const u8 *d, u32 n, u16 out[16])
{
    u32 body, dsize, cofs, i;

    if (n < 0x28 || memcmp(d, "RLCN", 4) != 0 || memcmp(d + 0x10, "TTLP", 4) != 0) {
        return -1;
    }
    body = 0x18;
    dsize = rd32(d + body + 8);
    cofs = rd32(d + body + 12);
    if (dsize < 32 || body + cofs + 32 > n) {
        return -1;
    }
    for (i = 0; i < 16; i++) {
        out[i] = (u16)rd16(d + body + cofs + i * 2);
    }
    return 0;
}

int avatar_init(void)
{
    static u32 seen;
    BwArcFile arc;
    int s;

    if (seen != bw_data_generation()) {
        seen = bw_data_generation();    /* the other version's data: its own palettes */
        g_init = 0;
    }
    if (g_init != 0) {
        return g_init > 0 ? 0 : -1;
    }
    g_init = -1;
    for (s = 0; s < AVATAR_SET_COUNT; s++) {
        long size;
        u8 *buf;
        int ok;

        if (bw_arc_open(&arc, k_src[s].arc) != 0) {
            if (getenv("EIDOS_AVATAR_LOG") != NULL) {
                fprintf(stderr, "eidos: avatar: %s cannot be opened\n", k_src[s].arc);
            }
            return -1;
        }
        size = k_src[s].member < arc.count ? bw_arc_member_size(&arc, k_src[s].member) : -1;
        buf = size > 0 ? (u8 *)malloc((size_t)size) : NULL;
        ok = buf != NULL && bw_arc_read_member(&arc, k_src[s].member, buf, (u32)size) == size &&
             (k_src[s].nclr ? nclr_palette0(buf, (u32)size, g_pal[s]) : btx_palette0(buf, (u32)size, g_pal[s])) == 0;
        free(buf);
        bw_arc_close(&arc);
        if (!ok) {
            return -1;
        }
    }
    g_init = 1;
    return 0;
}

u32 avatar_choice_rgb(int body, int part, int id)
{
    int set = body == 1 ? AVATAR_SET_HEROINE_FIELD : AVATAR_SET_HERO_FIELD;
    u16 c;

    if (id > 0) {
        return avatar_choice_target_rgb(part, id);
    }
    if (avatar_init() != 0 || part < 0 || part >= AVATAR_PARTS) {
        return 0x808080u;
    }
    c = g_pal[set][avatar_set_spec(set)->part[part].main];
    return ((u32)((c & 31u) * 255u / 31u) << 16) | ((u32)(((c >> 5) & 31u) * 255u / 31u) << 8) |
           (u32)(((c >> 10) & 31u) * 255u / 31u);
}

/* Which of the player's sets a palette is: -1 none.  Entry 0, the
 * see-through colour, is never drawn: an other player's copy of the sprite
 * carries its tag there (avatar_field.c), so only entries 1 to 15 count. */
static int set_of(const u16 *pal)
{
    int s;

    for (s = 0; s < AVATAR_SET_COUNT; s++) {
        if (memcmp(pal + 1, g_pal[s] + 1, 15 * sizeof(u16)) == 0) {
            return s;
        }
    }
    return -1;
}

void avatar_bump_version(void)
{
    g_version++;
}

/* ------------------------------------------------------------------ */
/* One picture                                                         */
/* ------------------------------------------------------------------ */

static void put_rgb(u8 *px, u16 c)
{
    px[0] = (u8)((c & 31u) * 255u / 31u);
    px[1] = (u8)(((c >> 5) & 31u) * 255u / 31u);
    px[2] = (u8)(((c >> 10) & 31u) * 255u / 31u);
}

/* avatar_recolor with the picture's mask given (`given`, w x h), or made
 * here from the picture (NULL). */
static int recolor_masked(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look,
                          u8 *rgba, const u8 *given);

int avatar_recolor(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look, u8 *rgba)
{
    return recolor_masked(idx, w, h, pal, c0_clear, look, rgba, NULL);
}

static int recolor_masked(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look,
                          u8 *rgba, const u8 *given)
{
    AvatarLook mine;
    const AvatarSetSpec *spec;
    u16 ext[16 + 16];
    u8 *mask, part_of[16];
    int set, i, p, k;

    if (idx == NULL || pal == NULL || rgba == NULL || w <= 0 || h <= 0 || avatar_init() != 0) {
        return 0;
    }
    set = set_of(pal);
    if (getenv("EIDOS_AVATAR_LOG") != NULL) {
        static int said[AVATAR_SET_COUNT + 1];

        if (!said[set + 1]) {
            said[set + 1] = 1;
            fprintf(stderr, "eidos: avatar: a %dx%d picture, set %d (palette %04X %04X %04X; hero %04X %04X %04X)\n", w,
                    h, set, pal[1], pal[2], pal[3], g_pal[0][1], g_pal[0][2], g_pal[0][3]);
        }
    }
    if (set < 0) {
        return 0;
    }
    if (look == NULL) {
        /* an other player's copy: the look its tag stands for; else ours */
        if (pal[0] == g_pal[set][0] || !avatar_field_tag_look(pal[0], &mine)) {
            avatar_look_now(&mine);
        }
        look = &mine;
    }
    if (getenv("EIDOS_AVATAR_LOG") != NULL) {
        static int n;

        if (n++ < 6) {
            fprintf(stderr, "eidos: avatar: set %d %dx%d look %d %d %d %d\n", set, w, h, look->hair, look->accent,
                    look->pants, look->skin);
        }
    }
    if (look->hair == 0 && look->accent == 0 && look->pants == 0 && look->skin == 0) {
        return 0;                       /* the game's own colours */
    }
    spec = avatar_set_spec(set);
    /* the choices aim at the shades the walking sprite of the same body shows */
    (void)avatar_extended_palette(ext, pal,
                                  g_pal[set == AVATAR_SET_HEROINE_FIELD || set == AVATAR_SET_HEROINE_BACK ||
                                        set == AVATAR_SET_HEROINE_FRONT ? AVATAR_SET_HEROINE_FIELD
                                                                        : AVATAR_SET_HERO_FIELD],
                                  set, look);
    /* the entries a part owns alone: the palette is enough for them */
    memset(part_of, 0, sizeof part_of);
    for (p = 0; p < AVATAR_PARTS; p++) {
        for (k = 0; k < spec->part[p].nidx; k++) {
            part_of[spec->part[p].idx[k]] = (u8)(p + 1);
        }
    }
    mask = (u8 *)malloc((size_t)(w * h));
    if (mask == NULL) {
        return 0;
    }
    /* the field keeps a form's frames in one tall texture (the walk: 32 of
     * 32 x 32 in 32 x 1024): the masks read one frame at a time */
    if (given != NULL) {
        memcpy(mask, given, (size_t)(w * h));
    } else {
        int fh = (h > w && h % w == 0) ? w : h, f;

        for (f = 0; f + fh <= h; f += fh) {
            avatar_mask(set, idx + f * w, w, fh, h / fh, mask + f * w);
        }
    }
    for (i = 0; i < w * h; i++) {
        int v = idx[i] & 15, slot = v;

        if (mask[i] == AVATAR_MASK_HAIR_DARK) {
            /* a dot that shades the hair: the hair's darkest shade */
            int s = avatar_split_slot(set, 8, AVATAR_PART_HAIR);

            slot = s >= 0 ? s : v;
        } else if (mask[i] != 0 && part_of[v] == 0) {
            int s = avatar_split_slot(set, v, mask[i] - 1);

            slot = s >= 0 ? s : v;
        }
        put_rgb(rgba + i * 4, ext[slot]);
        rgba[i * 4 + 3] = (u8)(v == 0 && c0_clear ? 0 : 255);
    }
    free(mask);
    return 1;
}

int avatar_rows(const u8 *idx, int w, int h, const u16 *pal, u16 rows[AVATAR_ROWS * 16], u8 *row)
{
    const AvatarSetSpec *spec;
    AvatarLook look;
    u16 ext[16 + 16];
    u8 part_of[16];
    int set, i, p, k;

    if (avatar_init() != 0 || (set = set_of(pal)) < 0) {
        return 0;
    }
    if (pal[0] == g_pal[set][0] || !avatar_field_tag_look(pal[0], &look)) {
        avatar_look_now(&look);
    }
    if (look.hair == 0 && look.accent == 0 && look.pants == 0 && look.skin == 0) {
        return 0;
    }
    spec = avatar_set_spec(set);
    (void)avatar_extended_palette(ext, pal,
                                  g_pal[set == AVATAR_SET_HEROINE_FIELD || set == AVATAR_SET_HEROINE_BACK ||
                                        set == AVATAR_SET_HEROINE_FRONT ? AVATAR_SET_HEROINE_FIELD
                                                                        : AVATAR_SET_HERO_FIELD],
                                  set, &look);
    memset(part_of, 0, sizeof part_of);
    for (p = 0; p < AVATAR_PARTS; p++) {
        for (k = 0; k < spec->part[p].nidx; k++) {
            part_of[spec->part[p].idx[k]] = (u8)(p + 1);
        }
    }
    /* row 0: no part's; 1 to AVATAR_PARTS: the parts'; the last: the dots that shade the hair */
    for (p = 0; p < AVATAR_ROWS; p++) {
        for (i = 0; i < 16; i++) {
            const int dot = p == AVATAR_PARTS + 1;
            const int s = dot ? avatar_split_slot(set, 8, AVATAR_PART_HAIR)
                              : p > 0 && part_of[i] == 0 ? avatar_split_slot(set, i, p - 1) : -1;

            rows[p * 16 + i] = ext[s >= 0 ? s : i];
        }
    }
    avatar_mask(set, idx, w, h, 1, row);
    for (i = 0; i < w * h; i++) {
        if (row[i] == AVATAR_MASK_HAIR_DARK) {
            row[i] = AVATAR_PARTS + 1;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The player's 2D pictures                                            */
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
 * Each is read from the cartridge once and its mask made from it.  A tile
 * of an OBJ or a BG that draws one is an 8 x 8 window of it, maybe
 * flipped: avatar_recolor_tile finds the window by the tile's own pixels
 * and gives its colours from the recoloured picture.  A tile whose pixels
 * are at several places that the look colours differently is left alone
 * (nothing is guessed).  The OBJ pictures share a palette, apart from its
 * entry 0 (never drawn): a tile is looked for in the picture whose entry 0
 * the OBJ's palette has first.
 */
extern u8 *g2d_decompress(const u8 *data, u32 size, u32 *out_size) __attribute__((weak));
extern int bw_overlay_is_loaded(u32 id) __attribute__((weak));     /* sdk/overlay.h */

#define PIC 80                          /* the largest picture's size */

enum { PK_FRONT, PK_INTRO, PK_CARD, PK_KINDS };

typedef struct Pic2d {
    int state;                          /* 0 not read, 1 read, -1 not there */
    int w, h;
    u16 entry0;                         /* its palette's entry 0 */
    u8 idx[PIC * PIC];
    u8 mask[PIC * PIC];
    u32 version;                        /* the look the colours below are for */
    u16 pal1[16];                       /* and the palette */
    u8 rgba[PIC * PIC * 4];
    int coloured;                       /* the look changes this picture */
    AvatarLook look;                    /* the look those colours are in */
} Pic2d;

/* [kind][body]; on the heap (the 32-bit image has little room for statics) */
static Pic2d *g_pic[PK_KINDS][2];

static const int k_front_set[2] = { AVATAR_SET_HERO_FRONT, AVATAR_SET_HEROINE_FRONT };

/* A member of an archive, LZ-expanded when it is packed; NULL, or a buffer
 * to free with its size in *n. */
static u8 *member(const char *path, u32 m, u32 *n)
{
    BwArcFile arc;
    long size;
    u8 *buf, *out = NULL;

    *n = 0;
    if (bw_arc_open(&arc, path) != 0) {
        return NULL;
    }
    size = m < arc.count ? bw_arc_member_size(&arc, m) : -1;
    buf = size > 0 ? (u8 *)malloc((size_t)size) : NULL;
    if (buf != NULL && bw_arc_read_member(&arc, m, buf, (u32)size) != size) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    if (buf == NULL) {
        return NULL;
    }
    if (size >= 4 && (memcmp(buf + 1, "GCN", 3) == 0 || memcmp(buf + 1, "CSN", 3) == 0 ||
                      memcmp(buf + 1, "ECN", 3) == 0 || memcmp(buf + 1, "LCN", 3) == 0)) {
        *n = (u32)size;
        return buf;                     /* not packed */
    }
    if (g2d_decompress != NULL) {
        out = g2d_decompress(buf, (u32)size, n);
    }
    free(buf);
    return out;
}

/* A section of a Nitro file (RGCN's RAHC, RCSN's NRCS, ...): its start, or
 * NULL; *len its size. */
static const u8 *section(const u8 *f, u32 n, const char *magic, u32 *len)
{
    u32 o = n >= 16 ? (u32)(f[12] | (f[13] << 8)) : n;

    while (o + 8 <= n) {
        u32 sz = (u32)(f[o + 4] | (f[o + 5] << 8) | (f[o + 6] << 16) | ((u32)f[o + 7] << 24));

        if (sz < 8 || o + sz > n) {
            return NULL;
        }
        if (memcmp(f + o, magic, 4) == 0) {
            *len = sz;
            return f + o;
        }
        o += sz;
    }
    return NULL;
}

/* A palette's entry 0 (RLCN), into *out: 0, or -1. */
static int pal_entry0(const char *path, u32 m, u16 *out)
{
    u32 n, len;
    u8 *f = member(path, m, &n);
    const u8 *s = f != NULL ? section(f, n, "TTLP", &len) : NULL;
    int ok = s != NULL && len >= 0x1A;

    if (ok) {
        *out = (u16)rd16(s + 0x18);
    }
    free(f);
    return ok ? 0 : -1;
}

/* The front's picture: the top left 80 x 80 of the 4bpp linear texture. */
static int load_front(Pic2d *p, int body)
{
    u32 n, len, w, x, y;
    u8 *f = member("a/0/7/2", body ? 9u : 1u, &n);
    const u8 *s = f != NULL ? section(f, n, "RAHC", &len) : NULL;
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
    return ok && pal_entry0("a/0/7/2", body ? 15u : 7u, &p->entry0) == 0 ? 0 : -1;
}

/* The intro's picture: its 4bpp characters (1D) drawn with the first cell
 * of its cell bank, placed at the cell's top left (as the front's own 2D
 * picture is). */
static int load_intro(Pic2d *p, int body)
{
    static const u8 k_size[3][4][2] = {
        { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
        { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
        { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
    };
    u32 nc, ne, lc, le, i;
    u8 *fc = member("a/1/7/0", body ? 10u : 6u, &nc);
    u8 *fe = member("a/1/7/0", body ? 9u : 5u, &ne);
    const u8 *chr = fc != NULL ? section(fc, nc, "RAHC", &lc) : NULL;
    const u8 *ceb = fe != NULL ? section(fe, ne, "KBEC", &le) : NULL;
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
    return ok && pal_entry0("a/1/7/0", body ? 11u : 7u, &p->entry0) == 0 ? 0 : -1;
}

/* The trainer card's picture: the 8bpp characters through the screen, cut
 * to the figure (the pixels' low four bits: the picture keeps to one
 * palette row). */
static int load_card(Pic2d *p, int body)
{
    u32 nc, ns, lc, ls, i, sw;
    u8 *fc = member("a/0/4/0", 0x1Fu, &nc);
    u8 *fs = member("a/0/4/0", body ? 0x2Cu : 0x2Bu, &ns);
    const u8 *chr = fc != NULL ? section(fc, nc, "RAHC", &lc) : NULL;
    const u8 *scr = fs != NULL ? section(fs, ns, "NRCS", &ls) : NULL;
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

/* Picture kind of body, read and masked (NULL when it is not there). */
static Pic2d *pic(int kind, int body)
{
    Pic2d *p = g_pic[kind][body];
    int ok;

    if (p == NULL) {
        p = (Pic2d *)calloc(1, sizeof(Pic2d));
        if (p == NULL) {
            return NULL;
        }
        g_pic[kind][body] = p;
    }
    if (p->state != 0) {
        return p->state > 0 ? p : NULL;
    }
    p->state = -1;
    if (kind == PK_FRONT) {
        ok = load_front(p, body) == 0;
        if (ok) {
            avatar_mask(k_front_set[body], p->idx, PIC, PIC, 1, p->mask);
        }
    } else if (kind == PK_INTRO) {
        Pic2d *f = pic(PK_FRONT, body);

        ok = f != NULL && load_intro(p, body) == 0;
        if (ok) {
            avatar_mask_intro(k_front_set[body], p->idx, f->idx, p->mask);
        }
    } else {
        ok = load_card(p, body) == 0;   /* (masked as it is read) */
    }
    p->state = ok ? 1 : -1;
    return ok ? p : NULL;
}

/* The picture in the look of the moment, for this palette: 1 when the look
 * changes it.  `version`: avatar_version() at the caller's look. */
static int pic_colours(Pic2d *p, const u16 pal[16], const AvatarLook *look, u32 version)
{
    if (p->version != version || memcmp(p->pal1 + 1, pal + 1, 15 * sizeof(u16)) != 0 ||
        memcmp(&p->look, look, sizeof p->look) != 0) {
        p->version = version;
        memcpy(p->pal1, pal, sizeof p->pal1);
        p->look = *look;
        p->coloured = recolor_masked(p->idx, p->w, p->h, pal, 1, look, p->rgba, p->mask);
        return -1;                      /* other colours: the caller looks again */
    }
    return p->coloured;
}

/*
 * Whose Trainer Card is on screen (avatar_card_owner): the card's picture
 * takes that player's look.  0 the player's own, 1 another player's
 * (g_card_look), 2 nobody's known (the game's own colours).
 */
static int g_card_whose;
static AvatarLook g_card_look;
static u32 g_card_gen;

void avatar_card_owner(int own, const u8 look_bytes[5])
{
    int whose = own ? 0 : look_bytes != NULL ? 1 : 2;
    AvatarLook look = g_card_look;

    if (whose == 1) {
        avatar_look_from_bytes(look_bytes, &look);
    }
    if (whose != g_card_whose || (whose == 1 && memcmp(&look, &g_card_look, sizeof look) != 0)) {
        g_card_whose = whose;
        g_card_look = look;
        g_card_gen++;                   /* (only a change: a caller may say it every frame) */
    }
}

u32 avatar_card_generation(void)
{
    return g_card_gen;
}

/* The composers run the screens on several threads at once: the palettes
 * read at the first use, the look, the pictures, their colours and the tile
 * cache are shared, so one lookup at a time.  bw_shared_lock, which a thread
 * may take again: a spin lock made here with the compiler's own atomics is
 * no lock in the wasm32 build (that module is compiled without threads, so
 * they are a plain load and store).  Two threads could then both find it
 * taken after the last had given it back, and wait for good. */
static void lock_2d(void)
{
    bw_shared_lock();
}

static void unlock_2d(void)
{
    bw_shared_unlock();
}

/* The window of picture p that holds these 64 pixels (any of the four
 * flips), its colours in rgb: 1, or 0 when no window has them or two
 * windows colour them differently. */
static int tile_search(const Pic2d *p, const u8 px[64], u8 rgb[64 * 3])
{
    int x, y, f, found = 0;

    for (y = 0; y + 8 <= p->h; y++) {
        for (x = 0; x + 8 <= p->w; x++) {
            for (f = 0; f < 4; f++) {
                u8 out[64 * 3];
                int j, same = 1;

                for (j = 0; j < 64 && same; j++) {
                    int tx = j % 8, ty = j / 8;
                    int sx = x + ((f & 1) ? 7 - tx : tx), sy = y + ((f & 2) ? 7 - ty : ty);

                    same = p->idx[sy * p->w + sx] == px[j];
                }
                if (!same) {
                    continue;
                }
                for (j = 0; j < 64; j++) {
                    int tx = j % 8, ty = j / 8;
                    int sx = x + ((f & 1) ? 7 - tx : tx), sy = y + ((f & 2) ? 7 - ty : ty);
                    const u8 *c = p->rgba + (sy * p->w + sx) * 4;

                    out[j * 3] = c[0];
                    out[j * 3 + 1] = c[1];
                    out[j * 3 + 2] = c[2];
                }
                if (found) {
                    for (j = 0; j < 64; j++) {
                        if (px[j] != 0 && memcmp(out + j * 3, rgb + j * 3, 3) != 0) {
                            return 0;   /* the same pixels coloured two ways */
                        }
                    }
                }
                memcpy(rgb, out, sizeof out);
                found = 1;
            }
        }
    }
    return found;
}

/* The tiles already looked up, for the look and palette in force: an OBJ's
 * or a BG's tiles are asked again every frame. */
#define TILE_CACHE 128
static struct {
    u8 px[64];
    u8 kinds, body, used, ok;
    u8 rgb[64 * 3];
} g_tiles[TILE_CACHE];
static u32 g_tile_next;

/* The tile (64 pixels of 4 bits) in the pictures `kinds` (a bit per kind)
 * of the body whose front set the palette is; `first` is looked in first
 * (-1: none). */
static int recolor_px(const u16 pal[16], const u8 px[64], u32 kinds, int first, const AvatarLook *look,
                      u32 version, u8 rgb[64 * 3])
{
    int set, body, k, i, ok = 0, changed = 0, any = 0;
    Pic2d *ps[PK_KINDS];

    if (pal == NULL || px == NULL || rgb == NULL || avatar_init() != 0) {
        return 0;
    }
    set = set_of(pal);
    body = set == AVATAR_SET_HERO_FRONT ? 0 : set == AVATAR_SET_HEROINE_FRONT ? 1 : -1;
    if (body < 0) {
        return 0;
    }
    for (k = 0; k < PK_KINDS; k++) {
        ps[k] = (kinds >> k) & 1u ? pic(k, body) : NULL;
        if (ps[k] != NULL) {
            int c = pic_colours(ps[k], pal, look, version);

            if (c < 0) {
                changed = 1;
                c = ps[k]->coloured;
            }
            any |= c;
        }
    }
    if (changed) {
        memset(g_tiles, 0, sizeof g_tiles);     /* other colours: look again */
    }
    if (!any) {
        return 0;                       /* the game's own colours */
    }
    for (i = 0; i < 64 && px[i] == 0; i++) {
    }
    if (i == 64) {
        return 0;
    }
    for (i = 0; i < TILE_CACHE; i++) {
        if (g_tiles[i].used && g_tiles[i].kinds == (u8)(kinds | (u32)(first + 1) << 4) &&
            g_tiles[i].body == body && memcmp(g_tiles[i].px, px, 64) == 0) {
            if (g_tiles[i].ok) {
                memcpy(rgb, g_tiles[i].rgb, sizeof g_tiles[i].rgb);
            }
            return g_tiles[i].ok;
        }
    }
    if (first >= 0 && ps[first] != NULL && ps[first]->coloured) {
        ok = tile_search(ps[first], px, rgb);
    }
    for (k = 0; !ok && k < PK_KINDS; k++) {
        if (k != first && ps[k] != NULL && ps[k]->coloured) {
            ok = tile_search(ps[k], px, rgb);
        }
    }
    i = (int)(g_tile_next++ % TILE_CACHE);
    memcpy(g_tiles[i].px, px, 64);
    g_tiles[i].kinds = (u8)(kinds | (u32)(first + 1) << 4);
    g_tiles[i].body = (u8)body;
    g_tiles[i].used = 1;
    g_tiles[i].ok = (u8)ok;
    if (ok) {
        memcpy(g_tiles[i].rgb, rgb, sizeof g_tiles[i].rgb);
    }
    return ok;
}

static int recolor_tile(const u16 pal[16], const u8 tile[32], u8 rgb[64 * 3])
{
    u8 px[64];
    int i, set, first = -1;
    AvatarLook own;
    u32 version;

    if (pal == NULL || tile == NULL || avatar_init() != 0) {
        return 0;
    }
    for (i = 0; i < 64; i++) {
        px[i] = (u8)((tile[i / 2] >> ((i & 1) * 4)) & 15u);
    }
    set = set_of(pal);
    if (set != AVATAR_SET_HERO_FRONT && set != AVATAR_SET_HEROINE_FRONT) {
        return 0;
    }
    /* The Wi-Fi Club (overlay 99) and its 2D map (overlay 128) draw the
     * front picture for a friend on the friend roster (WIFICLUB_CreateTrainerActor:
     * the friend's own trainer view), never for the player: those keep the
     * game's colours.  (The beacon detail, overlay 216, draws trainer
     * classes 2 and on, never the player's.) */
    if (bw_overlay_is_loaded != NULL && (bw_overlay_is_loaded(99) || bw_overlay_is_loaded(128))) {
        return 0;
    }
    version = look_now_version(&own);   /* the Hall of Fame's and the intro's: the player's own */
    {
        /* the OBJ's palette entry 0 says which picture it was loaded with */
        int body = set == AVATAR_SET_HEROINE_FRONT, k;

        for (k = PK_FRONT; k <= PK_INTRO; k++) {
            Pic2d *p = pic(k, body);

            if (p != NULL && p->entry0 == pal[0] && first < 0) {
                first = k;
            }
        }
    }
    return recolor_px(pal, px, 1u << PK_FRONT | 1u << PK_INTRO, first, &own, version, rgb);
}

int avatar_recolor_tile(const u16 pal[16], const u8 tile[32], u8 rgb[64 * 3])
{
    int ok;

    lock_2d();
    ok = recolor_tile(pal, tile, rgb);
    unlock_2d();
    return ok;
}

int avatar_palette_is_player(const u16 pal[16])
{
    int set = -1;

    if (pal == NULL) {
        return 0;
    }
    lock_2d();
    if (avatar_init() == 0) {
        set = set_of(pal);
    }
    unlock_2d();
    return set == AVATAR_SET_HERO_FRONT || set == AVATAR_SET_HEROINE_FRONT;
}

int avatar_recolor_tile8(const u16 pal[16], const u8 px[64], u8 rgb[64 * 3])
{
    AvatarLook look;
    u32 version;
    int ok;

    if (g_card_whose == 2) {
        return 0;                       /* a card whose look is not known */
    }
    lock_2d();
    if (g_card_whose == 1) {
        look = g_card_look;
        version = avatar_version();
    } else {
        version = look_now_version(&look);
    }
    ok = recolor_px(pal, px, 1u << PK_CARD, PK_CARD, &look, version, rgb);
    unlock_2d();
    return ok;
}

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
#include "game_numbers.h"
#include "port.h"
#include "plat_thread.h"
#include "mp.h"                     /* a session's players see the look */

/* engine/platform/settings.h */
extern void eidos_settings_avatar(int out[AVATAR_LOOK_BYTES]);
extern void eidos_settings_avatar_set(const int v[AVATAR_LOOK_BYTES]);

static u16 g_pal[AVATAR_SETS_MAX][16];
static int g_init;                     /* 0 not tried, 1 read, -1 not there */
static u32 g_version = 1;

/* Whether the game running is one of the Multiplayer screen's: a session,
 * the new game of a mode, or a save under Your games (sdk/mp.h,
 * sdk/mod_menu.h, sdk/save_slots.h; weak: the tests link without them). */
extern u32 bw_mp_player_count(void) __attribute__((weak));
extern int bw_mod_menu_mode_running(void) __attribute__((weak));
extern int bw_slots_current_hidden(void) __attribute__((weak));

/* The game's own word for who the player is, and the player this one is linked
 * with (sdk/mp_trainer.c). */
extern void *bw_mod_state_game_data(void) __attribute__((weak));
extern void *GAME_DATA_GetMyStatus(void *game_data) __attribute__((weak));
extern u32 MYSTATUS_GetSex(const void *status) __attribute__((weak));
extern int bw_mp_linked_look(u8 out[AVATAR_LOOK_BYTES]) __attribute__((weak));

static int g_body = -1;             /* 0 the hero, 1 the heroine, -1 no game yet */
static AvatarLook g_linked;         /* the linked player's look */
static int g_is_linked;

/* Who the player is and whom they are linked with, as it is now. */
static void see_players(void)
{
    void *data = bw_mod_state_game_data != NULL && GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetSex != NULL
                     ? bw_mod_state_game_data() : NULL;
    const int body = data != NULL ? MYSTATUS_GetSex(GAME_DATA_GetMyStatus(data)) == 1u : -1;
    u8 bytes[AVATAR_LOOK_BYTES];
    const int is_linked = bw_mp_linked_look != NULL && bw_mp_linked_look(bytes);
    AvatarLook linked;

    memset(&linked, 0, sizeof linked);
    if (is_linked) {
        avatar_look_from_bytes(bytes, &linked);
    }
    if (body != g_body || is_linked != g_is_linked || memcmp(&linked, &g_linked, sizeof linked) != 0) {
        g_body = body;
        g_is_linked = is_linked;
        g_linked = linked;
        g_version++;                /* a picture may be another person's now */
    }
}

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
    see_players();
    return g_version;
}

/* ------------------------------------------------------------------ */
/* The look                                                            */
/* ------------------------------------------------------------------ */

static AvatarLook clamp_look(const int v[AVATAR_LOOK_BYTES])
{
    AvatarLook l;

    l.body = (u8)(v[0] == 1 ? 1 : 0);
    l.hair = (u8)(v[1] > 0 && v[1] < AVATAR_HAIR_COUNT ? v[1] : 0);
    l.accent = (u8)(v[2] > 0 && v[2] < AVATAR_ACCENT_COUNT ? v[2] : 0);
    l.pants = (u8)(v[3] > 0 && v[3] < AVATAR_PANTS_COUNT ? v[3] : 0);
    l.skin = (u8)(v[4] > 0 && v[4] < AVATAR_SKIN_COUNT ? v[4] : 0);
    l.visor = (u8)(v[5] > 0 && v[5] < avatar_choice_count(AVATAR_PART_VISOR) ? v[5] : 0);
    return l;
}

void avatar_look(AvatarLook *out)
{
    int v[AVATAR_LOOK_BYTES];

    eidos_settings_avatar(v);
    *out = clamp_look(v);
}

void avatar_look_now(AvatarLook *out)
{
    avatar_look(out);
    if (!look_shown()) {
        out->hair = out->accent = out->pants = out->skin = out->visor = 0;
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
    int v[AVATAR_LOOK_BYTES];

    v[0] = look->body;
    v[1] = look->hair;
    v[2] = look->accent;
    v[3] = look->pants;
    v[4] = look->skin;
    v[5] = look->visor;
    eidos_settings_avatar_set(v);
    g_version++;                    /* every recoloured picture is made again */
    bw_mp_look_changed();           /* the other players of a session see it */
}

void avatar_look_bytes(u8 out[AVATAR_LOOK_BYTES])
{
    AvatarLook l;

    avatar_look(&l);
    out[0] = l.body;
    out[1] = l.hair;
    out[2] = l.accent;
    out[3] = l.pants;
    out[4] = l.skin;
    out[5] = l.visor;
}

void avatar_look_from_bytes(const u8 in[AVATAR_LOOK_BYTES], AvatarLook *out)
{
    int v[AVATAR_LOOK_BYTES], i;

    for (i = 0; i < AVATAR_LOOK_BYTES; i++) {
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
    for (s = 0; s < g_avatar_game.sets; s++) {
        long size;
        u8 *buf;
        int ok;

        if (bw_arc_open(&arc, g_avatar_game.src[s].arc) != 0) {
            if (getenv("EIDOS_AVATAR_LOG") != NULL) {
                fprintf(stderr, "eidos: avatar: %s cannot be opened\n", g_avatar_game.src[s].arc);
            }
            return -1;
        }
        size = g_avatar_game.src[s].member < arc.count ? bw_arc_member_size(&arc, g_avatar_game.src[s].member) : -1;
        buf = size > 0 ? (u8 *)malloc((size_t)size) : NULL;
        ok = buf != NULL && bw_arc_read_member(&arc, g_avatar_game.src[s].member, buf, (u32)size) == size &&
             (g_avatar_game.src[s].nclr ? nclr_palette0(buf, (u32)size, g_pal[s]) : btx_palette0(buf, (u32)size, g_pal[s])) == 0;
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
    int set = g_avatar_game.field[body == 1];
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

    for (s = 0; s < g_avatar_game.sets; s++) {
        if (memcmp(pal + 1, g_pal[s] + 1, 15 * sizeof(u16)) == 0) {
            return s;
        }
    }
    return -1;
}

/* The game's own fade (MCSS_SetPaletteFade): `level` sixteenths of the way to a colour. */
static u16 fade_to(u16 c, u16 to, int level)
{
    int k, out = 0;

    for (k = 0; k < 15; k += 5) {
        const int a = (c >> k) & 31, b = (to >> k) & 31;

        out |= (a + (((b - a) * level) >> 4)) << k;
    }
    return (u16)out;
}

/* A battle's trainer comes in black and gets its colours step by step.  Which
 * set a palette on that way is, with the colour and the level: -1 none.  (The
 * field's sets have no fade, and another player's tag would be lost in one.) */
static int faded_set_of(const u16 *pal, u16 *to, int *level)
{
    static const u16 k_to[2] = { 0, 0x7FFF };
    int s, t, l, i;

    for (s = 0; s < g_avatar_game.sets; s++) {
        if (s == g_avatar_game.field[0] || s == g_avatar_game.field[1]) {
            continue;
        }
        for (t = 0; t < 2; t++) {
            for (l = 1; l < 16; l++) {
                for (i = 1; i < 16 && fade_to(g_pal[s][i], k_to[t], l) == (pal[i] & 0x7FFFu); i++) {
                }
                if (i == 16) {
                    *to = k_to[t];
                    *level = l;
                    return s;
                }
            }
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

/*
 * Whose picture a 3D texture of a set is.  Not every Nate is the player: a
 * trainer of a battle, a partner in the Battle Subway, a linked player.
 *
 *   - the battle's front is never the player, who is seen from the back there;
 *   - any other picture of the body the player does not have is somebody else;
 *   - the rest is the player.
 *
 * Somebody else has the game's own colours, or the linked player's look when
 * that is their body.  (A picture the size of a face, Black 2's tournament
 * screen, shows the player too.)
 */
static void look_of_scene(int set, int w, AvatarLook *look)
{
    const int body = avatar_set_spec(set)->body;
    const int front = set == g_avatar_game.front[0] || set == g_avatar_game.front[1];

    if (!(front && w > 32) && (g_body < 0 || body == g_body)) {
        avatar_look_now(look);
    } else if (g_is_linked && g_linked.body == body) {
        *look = g_linked;
    } else {
        memset(look, 0, sizeof *look);
    }
}

int avatar_recolor_scene(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, u8 *rgba)
{
    AvatarLook look;
    u16 to;
    int set, level;

    if (pal == NULL || avatar_init() != 0 ||
        ((set = set_of(pal)) < 0 && (set = faded_set_of(pal, &to, &level)) < 0)) {
        return 0;
    }
    if (pal[0] == g_pal[set][0] || !avatar_field_tag_look(pal[0], &look)) {
        look_of_scene(set, w, &look);
    }
    return recolor_masked(idx, w, h, pal, c0_clear, &look, rgba, NULL);
}

static int recolor_masked(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look,
                          u8 *rgba, const u8 *given)
{
    AvatarLook mine;
    const AvatarSetSpec *spec;
    u16 ext[AVATAR_EXT_MAX];
    u8 *mask, part_of[16];
    u16 whole[16], to = 0;
    int set, i, p, k, n, level = 0;

    if (idx == NULL || pal == NULL || rgba == NULL || w <= 0 || h <= 0 || avatar_init() != 0) {
        return 0;
    }
    set = set_of(pal);
    if (set < 0 && (set = faded_set_of(pal, &to, &level)) >= 0) {
        memcpy(whole, g_pal[set], sizeof whole);    /* coloured as it is without the fade, then faded */
        pal = whole;
    }
    if (getenv("EIDOS_AVATAR_LOG") != NULL) {
        static int said[AVATAR_SETS_MAX + 1];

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
            fprintf(stderr, "eidos: avatar: set %d %dx%d look %d %d %d %d %d\n", set, w, h, look->hair, look->accent,
                    look->pants, look->skin, look->visor);
        }
    }
    if (look->hair == 0 && look->accent == 0 && look->pants == 0 && look->skin == 0 && look->visor == 0) {
        return 0;                       /* the game's own colours */
    }
    spec = avatar_set_spec(set);
    /* the choices aim at the shades the walking sprite of the same body shows */
    n = avatar_extended_palette(ext, pal, g_pal[g_avatar_game.field[spec->body]], set, look);
    for (i = 0; level > 0 && i < n; i++) {
        ext[i] = fade_to(ext[i], to, level);
    }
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
    u16 ext[AVATAR_EXT_MAX];
    u8 part_of[16];
    int set, i, p, k;

    if (avatar_init() != 0 || (set = set_of(pal)) < 0) {
        return 0;
    }
    if (pal[0] == g_pal[set][0] || !avatar_field_tag_look(pal[0], &look)) {
        avatar_look_now(&look);
    }
    if (look.hair == 0 && look.accent == 0 && look.pants == 0 && look.skin == 0 && look.visor == 0) {
        return 0;
    }
    spec = avatar_set_spec(set);
    (void)avatar_extended_palette(ext, pal,
                                  g_pal[g_avatar_game.field[spec->body]], set, &look);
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
 * The game draws a few 2D pictures of the player in the battle front's
 * palette (the front sets): avatar_pic_load reads them, each game its own
 * (avatar_black.c; games/bw2/avatar/).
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

#define PIC AVATAR_PIC

/* [kind][body]; on the heap (the 32-bit image has little room for statics) */
static AvatarPic *g_pic[PK_KINDS][2];

/* A member of an archive, LZ-expanded when it is packed; NULL, or a buffer
 * to free with its size in *n. */
u8 *avatar_member(const char *path, u32 m, u32 *n)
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
                      memcmp(buf + 1, "ECN", 3) == 0 || memcmp(buf + 1, "LCN", 3) == 0 ||
                      memcmp(buf, "BTX0", 4) == 0)) {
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
const u8 *avatar_section(const u8 *f, u32 n, const char *magic, u32 *len)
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
int avatar_pal_entry0(const char *path, u32 m, u16 *out)
{
    u32 n, len;
    u8 *f = avatar_member(path, m, &n);
    const u8 *s = f != NULL ? avatar_section(f, n, "TTLP", &len) : NULL;
    int ok = s != NULL && len >= 0x1A;

    if (ok) {
        *out = (u16)rd16(s + 0x18);
    }
    free(f);
    return ok ? 0 : -1;
}

/* Picture kind of body, read and masked (NULL when it is not there). */
static AvatarPic *pic(int kind, int body)
{
    AvatarPic *p = g_pic[kind][body];
    int ok;

    if (p == NULL) {
        p = (AvatarPic *)calloc(1, sizeof(AvatarPic));
        if (p == NULL) {
            return NULL;
        }
        g_pic[kind][body] = p;
    }
    if (p->state != 0) {
        return p->state > 0 ? p : NULL;
    }
    p->state = -1;
    ok = avatar_pic_load(kind, body, p) == 0;
    p->state = ok ? 1 : -1;
    return ok ? p : NULL;
}

/* The picture in the look of the moment, for this palette: 1 when the look
 * changes it.  `version`: avatar_version() at the caller's look. */
static int pic_colours(AvatarPic *p, const u16 pal[16], const AvatarLook *look, u32 version)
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

void avatar_card_owner(int own, const u8 look_bytes[AVATAR_LOOK_BYTES])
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
static int tile_search(const AvatarPic *p, const u8 px[64], u8 rgb[64 * 3])
{
    const int step = p->frames ? 8 : 1;
    int x, y, f, found = 0;

    for (y = 0; y + 8 <= p->h; y += step) {
        for (x = 0; x + 8 <= p->w; x += step) {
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
    AvatarPic *ps[PK_KINDS];

    if (pal == NULL || px == NULL || rgb == NULL || avatar_init() != 0) {
        return 0;
    }
    set = set_of(pal);
    body = set < 0 ? -1 : set == g_avatar_game.front[0] ? 0 : set == g_avatar_game.front[1] ? 1 : -1;
    if ((kinds >> PK_WALK) & 1u) {
        body = set == g_avatar_game.field[0] ? 0 : set == g_avatar_game.field[1] ? 1 : -1;
    }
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

/* A page is up that draws the player's walking figure as an OBJ. */
static int walk_page(void)
{
#ifdef GAME_OV_TOURNAMENT_TABLE
    return bw_overlay_is_loaded != NULL &&
           (bw_overlay_is_loaded(GAME_OV_TOURNAMENT_TABLE) || bw_overlay_is_loaded(GAME_OV_NAME_PAGE));
#else
    return 0;
#endif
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
    if (set >= 0 && walk_page() && (set == g_avatar_game.field[0] || set == g_avatar_game.field[1])) {
        version = look_now_version(&own);
        if (g_body >= 0 && avatar_set_spec(set)->body != g_body) {
            return 0;                   /* somebody else */
        }
        return recolor_px(pal, px, 1u << PK_WALK, PK_WALK, &own, version, rgb);
    }
    if (set < 0 || (set != g_avatar_game.front[0] && set != g_avatar_game.front[1])) {
        return 0;
    }
    /* The Wi-Fi Club (Black's overlay 99) and its 2D map (overlay 128) draw the
     * front picture for a friend on the friend roster (WIFICLUB_CreateTrainerActor:
     * the friend's own trainer view), never for the player: those keep the
     * game's colours.  (The beacon detail, overlay 216, draws trainer
     * classes 2 and on, never the player's.) */
    if (bw_overlay_is_loaded != NULL && (bw_overlay_is_loaded(GAME_OV_WIFI_CLUB) || bw_overlay_is_loaded(GAME_OV_WIFI_CLUB_MAP))) {
        return 0;
    }
    version = look_now_version(&own);   /* the Hall of Fame's and the intro's: the player's own */
    {
        /* the OBJ's palette entry 0 says which picture it was loaded with */
        int body = set == g_avatar_game.front[1], k;

        for (k = PK_FRONT; k <= PK_INTRO; k++) {
            AvatarPic *p = pic(k, body);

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
    return set >= 0 && (set == g_avatar_game.front[0] || set == g_avatar_game.front[1] ||
                        ((set == g_avatar_game.field[0] || set == g_avatar_game.field[1]) && walk_page()));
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

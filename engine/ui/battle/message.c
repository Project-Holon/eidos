/*
 * engine/ui/battle/message.c -- the battle's message box, with its words coloured.
 */

#include "battle.h"

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param)
    __attribute__((weak));                                    /* 0x0201BD28 */

/* ------------------------------------------------------------------ */
/* Plain battle                                                        */
/* ------------------------------------------------------------------ */

int bt_plain_match(void)
{
    Bt b;

    if (!bt_read(&b)) {
        return 0;
    }
    /* the screens the menus own are matched by their own recipes; the
     * choice, rotation and counter screens fall back */
    if (b.screen == 0) {
        /* Between two menus (a command chosen, the party opening) the
         * battle passes through its plain screen for a few frames: that
         * would show the game's own plates and box for a moment, so right
         * after a menu the plain screen waits, and the last view holds. */
        if (bw_input_frame_number() - g_bt_menu_frame < PLAIN_AFTER_MENU) {
            return 0;
        }
        return 1;
    }
    return 0;
}

/*
 * Coloured move names.  The scene unit keeps the text it printed in a string
 * buffer (BtlvScu.textBuf, +0x034).  A move name in it is looked for in the
 * bitmap: the name set in the game's own font gives the exact letter pixels,
 * and where they all sit on ink pixels the name is found.  Only a name typed
 * so far (three letters or more) is coloured.
 */
#define MV_MAX   700
#define MV_NAME  20
#define MV_FONT  UI_FONT_LARGE
#define MV_FILL  1      /* the letters' colour in the window (GF_FONT_SetTextColor 1, 9, 12) */

static char g_mv_name[MV_MAX][MV_NAME];
static int g_mv_ready;

static void mv_names_load(void)
{
    static u32 gen;
    int id, n = 0;

    if (gen != eidos_ui_data_generation()) {
        gen = eidos_ui_data_generation();       /* the other version's data: its own move names */
        g_mv_ready = 0;
    }
    if (g_mv_ready) {
        return;
    }
    for (id = 1; id < MV_MAX; id++) {
        g_mv_name[id][0] = '\0';
        if (msg_line(MSG_MOVE, (u32)id, g_mv_name[id], MV_NAME) && strlen(g_mv_name[id]) >= 3) {
            n++;
        } else {
            g_mv_name[id][0] = '\0';
        }
    }
    g_mv_ready = n > 100;
}

/* A letter or a digit: what a word is made of (any byte past ASCII too). */
static int mv_word_char(char ch)
{
    u8 b = (u8)ch;

    return b >= 0x80 || (b >= '0' && b <= '9') || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z');
}

/* Where is the name in the text as a word of its own (-1: nowhere)?  Charm
 * is not in "Charmander", nor Growl in "Growlithe". */
static int mv_in_text(const char *text, const char *name, size_t l)
{
    const char *at = text;

    while ((at = strstr(at, name)) != NULL) {
        if ((at == text || !mv_word_char(at[-1])) && !mv_word_char(at[l])) {
            return (int)(at - text);
        }
        at++;
    }
    return -1;
}

/* The longest move name inside the message text, as a move id (0: none),
 * and where it stands in the text. */
static int mv_find(const char *text, int *at)
{
    int id, best = 0;
    size_t bl = 0;

    for (id = 1; id < MV_MAX; id++) {
        size_t l = strlen(g_mv_name[id]);
        int pos = l > bl ? mv_in_text(text, g_mv_name[id], l) : -1;

        if (pos >= 0) {
            best = id;
            bl = l;
            *at = pos;
        }
    }
    return best;
}

/* How many times the name's first k letters stand in the text before `at`:
 * the words before the move's that start as it does ("Diglett used Dig!"). */
static int mv_before(const char *text, int at, const char *name, int k)
{
    int i, n = 0;

    for (i = 0; i < at; i++) {
        if (strncmp(text + i, name, (size_t)k) == 0) {
            n++;
        }
    }
    return n;
}

/* Does the name's first n letters, set in the game's font with the pen at
 * (ox, oy), sit on ink pixels?  Fills the letters' end x on a hit. */
static int mv_fit(const u8 *px, int bw, int bh, int ink, const UiGlyph *g, int n, int ox, int oy,
                  int *end)
{
    int i, pen = 0, gx, gy;

    for (i = 0; i < n; i++) {
        for (gy = 0; gy < g[i].cell_h; gy++) {
            for (gx = 0; gx < g[i].cell_w; gx++) {
                int k = gy * g[i].cell_w + gx;
                int v = (g[i].bitmap[k >> 2] >> (6 - 2 * (k & 3))) & 3;
                int bx = ox + pen + g[i].bearing + gx, by = oy + gy;

                if (v == 1 && (bx < 0 || bx >= bw || by >= bh || ui_tile4_px(px, bw, bx, by) != ink)) {
                    return 0;
                }
            }
        }
        pen += g[i].adv;
    }
    *end = ox + pen;
    return 1;
}

/* Find the move name (or its typed start) in the bitmap and mark the pixels
 * of its box in hit[]: 1 for the letter colour, 2 for the rest.  The name
 * stands at `at` in the text: the same letters earlier in the text (a
 * Pokemon's name that starts as its move does) are passed over, in reading
 * order.  Returns whether a name was found. */
static int mv_mark(const u8 *px, int bw, int bh, int ground, int ink, const char *name,
                   const char *text, int at, u8 (*hit)[256])
{
    UiGlyph g[MV_NAME];
    int n = 0, k, ox, oy, end, x, y, skip;

    for (; name[n] != '\0' && n < MV_NAME; n++) {
        if ((u8)name[n] >= 0x80 || !ui_font_glyph(MV_FONT, (u32)(u8)name[n], &g[n])
            || g[n].bitmap == NULL) {
            return 0;
        }
    }
    for (k = n; k >= 3; k--) {
        skip = mv_before(text, at, name, k);
        for (oy = 0; oy + g[0].cell_h <= bh; oy++) {
            for (ox = -2; ox < bw; ox++) {
                if (mv_fit(px, bw, bh, ink, g, k, ox, oy, &end)) {
                    if (skip > 0) {
                        skip--;
                        ox = end - 1;
                        continue;
                    }
                    for (y = oy; y < oy + g[0].cell_h && y < bh; y++) {
                        for (x = ox < 0 ? 0 : ox; x <= end && x < bw; x++) {
                            int v = ui_tile4_px(px, bw, x, y);

                            hit[y][x] = v == ink ? 1 : v != ground ? 2 : 0;
                        }
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

/*
 * The move named in a message and the pixels it covers: the search reads the
 * whole text and fits letters over the whole picture, so its result is kept
 * until what it read changes (the picture, the two texts, the names).
 */
static struct {
    int valid, bw, bh, ground;
    u32 gen;
    u8 px[256 * 64 / 2];            /* the picture: 4 bits a dot */
    char text[2][128];
    int has[2];
    int id;                         /* the move named, 0 none */
    u8 hit[64][256];
} g_mvc;

static int mv_search(const u8 *px, int bw, int bh, int ground, const u8 *const src[2], u8 (*hit)[256])
{
    const size_t n = (size_t)bw * (size_t)bh / 2u;
    char text[2][128];
    int has[2], i;

    mv_names_load();
    for (i = 0; i < 2; i++) {
        has[i] = strbuf_text(src[i], text[i], sizeof text[i]) != 0;
        if (!has[i]) {
            text[i][0] = '\0';
        }
    }
    if (g_mvc.valid && n <= sizeof g_mvc.px && g_mvc.bw == bw && g_mvc.bh == bh && g_mvc.ground == ground
        && g_mvc.gen == eidos_ui_data_generation() && g_mvc.has[0] == has[0] && g_mvc.has[1] == has[1]
        && strcmp(g_mvc.text[0], text[0]) == 0 && strcmp(g_mvc.text[1], text[1]) == 0 && memcmp(g_mvc.px, px, n) == 0) {
        if (g_mvc.id != 0) {
            memcpy(hit, g_mvc.hit, sizeof g_mvc.hit);
        }
        return g_mvc.id;
    }
    g_mvc.valid = 0;
    g_mvc.id = 0;
    for (i = 0; i < 2 && g_mvc.id == 0; i++) {
        int at = 0;
        int id = has[i] ? mv_find(text[i], &at) : 0;

        if (id != 0 && mv_mark(px, bw, bh, ground, MV_FILL, g_mv_name[id], text[i], at, hit)) {
            g_mvc.id = id;
        }
    }
    if (n <= sizeof g_mvc.px) {
        g_mvc.valid = 1;
        g_mvc.bw = bw;
        g_mvc.bh = bh;
        g_mvc.ground = ground;
        g_mvc.gen = eidos_ui_data_generation();
        memcpy(g_mvc.px, px, n);
        memcpy(g_mvc.text, text, sizeof text);
        memcpy(g_mvc.has, has, sizeof has);
        memcpy(g_mvc.hit, hit, sizeof g_mvc.hit);
    }
    return g_mvc.id;
}

/*
 * Effect colours: an effectiveness message ("It's super effective!", "It's
 * not very effective...", "It doesn't affect ...") takes a colour for the
 * hit's multiplier, the whole line.  The battle server's matchup comes from
 * the game side (sdk/mod_event_battle.c, bw_battle_effect_message): the
 * message the battle screen printed last and its matchup.  The colour
 * holds while the core's text is the text it had when that message was
 * printed, so a message printed another way ends it.
 *
 * Two sets: the light colours on a dark box, deeper ones on a light box.
 */

extern int bw_battle_effect_message(u32 *serial) __attribute__((weak));

static const u32 k_eff_on_dark[6] = {
    0xE8DCC0u,      /* no effect: beige        */
    0xD9485Au,      /* a quarter: dark red     */
    0xFFB3C1u,      /* a half: light pink-red  */
    0u,             /* neutral: no message     */
    0x7FD98Cu,      /* twice: green            */
    0x7DB3FFu,      /* four times: blue        */
};
static const u32 k_eff_on_light[6] = {
    0xBD973Du, 0x861523u, 0xFF0D4Fu, 0u, 0x2CAE3Fu, 0x0061E9u,
};

/* The matchup of the message on screen (0..5, not 3), -1 when it is not an
 * effectiveness message. */
static int battle_effect_now(const Bt *b)
{
    static u32 seen = 0xFFFFFFFFu;
    static int cur = -1;
    static char text[128];
    char now[128];
    u32 serial = 0;
    int m, has;

    if (bw_battle_effect_message == NULL) {
        return -1;
    }
    m = bw_battle_effect_message(&serial);
    has = strbuf_text(rdp(b->core, 0x0AC), now, sizeof now) != 0;
    if (serial != seen) {
        seen = serial;
        cur = m;
        snprintf(text, sizeof text, "%s", has ? now : "");
    }
    if (cur < 0 || cur > 5 || cur == 3 || !has || strcmp(now, text) != 0) {
        return -1;
    }
    return cur;
}

int bt_draw_battle_message(EidosUiCtx *c, const Bt *b, int x, int y, int w, int h)
{
    const u8 *scu = rdp(b->core, 0x17C);
    const u8 *bmp = scu != NULL ? rdp(scu, 0x004) : NULL;
    const u8 *px;
    int bw, bh, cnt[16] = { 0 }, ground = 0, ink = -1, i, yy, xx, any = 0;
    u8 hit[64][256];
    u32 mcol = 0, mdark = 0, tcol = UI_WHITE;
    s32 tsh = (s32)UI_EDGE;

    if (bmp == NULL || (px = rdp(bmp, 0x00)) == NULL) {
        return 0;
    }
    bw = rd16(bmp, 0x04);
    bh = rd16(bmp, 0x06);
    if (bw <= 0 || bh <= 0 || bw > 256 || bh > 64) {
        return 0;
    }
    for (yy = 0; yy < bh; yy++) {
        for (xx = 0; xx < bw; xx++) {
            cnt[ui_tile4_px(px, bw, xx, yy)]++;
        }
    }
    for (i = 1; i < 16; i++) {
        if (cnt[i] > cnt[ground]) {
            ground = i;
        }
    }
    /* the letters are colour 1, their shadow 9 (BTLV_SCU prints with
     * GF_FONT_SetTextColor(1, 9, 12)); the most used other colour when a
     * message has no colour 1 */
    if (ground != 1 && cnt[1] > 0) {
        ink = 1;
    } else {
        for (i = 0; i < 16; i++) {
            if (i != ground && cnt[i] > 0 && (ink < 0 || cnt[i] > cnt[ink])) {
                ink = i;
            }
        }
    }
    if (ink < 0) {
        return 0;
    }
    memset(hit, 0, sizeof(hit));
    if (eidos_settings_get(EIDOS_OPT_MOVE_COLOURS) != 0) {
        /* the text lives in the scene unit's own buffer (entry messages) or
         * in the core's (the battle's messages) */
        const u8 *const src[2] = { rdp(scu, 0x034), rdp(b->core, 0x0AC) };
        const int id = mv_search(px, bw, bh, ground, src, hit);

        if (id != 0) {
            int type = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)id, 0) : 0;

            mcol = ui_type_color(type);
            mdark = ((mcol >> 17) & 0x7F) << 16 | ((mcol >> 9) & 0x7F) << 8
                    | ((mcol >> 1) & 0x7F);
        }
    }
    battle_box(c, x, y, w, h, 225);
    {
        /* the letters and their shadow are text: the theme's colours for
         * the surface they stand on (dark ink on a light box) */
        int bx = c->ox + x + 10, by = c->oy + y + h / 2;
        u32 behind = 0;

        if (bx >= 0 && by >= 0 && bx < c->canvas->w && by < c->canvas->h) {
            const u8 *cp = c->canvas->rgba + ((size_t)by * (size_t)c->canvas->w + (size_t)bx) * 4u;

            behind = ((u32)cp[0] << 16) | ((u32)cp[1] << 8) | cp[2];
        }
        ui_theme_text(&tcol, &tsh, behind);
    }
    if (eidos_settings_get(EIDOS_OPT_EFFECT_COLOURS) != 0) {
        const int eff = battle_effect_now(b);

        if (eff >= 0) {
            /* the theme's text colour says the surface: dark letters on a
             * light box */
            const u32 t = tcol & 0xFFFFFFu;
            const int light = ((t >> 16) & 0xFF) * 3 + ((t >> 8) & 0xFF) * 6 + (t & 0xFF) < 128 * 10;
            const u32 col = light ? k_eff_on_light[eff] : k_eff_on_dark[eff];

            memset(hit, 0, sizeof(hit));
            mcol = UI_RAW(col);
            mdark = light ? UI_RAW((u32)tsh & 0xFFFFFFu)
                          : UI_RAW(((col >> 17) & 0x7F) << 16 | ((col >> 9) & 0x7F) << 8 | ((col >> 1) & 0x7F));
            for (yy = 0; yy < bh; yy++) {
                for (xx = 0; xx < bw; xx++) {
                    const int v = ui_tile4_px(px, bw, xx, yy);

                    hit[yy][xx] = v == ink ? 1 : v != ground ? 2 : 0;
                }
            }
        }
    }
    for (yy = 0; yy < bh && yy + 4 < h; yy++) {
        for (xx = 0; xx < bw && xx + 10 < w; xx++) {
            int v = ui_tile4_px(px, bw, xx, yy);

            if (v == ground) {
                continue;
            }
            ui_fill(c, x + 10 + xx, y + (h - bh) / 2 + yy, 1, 1,
                    hit[yy][xx] == 1 ? mcol : hit[yy][xx] == 2 ? mdark
                                                               : v == ink ? UI_RAW(tcol) : UI_RAW((u32)tsh),
                    255);
            any = 1;
        }
    }
    return any;
}

/* ------------------------------------------------------------------ */
/* Level-up stat panel                                                 */
/* ------------------------------------------------------------------ */

/* The two windows the game opens after a level up: the gains per stat, then
 * the new totals (BTLV_SCU_StepBallWindowOpen and ...Refresh, which the game's
 * names call the ball window).  Both read BtlvScu.ballStates (+0x170): a
 * level word and six stats in the order HP, Attack, Defense, Sp. Atk,
 * Sp. Def, Speed.  The step the scene unit runs (BtlvScu.mainProc, +0x0E4)
 * says which window is up. */

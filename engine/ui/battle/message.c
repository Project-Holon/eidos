/*
 * engine/ui/battle/message.c -- the battle's message box, with its words coloured.
 */

#include "battle.h"
#include "game_addr.h"
#include "../textbox.h"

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
#define MV_NAME  40         /* bytes of UTF-8: accents and kana take two and three */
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

/*
 * The words the game put in the message that are no move: a Trainer's class
 * and name, a Pokemon's name, an item.  "Psychic" is a move and a Trainer
 * class, and a Pokemon can be named after a move.  The message builder
 * (gBtlMsgState, ov093 btl_msg.c) keeps the message as the file has it, with
 * a tag for each word, and the words by their slot; a tag of kind 7 is a
 * move's (BTL_MSG_ExpandTags).  The words stand in the text in the tags' order.
 */
#define MV_WORDS      8
#define MSG_WORDSET   0x08      /* BtlMsgState.wordSet */
#define MSG_TEMPLATE  0x0C      /* BtlMsgState.msgBuf */
#define TAG_MARK      0xF000u
#define TAG_KIND_MOVE 0x0107u

typedef struct {
    int n;
    short from[MV_WORDS], to[MV_WORDS];     /* in the text, `to` past the last byte */
} MvWords;

static void mv_words(const char *text, MvWords *w)
{
    const u8 *state, *set, *slots, *tmpl;
    u32 i, count, len;
    int at = 0;

    w->n = 0;
    if (!bw_overlay_is_loaded(93) || (state = bw_ds_try_ptr(GA_OV093_MSG_STATE)) == NULL) {
        return;
    }
    set = rdp(state, MSG_WORDSET);
    tmpl = rdp(state, MSG_TEMPLATE);
    if (!gptr_ok(set) || !gptr_ok(tmpl)) {
        return;
    }
    count = rd32(set, 0x00);
    slots = rdp(set, 0x08);
    len = rd16(tmpl, 0x02);
    if (!gptr_ok(slots) || count > 16u || len > 0x400u) {
        return;
    }
    for (i = 0; i < len && w->n < MV_WORDS; i++) {
        char word[64];
        u32 kind, slot;

        if (rd16(tmpl, 0x08 + i * 2u) != TAG_MARK || i + 3u >= len) {
            continue;
        }
        kind = rd16(tmpl, 0x08 + (i + 1u) * 2u);
        slot = rd16(tmpl, 0x08 + (i + 3u) * 2u);
        i += 2u + rd16(tmpl, 0x08 + (i + 2u) * 2u);
        if ((kind >> 8 != 1u && kind >> 8 != 2u) || slot >= count) {
            continue;
        }
        if (strbuf_text(rdp(slots, slot * 12u + 8u), word, sizeof word)) {
            const char *p = strstr(text + at, word);

            if (p == NULL) {
                w->n = 0;               /* another message's words */
                return;
            }
            at = (int)(p - text) + (int)strlen(word);
            if (kind != TAG_KIND_MOVE) {
                w->from[w->n] = (short)(p - text);
                w->to[w->n] = (short)at;
                w->n++;
            }
        }
    }
}

/* Where is the name in the text as a word of its own (-1: nowhere)?  Charm
 * is not in "Charmander", nor Growl in "Growlithe".  A word the game put
 * there as another thing than a move does not count. */
static int mv_in_text(const char *text, const char *name, size_t l, const MvWords *w)
{
    const char *at = text;

    while ((at = strstr(at, name)) != NULL) {
        const int pos = (int)(at - text);
        int i, other = 0;

        for (i = 0; i < w->n; i++) {
            other |= pos >= w->from[i] && pos < w->to[i];
        }
        if (!other && (at == text || !mv_word_char(at[-1])) && !mv_word_char(at[l])) {
            return pos;
        }
        at++;
    }
    return -1;
}

/* The longest move name inside the message text, as a move id (0: none),
 * and where it stands in the text. */
static int mv_find(const char *text, int *at)
{
    /* the last answers, one a text: a message is typed a letter at a time and
     * its picture changes with each, its text and words do not */
    static struct {
        char text[128];
        MvWords words;
        int id, at;
        u32 gen;                /* the data's, and one more (0: none) */
    } kept[2], *q;
    static u32 turn;
    MvWords words;
    int id, i, best = 0;
    size_t bl = 0;

    memset(&words, 0, sizeof words);
    mv_words(text, &words);
    for (i = 0; i < 2; i++) {
        q = &kept[i];
        if (q->gen == eidos_ui_data_generation() + 1u && strcmp(q->text, text) == 0
            && q->words.n == words.n
            && memcmp(q->words.from, words.from, (size_t)words.n * sizeof words.from[0]) == 0
            && memcmp(q->words.to, words.to, (size_t)words.n * sizeof words.to[0]) == 0) {
            if (q->id != 0) {
                *at = q->at;
            }
            return q->id;
        }
    }
    for (id = 1; id < MV_MAX; id++) {
        size_t l = strlen(g_mv_name[id]);
        int pos = l > bl ? mv_in_text(text, g_mv_name[id], l, &words) : -1;

        if (pos >= 0) {
            best = id;
            bl = l;
            *at = pos;
        }
    }
    if (strlen(text) < sizeof kept[0].text) {
        q = &kept[turn++ & 1u];
        strcpy(q->text, text);
        q->words = words;
        q->id = best;
        q->at = best != 0 ? *at : 0;
        q->gen = eidos_ui_data_generation() + 1u;
    }
    return best;
}

/* How many times the name's first k bytes stand in the text before `at`:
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

/* The dots of a name's letters, set in the game's font, in order; how many
 * the first letters have, and where the pen stands after them.  (A place of
 * the picture is tried for each, and nearly all fail at the first dot.) */
#define MV_CELL 1024            /* the dots of a letter's cell at most */

typedef struct MvDots {
    s16 x[MV_NAME * MV_CELL], y[MV_NAME * MV_CELL];
    int n[MV_NAME + 1], pen[MV_NAME + 1];
} MvDots;

static int mv_dots(const UiGlyph *g, int n, MvDots *d)
{
    int i, gx, gy, at = 0, pen = 0;

    d->n[0] = d->pen[0] = 0;
    for (i = 0; i < n; i++) {
        if (g[i].cell_w * g[i].cell_h > MV_CELL) {
            return 0;
        }
        for (gy = 0; gy < g[i].cell_h; gy++) {
            for (gx = 0; gx < g[i].cell_w; gx++) {
                const int k = gy * g[i].cell_w + gx;

                if (((g[i].bitmap[k >> 2] >> (6 - 2 * (k & 3))) & 3) == 1) {
                    d->x[at] = (s16)(pen + g[i].bearing + gx);
                    d->y[at++] = (s16)gy;
                }
            }
        }
        pen += g[i].adv;
        d->n[i + 1] = at;
        d->pen[i + 1] = pen;
    }
    return 1;
}

/* Do the name's first n letters, with the pen at (ox, oy), sit on ink pixels
 * (`dot`, the picture)?  Fills the letters' end x on a hit. */
static int mv_fit(u8 (*dot)[256], int bw, int bh, int ink, const MvDots *d, int n, int ox, int oy, int *end)
{
    int i;

    for (i = 0; i < d->n[n]; i++) {
        const int x = ox + d->x[i], y = oy + d->y[i];

        if (x < 0 || x >= bw || y >= bh || dot[y][x] != ink) {
            return 0;
        }
    }
    *end = ox + d->pen[n];
    return 1;
}

/* What mv_mark works in, taken once at the start (bt_message_start), not in
 * the program's image: the 32-bit one has to end below the DS's memory. */
static struct MvWork {
    MvDots dots;
    u8 dot[64][256];                /* the picture, a byte a dot */
} *g_mv_work;

void bt_message_start(void)
{
    static int tried;

    if (!tried) {
        tried = 1;
        g_mv_work = (struct MvWork *)malloc(sizeof *g_mv_work);
    }
}

/* Find the move name (or its typed start) in the bitmap and mark the pixels
 * of its box in hit[]: 1 for the letter colour, 2 for the rest.  The name
 * stands at `at` in the text: the same letters earlier in the text (a
 * Pokemon's name that starts as its move does) are passed over, in reading
 * order.  Returns whether a name was found. */
static int mv_mark(const u8 *px, int bw, int bh, int ground, int ink, const char *name,
                   const char *text, int at, u8 (*hit)[256])
{
    struct MvWork *const work = g_mv_work;
    u8 (*dot)[256];
    UiGlyph g[MV_NAME];
    u8 to[MV_NAME];                 /* the bytes up to and with letter i */
    const char *s = name;
    int n = 0, k, ox, oy, end, x, y, skip;

    if (work == NULL || bw > 256 || bh > 64) {
        return 0;                   /* (no memory: the name keeps the message's own colour) */
    }
    dot = work->dot;
    for (; *s != '\0' && n < MV_NAME; n++) {
        if (!ui_font_glyph(MV_FONT, ui_text_next(&s), &g[n]) || g[n].bitmap == NULL) {
            return 0;
        }
        to[n] = (u8)(s - name);
    }
    if (n < 3 || !mv_dots(g, n, &work->dots)) {
        return 0;
    }
    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            dot[y][x] = (u8)ui_tile4_px(px, bw, x, y);
        }
    }
    for (k = n; k >= 3; k--) {
        skip = mv_before(text, at, name, to[k - 1]);
        for (oy = 0; oy + g[0].cell_h <= bh; oy++) {
            for (ox = -2; ox < bw; ox++) {
                if (mv_fit(dot, bw, bh, ink, &work->dots, k, ox, oy, &end)) {
                    if (skip > 0) {
                        skip--;
                        ox = end - 1;
                        continue;
                    }
                    for (y = oy; y < oy + g[0].cell_h && y < bh; y++) {
                        for (x = ox < 0 ? 0 : ox; x <= end && x < bw; x++) {
                            const int v = dot[y][x];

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

/* The game's message window: its picture, the ground's colour and the letters'.  0: nothing is printed in it. */
typedef struct MsgWindow {
    const u8 *scu, *bmp, *px;
    int bw, bh, ground, ink;
} MsgWindow;

static int msg_window(const Bt *b, MsgWindow *m)
{
    const u8 *scu = rdp(b->core, 0x17C);
    const u8 *bmp = scu != NULL ? rdp(scu, 0x004) : NULL;
    const u8 *px;
    int bw, bh, cnt[16] = { 0 }, ground = 0, ink = -1, i, yy, xx;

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
    *m = (MsgWindow){ scu, bmp, px, bw, bh, ground, ink };
    return 1;
}

/* The move the window's text names (0: none), its letters marked in hit. */
static int msg_move(const Bt *b, const MsgWindow *m, u8 (*hit)[256])
{
    /* the text lives in the scene unit's own buffer (entry messages) or
     * in the core's (the battle's messages) */
    const u8 *const src[2] = { rdp(m->scu, 0x034), rdp(b->core, 0x0AC) };

    return mv_search(m->px, m->bw, m->bh, m->ground, src, hit);
}

/* The game prints a sentence while its command or move screen stays open: what was chosen is refused (Disable,
 * a battle nobody runs from).  BtlvScu.msgStep is 1 to 6 while a message runs; the prompt of the commands is a
 * text put there at once (msgKeepText). */
int bt_refusal_now(const Bt *b)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;

    return gptr_ok(scu) && scu[0x13E] == 0 && scu[0x13F] >= 1 && scu[0x13F] <= 6;
}

/* The words for a theme that draws them (theme_battle.h). */
void bt_page_say(const Bt *b, UiBattleSay *say)
{
    MsgWindow m;
    u8 hit[64][256];
    int x, y, w = 0;

    if (!msg_window(b, &m)) {
        return;
    }
    say->letters = m.bmp;
    say->lines = m.bh >= 32 && ui_letters_line(NULL, m.bmp, 1, 0, 0, 0, 0, &w) ? 2 : 1;
    /* the message is out and the game waits for a key or its time (BtlvScu.msgStep) */
    say->wait = m.scu[0x13F] == 3;
    if (eidos_settings_get(EIDOS_OPT_EFFECT_COLOURS) != 0) {
        const int eff = battle_effect_now(b);

        say->matchup = eff >= 0 ? eff : UI_NO_VALUE;
    }
    memset(hit, 0, sizeof hit);
    if (say->matchup == UI_NO_VALUE && eidos_settings_get(EIDOS_OPT_MOVE_COLOURS) != 0) {
        const int id = msg_move(b, &m, hit);
        int x0 = m.bw, x1 = 0, first = m.bw;

        say->move_line = -1;
        for (y = 0; id != 0 && y < m.bh; y++) {
            for (x = 0; x < m.bw; x++) {
                if (hit[y][x] != 0 && (say->move_line < 0 || say->move_line == y / 16)) {
                    say->move_line = y / 16;
                    x0 = x < x0 ? x : x0;
                    x1 = x + 1 > x1 ? x + 1 : x1;
                }
            }
        }
        if (say->move_line >= 0) {
            /* (a line's letters are drawn from the first one's column) */
            for (y = say->move_line * 16; y < (say->move_line + 1) * 16 && y < m.bh; y++) {
                for (x = 0; x < first; x++) {
                    if (ui_tile4_px(m.px, m.bw, x, y) != m.ground) {
                        first = x;
                    }
                }
            }
            say->move_type = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)id, 0) : 0;
            say->move_x = x0 - first;
            say->move_w = x1 - x0;
        }
    }
}

int bt_draw_battle_message(EidosUiCtx *c, const Bt *b, int x, int y, int w, int h)
{
    MsgWindow m;
    const u8 *px;
    int bw, bh, ground, ink, yy, xx, any = 0;
    u8 hit[64][256];
    u32 mcol = 0, mdark = 0, tcol = UI_WHITE;
    s32 tsh = (s32)UI_EDGE;

    if (!msg_window(b, &m)) {
        return 0;
    }
    px = m.px;
    bw = m.bw;
    bh = m.bh;
    ground = m.ground;
    ink = m.ink;
    memset(hit, 0, sizeof(hit));
    if (eidos_settings_get(EIDOS_OPT_MOVE_COLOURS) != 0) {
        const int id = msg_move(b, &m, hit);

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
            u8 cp[4];

            ui_dot(c, bx, by, cp);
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

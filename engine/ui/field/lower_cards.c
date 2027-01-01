/*
 * engine/ui/field/lower_cards.c -- the Dowsing MCHN, Pass Powers, Union Room and Entralink cards.
 */

#include "field.h"
#include "spoken.h"
#include "input.h"

extern u32 ov021_FIELDMAP_GetHeapId(void *fieldMap) WEAK;

/* ------------------------------------------------------------------ */
/* The Dowsing Machine                                                 */
/* ------------------------------------------------------------------ */

/*
 * The Dowsing Machine (mode 6, ov033 dowsing.c): its rods, cut from the
 * game's lower screen, on a small card at the top right under the bar,
 * clear of the player in the middle of the window (the whole screen as a
 * sheet covered them).  The game closes it with X (the bar's button says
 * Close meanwhile) or a tap on its cross: the card's Close button taps the
 * cross.
 *
 * The picture is the game's, from its data (DowsingWork: the four parts'
 * sprites at 0x38, 12 bytes apart; a/1/9/5): the grid of BG 7 and the
 * sprites, blended as the game blends them.  The cut is the grid inside the
 * game's frame: over the machine's eight directions and "found" the rods,
 * the arrow and the mark use x 18..237 and y 34..157 of the screen.
 */

extern void *bw_dsref_ov033_sDowsingPartIds WEAK;
extern u16 bw_io_read16(u32 addr) WEAK;

static const u8 *dowsing_picture(const u8 *w)
{
    static u8 *px;
    static const u8 order[4] = { 3, 2, 1, 0 };
    const u8 *ids = &bw_dsref_ov033_sDowsingPartIds != NULL ? (const u8 *)bw_dsref_ov033_sDowsingPartIds : NULL;
    const u16 *back = (const u16 *)bw_ds_try_ptr(0x05000400u);
    int i, eva = 16, evb = 0;
    u32 b = back != NULL ? back[0] : 0, k;

    if (w == NULL || ids == NULL || bw_io_read16 == NULL || !ui_dsmap_ready()) {
        return NULL;
    }
    if (px == NULL && (px = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL) {
        return NULL;
    }
    for (k = 0; k < 256u * 192u; k++) {
        px[k * 4u] = (u8)((b & 31u) * 255u / 31u);
        px[k * 4u + 1u] = (u8)(((b >> 5) & 31u) * 255u / 31u);
        px[k * 4u + 2u] = (u8)(((b >> 10) & 31u) * 255u / 31u);
        px[k * 4u + 3u] = 255;
    }
    ui_dsmap_bg_live(px, 256, 192, "a/1/9/5", 2, 7, 1, 0, 24, 1);     /* (BG_SYS_FillTileMap: palette row 1) */
    /* the tip of the frame's bottom tab, which stands between the rods'
     * lowest ends: the grid is one 8 x 8 tile, so a place a whole number of
     * tiles away shows what is under it */
    for (i = 155; i < 160; i++) {
        memcpy(px + ((size_t)i * 256 + 108) * 4, px + ((size_t)(i - 120) * 256 + 20) * 4, (size_t)40 * 4);
    }
    if ((bw_io_read16(0x04001050u) & 0x0800u) != 0u) {
        u16 a = bw_io_read16(0x04001052u);

        eva = (a & 31) > 16 ? 16 : a & 31;
        evb = ((a >> 8) & 31) > 16 ? 16 : (a >> 8) & 31;
    }
    for (i = 0; i < 4; i++) {
        int part = order[i], of = part == 1 ? 0 : part;
        UiSheet sheet = { "a/1/9/5", ids[of * 3], -1, ids[of * 3 + 1], ids[of * 3 + 2] };

        ui_dsmap_sprite_live_mix(px, 256, 192, rdp(w, 0x38 + 12 * part), &sheet, 1, 1, eva, evb);
    }
    if ((bw_io_read16(0x0400106Cu) & 0xC000u) == 0x8000u) {
        /* the machine fades in from black (the lower screen's brightness) */
        u32 f = bw_io_read16(0x0400106Cu) & 31u;

        f = f > 16u ? 16u : f;
        for (k = 0; f != 0u && k < 256u * 192u * 4u; k++) {
            if ((k & 3u) != 3u) {
                px[k] = (u8)((u32)px[k] * (16u - f) / 16u);
            }
        }
    }
    return px;
}

/* The card on a canvas of the interface's own scale: small, at the top right
 * under the bar: the rods at half size in a thin frame, no title and no
 * button of its own (the bar's Close stays; a click on the card closes it
 * too).  It was a 230 x 152 card with a title: 15 to 27 % of the window, and
 * it covered the player in a narrow window (#50).
 * (sx and the sizes even: the half-size picture takes whole 2 x 2 blocks,
 * and the grid's lines, every 8 pixels, stay in step) */
#define DOWSING_SX 16
#define DOWSING_SY 30
#define DOWSING_W  224
#define DOWSING_H  130
#define DOWSING_TOP (ui_top_bar_h() + 28)       /* under the fast-forward badge's place (engine/ui/core/ speed_badge; its frame ends at 40) */

void eidos_ui_dowsing_card_draw(EidosUiCtx *c, const u8 *pic)
{
    int x = c->canvas->w - DOWSING_W / 2 - 6 - c->safe_r, y = DOWSING_TOP;

    ui_fill(c, x - 2, y - 2, DOWSING_W / 2 + 4, DOWSING_H / 2 + 4, UI_EDGE, 255);
    ui_fill(c, x - 1, y - 1, DOWSING_W / 2 + 2, DOWSING_H / 2 + 2, UI_INK, 255);
    ui_blit_screen_half(c, x, y, pic, DOWSING_SX, DOWSING_SY, DOWSING_W, DOWSING_H);
}

int field_dowsing_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work)
{
    const u8 *pic = dowsing_picture(work);
    int k = c->canvas->k, kn = eidos_ui_scale(in->win_w, in->win_h);
    EidosUiRect r;

    if (pic == NULL || c->canvas->w < DOWSING_W / 2 + 16) {
        return 0;
    }
    if (k > kn && kn > 0) {
        /* the canvas has the game's text size for this frame (a message, a passer-by's speech bubble: larger
         * pixels than the interface's own).  Drawn here the card grew with them and shrank again when the text
         * went (#83).  The layer draws it at the interface's own scale on a second canvas
         * (engine/ui/core/ steady_over), so it is the same with and without text.  Its click is taken here, at the place
         * it has in this canvas. */
        int cwn = (in->win_w + kn - 1) / kn, safe = in->safe_r > 0 ? (in->safe_r + kn - 1) / kn : 0;
        int x = cwn - DOWSING_W / 2 - 6 - safe, y = DOWSING_TOP;

        eidos_ui_steady_card(pic);
        r.x = (x - 2) * kn / k;
        r.y = (y - 2) * kn / k;
        r.w = (DOWSING_W / 2 + 4) * kn / k + 1;
        r.h = (DOWSING_H / 2 + 4) * kn / k + 1;
    } else {
        eidos_ui_dowsing_card_draw(c, pic);
        r.x = c->canvas->w - DOWSING_W / 2 - 6 - c->safe_r - 2;
        r.y = DOWSING_TOP - 2;
        r.w = DOWSING_W / 2 + 4;
        r.h = DOWSING_H / 2 + 4;
    }
    if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
        eidos_ui_tap(0xF0, 0xB0, 3);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The C-Gear's power                                                  */
/* ------------------------------------------------------------------ */

/*
 * The C-Gear's power on/off question (field sub-screen mode 9, ov035
 * c_gear_power_onoff.c; mock-up "cgear_prompt"): the question as a system
 * box at the bottom, the game's note above it, its YES / NO as a system
 * list.  The game takes no keys for that menu, so the list's own cursor
 * moves with them and A taps the row.  After the answer the game waits for
 * a touch on its message: a click on the box is that touch.
 *
 * CGearPowerOnOffWork (ov035/c_gear_power_onoff_types.h): messageWindow
 * 0x18, menuWindow 0x1C (the note), msgBank 0x38, taskMenu 0x44.
 */
int field_power_want(void)
{
    return 0;
}

int field_power_card(EidosUiCtx *c, const FieldNow *f)
{
    const u8 *w = f->panel;
    const void *msg, *note;
    void *menu;
    int cw = c->canvas->w, ch = c->canvas->h, bh, bw, x, y, nw = 0, nh = 0;

    if (w == NULL) {
        return 0;
    }
    msg = rdp(w, 0x18);
    note = rdp(w, 0x1C);
    menu = rdp(w, 0x44);
    {
        int mw2 = 0, mh2 = 0;

        /* the box as tall as the words (the game's window has room for a
         * longer message) */
        if (!ui_letters(NULL, ui_bmpwin_bmp(msg), 0, 0, 0, 0, &mw2, &mh2)) {
            /* no message: the game's notice alone (the C-Gear cannot be
             * started), which it ends at a touch.  The note is the box. */
            EidosUiRect r;
            u32 k = eidos_ui_keys_pressed();

            if (note == NULL || !ui_letters(NULL, ui_bmpwin_bmp(note), 0, 0, 0, 0, &nw, &nh)) {
                return 1;               /* nothing printed yet             */
            }
            bh = nh + 14;
            bw = nw + 24 > 256 ? nw + 24 : 256;
            if (bw > cw - 8) {
                bw = cw - 8;
            }
            x = (cw - bw) / 2;
            y = ch - 4 - bh;
            ui_textbox_frame(c, UI_TEXTBOX_SYSTEM, x, y, bw, bh);
            ui_letters(c, ui_bmpwin_bmp(note), x + 12, y + 7, UI_WHITE, 0x464850u, NULL, NULL);
            r.x = x; r.y = y; r.w = bw; r.h = bh;
            eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);
            if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) || (k & (BW_KEY_A | BW_KEY_B))) {
                eidos_ui_tap(128, 96, 2);
            }
            g_field_card.x = x;
            g_field_card.y = y;
            g_field_card.w = bw;
            g_field_card.h = ch - y;
            return 1;
        }
        bh = mh2 + 14;
        bw = cw - 8 < 256 ? cw - 8 : 256;
        x = (cw - bw) / 2;
        y = ch - 4 - bh;
        ui_textbox_frame(c, UI_TEXTBOX_SYSTEM, x, y, bw, bh);
        ui_letters(c, ui_bmpwin_bmp(msg), x + 12, y + 7, UI_WHITE, 0x464850u, NULL, NULL);
    }
    if (note != NULL && ui_letters(NULL, ui_bmpwin_bmp(note), 0, 0, 0, 0, &nw, &nh)) {
        /* the note: a quieter panel above the box, at its left */
        ui_panel(c, x, y - nh - 18, nw + 20, nh + 14, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x464850u, 220);
        ui_letters(c, ui_bmpwin_bmp(note), x + 10, y - nh - 11, UI_LIGHT, 0x464850u, NULL, NULL);
    }
    if (menu != NULL) {
        /* (the game deletes the two words as soon as its menu is open: they come from its text again) */
        char yes[24], no[24];
        const char *const words[2] = { yes, no };

        (void)ui_open_bank_text(rdp(w, 0x38), 5, yes, (int)sizeof yes, 0);
        (void)ui_open_bank_text(rdp(w, 0x38), 6, no, (int)sizeof no, 0);
        ui_taskmenu_labels(c, menu, x + bw, y - 3, UI_CHOICE_SYSTEM, words);
    } else {
        EidosUiRect r;
        u32 k = eidos_ui_keys_pressed();

        r.x = x; r.y = y; r.w = bw; r.h = bh;
        eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);
        if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) || (k & (BW_KEY_A | BW_KEY_B))) {
            eidos_ui_tap(128, 96, 2);
        }
    }
    g_field_card.x = x;
    g_field_card.y = y - nh - 18;
    g_field_card.w = bw;
    g_field_card.h = ch - g_field_card.y;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The Union Room                                                      */
/* ------------------------------------------------------------------ */

/*
 * The Union Room's lower screen (field sub-screen mode 2, ov031
 * union_subdisp.c) as a card on the right of the world (mock-up u1): the
 * chat log, the newest lines last, and the game's five buttons under it
 * (Talk, Battle, Trade, Draw, Spin Trade) as battle-style tiles with the
 * game's own icons.  A tile taps the game's button where the game drew it,
 * so the game does what it does for the stylus.
 *
 * The card can be put away so it does not hide the room: its Hide tab, or
 * SELECT, puts it away; a Chat tab at the right edge, or SELECT, brings it
 * back.  With the keys, SELECT first gives the card the keys: LEFT and
 * RIGHT move along the tiles, A presses the chosen one, B gives the keys
 * back to the room; SELECT again puts the card away.
 *
 * Records: UnionRoomWork (GAME_COMM_GetWork) chatLog 0x30E0, its entries
 * 0x24 bytes (name u16[8] 0x00, PMS 0x10, chatCount 0x18, sex 0x20,
 * chatType 0x21, relation 0x22), newestIndex 0x43C (the absolute index of
 * the newest line, -1 empty); the line of index i is entry[i % 30].  Fixed
 * lines are a/0/0/2 file 201 (chatType 1: 6, 2..5: 0..3; 4 FRIEND, 5
 * PLAYER).  UnionSubdispWork appealNo 0x30 (0: no button held down).
 */

extern void *GAMESYSTEM_GetGameComm(const void *gameSystem) WEAK;
extern void *GAME_COMM_GetWork(const void *comm) WEAK;
extern void *PMSI_PARAM_ToString(const void *sentence, unsigned int heapId) WEAK;
extern void  STRBUF_Delete(void *strbuf) WEAK;

#define UNION_LINES 4

static int g_union_shown = 1;       /* the card is out                      */
static int g_union_keys;            /* the card has the keys                */
static int g_union_focus = 1;       /* the tile the keys are on             */
static int g_union_pressed = -1;    /* the tile last pressed                */

/* A chat sentence's words, made on the game's thread (its heap). */
typedef struct UnionPms {
    s32 index;
    u16 count;
    char text[96];
} UnionPms;

static UnionPms g_union_pms[UNION_LINES] = { { -1, 0, "" }, { -1, 0, "" }, { -1, 0, "" }, { -1, 0, "" } };
static volatile int g_union_pms_busy;

typedef struct UnionPmsJob {
    void *fm;
    const u8 *entry;
    int slot;
    s32 index;
} UnionPmsJob;

static UnionPmsJob g_union_job;

static void union_pms_make(void *arg)
{
    UnionPmsJob *j = (UnionPmsJob *)arg;
    void *sb;

    g_union_pms[j->slot].text[0] = '\0';
    if (PMSI_PARAM_ToString != NULL && ov021_FIELDMAP_GetHeapId != NULL) {
        sb = PMSI_PARAM_ToString(j->entry + 0x10, ov021_FIELDMAP_GetHeapId(j->fm));
        if (sb != NULL) {
            (void)ui_strbuf_utf8(sb, g_union_pms[j->slot].text, (int)sizeof g_union_pms[j->slot].text, UI_TEXT_LINES);
            if (STRBUF_Delete != NULL) {
                STRBUF_Delete(sb);
            }
        }
    }
    g_union_pms[j->slot].index = j->index;
    g_union_pms[j->slot].count = rd16(j->entry, 0x18);
    g_union_pms_busy = 0;
}

/* The words of chat line `index` (entry `e`), into out. */
static void union_line_text(void *fm, const u8 *e, s32 index, int slot, char *out, int n)
{
    static const u8 fixed[6] = { 0, 6, 0, 1, 2, 3 };
    u8 type = e[0x21];

    out[0] = '\0';
    if (type >= 1 && type <= 5) {
        char *p;

        msg_text(201, fixed[type], out, n);
        for (p = out; *p != '\0'; p++) {
            if (*p == '\n') {
                *p = ' ';
            }
        }
        return;
    }
    if (g_union_pms[slot].index == index && g_union_pms[slot].count == rd16(e, 0x18)) {
        snprintf(out, (size_t)n, "%s", g_union_pms[slot].text);
        return;
    }
    if (!g_union_pms_busy) {
        g_union_pms_busy = 1;
        g_union_job.fm = fm;
        g_union_job.entry = e;
        g_union_job.slot = slot;
        g_union_job.index = index;
        if (!eidos_ui_game_call(union_pms_make, &g_union_job)) {
            g_union_pms_busy = 0;
        }
    }
}

static UnionUiNow g_union_now;      /* the card as last drawn, for speech */
static u32 g_union_now_at;

int union_ui_now(UnionUiNow *out)
{
    *out = g_union_now;
    return g_union_now_at != 0u && bw_input_frame_number() - g_union_now_at <= 2u;
}

/* Wraps s into lines of at most w pixels; returns the count. */
static int union_wrap(const char *s, int w, char lines[][96], int max)
{
    int n = 0;
    char cur[96] = "";
    const char *p = s;

    while (*p != '\0' && n < max) {
        char word[48];
        char t[160];
        int k = 0;

        while (*p == ' ') {
            p++;
        }
        while (*p != '\0' && *p != ' ' && k < 47) {
            word[k++] = *p++;
        }
        word[k] = '\0';
        if (k == 0) {
            break;
        }
        snprintf(t, sizeof t, "%s%s%s", cur, cur[0] ? " " : "", word);
        if (cur[0] != '\0' && ui_text_w(t, UI_FONT_LARGE) > w) {
            snprintf(lines[n++], 96, "%s", cur);
            snprintf(cur, sizeof cur, "%s", word);
        } else {
            snprintf(cur, sizeof cur, "%s", t);
        }
    }
    if (cur[0] != '\0' && n < max) {
        snprintf(lines[n++], 96, "%s", cur);
    }
    return n;
}

/* The cards' window, as the interface's windows (the trade, the Spin
 * Trade's lobby): navy, cut corners, the title in light blue. */
#define CARD_BODY   0x060E1Au
#define CARD_EDGE   0x103C5Au
#define CARD_TITLE  0x62BEFFu
#define CARD_HL     0x008BACu
#define CARD_TILE   0x0B1E34u

static void card_window(EidosUiCtx *c, int x, int y, int w, int h, const char *title)
{
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 10, CARD_BODY, CARD_EDGE, 240);
    ui_text(c, x + 12, y + 6, title, CARD_TITLE, 0x313131u, UI_FONT_SMALL, 1);
    ui_fill(c, x + 10, y + 19, w - 20, 1, CARD_EDGE, 255);
}

int field_union_card(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f)
{
    static const char *const names[5] = { "Talk", "Battle", "Trade", "Draw", "Spin" };
    static const int bx[5] = { 32, 80, 128, 176, 224 };
    u8 *uw, *log;
    int cw = c->canvas->w;
    int pw = cw / 2 - 8 > 196 ? 196 : cw / 2 - 8;
    int x0 = cw - 6 - pw, top = 22, y, i, tw, chh;
    s32 newest;
    u32 keys = eidos_ui_keys_pressed();
    EidosUiRect r;
    char text[UNION_LINES][160], wrapped[UNION_LINES][3][96];
    int nwrap[UNION_LINES], nl = 0;
    const u8 *ent[UNION_LINES];

    if (GAMESYSTEM_GetGameComm == NULL || GAME_COMM_GetWork == NULL
        || (uw = (u8 *)GAME_COMM_GetWork(GAMESYSTEM_GetGameComm(f->gs))) == NULL) {
        return 0;
    }
    log = uw + 0x30E0;
    newest = (s32)rd32(log, 0x43C);
    eidos_ui_want_objs(1);

    /* SELECT: the card out, then the keys to it, then put away */
    eidos_ui_take_keys(BW_KEY_SELECT | (g_union_keys ? (BW_KEY_A | BW_KEY_B | BW_KEY_LEFT | BW_KEY_RIGHT
                                                         | BW_KEY_UP | BW_KEY_DOWN) : 0u));
    if (keys & BW_KEY_SELECT) {
        if (!g_union_shown) {
            g_union_shown = 1;
            g_union_keys = 1;
        } else if (!g_union_keys) {
            g_union_keys = 1;
        } else {
            g_union_shown = 0;
            g_union_keys = 0;
        }
    }
    g_union_now_at = bw_input_frame_number();
    g_union_now.shown = g_union_shown;
    g_union_now.keys = g_union_keys;
    g_union_now.focus = g_union_focus;
    g_union_now.button = ui_tr(names[g_union_focus]);
    g_union_now.newest = (int)newest;
    g_union_now.text[0] = '\0';
    if (newest >= 0 && ACC_ASK(acc_on)) {
        const u8 *e = log + 0x24 * (u32)(newest % 30);
        char *p;

        (void)ui_utf8((const u16 *)e, 8, g_union_now.name, (int)sizeof g_union_now.name, 0);
        union_line_text(f->fm, e, newest, 0, g_union_now.text, (int)sizeof g_union_now.text);
        for (p = g_union_now.text; *p != '\0'; p++) {
            *p = *p == '\n' ? ' ' : *p;
        }
    }
    if (!g_union_shown) {
        /* the Chat tab at the right edge */
        int tx = cw - 4;
        int st = field_small_button(c, &tx, top + 4, "Chat", 17, "SELECT");

        if (st & EIDOS_UI_CLICK) {
            g_union_shown = 1;
        }
        return 1;
    }

    /* the lines: up to four, the newest last */
    for (i = newest; i >= 0 && i > newest - UNION_LINES; i--) {
        const u8 *e = log + 0x24 * (u32)(i % 30);
        int k = newest - i;

        ent[k] = e;
        union_line_text(f->fm, e, i, k, text[k], (int)sizeof text[k]);
        nwrap[k] = union_wrap(text[k], pw - 20, wrapped[k], 3);
        nl++;
    }
    chh = 22;
    for (i = 0; i < nl; i++) {
        chh += 11 + 16 * (nwrap[i] > 0 ? nwrap[i] : 1) + 4;
    }
    chh += 2;
    card_window(c, x0, top, pw, chh, ui_tr("UNION ROOM"));
    {
        /* Hide: the card goes away so the room shows */
        int hx = x0 + pw - 6;
        int st = field_small_button(c, &hx, top + 4, "Hide", 13, NULL);

        if (st & EIDOS_UI_CLICK) {
            g_union_shown = 0;
            g_union_keys = 0;
        }
    }
    y = top + 23;
    for (i = nl - 1; i >= 0; i--) {
        const u8 *e = ent[i];
        char name[24];
        int j;

        (void)ui_utf8((const u16 *)e, 8, name, (int)sizeof name, UI_TEXT_LINES);
        tw = ui_text(c, x0 + 10, y, name, e[0x20] ? 0xFF8C78u : 0x62BEFFu, 0x313131u, UI_FONT_SMALL, 1);
        if (e[0x22] == 1 || e[0x22] == 2) {
            char tag[24];

            msg_text(201, e[0x22] == 1 ? 4 : 5, tag, (int)sizeof tag);
            ui_text(c, tw + 5, y, tag, UI_GREY, 0x313131u, UI_FONT_SMALL, 1);
        }
        y += 11;
        for (j = 0; j < nwrap[i]; j++) {
            ui_text(c, x0 + 10, y + ui_text_y(16, UI_FONT_LARGE), wrapped[i][j], UI_WHITE, 0x313131u,
                    UI_FONT_LARGE, 1);
            y += 16;
        }
        if (nwrap[i] == 0) {
            y += 16;
        }
        y += 4;
    }

    /* the five buttons */
    {
        int tile = (pw - 4 * 3) / 5, by = top + chh + 4;

        g_field_card.x = x0;
        g_field_card.y = top;
        g_field_card.w = pw;
        g_field_card.h = chh + 4 + 34;
        int appeal = f->panel != NULL ? f->panel[0x30] : 0;

        if (g_union_keys) {
            if (keys & BW_KEY_LEFT) {
                g_union_focus = (g_union_focus + 4) % 5;
            }
            if (keys & BW_KEY_RIGHT) {
                g_union_focus = (g_union_focus + 1) % 5;
            }
            if (keys & BW_KEY_B) {
                g_union_keys = 0;
            }
        }
        for (i = 0; i < 5; i++) {
            int lit = i == g_union_pressed && appeal != 0;
            int focus = g_union_keys && i == g_union_focus;
            int tx = x0 + i * (tile + 3), ty = by - (lit ? 1 : 0), st, rr;
            u32 col = lit || focus ? CARD_HL : CARD_EDGE;

            r.x = tx;
            r.y = by;
            r.w = tile;
            r.h = 34;
            st = eidos_ui_hit(r);
            if (st & EIDOS_UI_HOVER) {
                col = CARD_HL;
            }
            ui_panel(c, tx, ty, tile, 34, UI_CUT_TL | UI_CUT_BR, 5,
                     lit ? 0x05343Eu : ((st & EIDOS_UI_HOVER) || focus) ? 0x0E2A44u : CARD_TILE,
                     lit ? CARD_HL : ((st & EIDOS_UI_HOVER) || focus) ? UI_WHITE : CARD_EDGE, 245);
            for (rr = 3; rr < 34 - 3; rr++) {
                int left = 3 + (rr < 7 ? 7 - rr : 0);

                if (left < 6) {
                    ui_fill(c, tx + left, ty + rr, 6 - left, 1, col, 255);
                }
            }
            if (in->objs_rgba[1] != NULL) {
                /* the game's icon, without its button frame */
                int sx, sy;

                for (sy = 0; sy < 14; sy++) {
                    for (sx = 0; sx < 16; sx++) {
                        const u8 *p = in->objs_rgba[1]
                                      + ((size_t)(175 + sy) * 256 + (size_t)(bx[i] - 8 + sx)) * 4;

                        if (p[3] != 0 && p[0] + p[1] + p[2] > 300) {
                            ui_fill(c, tx + (tile - 16) / 2 + 2 + sx, ty + 4 + sy, 1, 1,
                                    (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], 255);
                        }
                    }
                }
            }
            ui_text(c, tx + (tile - ui_text_w(ui_tr(names[i]), UI_FONT_SMALL)) / 2 + 2, ty + 22, ui_tr(names[i]),
                    lit ? UI_WHITE : UI_LIGHT, 0x313131u, UI_FONT_SMALL, 1);
            if ((st & EIDOS_UI_CLICK) || (focus && (keys & BW_KEY_A))) {
                eidos_ui_tap(bx[i], 181, 3);
                g_union_pressed = i;
            }
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The Entralink                                                       */
/* ------------------------------------------------------------------ */

/*
 * The Entralink's lower screen (field sub-screen mode 3, ov018
 * intrude_subdisp.c) as a card on the right of the world (mock-up
 * "entralink"): the game's own map, without the DS frame around it, in a
 * card of the Union Room card's family.  A click or a tap on the map taps
 * the game's map at the same point, so the game does what it does for the
 * stylus.  The game's messages there are field windows, drawn as the
 * interface's boxes by field_text.
 *
 * The card goes away and comes back as the Union Room card does: its Hide
 * tab and a Map tab, or SELECT on the keys, a pad or a keyboard.
 */
#define ENTRA_SX 22         /* the map on the game's lower screen          */
#define ENTRA_SY 26
#define ENTRA_W  214
#define ENTRA_H  120

static int g_entra_shown = 1;

#define ENTRA_DW (ENTRA_W * 2 / 3)    /* the map at two thirds          */
#define ENTRA_DH (ENTRA_H * 2 / 3)

/*
 * The map from the game's data (IntrudeSubdispWork): the two backgrounds of
 * a/0/3/6 (characters 4; BG 7 the screen 5, BG 6 the screen 6, or 7 while
 * others are there: bgLayerVariant 0x11F), the map's rows in the colours of
 * the world it shows (lastBgPalette 0x105: rows +5 and +1), then the
 * sprites 0x5C (the 21st, the number, stands below the map).  The game
 * darkens the screen while its map cannot be used (the sub engine's
 * brightness).
 */
#define ENTRA_ACTORS 20

static u8 *g_entra_px;

static const u8 *entralink_picture(const u8 *w)
{
    static const UiSheet sheet = { "a/0/3/6", 0, -1, 1, 2 };
    static const u8 order[ENTRA_ACTORS] = { 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 17, 18, 19, 12, 13, 14, 15 };
    u32 bld = bw_io_read16(0x04001050u), bldy = bw_io_read16(0x04001054u) & 31u;
    int i, home;

    if (w == NULL || !ui_dsmap_ready()) {
        return NULL;
    }
    if (g_entra_px == NULL && (g_entra_px = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL) {
        return NULL;
    }
    home = w[0x105] == 0xFF ? 0 : w[0x105];
    {
        const u16 *back = (const u16 *)bw_ds_try_ptr(0x05000400u);
        u32 k, b = back != NULL ? back[0] : 0;

        for (k = 0; k < 256u * 192u; k++) {
            g_entra_px[k * 4u] = (u8)((b & 31u) * 255u / 31u);
            g_entra_px[k * 4u + 1u] = (u8)(((b >> 5) & 31u) * 255u / 31u);
            g_entra_px[k * 4u + 2u] = (u8)(((b >> 10) & 31u) * 255u / 31u);
            g_entra_px[k * 4u + 3u] = 255;
        }
    }
    ui_dsmap_bg_live(g_entra_px, 256, 192, "a/0/3/6", 4, 5, 1, 2, 18, home + 5);
    ui_dsmap_bg_live(g_entra_px, 256, 192, "a/0/3/6", 4, w[0x11F] != 0 ? 7 : 6, 1, 2, 18, home + 1);
    for (i = 0; i < ENTRA_ACTORS; i++) {
        ui_dsmap_sprite_live(g_entra_px, 256, 192, rdp(w, 0x5C + 4 * order[i]), &sheet, 1);
    }
    if (((bld >> 6) & 3u) == 3u && bldy != 0u) {
        u32 k;

        bldy = bldy > 16u ? 16u : bldy;
        for (k = 0; k < 256u * 192u * 4u; k++) {
            if ((k & 3u) != 3u) {
                u32 v = ((u32)g_entra_px[k] * 31u + 127u) / 255u;

                g_entra_px[k] = (u8)((v - (v * bldy >> 4)) * 255u / 31u);
            }
        }
    }
    return g_entra_px;
}

int field_entralink_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work)
{
    const u8 *map;
    int cw = c->canvas->w;
    int pw = ENTRA_DW + 14, ph = 22 + ENTRA_DH + 8;
    int x0 = cw - 6 - pw, top = 22, st;
    u32 keys = eidos_ui_keys_pressed();
    EidosUiRect r;

    map = entralink_picture(work);
    (void)in;
    eidos_ui_take_keys(BW_KEY_SELECT);
    if (keys & BW_KEY_SELECT) {
        g_entra_shown = !g_entra_shown;
    }
    if (!g_entra_shown) {
        int tx = cw - 4;

        st = field_small_button(c, &tx, top + 4, "Map", 17, "SELECT");
        if (st & EIDOS_UI_CLICK) {
            g_entra_shown = 1;
        }
        return 1;
    }
    card_window(c, x0, top, pw, ph, ui_tr("OWN WORLD"));
    {
        int hx = x0 + pw - 6;

        st = field_small_button(c, &hx, top + 4, "Hide", 13, NULL);
        if (st & EIDOS_UI_CLICK) {
            g_entra_shown = 0;
        }
    }
    {
        /* the game's map, every third pixel of a row and column left out */
        int dx, dy;

        for (dy = 0; map != NULL && dy < ENTRA_DH; dy++) {
            for (dx = 0; dx < ENTRA_DW; dx++) {
                const u8 *p = map + ((size_t)(ENTRA_SY + dy * 3 / 2) * 256 + (size_t)(ENTRA_SX + dx * 3 / 2)) * 4;

                ui_fill(c, x0 + 7 + dx, top + 21 + dy, 1, 1, UI_RAW((u32)p[0] << 16 | (u32)p[1] << 8 | p[2]), 255);
            }
        }
    }
    g_field_card.x = x0;
    g_field_card.y = top;
    g_field_card.w = pw;
    g_field_card.h = ph;
    r.x = x0 + 7;
    r.y = top + 21;
    r.w = ENTRA_DW;
    r.h = ENTRA_DH;
    st = eidos_ui_hit(r);
    if (eidos_ui_held() && (st & EIDOS_UI_HOVER)) {
        int mx, my;

        if (eidos_ui_mouse_pos(&mx, &my)) {
            eidos_ui_tap(ENTRA_SX + (mx - r.x) * 3 / 2, ENTRA_SY + (my - r.y) * 3 / 2, 2);
        }
    }
    return 1;
}

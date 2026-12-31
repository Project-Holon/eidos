/*
 * games/bw2/ui/sets/union/calls.c -- the Xtransceiver's calls with the
 * game's characters (overlay 259, ov259/local_tvt_*.c), on one screen as
 * Black's story calls are (engine/ui/menus/tvt.c): each caller's picture is
 * a card at the top right, cut from the game's own upper screen, the one who
 * speaks has the lit edge, and the words stand beside them.  This game also
 * lets the player call: whom to call, what to talk about and which Pokemon
 * to show are lists at the left, and a click on a row is the stylus on the
 * game's own.
 */
#include "menus/menus.h"
#include "textbox.h"

extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;
extern u32  POKEPARTY_GetCount(const void *party) MN_WEAK;
extern void ov259_LOCAL_TVT_PERSON_SequenceMenu(void *seq, int *step, void *work) MN_WEAK;

#define OV_CALLS 259

/* LocalTvtSystem (local_tvt_sys.c) */
#define SYS_CALL     0x08           /* LocalTvtCallMode, 0 in a story call */
#define SYS_FACES    0x14           /* LocalTvtCharaSys                    */
#define SYS_WORDS    0x18           /* LocalTvtMessage                     */
/* LocalTvtCharaSys (local_tvt_chara.c); a face's `active` is on while its words run */
#define FACES_COUNT  0x58
#define FACES_FACE   0x40
#define FACES_SHOWN  0x74
#define FACE_ACTIVE  0x38
/* LocalTvtMessage */
#define WORDS_WINDOW 0x20
#define WORDS_STREAM 0x2C
/* LocalTvtCallMode */
#define CALL_SELECT  0x1C
#define CALL_PERSON  0x24
#define CALL_LISTED  0x40           /* u16: who stands in the list             */
#define CALL_CHOSEN  0x4C
#define CALL_RING    0x2C           /* LocalTvtCalling: its window "Calling" */
/* LocalTvtCallSelect: the list at 0x58 (scroll, count, cursor, items at 0x0C, the button at 0x100) */
#define SEL_LIST     0x58
#define ITEM_BYTES   36u
#define ITEM_WINDOW  28u
#define BUTTON_CALL  16u            /* LocalTvtCallButton.callString, promptString */
#define BUTTON_ASK   20u
#define BUTTON_SHOWN 28u
/* LocalTvtPerson, LocalTvtMenu, LocalTvtSequence */
#define PERSON_WORK  0x04
#define PERSON_SEQ   0x4C
#define PERSON_MENU  0x50
#define MENU_COUNT   0x1C
#define MENU_WINDOW  0x24
#define MENU_CURSOR  0x34
/* the three who look at a Pokemon (LOCAL_TVT_CALL_DOCTOR 0, CHEREN 2, SUPPORT 3) keep the list at the same place */
#define LOOKS_AT_MONS(who) ((who) == 0u || (who) == 2u || (who) == 3u)
#define TOPIC_SELECT 0x08
#define MON_PARTY    0x08
#define MON_WINDOW   0xB0
#define MON_CURSOR   0x9C

#define ROW_H 22

static int g_speaker = -1;

static const u8 *calls_work(void)
{
    return (const u8 *)app_work(OV_CALLS);
}

static int calls_match(void)
{
    const u8 *w = calls_work();

    return w != NULL && rdp(w, SYS_FACES) != NULL && rdp(w, SYS_WORDS) != NULL;
}

/* A row of a list: the words as the game printed them; returns what the pointer does there. */
static int row(EidosUiCtx *c, int x, int y, int w, const void *win, const char *text, int here)
{
    EidosUiRect r;
    int st, lit;

    r.x = x; r.y = y; r.w = w; r.h = ROW_H - 2;
    st = eidos_ui_hit(r);
    lit = here || (st & EIDOS_UI_HOVER);
    ui_panel(c, x, y, w, ROW_H - 2, UI_CUT_TL | UI_CUT_BR, 5, lit ? 0x05343Eu : UI_BODY, lit ? IN_HL : UI_EDGE, 245);
    if (win_bmp_of(win) != NULL) {
        ui_letters(c, win_bmp_of(win), x + 12, y + 2, UI_WHITE, IN_SHADOW, NULL, NULL);
    } else if (text != NULL) {
        ui_text(c, x + 12, y + ui_text_y(ROW_H - 2, UI_FONT_LARGE), text, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
    }
    return st;
}

static void ask(EidosUiCtx *c, int x, int y, const char *text)
{
    ui_text(c, x + 2, y, text, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
}

/* Whom to call, and the button that calls. */
static void whom(EidosUiCtx *c, const u8 *sel, int x, int y, int w)
{
    const u8 *list = sel + SEL_LIST, *button = list + 0x100;
    const int count = (int)rd16(list, 2), cursor = (int)rd32(list, 4), scroll = (int)rd16(list, 0);
    char t[96];
    int i;

    t[0] = '\0';
    (void)ui_strbuf_utf8(rdp(button, BUTTON_ASK), t, (int)sizeof t, 0);
    ask(c, x, y, t);
    y += 20;
    for (i = 0; i < count && i < 6; i++) {
        const u8 *item = list + 0x0C + (u32)i * ITEM_BYTES;
        const int at = i * 32 + 16 - scroll;
        const int chosen = rd32(item, 0) != 0;

        if (row(c, x, y, w, rdp(item, ITEM_WINDOW), NULL, eidos_ui_keys_lit() && i == cursor) & EIDOS_UI_CLICK) {
            if (at > 0 && at < 168) {
                tap(100, at);
            } else {
                eidos_ui_press(BW_KEY_DOWN, 2);
            }
        }
        if (chosen) {
            ui_fill(c, x + 5, y + 4, 3, ROW_H - 10, IN_HL, 255);
        }
        y += ROW_H;
    }
    if (rd32(button, BUTTON_SHOWN) != 0) {
        t[0] = '\0';
        (void)ui_strbuf_utf8(rdp(button, BUTTON_CALL), t, (int)sizeof t, 0);
        if (row(c, x + w - 90, y + 4, 90, NULL, t, eidos_ui_keys_lit() && cursor == count) & EIDOS_UI_CLICK) {
            tap(200, 180);
        }
    }
}

/* What to talk about. */
static void topics(EidosUiCtx *c, const u8 *menu, int x, int y, int w)
{
    const int count = (int)rd32(menu, MENU_COUNT), cursor = (int)rd32(menu, MENU_CURSOR);
    int i;

    for (i = 0; i < count && i < 4; i++) {
        if (row(c, x, y, w, rdp(menu, MENU_WINDOW + 4u * (u32)i), NULL, eidos_ui_keys_lit() && i == cursor) & EIDOS_UI_CLICK) {
            tap(124, i * 40 + 32);
        }
        y += ROW_H;
    }
}

/* Which Pokemon to show: two columns as on the game's screen. */
static void which(EidosUiCtx *c, const u8 *sel, int x, int y, int w)
{
    const int count = POKEPARTY_GetCount != NULL ? (int)POKEPARTY_GetCount(rdp(sel, MON_PARTY)) : 0;
    const int cursor = (int)rd32(sel, MON_CURSOR), half = (w - 6) / 2;
    int i;

    for (i = 0; i < count && i < 6; i++) {
        const void *win = rdp(sel, MON_WINDOW + 4u * (u32)i);
        const int rx = x + (i & 1) * (half + 6), ry = y + (i / 2) * 44;
        EidosUiRect r;
        int st, lit;

        r.x = rx; r.y = ry; r.w = half; r.h = 40;
        st = eidos_ui_hit(r);
        lit = (st & EIDOS_UI_HOVER) || (eidos_ui_keys_lit() && i == cursor);
        ui_panel(c, rx, ry, half, 40, UI_CUT_TL | UI_CUT_BR, 5, lit ? 0x05343Eu : UI_BODY, lit ? IN_HL : UI_EDGE, 245);
        if (win_bmp_of(win) != NULL) {
            ui_letters(c, win_bmp_of(win), rx + 12, ry + 4, UI_WHITE, IN_SHADOW, NULL, NULL);
        }
        if (st & EIDOS_UI_CLICK) {
            tap((i & 1) ? 188 : 60, 28 + (i / 2) * 48 + (i & 1) * 16);
        }
    }
}

/* The callers' pictures; returns the left end of the cards, and where the speaker's is. */
static int faces(EidosUiCtx *c, const EidosUiFrame *in, int n, int speaker, int *sy)
{
    const u8 *scr = eidos_ui_screen(in, 0);
    const int fw = c->canvas->w / 5 < 128 ? c->canvas->w / 5 : 128, fh = n == 4 ? fw * 96 / 128 : fw * 192 / 128;
    const int gx = c->canvas->w - 10 - 2 * fw;
    int i;

    *sy = 6 + fh / 2;
    for (i = 0; i < n; i++) {
        const int x = gx + (i % 2) * (fw + 4), y = 6 + (i / 2) * (fh + 4);
        const int srcx = (i % 2) * 128, srcy = n == 4 ? (i / 2) * 96 : 0, srch = n == 4 ? 96 : 192, lit = i == speaker;
        int dx, dy;

        ui_panel(c, x - 3, y - 3, fw + 6, fh + 6, UI_CUT_TL | UI_CUT_BR, 6, IN_MBODY, lit ? IN_HL : IN_MEDGE, 245);
        for (dy = 0; scr != NULL && dy < fh; dy++) {
            for (dx = 0; dx < fw; dx++) {
                const u8 *p = scr + ((size_t)(srcy + dy * srch / fh) * 256 + (size_t)(srcx + dx * 128 / fw)) * 4;

                ui_fill(c, x + dx, y + dy, 1, 1, (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], 255);
            }
        }
        if (lit) {
            *sy = y + fh / 2;
        }
    }
    return gx;
}

static void calls_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = calls_work(), *fs, *words, *call, *person, *sel = NULL, *menu = NULL, *mons = NULL, *win;
    const int cw = c->canvas->w, ch = c->canvas->h;
    const char *hints[6];
    u32 keys[3];
    int n = 0, i, shown, left = cw - 6, sy = 60, talking, lists, nh = 0;

    in_view(view);
    if (w == NULL) {
        return;
    }
    fs = (const u8 *)rdp(w, SYS_FACES);
    words = (const u8 *)rdp(w, SYS_WORDS);
    call = (const u8 *)rdp(w, SYS_CALL);
    if (fs == NULL || words == NULL) {
        return;
    }
    n = (int)rd32(fs, FACES_COUNT);
    shown = rd32(fs, FACES_SHOWN) != 0 && (n == 2 || n == 4);
    win = (const u8 *)rdp(words, WORDS_WINDOW);
    talking = rdp(words, WORDS_STREAM) != NULL;
    if (win != NULL && g2d_hw_hide_main_bgs != NULL && win[2] < 4) {
        g2d_hw_hide_main_bgs(1u << win[2]);     /* the game's text window */
    }
    for (i = 0; shown && i < n; i++) {
        const void *face = rdp(fs, FACES_FACE + 4u * (u32)i);

        if (face != NULL && rd32(face, FACE_ACTIVE) != 0) {
            g_speaker = i;
        }
    }
    if (!talking) {
        g_speaker = -1;
    }
    if (call != NULL) {
        sel = (const u8 *)rdp(call, CALL_SELECT);
        person = (const u8 *)rdp(call, CALL_PERSON);
        if (sel == NULL && person != NULL && shown) {
            const u8 *seq = (const u8 *)rdp(person, PERSON_SEQ), *topic = (const u8 *)rdp(person, PERSON_WORK);

            if (seq != NULL && rdp(seq, 0) == (void *)ov259_LOCAL_TVT_PERSON_SequenceMenu) {
                menu = rd32(seq, 4) == 4u ? (const u8 *)rdp(person, PERSON_MENU) : NULL;
            } else if (topic != NULL && LOOKS_AT_MONS(rd16(call, CALL_LISTED + 2u * rd32(call, CALL_CHOSEN)))) {
                mons = (const u8 *)rdp(topic, TOPIC_SELECT);
            }
        }
    }
    if (shown) {
        left = faces(c, in, n, g_speaker, &sy);
    }
    lists = sel != NULL || menu != NULL || mons != NULL;
    if (talking && win != NULL) {
        const int bh = ui_textbox_h(win), bw = left - 14 < 260 ? left - 14 : 260, bx = left - 10 - bw;

        if (bh > 0 && bw > 80) {
            int by = g_speaker >= 0 ? sy - bh / 2 : 6;

            ui_textbox_draw(c, UI_TEXTBOX_NARRATION, bx, by < 6 ? 6 : by, bw, win, -1, -1);
        }
    }
    if (lists) {
        const int lw = left - 24 < 236 ? left - 24 : 236, lx = shown ? (left - lw) / 2 : (cw - lw) / 2;
        const int high = sel != NULL ? 20 + 7 * ROW_H : menu != NULL ? 4 * ROW_H : 132;
        const int ly = (ch - ui_bar_h(c) - high) / 2;

        if (sel != NULL) {
            whom(c, sel, lx, ly, lw);
        } else if (menu != NULL) {
            topics(c, menu, lx, ly, lw);
        } else {
            which(c, mons, lx, ly, lw);
        }
    } else if (call != NULL && !shown && ui_textbox_h(rdp(call, CALL_RING)) > 0) {
        ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, (cw - 240) / 2, ch / 2 - 20, 240, rdp(call, CALL_RING), -1, -1);
    }
    if (!lists) {
        EidosUiRect all;

        all.x = 0; all.y = 0; all.w = cw; all.h = ch - ui_bar_h(c);
        if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    hints[nh * 2] = "A"; hints[nh * 2 + 1] = lists ? "OK" : "Next"; keys[nh++] = BW_KEY_A;
    if (lists) {
        hints[nh * 2] = "B"; hints[nh * 2 + 1] = "Back"; keys[nh++] = BW_KEY_B;
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, nh, keys);
}

static void calls_reset(void)
{
    g_speaker = -1;
}

const EidosUiRecipe calls_recipe = { "xtransceiver_calls", calls_match, calls_run, calls_reset, 0 };

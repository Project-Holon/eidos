/*
 * engine/ui/menus/survey.c -- the Survey Radar.
 */

#include "menus.h"

/* ------------------------------------------------------------------ */
/* The Survey Radar                                                    */
/* ------------------------------------------------------------------ */

/*
 * The Survey Radar's first screen (overlay 217, ov217/research_top.c) as
 * a window over the blurred field (mock-up "survey"): the title, Select a
 * Survey and Check Survey Results as battle-style tiles that tap the
 * game's own buttons; the keys move the window's cursor and A presses it;
 * B or a right click leaves.  The survey list and the report follow
 * (survey_list_run, survey_report_run).
 *
 * The first screen is the proc's step RS_TOP (its menu, waiting).
 */
#define RS_OVERLAY 217
#define RS_LIST    202          /* the proc's step: the survey list       */
#define RS_REPORT  203          /* the survey report                      */

static int g_survey_top = 201;      /* the step of the first screen: main, its menu */

static int survey_step(void)
{
    void *gs = ui_game_system(), *cur;

    if (gs == NULL || (cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS))) == NULL || (int)rd32(cur, 0x04) != RS_OVERLAY) {
        return -1;
    }
    return (int)rd32(cur, 0x08) * 100 + (int)rd32(cur, 0x0C);
}

static int survey_match(void)
{
    int st;

    if (app_work(RS_OVERLAY) == NULL) {
        return 0;
    }
    st = survey_step();
    if (getenv("EIDOS_UI_SURVEY_LOG") != NULL) {
        static int last = -99;

        if (st != last) {
            fprintf(stderr, "eidos: ui survey step %d\n", st);
            last = st;
        }
    }
    return st == g_survey_top || st == RS_LIST || st == RS_REPORT;
}

static void survey_top_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static int focus;
    int cw = c->canvas->w, ch = c->canvas->h, mw, mh = 114, mx, my, i, pick = -1;
    u32 k = eidos_ui_keys_pressed();
    const char *labels[2];

    (void)in;
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    labels[0] = ui_tr("Select a Survey");
    labels[1] = ui_tr("Check Survey Results");
    mw = cw - 40 < 300 ? cw - 40 : 300;
    mx = (cw - mw) / 2;
    my = (ch - 17 - mh) / 2;
    if (!ui_app_window(c, "survey", &mx, &my, &mw, &mh)) {
        ui_panel(c, mx, my, mw, mh, UI_CUT_TL | UI_CUT_BR, 10, 0x060E1Au, 0x103C5Au, 245);
    }
    ui_text(c, mx + 12, my + 6, ui_tr("SURVEY RADAR"), 0x62BEFFu, 0x313131u, UI_FONT_SMALL, 1);
    ui_fill(c, mx + 10, my + 19, mw - 20, 1, 0x103C5Au, 255);
    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_A);
    if (k & BW_KEY_UP) focus = (focus + 1) % 2;
    if (k & BW_KEY_DOWN) focus = (focus + 1) % 2;
    if (k & BW_KEY_A) pick = focus;
    for (i = 0; i < 2; i++) {
        int st = menu_sheet_tile_hit(c, mx + 12, my + 30 + 38 * i, mw - 24, 32, labels[i],
                                eidos_ui_keys_lit() && i == focus);

        if (st & EIDOS_UI_CLICK) pick = i;
        if (st & EIDOS_UI_HOVER) focus = i;
    }
    if (pick == 0) eidos_ui_tap(128, 63, 3);
    if (pick == 1) eidos_ui_tap(128, 119, 3);
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/*
 * The survey list (ov217/research_list.c, the proc's step 202): the
 * surveys as tiles, the game's words under the window as a system box;
 * once one is chosen, its title, its text and its three questions, the
 * game's question and CONFIRM / CANCEL.
 *
 * ResearchList (graphObject, ResearchProc 0x14): state 0x1C, selection
 * 0x2C (0 confirm, 1 cancel), entryCount 0x30, cursorSlot 0x32,
 * touchRects 0x58 (rectangle 0 CONFIRM, 1 CANCEL, 3 + i survey i),
 * entryLabels[10] 0xB4, labels[7] 0xDC (0 title, 1 hint, 2 survey
 * title, 3 its text, 4 .. 6 its questions).  BgTextLabel: window 0x18,
 * visible 0x1C.  States: 1 and 2 choosing (touch, keys), 7 .. 10 the
 * chosen survey (8 touch, 10 keys), 12 starting.  Words: a/0/0/2 file
 * 169 (6 the question, 7 CONFIRM, 8 CANCEL, 9 the survey is starting).
 */
#define SL_ROWS    5

static const void *label_bmp(const u8 *lab, int need_visible)
{
    if (lab == NULL || (need_visible && rd32(lab, 0x1C) == 0)) {
        return NULL;
    }
    return win_bmp_of(rdp(lab, 0x18));
}

static const void *label_win(const u8 *lab)
{
    return lab != NULL ? rdp(lab, 0x18) : NULL;
}

static void survey_list_run(EidosUiCtx *c, const u8 *l)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - 24 < 460 ? cw - 24 : 460;
    int state = (int)rd32(l, 0x1C), count = l[0x30], chosen = state >= 7 && state <= 10;
    int mh, mx, my, i, y, rows;
    const u8 *labs = l + 0xDC;

    if (count > 10) count = 10;
    rows = count < SL_ROWS ? count : SL_ROWS;
    if (chosen) {
        /* the chosen survey: its title, its text, its questions */
        const void *t = label_bmp(rdp(labs, 4 * 2), 0), *d = label_bmp(rdp(labs, 4 * 3), 0);
        int th = 0, dh = 0, qh[3] = { 0 }, bw, bh = 44;

        ui_letters(NULL, t, 0, 0, 0, 0, &bw, &th);
        ui_letters(NULL, d, 0, 0, 0, 0, &bw, &dh);
        for (i = 0; i < 3; i++) {
            ui_letters(NULL, label_bmp(rdp(labs, 4 * (u32)(4 + i)), 0), 0, 0, 0, 0, &bw, &qh[i]);
        }
        mh = IN_HEAD + 8 + th + 8 + dh + 10 + (qh[0] + qh[1] + qh[2] + 12) + 14;
        mx = (cw - mw) / 2;
        my = (ch - 17 - mh - 4 - bh) / 2;
        if (my < 4) my = 4;
        menu_in_window(c, mx, my, mw, mh, label_bmp(rdp(labs, 0), 0));
        y = my + IN_HEAD + 6;
        ui_letters(c, t, mx + 14, y, IN_TITLE, IN_SHADOW, NULL, NULL);
        y += th + 8;
        ui_letters(c, d, mx + 14, y, UI_WHITE, IN_SHADOW, NULL, NULL);
        y += dh + 10;
        in_panel(c, mx + 12, y, mw - 24, qh[0] + qh[1] + qh[2] + 12 + 4);
        y += 6;
        for (i = 0; i < 3; i++) {
            ui_fill(c, mx + 22, y + qh[i] / 2 - 1, 3, 3, IN_HL, 255);
            ui_letters(c, label_bmp(rdp(labs, 4 * (u32)(4 + i)), 0), mx + 30, y, UI_LIGHT, IN_SHADOW, NULL, NULL);
            y += qh[i] + 4;
        }
        y = my + mh + 4;
        menu_in_sys_text(c, mx, y, mw - 112, bh, ui_game_text(2, 169, 6));
        for (i = 0; i < 2; i++) {
            const char *lab = ui_game_text(2, 169, 7u + (u32)i);
            int st = menu_in_tile_words(c, mx + mw - 108, y + 23 * i, 108, 21, NULL,
                                   lab[0] != '\0' ? lab : (i == 0 ? ui_tr("CONFIRM") : ui_tr("CANCEL")),
                                   state == 10 && (int)rd32(l, 0x2C) == i, 0);

            if ((st & EIDOS_UI_CLICK) && (state == 8 || state == 10)) {
                tap_rect(l + 0x58, i);
            }
        }
    } else {
        int bh = ui_textbox_h(label_win(rdp(labs, 4 * 1)));
        int sel = state == 2 ? l[0x32] : -1;
        static int first;

        mh = IN_HEAD + rows * 32 + 26 + 4 + 10;
        mx = (cw - mw) / 2;
        my = (ch - 17 - mh - 4 - (bh > 0 ? bh : 44)) / 2;
        if (my < 4) my = 4;
        menu_in_window(c, mx, my, mw, mh, label_bmp(rdp(labs, 0), 0));
        if (sel >= 0) {
            if (sel < first) first = sel;
            if (sel >= first + SL_ROWS) first = sel - SL_ROWS + 1;
        }
        if (first > count - rows) first = count - rows;
        if (first < 0) first = 0;
        for (i = 0; i < rows; i++) {
            int e = first + i;
            int st = menu_in_tile_words(c, mx + 12, my + IN_HEAD + 32 * i, mw - 24, 28,
                                   label_bmp(rdp(l, 0xB4 + 4 * (u32)e), 0), NULL, e == sel, 0);

            if ((st & EIDOS_UI_CLICK) && (state == 1 || state == 2)) {
                int tx, ty;

                /* the game's own rectangle for the survey, when it is on
                 * its screen */
                if (touch_rect_mid(l + 0x58, 3 + e, &tx, &ty) && ty >= 24 && ty <= 168) {
                    eidos_ui_tap(tx, ty, 3);
                }
            }
        }
        y = my + IN_HEAD + rows * 32 + 4;
        if (menu_in_tile_words(c, mx + 12, y, mw - 24, 26, NULL, ui_tr("Back"), 0, 0) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        if (state == 12 || state == 13) {
            menu_in_sys_text(c, mx, my + mh + 4, mw, 26, ui_game_text(2, 169, 9));
        } else if (bh > 0) {
            ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, mx, my + mh + 4, mw, label_win(rdp(labs, 4 * 1)), -1, -1);
        }
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/*
 * The survey report (ov217/research_graph.c, the proc's step 203): the
 * survey and its question on the left with the rows the game moves
 * through (the question, the display mode, check the results), the
 * game's circle graph on the right as it draws it, with its words.
 *
 * ResearchGraph (detailObject, ResearchProc 0x18): state 0x20 (2 input
 * by touch, 3 by keys), cursorIndex 0x34 (0 the question, 1 and 2 an
 * answer, 3 the display mode, 4 check the results), touchRects 0x2FE
 * (rectangle 7 check the results), label[9] 0x344 (0 the title, 1 and
 * 2 the survey, 3 the question, 4 an answer, 6 the display mode, 7 not
 * done yet, 8 updating).  Words: a/0/0/2 file 169, 20 check the results.
 */
static int g_rp_target = -1;    /* the row the keys are moving to          */
static u32 g_rp_key;            /* then this key                            */
static int g_rp_wait, g_rp_time;

static void rp_drive(const u8 *g)
{
    int state = (int)rd32(g, 0x20), cur = (int)rd32(g, 0x34);

    if (g_rp_target < 0) {
        return;
    }
    if (++g_rp_time > 120) {
        g_rp_target = -1;             /* a row the game does not offer    */
        return;
    }
    if (g_rp_wait > 0) {
        g_rp_wait--;
        return;
    }
    g_rp_wait = 4;
    if (state == 2) {
        eidos_ui_press(BW_KEY_A, 2);    /* the pad takes over from touch   */
        g_rp_wait = 8;
    } else if (state == 3) {
        if (cur != g_rp_target) {
            eidos_ui_press(BW_KEY_DOWN, 2);
        } else {
            if (g_rp_key != 0) {
                eidos_ui_press(g_rp_key, 2);
            }
            g_rp_target = -1;
        }
    }
}

static void rp_go(int row, u32 key)
{
    g_rp_target = row;
    g_rp_key = key;
    g_rp_wait = 0;
    g_rp_time = 0;
}

/* The report's circle graph as a radar, R pixels round at (cx, cy): a
 * dark disc with rings, a cross and a turning sweep in the interface's
 * blue, and over it what the game draws in its circle ((6, 46) .. (116,
 * 156) of the lower screen: the slices, the outline, the centre), its
 * backdrop (the colour at the square's corner) left out. */
static u32 mix_rgb(u32 a, u32 b, int t)
{
    int r = (int)((a >> 16) & 255) + ((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t / 256;
    int g = (int)((a >> 8) & 255) + ((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t / 256;
    int bl = (int)(a & 255) + ((int)(b & 255) - (int)(a & 255)) * t / 256;

    return (u32)r << 16 | (u32)g << 8 | (u32)bl;
}

static void radar(EidosUiCtx *c, int cx, int cy, int R, const u8 *screen, u32 frame)
{
    const int sr = 55, sx = 61, sy = 101;
    const u8 *k = screen != NULL ? screen + ((size_t)(sy - sr) * 256 + (size_t)(sx - sr)) * 4 : NULL;
    float sweep = (float)(frame % 240) / 240.0f * 6.2831853f;
    int dx, dy;

    for (dy = -R - 2; dy <= R + 2; dy++) {
        for (dx = -R - 2; dx <= R + 2; dx++) {
            float d = sqrtf((float)(dx * dx + dy * dy));
            u32 col;
            int t;

            if (d > (float)R + 2.0f) {
                continue;
            }
            if (d > (float)R) {
                ui_fill(c, cx + dx, cy + dy, 1, 1, IN_HL, 255);     /* the rim */
                continue;
            }
            col = 0x061826u;
            if (fabsf(d - (float)R / 3.0f) < 0.6f || fabsf(d - (float)R * 2.0f / 3.0f) < 0.6f
                || dx == 0 || dy == 0) {
                col = 0x0E3A52u;
            }
            {
                /* the sweep and its fading trail */
                float a = atan2f((float)dy, (float)dx) - sweep;

                while (a < 0.0f) a += 6.2831853f;
                while (a >= 6.2831853f) a -= 6.2831853f;
                if (a > 5.5f) {
                    t = (int)((a - 5.5f) / 0.7831853f * 150.0f);
                    col = mix_rgb(col, IN_HL, t);
                }
            }
            if (screen != NULL) {
                int gx = sx + dx * sr / R, gy2 = sy + dy * sr / R;
                const u8 *p = screen + ((size_t)gy2 * 256 + (size_t)gx) * 4;

                if (p[0] != k[0] || p[1] != k[1] || p[2] != k[2]) {
                    col = (u32)p[0] << 16 | (u32)p[1] << 8 | p[2];
                }
            }
            ui_fill(c, cx + dx, cy + dy, 1, 1, col, 255);
        }
    }
}

static void survey_report_run(EidosUiCtx *c, const u8 *g, const EidosUiFrame *in)
{
    static const char *const hints[] = { "LEFT", "Change", "B", "Back" };
    static const u32 keys[] = { BW_KEY_LEFT, BW_KEY_B };
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - 24 < 460 ? cw - 24 : 460;
    int mh = ch - 17 - 8 < 240 ? ch - 17 - 8 : 240;
    int mx = (cw - mw) / 2, my = (ch - 17 - mh) / 2;
    int lw = mw / 2 + 10, state = (int)rd32(g, 0x20), cur = state == 3 ? (int)rd32(g, 0x34) : -1;
    int y, h1 = 0, h2 = 0, bw, dy, st, i;
    const u8 *labs = g + 0x344;
    const void *b1 = label_bmp(rdp(labs, 4), 0), *b2 = label_bmp(rdp(labs, 8), 0);

    g_menu_in_app = "survey";
    menu_in_window(c, mx, my, mw, mh, label_bmp(rdp(labs, 0), 0));
    y = my + IN_HEAD;
    ui_letters(NULL, b1, 0, 0, 0, 0, &bw, &h1);
    ui_letters(NULL, b2, 0, 0, 0, 0, &bw, &h2);
    in_panel(c, mx + 12, y, lw - 12, 8 + h1 + 4 + h2 + 8);
    ui_letters(c, b1, mx + 22, y + 8, UI_WHITE, IN_SHADOW, NULL, NULL);
    ui_letters(c, b2, mx + 22, y + 8 + h1 + 4, UI_LIGHT, IN_SHADOW, NULL, NULL);
    y += 8 + h1 + 4 + h2 + 8 + 4;

    /* the question, its arrows change it */
    st = menu_in_tile_words(c, mx + 12, y, lw - 12, 28, NULL, NULL, cur == 0, 0);
    {
        const void *q = label_bmp(rdp(labs, 12), 0);
        int qw = 0, qh = 0;

        ui_letters(NULL, q, 0, 0, 0, 0, &qw, &qh);
        ui_letters(c, q, mx + 12 + (lw - 12 - qw) / 2, y + (cur == 0 ? -1 : 0) + (28 - qh) / 2, UI_WHITE,
                   IN_SHADOW, NULL, NULL);
    }
    if (menu_in_arrow(c, mx + 16, y, 28, 0, 0) & EIDOS_UI_CLICK) {
        rp_go(0, BW_KEY_LEFT);
    } else if (menu_in_arrow(c, mx + lw - 20, y, 28, 1, 0) & EIDOS_UI_CLICK) {
        rp_go(0, BW_KEY_RIGHT);
    } else if (st & EIDOS_UI_CLICK) {
        rp_go(0, 0);
    }
    y += 32;

    /* the display mode: a click changes it */
    {
        const void *m = label_bmp(rdp(labs, 24), 0);
        int mh2 = 0;

        ui_letters(NULL, m, 0, 0, 0, 0, &bw, &mh2);
        if (mh2 < 20) mh2 = 20;
        st = menu_in_tile(c, mx + 12, y, lw - 12, mh2 + 10, cur == 3, &dy);
        ui_letters(c, m, mx + 24, y + dy + 5, UI_WHITE, IN_SHADOW, NULL, NULL);
        if (st & EIDOS_UI_CLICK) {
            rp_go(3, BW_KEY_RIGHT);
        }
        y += mh2 + 14;
    }
    {
        const char *lab = ui_game_text(2, 169, 20);

        if (menu_in_tile_words(c, mx + 12, y, lw - 12, 26, NULL, lab[0] != '\0' ? lab : ui_tr("Check the survey results"),
                          cur == 4, 0) & EIDOS_UI_CLICK) {
            tap_rect(g + 0x2FE, 7);
        }
        y += 30;
    }
    if (menu_in_tile_words(c, mx + 12, y, lw - 12, 24, NULL, ui_tr("Back"), 0, 0) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_B, 2);
    }

    /* the game's graph, as it draws it, as a radar, and its words */
    {
        int px = mx + lw + 6, pw = mx + mw - 12 - px, ph = my + mh - 10 - (my + IN_HEAD);
        int gy = my + IN_HEAD + 10, texts = 0, R;

        in_panel(c, px, my + IN_HEAD, pw, ph);
        for (i = 4; i <= 8; i++) {
            int tw2 = 0, th2 = 0;

            if (i != 6 && ui_letters(NULL, label_bmp(rdp(labs, 4 * (u32)i), 1), 0, 0, 0, 0, &tw2, &th2)) {
                texts += th2 + 4;
            }
        }
        R = (pw - 24 < ph - 20 - texts ? pw - 24 : ph - 20 - texts) / 2;
        if (R > 30) {
            radar(c, px + pw / 2, gy + R, R, eidos_ui_screen(in, 1), in->frame);
            gy += 2 * R + 8;
        }
        for (i = 4; i <= 8; i++) {
            const void *t = label_bmp(rdp(labs, 4 * (u32)i), 1);
            int tw2 = 0, th2 = 0;

            if (i == 6 || t == NULL || !ui_letters(NULL, t, 0, 0, 0, 0, &tw2, &th2)) {
                continue;
            }
            ui_letters(c, t, px + (pw - tw2) / 2, gy, UI_WHITE, IN_SHADOW, NULL, NULL);
            gy += th2 + 4;
        }
    }
    rp_drive(g);
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void survey_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = (const u8 *)app_work(RS_OVERLAY);
    int st = survey_step();

    if (w == NULL) {
        return;
    }
    if (st == g_survey_top) {
        survey_top_run(c, view, in);
        return;
    }
    in_view(view);
    if (st == RS_LIST && rdp(w, 0x14) != NULL && rd32(rdp(w, 0x14), 0x1C) != 0) {
        survey_list_run(c, (const u8 *)rdp(w, 0x14));
    } else if (st == RS_REPORT && rdp(w, 0x18) != NULL && rd32(rdp(w, 0x18), 0x20) != 0) {
        survey_report_run(c, (const u8 *)rdp(w, 0x18), in);
    } else {
        g_rp_target = -1;
    }
}

static void survey_reset(void)
{
    g_rp_target = -1;
}

const EidosUiRecipe menu_recipe_survey = {
    "survey", survey_match, survey_run, survey_reset, 0
};

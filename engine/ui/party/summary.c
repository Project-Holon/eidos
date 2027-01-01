/*
 * engine/ui/party/summary.c -- the summary: the page on show and what the player does.
 */

#include "party.h"

extern void *POKEPARTY_GetMember(void *party, u32 pos) BW_WEAK;
extern void *ov131_P_STATUS_GetPokePara(void *wk) BW_WEAK;       /* the stored record of the Pokemon shown */
extern void ov131_P_STATUS_RequestRefresh(void *wk) BW_WEAK;     /* the summary shows its page again */

static int summary_read(SummaryView *s)
{
    const void *w = party_app_work(131, NULL, NULL);
    const void *p;
    int ppt;
    void *mon;

    if (w == NULL) {
        return 0;
    }
    p = rdp(w, SW_PARAM);
    if (p == NULL) {
        return 0;
    }
    ppt = (int)rd8(p, SP_PPT);
    s->pos = (int)rd16(w, SW_POS);
    if (ppt == 0) {
        mon = rdp(p, SP_PPD);
    } else if (ppt == 1) {
        void *party = rdp(p, SP_PPD);

        mon = party != NULL ? POKEPARTY_GetMember(party, (u32)s->pos) : NULL;
    } else {
        mon = rdp(w, SW_TEMPPP);
    }
    if (mon == NULL || ov131_P_STATUS_GetPokePara == NULL || POKE_TOOL_GetBoxValue == NULL) {
        return 0;
    }
    s->box = ov131_P_STATUS_GetPokePara((void *)(uintptr_t)w);
    if (s->box == NULL) {
        return 0;
    }
    s->work = w;
    s->param = p;
    s->mon = mon;
    s->max = (int)rd8(p, SP_MAX);
    s->page = rds32(w, SW_PAGE);
    s->mode = (int)rd8(p, SP_MODE);
    s->egg = (int)rd32(w, SW_ISEGG) != 0;
    s->has_ribbon = rds32(w, SW_HASRIBBON) != 0;
    s->input_enabled = rds32(w, SW_INPUTENABLE) != 0;
    s->seq = rds32(w, SW_SEQ);
    s->can_use = rds32(p, SP_CANUSE) != 0;
    s->cursor = 0xFF;
    s->slot_count = 4;
    {
        const void *sk = rdp(w, SW_SKILL);

        if (sk != NULL) {
            s->cursor = (int)rd8(sk, SK_CURSOR);
            s->slot_count = (int)rd8(sk, SK_SLOTCOUNT);
        }
    }
    return 1;
}

/* For the spoken summary (engine/access/menus_summary.c). */
int party_summary_now(SummaryView *s) { return summary_read(s); }
int g_party_one_screen;          /* INFO and SKILLS stand on one page */

static int summary_match(void)
{
    SummaryView s;

    return summary_read(&s) && s.page >= 0 && s.page <= 3;
}

/* The state the recipe keeps between frames. */
static u32 g_prev_buttons;
int g_party_move_hover = -1;

const u8 *party_ribbon_table(void)
{
    const u8 *t = (const u8 *)bw_ds_try_ptr(RIBBON_TABLE_ADDR);
    int i;

    if (t == NULL) {
        return NULL;
    }
    /* a sanity check: every row names messages inside the ribbon bank */
    for (i = 0; i < RIBBON_ROWS; i += 9) {
        if (rd16(t, 16u * (u32)i + 8) > 200 || rd16(t, 16u * (u32)i + 10) > 200 ||
            rd32(t, 16u * (u32)i) > 0xB1) {
            return NULL;
        }
    }
    return t;
}

static int g_ribbon_sel;
static int g_ribbon_scroll;

static void draw_ribbon_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                             const EidosUiFrame *in)
{
    const void *rw = rdp(s->work, SW_RIBBON);
    const u8 *tab = party_ribbon_table();
    int n = rw != NULL ? (int)rd8(rw, RB_COUNT) : 0, i, rows, rowh = 17, listw;
    char name[80], d[300];
    EidosUiRect lr;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY2, UI_EDGE, 255);
    if (n <= 0 || tab == NULL) {
        ui_text(c, x + 8, y + 8, ui_tr("No ribbons."), UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
        return;
    }
    if (n > 81) n = 81;
    listw = w * 55 / 100;
    rows = (h - 8) / (rowh + 1);
    lr.x = x; lr.y = y; lr.w = listw; lr.h = h;
    {
        int wheel = eidos_ui_wheel(lr);

        g_ribbon_scroll -= wheel;
    }
    if (g_ribbon_sel >= n) g_ribbon_sel = 0;
    if (g_ribbon_sel < g_ribbon_scroll) g_ribbon_scroll = g_ribbon_sel;
    if (g_ribbon_sel >= g_ribbon_scroll + rows) g_ribbon_scroll = g_ribbon_sel - rows + 1;
    if (g_ribbon_scroll > n - rows) g_ribbon_scroll = n - rows;
    if (g_ribbon_scroll < 0) g_ribbon_scroll = 0;
    for (i = 0; i < rows && g_ribbon_scroll + i < n; i++) {
        int idx = g_ribbon_scroll + i;
        u32 no = rd8(rw, RB_OWNED + 8u * (u32)idx + 4);
        EidosUiRect r;
        int hit;

        r.x = x + 4; r.y = y + 4 + i * (rowh + 1); r.w = listw - 12; r.h = rowh;
        hit = eidos_ui_hit(r);
        if (hit & EIDOS_UI_CLICK) {
            g_ribbon_sel = idx;
        }
        ui_row(c, r.x, r.y, r.w, r.h, idx == g_ribbon_sel, (hit & EIDOS_UI_HOVER) != 0,
               &UI_THEME_PARTY);
        if (no < RIBBON_ROWS) {
            (void)msg_text(BANK_RIBBON, rd16(tab, 16u * no + 8), name, (int)sizeof name, 0);
            ui_row_label(c, r.x, r.y + ui_text_y(rowh, UI_FONT_LARGE), name,
                         idx == g_ribbon_sel || (hit & EIDOS_UI_HOVER) != 0, 1, UI_FONT_LARGE);
        }
    }
    ui_scrollbar(c, x + listw - 6, y + 4, h - 8, g_ribbon_scroll, rows, n, UI_SKY);
    {
        u32 no = rd8(rw, RB_OWNED + 8u * (u32)g_ribbon_sel + 4);

        if (no < RIBBON_ROWS) {
            int dx = x + listw + 6, dw = w - listw - 12;

            (void)msg_text(BANK_RIBBON, rd16(tab, 16u * no + 8), name, (int)sizeof name, 0);
            draw_wrapped(c, dx, y + 8, dw, 15, 2, name, UI_FONT_LARGE, UI_WHITE, UI_EDGE);
            (void)msg_text(BANK_RIBBON, rd16(tab, 16u * no + 10), d, (int)sizeof d, 0);
            draw_wrapped(c, dx, y + 42, dw, 12, (h - 46) / 12, d, UI_FONT_MEDIUM, UI_LIGHT,
                         UI_EDGE);
        }
    }
    (void)in;
}
extern u32 bw_ui_forget_refusal(u32 *serial) BW_WEAK;

/* Step across all available summary pages (including EV & IV when active)
 * without ever skipping SKILLS or RIBBONS. */
static void summary_step_page(const SummaryView *s, int one_screen, int dir)
{
    static const int k_tap_x[3] = { 20, 60, 100 };
    int pages[5], np = 0, cur_i = 0, cur_code, i, next_code;

    if (one_screen) {
        pages[np++] = 1;                /* fused SUMMARY (backed by SKILLS=1) */
    } else {
        pages[np++] = 0;                /* INFO */
        pages[np++] = 1;                /* SKILLS */
    }
    if (s->has_ribbon) {
        pages[np++] = 2;                /* RIBBONS */
    }
    pages[np++] = 101;                  /* EV (a wide screen: EV and IV on one page) */
    if (!one_screen) {
        pages[np++] = 102;              /* IV */
    }

    cur_code = g_party_eviv_page == 1 ? 101 : g_party_eviv_page == 2 ? 102
             : (one_screen && s->page <= 1 ? 1 : (int)s->page);
    for (i = 0; i < np; i++) {
        if (pages[i] == cur_code) {
            cur_i = i;
            break;
        }
    }
    next_code = pages[(cur_i + dir + np) % np];
    if (next_code == 101) {
        g_party_eviv_page = 1;
    } else if (next_code == 102) {
        g_party_eviv_page = 2;
    } else {
        g_party_eviv_page = 0;
        if (next_code != (int)s->page) {
            eidos_ui_tap(k_tap_x[next_code], 180, 3);
        }
    }
}

/* The Pokemon after `dir` that the game would step to (it skips empty
 * entries and, on the ribbon page, Pokemon without ribbons); the screen's
 * own up and down handle it, so the recipe only presses the keys. */

/* The front sprites of the party's other Pokemon, one every 12 frames while the
 * page rests: an arrow to the next one then draws it at once, where decoding it
 * in the frame of the change and its cry made the sound stop for a moment. */
static void neighbours_ready(const SummaryView *s, u32 frame)
{
    static const void *work;
    static u32 last;
    static int next;
    void *party = rdp(s->param, SP_PPD), *mon;

    if (work != s->work) {
        work = s->work;
        last = frame;
        next = 0;
    }
    if (s->max <= 1 || s->seq != 4 || !s->input_enabled || rd8(s->param, SP_PPT) != 1 || party == NULL
        || next >= s->max || frame - last < 12u) {
        return;
    }
    last = frame;
    next++;
    mon = POKEPARTY_GetMember(party, (u32)((s->pos + next) % s->max));
    if (mon != NULL && pv(mon, P_IS_EGG) == 0) {
        (void)ui_mon_front((u16)pv(mon, P_SPECIES), (u8)pv(mon, P_FORM), gender_of(mon), mon_shiny(mon));
    }
}

static void summary_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    SummaryView s;
    int mx, my, mw, mh, cx, cy, cw, ch, cardw, tabx, taby;
    int page_idx, wide_frame, card_right = 0, one_screen = 0, tabs_row = 1;
    char right[24], sub[24];
    static const char *const hints_n[] = {
        "L R", "Page", "\xE2\x86\x91\xE2\x86\x93", "Pok\xC3\xA9mon", "B", "Back"
    };
    static const u32 keys_n[] = { BW_KEY_RIGHT, BW_KEY_DOWN, BW_KEY_B };
    int back = 0;

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    view->zoom = 1.0f;

    if (!summary_read(&s)) {
        return;
    }
    if (UI_THEME_PAGE(summary)) {
        BwInputState st;
        u32 now, edge;

        bw_input_current(&st);
        now = in->buttons | st.buttons;
        edge = now & ~g_prev_buttons;
        g_prev_buttons = now;
        view->sharp = 1;
        party_summary_page(c, &s, in, edge);
        return;
    }
    party_modal_rect(c, &mx, &my, &mw, &mh);
    wide_frame = ui_window(c, "summary", &mx, &my, &mw, &mh, &ui_look_party);

    /* a theme's wide screen holds INFO and SKILLS together when it has the
     * width for both */
    one_screen = wide_frame && c->canvas->w >= 600;
    g_party_one_screen = one_screen;
    {
        int eviv_on = ev_iv_enabled() && !s.egg && s.mode != 2;

        if (!eviv_on) {
            g_party_eviv_page = 0;
        }
        if (one_screen && g_party_eviv_page == 2) {
            g_party_eviv_page = 1;        /* a wide screen has EV and IV on one page */
        }
        /* L and R turn the pages (the game's own keys for it are left and right) */
        {
            BwInputState st;
            u32 now, edge;

            bw_input_current(&st);
            now = in->buttons | st.buttons;
            edge = now & ~g_prev_buttons;
            g_prev_buttons = now;
            if (s.seq == 4 && s.input_enabled && s.mode != 2) {
                /* the pages turn with L and R alone: the arrows' left and right
                 * (the game's own keys for it) are not offered twice */
                eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
                if (g_party_eviv_page != 0) {
                    /* the game under an EV or IV page stands on its SKILLS page,
                     * where A picks a move nobody sees */
                    eidos_ui_take_keys(BW_KEY_A);
                }
                if (eviv_on) {
                    if (edge & BW_KEY_R) summary_step_page(&s, one_screen, 1);
                    if (edge & BW_KEY_L) summary_step_page(&s, one_screen, -1);
                } else if (one_screen && !s.egg) {
                    /* INFO and SKILLS are one page: the keys go between it and
                     * the ribbons, when it has any (the game's own page buttons) */
                    if ((edge & (BW_KEY_R | BW_KEY_L)) && s.has_ribbon) {
                        eidos_ui_tap(s.page == 2 ? 60 : 100, 180, 3);       /* (back to SKILLS: the fused page's own) */
                    }
                } else {
                    if (edge & BW_KEY_R) eidos_ui_press(BW_KEY_RIGHT, 2);
                    if (edge & BW_KEY_L) eidos_ui_press(BW_KEY_LEFT, 2);
                }
            }
        }

    /* A theme's fused page shows INFO and SKILLS as one, and the game under it stood on its INFO page, where A and a
     * click on a move do nothing: a move is chosen and moved on the game's SKILLS page, so the moves' order could
     * not be changed in those styles (#59).  Under the fused page the game's page is SKILLS, turned as the game's
     * own tab turns it (P_STATUS_CheckTouch case 1: the page, then P_STATUS_RequestRefresh), without the tab's
     * sound: nothing turns on screen.  Not while a page is still being shown (dispPage). */
    if (one_screen && !s.egg && s.page == 0 && s.mode != 2 && s.seq == 4 && s.input_enabled
        && rd32(s.work, SW_PAGE + 4) == 0 && ov131_P_STATUS_RequestRefresh != NULL) {
        const u32 skills = 1;

        memcpy((u8 *)(uintptr_t)s.work + SW_PAGE, &skills, 4);
        ov131_P_STATUS_RequestRefresh((void *)(uintptr_t)s.work);
        s.page = 1;
    }

    page_idx = s.page;
    snprintf(sub, sizeof sub, "%s",
             g_party_eviv_page == 1 ? (one_screen ? "EV / IV" : "EV") : g_party_eviv_page == 2 ? "IV" :
             ui_tr(s.mode == 2 ? "FORGET A MOVE" : one_screen && page_idx <= 1 && !s.egg ? "" :
             page_idx == 0 ? "INFO" : page_idx == 1 ? "SKILLS" :
             page_idx == 2 ? "RIBBONS" : "MOVES"));
    right[0] = '\0';
    if (s.max > 1) {
        snprintf(right, sizeof right, "%d/%d", s.pos + 1, s.max);
    }
    ui_header(c, mx + 4, my + 4, mw - 8, ui_tr("SUMMARY"), sub, "", UI_SKY);
    if (s.mode == 2) {
        party_forget_view(c, &s, mx, my, mw, mh, in->frame);
        return;
    }

    /* the Pokemon arrows (up/down) and EV/IV page arrows (left/right), on the title bar */
    {
        int right_edge = mx + mw - 8;
        int ay = my + 4 + 3;

        if (s.max > 1 && s.mode != 2) {
            int ax = right_edge - 44;
            EidosUiRect rp, rn;
            int hp, hn, cnt_w = ui_text_w(right, UI_FONT_LARGE);

            rp.x = ax; rp.y = ay; rp.w = 20; rp.h = 15;
            rn.x = ax + 22; rn.y = ay; rn.w = 20; rn.h = 15;
            hp = eidos_ui_hit(rp);
            hn = eidos_ui_hit(rn);
            ui_fill(c, rp.x, rp.y, rp.w, rp.h, (hp & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY2, 255);
            ui_fill(c, rn.x, rn.y, rn.w, rn.h, (hn & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY2, 255);
            ui_text(c, rp.x + 5, rp.y + ui_text_y(15, UI_FONT_SMALL), "\xE2\x86\x91", UI_WHITE,
                    UI_EDGE, UI_FONT_SMALL, 1);
            ui_text(c, rn.x + 5, rn.y + ui_text_y(15, UI_FONT_SMALL), "\xE2\x86\x93", UI_WHITE,
                    UI_EDGE, UI_FONT_SMALL, 1);
            ui_text(c, ax - 6 - cnt_w, my + 4 + ui_text_y(19, UI_FONT_LARGE),
                    right, UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
            if (s.seq == 4 && s.input_enabled && (hp & EIDOS_UI_CLICK)) eidos_ui_tap(156, 180, 3);
            if (s.seq == 4 && s.input_enabled && (hn & EIDOS_UI_CLICK)) eidos_ui_tap(180, 180, 3);
            if (s.seq == 4 && s.input_enabled && s.page != 2 && eidos_ui_wheel((EidosUiRect){ mx, my, mw, mh }) != 0) {
                /* the wheel steps through the Pokemon */
                int wh = eidos_ui_wheel((EidosUiRect){ mx, my, mw, mh });

                if (wh > 0) eidos_ui_tap(156, 180, 3);
                else if (wh < 0) eidos_ui_tap(180, 180, 3);
            }
            right_edge = ax - 6 - cnt_w - 8;
        }
        if (eviv_on) {
            int lx = right_edge - 44;
            EidosUiRect rl, rr;
            int hl, hr;

            rl.x = lx; rl.y = ay; rl.w = 20; rl.h = 15;
            rr.x = lx + 22; rr.y = ay; rr.w = 20; rr.h = 15;
            hl = eidos_ui_hit(rl);
            hr = eidos_ui_hit(rr);
            ui_fill(c, rl.x, rl.y, rl.w, rl.h, (hl & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY2, 255);
            ui_fill(c, rr.x, rr.y, rr.w, rr.h, (hr & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY2, 255);
            ui_text(c, rl.x + 5, rl.y + ui_text_y(15, UI_FONT_SMALL), "\xE2\x86\x90", UI_WHITE,
                    UI_EDGE, UI_FONT_SMALL, 1);
            ui_text(c, rr.x + 5, rr.y + ui_text_y(15, UI_FONT_SMALL), "\xE2\x86\x92", UI_WHITE,
                    UI_EDGE, UI_FONT_SMALL, 1);
            if (s.seq == 4 && s.input_enabled && (hl & EIDOS_UI_CLICK)) {
                summary_step_page(&s, one_screen, -1);
            }
            if (s.seq == 4 && s.input_enabled && (hr & EIDOS_UI_CLICK)) {
                summary_step_page(&s, one_screen, 1);
            }
        }
    }

    /* the tabs: the game's three pages, plus EV / IV tabs when the mod is active */
    tabx = mx + 8;
    taby = my + 4 + 22 + 3;
    tabs_row = eviv_on || !(one_screen && !s.egg && !s.has_ribbon);
    if (s.mode != 2 && tabs_row) {
        static const char *const names_n[3] = { "INFO", "SKILLS", "RIBBONS" };
        static const char *const names_1[3] = { "SUMMARY", "SKILLS", "RIBBONS" };
        const char *const *names = one_screen && !s.egg ? names_1 : names_n;
        static const int tap_x[3] = { 20, 60, 100 };
        int t;

        for (t = 0; t < 3; t++) {
            int tw = ui_text_w(ui_tr(names[t]), UI_FONT_SMALL) + 16;
            EidosUiRect r;
            int hit, avail = 1;

            if (t == 1 && s.egg) avail = 0;
            if (t == 1 && one_screen) avail = 0;        /* with INFO on one screen */
            if (t == 2 && (s.egg || !s.has_ribbon)) avail = 0;
            if (!avail) {
                continue;
            }
            r.x = tabx; r.y = taby; r.w = tw; r.h = 14;
            hit = eidos_ui_hit(r);
            ui_tab(c, tabx, taby, ui_tr(names[t]),
                   (g_party_eviv_page == 0 && (t == s.page || (one_screen && t == 0 && s.page == 1))) || (hit & EIDOS_UI_HOVER),
                   (g_party_eviv_page == 0 && (t == s.page || (one_screen && t == 0 && s.page == 1))) ? UI_SKY : UI_EDGE2,
                   (g_party_eviv_page == 0 && (t == s.page || (one_screen && t == 0 && s.page == 1))) ? UI_NAVY2 : UI_NAVY);
            if ((hit & EIDOS_UI_CLICK) && s.seq == 4 && s.input_enabled) {
                g_party_eviv_page = 0;
                if (t != s.page && !(one_screen && t == 0 && s.page == 1)) {
                    eidos_ui_tap(tap_x[t], 180, 3);
                }
            }
            tabx += tw + 3;
        }
        if (eviv_on) {
            static const char *const eviv_names[2] = { "EV", "IV" };
            const int n_tabs = one_screen ? 1 : 2;      /* a wide screen: one page, one tab */
            int e;

            for (e = 0; e < n_tabs; e++) {
                const char *name = one_screen ? "EV / IV" : eviv_names[e];
                int tw = ui_text_w(name, UI_FONT_SMALL) + 16;
                EidosUiRect r;
                int hit, active = (g_party_eviv_page == e + 1);

                r.x = tabx; r.y = taby; r.w = tw; r.h = 14;
                hit = eidos_ui_hit(r);
                ui_tab(c, tabx, taby, name, active || (hit & EIDOS_UI_HOVER),
                       active ? UI_SKY : UI_EDGE2, active ? UI_NAVY2 : UI_NAVY);
                if ((hit & EIDOS_UI_CLICK) && s.seq == 4 && s.input_enabled) {
                    g_party_eviv_page = e + 1;
                }
                tabx += tw + 3;
            }
        }
    }

    /* the content */
    cx = mx + 8;
    cy = my + 4 + 22 + 3 + (tabs_row ? 14 + 4 : 2);
    cw = mw - 16;
    ch = my + mh - 6 - cy;
    cardw = cw * 28 / 100;
    if (cardw < 100) cardw = 100;
    if (cardw > 130) cardw = 130;
    if (wide_frame) {
        cardw = cw * 30 / 100;
    }
    card_right = wide_frame && ui_theme_active() != NULL && ui_theme_active()->summary_card_right;
    party_draw_card(c, &s, card_right ? cx + cw - cardw : cx, cy, cardw, ch, in);
    if (cardw > 130) {
        neighbours_ready(&s, in->frame);        /* (a wide card shows the front sprite) */
    }
    {
        int px = card_right ? cx : cx + cardw + 6, pw = cw - cardw - 6;

        if (g_party_eviv_page == 1 && eviv_on && one_screen) {
            /* a wide screen: the EV list and the IV chart side by side */
            const int half = (pw - 6) / 2;

            party_draw_ev_page(c, &s, px, cy, half, ch);
            party_draw_iv_page(c, &s, px + half + 6, cy, pw - half - 6, ch, 1);
        } else if (g_party_eviv_page == 1 && eviv_on) {
            party_draw_ev_page(c, &s, px, cy, pw, ch);
        } else if (g_party_eviv_page == 2 && eviv_on) {
            party_draw_iv_page(c, &s, px, cy, pw, ch, 0);
        } else if (one_screen && s.page <= 1 && !s.egg) {
            /* a theme's wide screen: the facts and the skills together */
            party_draw_one_screen(c, &s, px, cy, pw, ch, in);
        } else if (s.page == 0) {
            party_draw_info_page(c, &s, px, cy, pw, ch);
        } else if (s.page == 1) {
            party_draw_skills_page(c, &s, px, cy, pw, ch, in);
        } else if (s.page == 2) {
            draw_ribbon_page(c, &s, px, cy, pw, ch, in);
        } else {
            party_draw_forget_page(c, &s, px, cy, pw, ch, in);
        }
    }

    /* B: a right click, or a click outside the modal */
    if (eidos_ui_right_click() || party_click_outside(c, mx, my, mw, mh)) {
        back = 1;
    }
    if (back && s.seq == 4) {
        eidos_ui_tap(244, 180, 3);
    }
    if (tabs_row || eviv_on) {
        draw_hints(c, hints_n, keys_n, 3);
    } else {
        draw_hints(c, hints_n + 2, keys_n + 1, 2);      /* no pages to turn */
    }
    }
}

static void summary_reset(void)
{
    g_prev_buttons = 0;
    g_party_eviv_page = 0;
    g_ribbon_sel = 0;
    g_ribbon_scroll = 0;
    g_party_move_hover = -1;
    g_party_forget_next = -1;
    g_party_forget_steps = 0;
    g_party_forget_to = -1;
    g_party_forget_refused = -1;
    if (bw_ui_forget_refusal != NULL) {
        (void)bw_ui_forget_refusal(&g_party_forget_refusal_seen);     /* a refusal of an earlier visit is not this one's */
    }
}

const EidosUiRecipe party_recipe_summary = {
    "pokemon summary", summary_match, summary_run, summary_reset, 0
};

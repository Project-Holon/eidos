/*
 * engine/ui/battle/target.c -- the target menu of double and triple battles.
 */

#include "battle.h"
#include "../key_move.h"

/* ------------------------------------------------------------------ */
/* Target menu (double and triple battles)                             */
/* ------------------------------------------------------------------ */

/* The target the corners stand on, and its frame (bt_target_lit). */
static int g_lit_vp = -1;
static u32 g_lit_frame;

/* The view position lit on the target menu while the interface keeps the
 * choice itself (the corners on the Pokemon), else -1: the game's cursor. */
int bt_target_lit(void)
{
    return bw_input_frame_number() - g_lit_frame <= 1u ? g_lit_vp : -1;
}

static int target_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 3;
}

/* the centre of each region, double battles (region = view position - 2) */
static const int d_x[4] = { 64, 191, 191, 64 };
static const int d_y[4] = { 108, 60, 108, 60 };
/* triple battles */
static const int t_x[6] = { 48, 208, 128, 128, 208, 48 };
static const int t_y[6] = { 108, 60, 108, 60, 108, 60 };

/* The view positions a row of the choice stands for, and which can be chosen; returns how many.  `together`: one choice for all of them. */
static int target_rows(const Bt *b, int vp_list[6], int legal[6], int *together)
{
    const u8 *targets;
    int count, group, rows = 0, vp, i;

    targets = b->aux + 0x80;
    count = targets[0];
    /* foes first, then the own side */
    {
        for (vp = 3; vp <= 7; vp += 2) {
            if (bt_poke_at_view(b, vp) != NULL) {
                vp_list[rows++] = vp;
            }
        }
        for (vp = 2; vp <= 6; vp += 2) {
            if (bt_poke_at_view(b, vp) != NULL) {
                vp_list[rows++] = vp;
            }
        }
    }
    /* BtlvTargetSet: count, altCount, altKind, slots[6]; a move that hits
     * several at once (Earthquake, Surf) lists them as the alternate set,
     * one choice for all of them */
    group = count == 0 && targets[1] != 0;
    if (together != NULL) {
        *together = group;
    }
    for (i = 0; i < rows; i++) {
        int slot = bt_view_slot(b, vp_list[i]), j, n = group ? targets[1] : count;

        legal[i] = 0;
        for (j = 0; j < n && j < 6; j++) {
            if (targets[3 + j] == slot) {
                legal[i] = 1;
            }
        }
    }
    /* A fainted Pokemon's place stays in the game's set (the move then goes to another target), and the game's own
     * menu shows that row empty (BTLV_SCD_ShowTargetMenu: no name where the HP is 0).  With no sprite to mark, it
     * took the whole choice to the list, the fainted foe first (#60).  While a living target can be chosen, the
     * fainted ones are no rows: the last foe is chosen on itself, as two are. */
    {
        int alive = 0, n = 0;

        for (i = 0; i < rows; i++) {
            const u8 *pk = bt_poke_at_view(b, vp_list[i]);

            alive |= legal[i] && pk != NULL && rd16(pk, 0x10) != 0;
        }
        for (i = 0; alive && i < rows; i++) {
            const u8 *pk = bt_poke_at_view(b, vp_list[i]);

            if (pk != NULL && rd16(pk, 0x10) != 0) {
                vp_list[n] = vp_list[i];
                legal[n++] = legal[i];
            }
        }
        if (alive) {
            rows = n;
        }
    }
    return rows;
}

/* "Use Ember on which?" */
static void target_prompt(const Bt *b, char *buf, size_t cap)
{
    u32 raw = rd32(b->aux, 0x70) != 0 ? rd32(rdp(b->aux, 0x70), 0) : 0;
    char mname[40];

    if (!bt_move_name((int)((raw >> 7) & 0xFFFFu), mname, sizeof(mname))) {
        snprintf(mname, sizeof(mname), "%s", ui_tr("the move"));
    }
    snprintf(buf, cap, ui_trf("Use %s on which?"), mname);
}

/* The Pokemon of the page at view position vp (page.c gives each its place), or NULL. */
static UiBattleMon *page_mon(UiBattle *m, const Bt *b, int vp)
{
    const int own = (vp & 1) == 0, k = vp / 2 - 1, place = own ? k : (b->rule == 1 ? 1 : 2) - k;
    int i;

    for (i = 0; i < (own ? m->n_mine : m->n_foe); i++) {
        UiBattleMon *w = own ? &m->mine[i] : &m->foe[i];

        if (w->place == place) {
            return w;
        }
    }
    return NULL;
}

/*
 * Who is aimed at, for a theme that draws the battle whole.  Where the
 * Pokemon's own places are known they take the arrows and the pointer and
 * the theme marks them; else the choice is a list (n_row).
 */
static void target_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b)
{
    static int sel_vp = -1, lit_vp, follow;
    UiBattle *m = bt_page_begin(c, in, b, UI_BTL_TARGET);
    const UiBattle *was = bt_page_was();
    const int touch = eidos_ui_is_touch();
    int vp_list[6], legal[6], rows, together, i, ci = -1, to, pick = -1, known = 1, px, py, pressed, released, hov = -1;
    EidosUiRect at[6];
    char prompt[96];

    keys_live(b);
    rows = target_rows(b, vp_list, legal, &together);
    for (i = 0; i < rows; i++) {
        const UiBattleMon *w = page_mon(m, b, vp_list[i]);

        at[i] = w != NULL ? w->at : (EidosUiRect){ 0, 0, 0, 0 };
        known = legal[i] && at[i].w <= 0 ? 0 : known;
    }
    follow = m->in.age == 0 ? 1 : follow;
    if (follow) {
        /* the game's pick, which it makes while the screen opens, until the player moves; a foe first */
        sel_vp = bt_input_cursor(b) + 2;
        for (i = 0; (sel_vp & 1) == 0 && i < rows; i++) {
            sel_vp = legal[i] && (vp_list[i] & 1) != 0 ? -1 : sel_vp;
        }
    }
    if (sel_vp < 0 && known) {
        /* the page was opened by a tap, the game put no cursor: the foe furthest left, where its own keys start */
        for (i = 0; i < rows; i++) {
            if (legal[i] && (vp_list[i] & 1) != 0 && (ci < 0 || at[i].x < at[ci].x)) {
                ci = i;
            }
        }
        sel_vp = ci >= 0 ? vp_list[ci] : -1;
    }
    for (i = rows - 1; i >= 0; i--) {
        ci = legal[i] && (ci < 0 || vp_list[i] == sel_vp || (vp_list[ci] != sel_vp && i < ci)) ? i : ci;
    }
    for (i = 0; i < rows && !known; i++) {
        at[i] = bt_page_box(&was->row[i].spot);
    }
    to = bt_page_step(at, legal, rows, ci);
    eidos_ui_take_keys(BW_KEY_A);
    if (to >= 0) {
        eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */
        ci = to;
    }
    if (eidos_ui_keys_pressed() & BW_KEY_A) {
        pick = ci;
    }
    (void)eidos_ui_pointer(&px, &py, &pressed, &released);
    if (pressed) {
        lit_vp = ci >= 0 ? vp_list[ci] : -1;
    }
    for (i = 0; i < rows; i++) {
        const int st = !legal[i] ? 0 : known ? eidos_ui_hit(at[i]) : ui_spot_hit(&was->row[i].spot);

        if ((st & EIDOS_UI_HOVER) && !touch) {
            hov = i;
        }
        if ((st & EIDOS_UI_CLICK) && touch && known && lit_vp != vp_list[i]) {
            ci = i;                             /* the first tap marks, the second takes */
        } else if (st & EIDOS_UI_CLICK) {
            pick = ci = i;
        }
    }
    if (hov >= 0 && !eidos_ui_keys_lit()) {
        ci = hov;
        follow = 0;
    }
    follow = follow && to < 0 && pick < 0 && !pressed;
    sel_vp = ci >= 0 ? vp_list[ci] : -1;
    g_lit_vp = sel_vp;
    g_lit_frame = bw_input_frame_number();
    if (pick >= 0) {
        const int vp = vp_list[pick];

        bt_tap_request(b->rule == 2 ? t_x[vp - 2] : d_x[vp - 2], b->rule == 2 ? t_y[vp - 2] : d_y[vp - 2],
                       bt_sig(b, 3), in->frame);
    }
    for (i = 0; i < rows; i++) {
        UiBattleMon *w = page_mon(m, b, vp_list[i]);

        if (w != NULL && legal[i]) {
            w->aimed = i == ci || together ? 2 : 1;     /* (a move that hits several is on all of them) */
        }
        if (!known) {
            MonView v;

            bt_mon_view(bt_poke_at_view(b, vp_list[i]), &v);
            m->row[i].words = bt_page_keep(v.name);
            m->row[i].right = "";
            m->row[i].type = UI_NO_VALUE;
            m->row[i].off = !legal[i];
            m->row[i].icon = ui_mon_icon((u16)v.species, (u8)v.form, v.gender, 0);
            m->n_row = rows;
        }
    }
    bt_page_cursor(m, ci, g_bt_pend);
    m->can_back = 1;
    m->back_hover = (ui_spot_hit(&was->back) & EIDOS_UI_HOVER) != 0;
    if (ui_spot_hit(&was->back) & EIDOS_UI_CLICK) {
        bt_tap_request(215, 167, bt_sig(b, 3), in->frame);
    }
    bt_tap_service(bt_sig(b, 3), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    target_prompt(b, prompt, sizeof prompt);
    m->say.letters = NULL;
    m->say.words = bt_page_keep(prompt);
    bt_page_hint(m, "A", together ? "Use" : "Choose");
    bt_page_hint(m, "B", "Back");
    if (!together) {
        bt_page_hint(m, "Arrows", "Move");
    }
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
}

static void target_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    Bt b;
    Shell sh;
    int cw, x, y, i, rows = 0, back_y, hovered = -1, cur, corner, back_hot = 0;
    int vp_list[6], legal[6];
    int themed = ui_theme_active()->battle_layout != NULL;
    UiBattleLayout tl;
    EidosUiRect back;
    char prompt_buf[96];

    if (!bt_read(&b) || b.in == NULL || b.aux == NULL) {
        return;
    }
    view->hide_2d = 1;
    (void)bt_held_view(view);
    view->mode = EIDOS_VIEW_WORLD;
    if (UI_THEME_PAGE(battle)) {
        target_page(c, view, in, &b);
        return;
    }
    bt_shell_layout(c, &b, &sh);
    cw = sh.pw;
    x = sh.px;
    if (themed) {
        bt_battle_begin(c, &sh, &tl, UI_BATTLE_MESSAGE);      /* the theme's message ground */
    }
    keys_live(&b);
    cur = bt_input_cursor(&b);
    rows = target_rows(&b, vp_list, legal, NULL);
    /* Every legal target drawn this frame: corners on the Pokemon
     * themselves stand for the list, the arrows go by where they stand and
     * a click on one picks it.  Drawn first, under the interface. */
    {
        EidosUiRect mr[6];
        int first = -1;

        corner = rows > 0;
        for (i = 0; i < rows; i++) {
            if (!bt_mon_rect(c, vp_list[i], &mr[i])) {
                memset(&mr[i], 0, sizeof mr[i]);
                corner = legal[i] ? 0 : corner;
            }
            if (legal[i] && first < 0) {
                first = i;
            }
        }
        corner = corner && first >= 0;
        if (corner) {
            /* the target lit is the interface's own while the screen is up;
             * it starts on the game's choice, or on the first foe */
            static int sel_vp = -1, follow;
            static u32 seen;
            int ci = -1, hov = -1, to, pick = -1, dx, dy;
            u32 k = eidos_ui_keys_pressed();

            follow = in->frame - seen > 30u ? 1 : follow;
            if (follow) {
                /* a new choice: the game's pick, which it makes while the screen opens, a foe first */
                sel_vp = cur + 2;
                for (i = 0; (sel_vp & 1) == 0 && i < rows; i++) {
                    if (legal[i] && (vp_list[i] & 1) != 0) {
                        sel_vp = -1;
                    }
                }
            }
            seen = in->frame;
            for (i = 0; i < rows; i++) {
                if (legal[i] && vp_list[i] == sel_vp) {
                    ci = i;
                }
            }
            if (ci < 0) {
                ci = first;
                sel_vp = vp_list[ci];
            }
            /* the arrows move among the targets as they stand; A takes the
             * one lit, as a touch on it, so the game's own cursor is not
             * used */
            to = ui_key_arrow(k, &dx, &dy) ? ui_key_nearest(mr, legal, rows, ci, dx, dy, 2, UI_KEY_CONE) : -1;
            eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
            if (to >= 0) {
                eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */
                sel_vp = vp_list[to];
                ci = to;
                follow = 0;
            }
            if (k & BW_KEY_A) {
                pick = ci;
            }
            g_lit_vp = sel_vp;
            g_lit_frame = bw_input_frame_number();
            /* the mouse: of the targets under it, the one whose centre is
             * nearest; hovering one selects it.  A finger: a tap lights the
             * target, a tap on the one already lit takes it (their boxes
             * overlap, and nothing shows before the finger is down) */
            {
                static int lit_vp;              /* the target lit when the finger went down */
                const int touch = eidos_ui_is_touch();
                int mx = -1, my = -1, clicked = -1, px, py, pressed, released;
                long best = 0, best_click = 0;

                (void)eidos_ui_pointer(&px, &py, &pressed, &released);
                if (pressed) {
                    lit_vp = sel_vp;
                }

                (void)eidos_ui_mouse_pos(&mx, &my);
                for (i = 0; i < rows; i++) {
                    int st;
                    long dx, dy;

                    if (!legal[i]) {
                        continue;
                    }
                    st = hit(c, mr[i].x, mr[i].y, mr[i].w, mr[i].h);
                    dx = (long)(mr[i].x + mr[i].w / 2 - mx);
                    dy = (long)(mr[i].y + mr[i].h / 2 - my);
                    if ((st & EIDOS_UI_CLICK) && (clicked < 0 || dx * dx + dy * dy < best_click)) {
                        clicked = i;
                        best_click = dx * dx + dy * dy;
                    }
                    if ((st & EIDOS_UI_HOVER) == 0 || touch) {
                        continue;
                    }
                    if (hov < 0 || dx * dx + dy * dy < best) {
                        hov = i;
                        best = dx * dx + dy * dy;
                    }
                }
                if (hov >= 0 && !eidos_ui_keys_lit() && hov != ci) {
                    sel_vp = vp_list[hov];
                    ci = hov;
                    follow = 0;
                }
                if (clicked >= 0 && touch && lit_vp != vp_list[clicked]) {
                    eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */
                    sel_vp = vp_list[clicked];
                    ci = clicked;
                    follow = 0;
                } else if (clicked >= 0) {
                    pick = clicked;
                }
            }
            if (pick >= 0) {
                int vp = vp_list[pick];

                bt_tap_request(b.rule == 2 ? t_x[vp - 2] : d_x[vp - 2],
                            b.rule == 2 ? t_y[vp - 2] : d_y[vp - 2], bt_sig(&b, 3), in->frame);
            }
            /* one lit at a time, a move that hits several too (taking any
             * of them takes the move) */
            if (themed) {
                /* every Pokemon that can be chosen is marked, the chosen
                 * one with the theme's own mark */
                for (i = 0; i < rows; i++) {
                    UiPart mark = { mr[i], i == ci, 0, 0, 0 };

                    if (legal[i] && !ui_part(c, "target-mark", &mark) && i == ci) {
                        ui_cursor_corners(c, mr[i].x, mr[i].y, mr[i].w, mr[i].h, UI_CYAN);
                    }
                }
            } else
            ui_cursor_corners(c, mr[ci].x, mr[ci].y, mr[ci].w, mr[ci].h, UI_CYAN);
        }
    }
    /* The game lays the targets out as two rows (foes over the own side);
     * the list shows one column, so up and down walk the column and the
     * game's cursor follows them. */
    if (!corner) {
        int order[6], en[8] = { 0 };
        int to;

        for (i = 0; i < rows; i++) {
            order[i] = vp_list[i] - 2;
            en[vp_list[i] - 2] = legal[i];
        }
        /* the game's cursor starts hidden, on no legal target: the first
         * arrow lands on the first one of the column */
        if (cur < 0 || cur > 7 || !en[cur]) {
            u32 k = eidos_ui_keys_pressed() & (BW_KEY_UP | BW_KEY_DOWN);

            to = -1;
            for (i = 0; k != 0 && i < rows && to < 0; i++) {
                if (legal[i]) {
                    to = order[i];
                }
            }
            eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        } else {
            to = bt_column_step(order, rows, en, cur);
        }
        if (to >= 0) {
            bt_set_input_cursor(&b, to);
            cur = to;
        }
    }
    /* the targets stand on the plates, BACK nearest them */
    back_y = sh.top - 20;
    y = back_y - 3 - rows * 25;
    for (i = 0; !corner && i < rows; i++) {
        int ry = y + i * 25;
        int st = hit(c, x, ry, cw, 22);
        int vp = vp_list[i];
        int tx = b.rule == 2 ? t_x[vp - 2] : d_x[vp - 2];
        int ty = b.rule == 2 ? t_y[vp - 2] : d_y[vp - 2];
        u8 *poke = bt_poke_at_view(&b, vp);
        MonView mvw;
        const UiImage *icon;
        int own = (vp & 1) == 0;
        int sel;

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && legal[i]) {
            bt_tap_request(tx, ty, bt_sig(&b, 3), in->frame);
        }
        bt_mon_view(poke, &mvw);
        {
            /* the gender the HP box shows (the shown Pokemon's under
             * Illusion, as the game's target list: btlv_scd.c) */
            GaugeView gv;

            if (bt_plate_read(&b, vp, &gv) > 0) {
                mvw.gender = gv.gender;
            }
        }
        sel = hovered >= 0 ? hovered == i : cur == vp - 2;
        ui_panel(c, x, ry, cw, 22, UI_CUT_TL | UI_CUT_BR, 5, own ? UI_NAVY : UI_BODY,
                 sel && legal[i] ? UI_CURSOR : UI_EDGE, 235);
        icon = ui_mon_icon((u16)mvw.species, (u8)mvw.form, mvw.gender, 0);
        if (icon != NULL) {
            ui_image(c, x + 4, ry + (22 - icon->h) / 2, icon, 1);
        }
        {
            int tx2 = ui_text(c, x + 30, ry + 2, mvw.name, legal[i] ? UI_WHITE : UI_EDGE2, UI_EDGE,
                              UI_FONT_LARGE, 1);

            ui_gender(c, tx2 + 2, ry + 2, mvw.gender, UI_FONT_LARGE);
        }
        ui_bar(c, x + 30, ry + 17, cw - 40, 3, mvw.hp, mvw.maxhp);
        if (!legal[i]) {
            ui_fill(c, x + 3, ry + 3, cw - 6, 16, UI_INK, 120);
        }
    }
    back.x = x;
    back.y = back_y;
    back.w = cw;
    back.h = 20;
    if (themed) {
        /* inside the message box, at its right end (above it when narrow) */
        back.w = 72;
        back.h = 24;
        back.x = tl.msg.x + tl.msg.w - 10 - back.w;
        back.y = tl.msg.w >= 400 ? tl.msg.y + (tl.msg.h - back.h) / 2 : tl.msg.y - back.h - 4;
    }
    {
        int st = hit(c, back.x, back.y, back.w, back.h);

        back_hot = (st & EIDOS_UI_HOVER) != 0;
        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(215, 167, bt_sig(&b, 3), in->frame);
        }
        if (!themed) {
            ui_cmd_button(c, back.x, back.y, back.w, back.h, ui_tr("BACK"), UI_GREY, back_hot);
        }
    }
    bt_tap_service(bt_sig(&b, 3), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    target_prompt(&b, prompt_buf, sizeof(prompt_buf));
    bt_shell_draw(c, &b, &sh, prompt_buf, 1);
    if (themed) {
        ui_cmd_button(c, back.x, back.y, back.w, back.h, ui_tr("BACK"), UI_GREY, back_hot);
    }
    bt_draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
}

const EidosUiRecipe bt_recipe_target = { "battle_target", target_match, target_run, NULL, 0 };

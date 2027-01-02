/*
 * engine/ui/battle/choice.c -- the yes / no questions of a battle.
 */

#include "battle.h"

/* the mod's question while its choice is open (sdk/mod_text.c) */
extern int bw_mod_text_question(char *out, u32 size) __attribute__((weak));

static int choice_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 4;
}

static const int tap_y[2] = { 56, 104 };

/* The question for a theme that draws the battle whole. */
static void choice_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b, char (*text)[64],
                        const char *question)
{
    static const int en[2] = { 1, 1 };
    UiBattle *m = bt_page_begin(c, in, b, UI_BTL_CHOICE);
    const UiBattle *was = bt_page_was();
    EidosUiRect at[2];
    int i, cur, to, hovered = -1;

    keys_live(b);
    cur = bt_input_cursor(b);
    bt_note_key_choice(b, cur);
    m->n_row = 2;
    for (i = 0; i < 2; i++) {
        const int st = ui_spot_hit(&was->row[i].spot);

        at[i] = bt_page_box(&was->row[i].spot);
        m->row[i].words = bt_page_keep(text[i]);
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if (st & EIDOS_UI_CLICK) {
            bt_note_click(b, i);
            bt_tap_request(127, tap_y[i], bt_sig(b, 4), in->frame);
            cur = i;
        }
    }
    /* (the game's own two answers stand one over the other: its cursor moves by its own keys) */
    to = bt_page_step(at, en, 2, cur);
    if (to >= 0 && to != cur) {
        eidos_ui_press(to > cur ? BW_KEY_DOWN : BW_KEY_UP, 2);
    }
    if (g_bt_click_cur < 0 && hovered >= 0 && !eidos_ui_keys_lit()) {
        cur = hovered;
    }
    bt_page_cursor(m, cur, g_bt_click_cur >= 0);
    bt_tap_service(bt_sig(b, 4), in->frame);
    m->can_back = 1;
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    if (question[0] != '\0') {
        char line[160];
        size_t n;

        m->say.letters = NULL;
        snprintf(line, sizeof line, "%s", question);
        for (n = 0; line[n] != '\0'; n++) {
            line[n] = line[n] == '\n' ? ' ' : line[n];
        }
        m->say.words = bt_page_keep(line);
    }
    bt_page_hint(m, "A", "Choose");
    bt_page_hint(m, "B", "Back");
    bt_page_hint(m, "Arrows", "Move");
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
}

static void choice_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Select", "B", "No" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    Bt b;
    Shell sh;
    char text[2][64], question[160];
    int cw, x, y, i, hovered = -1, cur;

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    (void)bt_held_view(view);
    /* the two answers: the choice's own strings (the core's task work) */
    if (!strbuf_text(rdp(b.core, 0x2C), text[0], sizeof(text[0]))) {
        snprintf(text[0], sizeof(text[0]), "%s", ui_tr("YES"));
    }
    if (!strbuf_text(rdp(b.core, 0x30), text[1], sizeof(text[1]))) {
        snprintf(text[1], sizeof(text[1]), "%s", ui_tr("NO"));
    }
    /* a mod's question is its own text, not the core's message buffer (that
     * holds the battle's message the question went before) */
    if (bw_mod_text_question != NULL && bw_mod_text_question(question, sizeof(question))) {
        /* (the mod's text) */
    } else if (!strbuf_text_of(rdp(b.core, 0xAC), question, sizeof(question), UI_TEXT_LAST_PAGE)) {
        question[0] = '\0';
    }
    if (UI_THEME_PAGE(battle)) {
        choice_page(c, view, in, &b, text, question);
        return;
    }
    bt_shell_layout(c, &b, &sh);
    cw = sh.pw;
    x = sh.px;
    y = sh.top - 2 * 28 - 3;
    keys_live(&b);
    cur = bt_input_cursor(&b);
    /* the answer taken stays lit while the game puts its cursor back on the
     * first one (#45: NO, taken, showed YES lit as the question closed) */
    bt_note_key_choice(&b, cur);
    if (ui_theme_active()->battle_layout != NULL) {
        /* a theme: the question in its message box, the two answers side by
         * side inside the box at its right end (above it when it is narrow) */
        UiBattleLayout l;
        EidosUiRect r[2];
        int bh2 = 24, wide;

        bt_battle_place(c, &sh, &l, UI_BATTLE_MESSAGE);
        /* each as wide as its words; side by side in the box when the box
         * has the room beside the question, else over its right end */
        r[0].w = ui_clamp(ui_text_w(text[0], UI_FONT_LARGE) + 30, 72, 170);
        r[1].w = ui_clamp(ui_text_w(text[1], UI_FONT_LARGE) + 30, 72, 170);
        wide = l.msg.w >= 220 + r[0].w + r[1].w + 22;
        r[1].x = l.msg.x + l.msg.w - 10 - r[1].w;
        r[0].x = r[1].x - 6 - r[0].w;
        for (i = 0; i < 2; i++) {
            r[i].h = bh2;
            r[i].y = wide ? l.msg.y + (l.msg.h - bh2) / 2 : l.msg.y - bh2 - 4;
        }
        for (i = 0; i < 2; i++) {
            int st = hit(c, r[i].x, r[i].y, r[i].w, r[i].h);

            if (st & EIDOS_UI_HOVER) {
                hovered = i;
            }
            if (st & EIDOS_UI_CLICK) {
                bt_note_click(&b, i);
                bt_tap_request(127, tap_y[i], bt_sig(&b, 4), in->frame);
            }
        }
        {
            /* side by side: left and right move the game's cursor too */
            u32 k = eidos_ui_keys_pressed();

            eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
            if ((k & BW_KEY_LEFT) && cur == 1) {
                eidos_ui_press(BW_KEY_UP, 2);
            } else if ((k & BW_KEY_RIGHT) && cur == 0) {
                eidos_ui_press(BW_KEY_DOWN, 2);
            }
        }
        bt_tap_service(bt_sig(&b, 4), in->frame);
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        bt_shell_draw(c, &b, &sh, question, 0);
        for (i = 0; i < 2; i++) {
            ui_cmd_button(c, r[i].x, r[i].y, r[i].w, r[i].h, text[i], i == 0 ? UI_MON : UI_GREY,
                          hovered >= 0 ? hovered == i : cur == i);
        }
        bt_draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
        return;
    }
    for (i = 0; i < 2; i++) {
        int st = hit(c, x, y + i * 31, cw, 28);

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if (st & EIDOS_UI_CLICK) {
            bt_note_click(&b, i);
            bt_tap_request(127, tap_y[i], bt_sig(&b, 4), in->frame);
        }
    }
    for (i = 0; i < 2; i++) {
        int sel = hovered >= 0 ? hovered == i : cur == i;

        ui_cmd_button(c, x, y + i * 31, cw, 28, text[i], i == 0 ? UI_MON : UI_GREY, sel);
    }
    bt_tap_service(bt_sig(&b, 4), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_shell_draw(c, &b, &sh, question, 0);
    bt_draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
}

const EidosUiRecipe bt_recipe_choice = { "battle_choice", choice_match, choice_run, NULL, 0 };

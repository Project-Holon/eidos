/*
 * engine/ui/battle/action.c -- the action menu (FIGHT, BAG, POKEMON, RUN).
 */

#include "battle.h"

extern u32 ov093_BTL_MAIN_GetOwnClientId(void *btlMain) __attribute__((weak));
extern int bw_ui_battle_auto_move(void) __attribute__((weak));

/* "What will X do?" for the Pokemon that is choosing.  The game's line
 * names the Pokemon itself, not the look Illusion gives it (its tag is
 * kind 12, which BTL_MSG fills from BTL_POKEPARAM_GetMon). */
extern void *ov093_BTL_MAIN_GetTrainerHandle(void *btlMain, int slot) __attribute__((weak));
extern const u16 *MYSTATUS_GetName(const void *mystatus) __attribute__((weak));

const char *bt_prompt_for(const char *name, char *buf, int cap)
{
    if (!msg_line_sub(15, 69, name, buf, cap)) {
        snprintf(buf, (size_t)cap, ui_trf("What will %s do?"), name);
    }
    return buf;
}

const char *bt_prompt_choosing(const Bt *b, char *buf, int cap)
{
    u8 *poke = rdp(b->core, 0xBC);
    MonView m;

    if (b->rule == 3 && ov093_BTL_MAIN_GetOwnClientId != NULL && ov093_BTL_MAIN_GetTrainerHandle != NULL
        && MYSTATUS_GetName != NULL) {
        /* a rotation battle: the game's line names the player, not a Pokemon (BTL_CLIENT_BuildActionPromptMessage:
         * bank 15 line 70, its tag the client's trainer name) */
        const void *me = ov093_BTL_MAIN_GetTrainerHandle(b->main, (int)ov093_BTL_MAIN_GetOwnClientId(b->main));
        const u16 *units = gptr_ok((u8 *)me) ? MYSTATUS_GetName(me) : NULL;
        char who[40];

        if (units != NULL) {
            (void)ui_utf8(units, 16, who, sizeof(who), 0);
            if (!msg_line_sub(15, 70, who, buf, cap)) {
                snprintf(buf, (size_t)cap, ui_trf("What will %s do?"), who);
            }
            return buf;
        }
    }
    bt_mon_view(gptr_ok(poke) ? poke : NULL, &m);
    return bt_prompt_for(m.own, buf, cap);
}

/* ------------------------------------------------------------------ */
/* Action menu                                                         */
/* ------------------------------------------------------------------ */

static int action_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 1;
}
extern int bw_battle_view_mon_box(int pos, float box[4]) __attribute__((weak));

/* The canvas box of the Pokemon at view position vp, or 0. */
int bt_mon_rect(EidosUiCtx *c, int vp, EidosUiRect *r)
{
    float box[4];
    int cw = c->canvas->w, ch = c->canvas->h;

    if (bw_battle_view_mon_box == NULL || !bw_battle_view_mon_box(vp, box)) {
        return 0;
    }
    r->x = (int)(box[0] * (float)cw) - 2;
    r->y = (int)(box[1] * (float)ch) - 2;
    r->w = (int)(box[2] * (float)cw) + 2 - r->x;
    r->h = (int)(box[3] * (float)ch) + 2 - r->y;
    return r->w > 4 && r->h > 4;
}

/* The view position of the Pokemon choosing now, or -1. */
int bt_chooser_vp(const Bt *b)
{
    u8 *poke = rdp(b->core, 0xBC);
    int vp;

    for (vp = 2; gptr_ok(poke) && vp <= 7; vp += 2) {
        if (bt_poke_at_view(b, vp) == poke) {
            return vp;
        }
    }
    return -1;
}

/* Several Pokemon on a side: the one choosing has corners (drawn first, so
 * the interface stays over them). */
void bt_chooser_corners(EidosUiCtx *c, const Bt *b)
{
    EidosUiRect r;
    int vp = b->rule == 1 || b->rule == 2 ? bt_chooser_vp(b) : -1;

    if (vp >= 0 && bt_mon_rect(c, vp, &r)) {
        ui_cursor_corners(c, r.x, r.y, r.w, r.h, UI_CYAN);
    }
}

/* result order of the game: 0 FIGHT, 1 BAG, 2 POKEMON, 3 RUN; on the
 * sheet the same order, two by two */
static const int tap_x[4] = { 127, 40, 215, 128 };
static const int tap_y[4] = { 84, 167, 167, 171 };

extern int ov094_BTLV_EFFECT_GetVisibilityMode(void) __attribute__((weak));
extern void *ov094_BTLV_EFFECT_GetWorkPtr(void) __attribute__((weak));

/* The Bag's command: a battle with the Wonder Launcher has the game's other screen for it (BTLV_INPUT_GetMessageBoxMode),
 * in the same colour.  The style chooser draws the page with no battle there. */
static const char *bag_words(void)
{
    const int battle = ov094_BTLV_EFFECT_GetVisibilityMode != NULL && ov094_BTLV_EFFECT_GetWorkPtr != NULL && bw_overlay_is_loaded(94)
                       && ov094_BTLV_EFFECT_GetWorkPtr() != NULL;

    return battle && ov094_BTLV_EFFECT_GetVisibilityMode() == 1 ? ui_tr("LAUNCHER") : ui_tr("BAG");
}

/* Whose commands Back opens again: the one asked before this one in the
 * same turn (the game leaves out who cannot choose), or NULL. */
static const char *asked_before(const UiBattle *m, int can_back)
{
    static int before[3] = { -1, -1, -1 }, last = -1;
    int i, me = -1, at = -1;

    for (i = 0; i < m->n_mine; i++) {
        me = m->mine[i].chooses ? m->mine[i].place : me;
    }
    if (me < 0 || me > 2) {
        return NULL;
    }
    if (!can_back) {
        before[0] = before[1] = before[2] = -1;
    } else if (last >= 0 && last < me) {
        before[me] = last;
    }
    last = me;
    for (i = 0; i < m->n_mine; i++) {
        at = m->mine[i].place == before[me] ? i : at;
    }
    return at >= 0 ? m->mine[at].name : NULL;
}

/* The commands for a theme that draws the battle whole. */
static void action_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b)
{
    UiBattle *m = bt_page_begin(c, in, b, UI_BTL_COMMAND);
    const UiBattle *was = bt_page_was();
    const int can_back = b->aux != NULL ? b->aux[0x8B] : 0;
    EidosUiRect at[4];
    char prompt[96];
    const char *name = asked_before(m, can_back);
    int i, cur, to, hovered = -1, en[4];

    keys_live(b);
    cur = bt_input_cursor(b);
    bt_note_key_choice(b, cur);
    m->n_row = 4;
    m->row[0].words = ui_tr("FIGHT");
    m->row[1].words = bag_words();
    m->row[2].words = ui_tr("POK\xC3\x89MON");
    m->row[3].words = can_back ? ui_tr("BACK") : ui_tr("RUN");
    for (i = 0; i < 4; i++) {
        const int st = ui_spot_hit(&was->row[i].spot);

        en[i] = bt_entry_on(b, i);
        at[i] = bt_page_box(&was->row[i].spot);
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].off = !en[i];
        if ((st & EIDOS_UI_HOVER) && en[i]) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && en[i]) {
            bt_tap_request(tap_x[i], tap_y[i], bt_sig(b, 1), in->frame);
            bt_note_click(b, i);
            cur = i;
        }
    }
    to = bt_page_step(at, en, 4, cur);
    if (to >= 0) {
        bt_set_input_cursor(b, to);
        cur = to;
    }
    if (g_bt_click_cur < 0 && hovered >= 0 && !eidos_ui_keys_lit()) {
        cur = hovered;
    }
    bt_page_cursor(m, cur, g_bt_click_cur >= 0);
    bt_tap_service(bt_sig(b, 1), in->frame);
    m->can_back = can_back;
    if (eidos_ui_right_click() && can_back) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    m->say.letters = NULL;
    m->say.words = bt_page_keep(bt_prompt_choosing(b, prompt, sizeof prompt));
    bt_page_hint(m, "A", "Select");
    if (can_back && name != NULL) {
        snprintf(prompt, sizeof prompt, ui_trf("Back to %s"), name);
        bt_page_hint(m, "B", bt_page_keep(prompt));
    } else if (can_back) {
        bt_page_hint(m, "B", "Back");
    }
    bt_page_hint(m, "Arrows", "Move");
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
}

/* The four commands, `cur` the chosen one, those that are on. */
static void commands_draw(EidosUiCtx *c, const UiBattleLayout *l, int cur, const int en[4], int can_back)
{
    static const u32 colors[4] = { UI_FIGHT, UI_BAGY, UI_MON, UI_RUN };
    const char *const names[4] = { ui_tr("FIGHT"), bag_words(), ui_tr("POK\xC3\x89MON"),
                                   can_back ? ui_tr("BACK") : ui_tr("RUN") };
    const UiThemeOps *theme = ui_theme_active();
    int i;

    for (i = 0; i < 4; i++) {
        const int sel = cur == i && en[i];
        const EidosUiRect *r = &l->cmd[i];

        if (theme->battle_command != NULL) {
            theme->battle_command(c, r->x, r->y, r->w, r->h, i, names[i], colors[i], sel, en[i]);
        } else {
            bt_action_tile(c, r->x, r->y - (sel ? 1 : 0), r->w, r->h, names[i], colors[i], sel, en[i]);
        }
    }
}

void bt_commands_draw(EidosUiCtx *c, const UiBattleLayout *l, int cur)
{
    static const int en[4] = { 1, 1, 1, 1 };

    commands_draw(c, l, cur, en, 0);
}

void bt_commands_hints(EidosUiCtx *c, int can_back)
{
    static const char *const hints[] = { "A", "Select", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };

    bt_draw_hint_strip(c, 0, c->canvas->w, hints, can_back ? 2 : 1, keys);
}

static void action_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    Bt b;
    Shell sh;
    UiBattleLayout l;
    const UiThemeOps *theme = ui_theme_active();
    int i, hovered = -1, cur, can_back;
    char prompt_buf[96];
    int en[4];

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    (void)bt_held_view(view);
    if (UI_THEME_PAGE(battle)) {
        if (bt_refusal_now(&b)) {
            bt_say_page(c, view, in, &b);
            return;
        }
        action_page(c, view, in, &b);
        return;
    }
    if (bt_refusal_now(&b)) {
        bt_refusal_draw(c, &b);
        return;
    }
    bt_shell_layout(c, &b, &sh);
    bt_battle_begin(c, &sh, &l, UI_BATTLE_COMMANDS);
    bt_chooser_corners(c, &b);
    keys_live(&b);
    cur = bt_input_cursor(&b);
    bt_note_key_choice(&b, cur);
    can_back = b.aux != NULL ? b.aux[0x8B] : 0;
    for (i = 0; i < 4; i++) {
        en[i] = b.in[0x25A + i] != 0;
    }

    /* hit regions first so the hover is known when drawing */
    for (i = 0; i < 4; i++) {
        int st = hit(c, l.cmd[i].x, l.cmd[i].y, l.cmd[i].w, l.cmd[i].h);

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && en[i]) {
            bt_tap_request(tap_x[i], tap_y[i], bt_sig(&b, 1), in->frame);
            bt_note_click(&b, i);
            cur = i;
        }
    }
    if (bw_ui_battle_auto_move != NULL && bw_ui_battle_auto_move() != 0 && en[0]) {
        int t = auto_tick(1, in->frame);

        eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);

        if (t >= 40 && (t - 40) % 60 == 0) {
            bt_tap_request(tap_x[0], tap_y[0], bt_sig(&b, 1), in->frame);
            bt_note_click(&b, 0);
            cur = 0;
        }
    }
    {
        int to = bt_grid_step(en, cur, theme->battle_layout != NULL ? l.cmd : NULL);

        if (to >= 0) {
            bt_set_input_cursor(&b, to);
            cur = to;
        }
    }
    commands_draw(c, &l, g_bt_click_cur >= 0 ? cur : hovered >= 0 ? hovered : cur, en, can_back);
    bt_tap_service(bt_sig(&b, 1), in->frame);
    if (eidos_ui_right_click() && can_back) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_prompt_choosing(&b, prompt_buf, sizeof(prompt_buf));
    bt_shell_draw(c, &b, &sh, prompt_buf, 0);
    bt_commands_hints(c, can_back);
}

const EidosUiRecipe bt_recipe_action = { "battle_action", action_match, action_run, NULL, 0 };

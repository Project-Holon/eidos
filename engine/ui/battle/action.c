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
    if (!msg_line_sub(15, 69, m.own, buf, cap)) {
        snprintf(buf, (size_t)cap, ui_trf("What will %s do?"), m.own);
    }
    return buf;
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

/* The arrows among boxes on screen: the nearest enabled one in the arrow's
 * direction (centres compared), first among those mostly that way (within
 * about 63 degrees of it), else in the whole half the arrow points to; -1
 * when there is none. */
int bt_spatial_step(const EidosUiRect *r, const int *en, int n, int cur, u32 k)
{
    int i, best = -1, pass;
    long bestd = 0;
    int cx, cy;

    k &= BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT;
    if (cur < 0 || cur >= n || k == 0) {
        return -1;
    }
    cx = r[cur].x + r[cur].w / 2;
    cy = r[cur].y + r[cur].h / 2;
    for (pass = 0; pass < 2 && best < 0; pass++) {
        for (i = 0; i < n; i++) {
            int dx = r[i].x + r[i].w / 2 - cx, dy = r[i].y + r[i].h / 2 - cy;
            int horiz = (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) != 0;
            int along = horiz ? abs(dx) : abs(dy), across = horiz ? abs(dy) : abs(dx);
            long d;

            if (i == cur || !en[i]) {
                continue;
            }
            if (((k & BW_KEY_LEFT) && dx >= 0) || ((k & BW_KEY_RIGHT) && dx <= 0) ||
                ((k & BW_KEY_UP) && dy >= 0) || ((k & BW_KEY_DOWN) && dy <= 0)) {
                continue;
            }
            if (pass == 0 && 2 * along < across) {
                continue;
            }
            /* along the arrow counts once, across it twice */
            d = (long)along + 2L * (long)across;
            if (best < 0 || d < bestd) {
                best = i;
                bestd = d;
            }
        }
    }
    return best;
}

static void action_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Select", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    /* result order of the game: 0 FIGHT, 1 BAG, 2 POKEMON, 3 RUN; on the
     * sheet the same order, two by two */
    static const int tap_x[4] = { 127, 40, 215, 128 };
    static const int tap_y[4] = { 84, 167, 167, 171 };
    Bt b;
    Shell sh;
    UiBattleLayout l;
    const UiThemeOps *theme = ui_theme_active();
    int i, hovered = -1, cur, can_back;
    const char *names[4];
    u32 colors[4] = { UI_FIGHT, UI_BAGY, UI_MON, UI_RUN };
    char run_label[16];
    char prompt_buf[96];
    int en[4];

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    bt_shell_layout(c, &b, &sh);
    bt_battle_begin(c, &sh, &l, UI_BATTLE_COMMANDS);
    bt_chooser_corners(c, &b);
    keys_live(&b);
    cur = bt_input_cursor(&b);
    bt_note_key_choice(&b, cur);
    can_back = b.aux != NULL ? b.aux[0x8B] : 0;
    names[0] = ui_tr("FIGHT");
    names[1] = ui_tr("BAG");
    names[2] = ui_tr("POK\xC3\x89MON");
    snprintf(run_label, sizeof(run_label), "%s", can_back ? ui_tr("BACK") : ui_tr("RUN"));
    names[3] = run_label;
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
    for (i = 0; i < 4; i++) {
        int sel = g_bt_click_cur >= 0 ? cur == i : hovered >= 0 ? hovered == i : cur == i;
        const EidosUiRect *r = &l.cmd[i];

        if (theme->battle_command != NULL) {
            theme->battle_command(c, r->x, r->y, r->w, r->h, i, names[i], colors[i], sel && en[i], en[i]);
        } else {
            bt_action_tile(c, r->x, r->y - (sel && en[i] ? 1 : 0), r->w, r->h, names[i], colors[i],
                        sel && en[i], en[i]);
        }
    }
    bt_tap_service(bt_sig(&b, 1), in->frame);
    if (eidos_ui_right_click() && can_back) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_prompt_choosing(&b, prompt_buf, sizeof(prompt_buf));
    bt_shell_draw(c, &b, &sh, prompt_buf, 0);
    bt_draw_hint_strip(c, 0, c->canvas->w, hints, can_back ? 2 : 1, keys);
}

const EidosUiRecipe bt_recipe_action = { "battle_action", action_match, action_run, NULL, 0 };

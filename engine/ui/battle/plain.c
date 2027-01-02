/*
 * engine/ui/battle/plain.c -- a battle with no menu open.
 */

#include "battle.h"
#include "game_numbers.h"

extern int bw_preview_serving(void) __attribute__((weak));      /* engine/boot/serve.c */
extern int bw_preview_up(void) __attribute__((weak));           /* engine/ui/core/preview_scene.c */

extern int bw_anim_effect_bg_shown(void) __attribute__((weak));     /* sdk/move_anims.c */
extern void g2d_hw_hide_main_bgs(u32 mask) __attribute__((weak));
extern int g2d_hw_main_bg_one_screen(u32 bg) __attribute__((weak));

/*
 * A move's effect background (BG3 with an a/0/9/5 picture, the effect VM's
 * own state) shows through: the game's 2D stays on with its message window
 * (BG1), its BG2 and its OBJs left out, which the interface draws itself.
 */
static void effect_background_view(EidosUiView *view)
{
    if (bw_anim_effect_bg_shown != NULL && bw_anim_effect_bg_shown() && g2d_hw_hide_main_bgs != NULL) {
        view->hide_2d = 0;
        /* 15 of the game's 43 pictures go on round their map, 512 pixels wide: they continue past the DS screen.
         * The other 28 (the bursts and most patterns) are one screen wide, and left black sides: those are drawn
         * larger, to the window's width. */
        if (g2d_hw_main_bg_one_screen != NULL && g2d_hw_main_bg_one_screen(3)) {
            view->cover_2d = 1;
        } else {
            view->wide_bg = 1;
        }
        g2d_hw_hide_main_bgs(0x2u | 0x4u | 0x10u);
    }
}

extern int bw_held_bg_shown(void) __attribute__((weak));            /* sdk/battle_held_bg.c */
extern int bw_held_bg_one_screen(void) __attribute__((weak));

int bt_held_view(EidosUiView *view)
{
    if (bw_held_bg_shown == NULL || !bw_held_bg_shown() || g2d_hw_hide_main_bgs == NULL) {
        return 0;
    }
    /* as a move's effect background: the 2D stays on, without the game's
     * windows, plates and OBJs.  BG3 stays while a script has a picture of
     * its own in it. */
    view->hide_2d = 0;
    if (bw_held_bg_one_screen()) {
        view->cover_2d = 1;
    } else {
        view->wide_bg = 1;
    }
    g_ui_hidden_bgs = 0x2u | 0x4u | 0x10u
                    | (bw_anim_effect_bg_shown != NULL && bw_anim_effect_bg_shown() ? 0u : 0x8u);
    g2d_hw_hide_main_bgs(g_ui_hidden_bgs);
    return 1;
}

/* The battle with nothing to choose, for a theme that draws it whole. */
void bt_say_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b)
{
    UiBattle *m = bt_page_begin(c, in, b, UI_BTL_SAY);

    bt_page_level(m, b);
    bt_page_hint(m, "A", "Next");
    bt_page_draw(c, view, m, ui_theme_pages()->battle);
    if (hit(c, 0, 0, c->canvas->w, c->canvas->h - m->foot_h) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
}

/* Why a choice is refused ("can't use the same move twice in a row"), over the menu it was made in, for a theme that
 * does not draw the battle whole: the message box in the menu's place until the game goes on. */
void bt_refusal_draw(EidosUiCtx *c, const Bt *b)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    Shell sh;
    UiBattleLayout l;

    bt_shell_layout(c, b, &sh);
    bt_battle_begin(c, &sh, &l, UI_BATTLE_MESSAGE);
    bt_shell_draw(c, b, &sh, NULL, 0);
    (void)bt_draw_battle_message(c, b, l.msg.x, l.msg.y, l.msg.w, l.msg.h);
    bt_draw_name_plates(c, b, &l);
    if (hit(c, 0, 0, c->canvas->w, c->canvas->h - ui_bar_h(c)) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    bt_draw_hint_strip(c, 0, c->canvas->w, hints, 1, keys);
}

static void plain_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    int w = c->canvas->w;
    int full;
    Bt b;

    view->mode = EIDOS_VIEW_WORLD;
    (void)in;
    bt_tap_reset();
    /* The game's own plates and message box are not shown: the interface
     * draws the plates from the battle's state and the message from the
     * game's own window, so the screen looks the same as in the menus. */
    if (bt_read(&b) && b.core != NULL) {
        Shell sh;
        UiBattleLayout l;
        int lv;
        u32 now = bw_input_frame_number(), since;

        view->hide_2d = 1;
        if (!bt_held_view(view)) {
            effect_background_view(view);
        }
        if (UI_THEME_PAGE(battle)) {
            bt_say_page(c, view, in, &b);
            return;
        }
        lv = bt_levelup_phase(&b);
        if (ui_theme_active_has_frame()) {
            /* the plate rises while the stats show and comes back after */
            const u8 *scu = rdp(b.core, 0x17C);
            const u8 *poke = scu != NULL ? rdp(scu, 0x16C) : NULL;
            int vp;

            if (lv != LV_NONE) {
                g_bt_lv_shown = lv;
                g_bt_lv_vp = -1;
                for (vp = 2; vp <= 6; vp += 2) {
                    if (poke != NULL && bt_poke_at_view(&b, vp) == poke) {
                        g_bt_lv_vp = vp;
                    }
                }
                g_bt_lv_anim = g_bt_lv_anim < LV_ANIM ? g_bt_lv_anim + 1 : LV_ANIM;
            } else {
                g_bt_lv_anim = g_bt_lv_anim > 0 ? g_bt_lv_anim - 1 : 0;
            }
            {
                /* eased: fast at first, settling */
                int t256 = g_bt_lv_anim * 256 / LV_ANIM;

                t256 = 256 - (256 - t256) * (256 - t256) / 256;
                g_bt_lv_lift = g_bt_lv_vp >= 0 ? LV_BOX_H * t256 / 256 : 0;
            }
            g_bt_lv_frame = now;
        } else {
            g_bt_lv_lift = 0;
            g_bt_lv_anim = 0;
        }
        bt_shell_layout(c, &b, &sh);
        bt_battle_begin(c, &sh, &l, UI_BATTLE_MESSAGE);
        bt_shell_draw(c, &b, &sh, NULL, 0);
        if (bt_draw_battle_message(c, &b, l.msg.x, l.msg.y, l.msg.w, l.msg.h)) {
            g_bt_msg_frame = now;
        } else if ((since = now - g_bt_msg_frame) < MSG_HOLD_FRAMES + MSG_FADE_FRAMES) {
            int a = since < MSG_HOLD_FRAMES ? 225
                    : 225 * (int)(MSG_HOLD_FRAMES + MSG_FADE_FRAMES - since) / MSG_FADE_FRAMES;

            battle_box(c, l.msg.x, l.msg.y, l.msg.w, l.msg.h, a);
        }
        if (lv != LV_NONE) {
            bt_levelup_draw(c, &b, lv);
        } else if (g_bt_lv_anim > 0 && g_bt_lv_lift > 0) {
            bt_levelup_draw(c, &b, g_bt_lv_shown);        /* the plate coming back down over them */
        }
        bt_draw_name_plates(c, &b, &l);
    } else {
        /* a frame the battle's state is not readable (a screen changing):
         * the last picture stays, and the game's own plates stay hidden */
        view->hide_2d = 1;
        (void)bt_held_view(view);
        eidos_ui_hold_canvas();
        return;
    }
    /* a click anywhere that is not the hints advances the message */
    full = hit(c, 0, 0, w, c->canvas->h - ui_bar_h(c));
    if (full & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    bt_draw_hint_strip(c, 0, w, hints, 1, keys);
}

/* --preview-serve: the battle view with no battle behind it (sdk/preview.h). */
static int preview_match(void)
{
    return bw_preview_serving != NULL && bw_preview_serving() && bw_preview_up != NULL && bw_preview_up();
}

extern const BwPreviewShow *bw_preview_show(void) __attribute__((weak));

/* "Pikachu used Flamethrower!" on one line, in the game's words. */
static void preview_words(const BwPreviewPlate mon[2][2], char *out, int cap)
{
    u32 move = 0;
    const int who = bw_preview_said(&move);

    out[0] = '\0';
    if (who >= 0 && mon[who >> 1][who & 1].there) {
        char name[40];
        const char *slots[1] = { name };
        const UiTextTags tags = { slots, 1, NULL, NULL, NULL, NULL };

        species_name(mon[who >> 1][who & 1].species, name, (int)sizeof name);
        (void)ui_bank_text(2, GAME_TEXT_MOVE_USED, move * 3u + (who >> 1 ? 1u : 0u), out, cap, 0, &tags);
    }
}

/* Where the effect scripts have each place: yours blue, the foe's red. */
static void preview_anchors(EidosUiCtx *c, const BwPreviewPlate mon[2][2])
{
    int k;

    for (k = 0; k < 4; k++) {
        const BwPreviewPlate *m = &mon[k >> 1][k & 1];
        const int x = (int)(m->x * (float)c->canvas->w), y = (int)(m->y * (float)c->canvas->h);
        const u32 col = k >> 1 ? 0xFF5050u : 0x50A0FFu;

        if (!m->there || !m->anchored) {
            continue;
        }
        ui_fill(c, x - 9, y - 1, 19, 3, 0x000000u, 200);
        ui_fill(c, x - 1, y - 9, 3, 19, 0x000000u, 200);
        ui_fill(c, x - 8, y, 17, 1, col, 255);
        ui_fill(c, x, y - 8, 1, 17, col, 255);
    }
}

static void preview_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const BwPreviewShow *show = bw_preview_show != NULL ? bw_preview_show() : NULL;

    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    if (!bt_held_view(view)) {
        effect_background_view(view);
    }
    if (show != NULL && (show->plates || show->messages || show->anchors)) {
        BwPreviewPlate mon[2][2];
        char words[200] = "";
        int k;

        for (k = 0; k < 4; k++) {
            (void)bw_preview_plate(k >> 1, k & 1, &mon[k >> 1][k & 1]);
        }
        if (show->anchors) {
            preview_anchors(c, mon);
        }
        if (show->messages) {
            preview_words(mon, words, (int)sizeof words);
        }
        if (show->plates || words[0] != '\0') {
            if (UI_THEME_PAGE(battle)) {
                bt_page_draw(c, view, bt_page_preview(c, in, mon, show->plates, words), ui_theme_pages()->battle);
            } else {
                bt_preview_shell(c, mon, show->plates, words);
            }
        }
    }
}

const EidosUiRecipe bt_recipe_preview = { "battle_preview", preview_match, preview_run, NULL, 0 };

const EidosUiRecipe bt_recipe_plain = { "battle_plain", bt_plain_match, plain_run, NULL, 0 };

/*
 * engine/ui/title/update.c -- a newer eidos is out: its flag on the menu of a
 * game no launcher manages, and the window behind it (sdk/update_check.h).
 */

#include "title.h"
#include "update_check.h"

extern const char *bw_mod_eidos_version(void) TT_WEAK;
extern int eidos_platform_open_url(const char *url) TT_WEAK;
extern int eidos_settings_has_clipboard(void) TT_WEAK;

int g_title_upd_open, g_title_upd_cool;
static int g_upd_cur;           /* the window's choice: 0 the first */
static int g_upd_failed;        /* the system opened no browser */

/* The newer version, or NULL.  The question goes out when the menu is first
 * up with the setting on. */
static const char *upd_version(void)
{
    if (!mods_on() || eidos_settings_get(EIDOS_OPT_UPDATE_CHECK) == 0) {
        return NULL;
    }
    bw_update_check_start();
    return bw_update_available();
}

int title_upd_on(void)
{
    return upd_version() != NULL;
}

/* Beside the MODS flag; under it where the version's flag leaves no room. */
EidosUiRect title_upd_box(EidosUiCtx *c, int W, int H)
{
    EidosUiRect r;
    int right = W - STYLE_FLAG_W - 10 - c->safe_r;

    r.w = STYLE_FLAG_W;
    r.h = STYLE_FLAG_H;
    r.x = 24 + c->safe_l + STYLE_FLAG_W + 6;
    r.y = 0;
    if (ver_on()) {
        const EidosUiRect v = ver_flag_box(c, W, H);

        if (v.y == 0) {
            right = v.x;
        }
    }
    if (r.x + r.w + 6 > right) {
        r.x = 24 + c->safe_l;
        r.y = STYLE_FLAG_H + 4;
    }
    return r;
}

void title_upd_flag(EidosUiCtx *c, int W, int H, int hot)
{
    const char *v = upd_version();

    if (v != NULL) {
        title_flag_draw(c, title_upd_box(c, W, H), hot, ui_tr("UPDATE"), v);
    }
}

void title_upd_show(void)
{
    g_title_upd_open = 1;
    g_upd_cur = 0;
    g_upd_failed = 0;
    eidos_ui_sound(0x54C);
    eidos_ui_crossfade();
}

/* The window in the menu's place.  Returns whether it is up. */
int title_upd_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, int ready)
{
    const char *v = upd_version(), *ch[2], *hints[6];
    u32 hint_keys[3], k = eidos_ui_keys_pressed();
    char msg[320];
    size_t n;
    int bar = ui_bar_h(c), nch = 0, nh = 0, chosen = -1, dw, dh, dx, dy, i, styled;
    UiAskIn ask = { 0 };
    /* (a console has no browser: the window only says the version is out) */
    const int browser = eidos_platform_open_url != NULL && eidos_settings_has_clipboard != NULL
                        && eidos_settings_has_clipboard();

    if (v == NULL) {
        g_title_upd_open = 0;
        return 0;
    }
    eidos_ui_take_keys(BW_KEY_L);
    if (g_title_upd_cool > 0) {
        g_title_upd_cool--;             /* the key that closed it is not the menu's */
        eidos_ui_take_keys(BW_KEY_GAME);
    }
    if (!g_title_upd_open) {
        if (ready && g_title_upd_cool == 0 && (k & BW_KEY_L)) {
            title_upd_show();
        }
        if (!g_title_upd_open) {
            return 0;
        }
        k = 0;
    }
    eidos_ui_take_keys(BW_KEY_GAME);
    k = ui_ask_keys(k);
    title_backdrop(c, W, H, (int)in->frame);
    snprintf(msg, sizeof msg, ui_trf("eidos %s is available. You have %s."), v,
             bw_mod_eidos_version != NULL ? bw_mod_eidos_version() : "?");
    if (g_upd_failed) {
        n = strlen(msg);
        snprintf(msg + n, sizeof msg - n, " %s %s", ui_tr("Download:"), BW_UPDATE_PAGE_SHORT);
    }
    if (browser && !g_upd_failed) {
        ch[nch++] = ui_tr("DOWNLOAD");
    }
    ch[nch++] = ui_tr("BACK");
    dw = W - 80 < 320 ? W - 80 : 320;
    dh = 14 + 15 * ui_wrap(msg, dw - 20, UI_FONT_LARGE, NULL, NULL) + 26;
    dx = (W - dw) / 2;
    dy = (H - bar - dh) / 2;
    if (nch == 2 && (k & (BW_KEY_LEFT | BW_KEY_RIGHT))) {
        g_upd_cur = (k & BW_KEY_LEFT) ? 0 : 1;
        eidos_ui_sound(0x548);
    }
    if (g_upd_cur >= nch) {
        g_upd_cur = nch - 1;
    }
    hints[2 * nh] = "A";
    hints[2 * nh + 1] = "Confirm";
    hint_keys[nh++] = BW_KEY_A;
    if (nch == 2) {
        hints[2 * nh] = "\xE2\x86\x90\xE2\x86\x92";
        hints[2 * nh + 1] = "Choose";
        hint_keys[nh++] = BW_KEY_RIGHT;
    }
    hints[2 * nh] = "B";
    hints[2 * nh + 1] = "Back";
    hint_keys[nh++] = BW_KEY_B;
    ask.words = msg;
    ask.choice = ch;
    ask.n = nch;
    ask.cur = g_upd_cur;
    ask.follow = &g_upd_cur;
    ask.hint = hints;
    ask.n_hint = nh;
    styled = ui_ask(c, &ask, &chosen);
    if (!styled) {
        ui_dialog(c, dx, dy, dw, msg, ch, nch, g_upd_cur, UI_CYAN);
    }
    for (i = 0; i < nch && !styled; i++) {
        const EidosUiRect br = ui_dialog_button(i);
        const int st = eidos_ui_hit(br);

        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, br.x, br.y, br.w, br.h, UI_CYAN2, 90);
        }
        if (st & EIDOS_UI_CLICK) {
            chosen = i;
        }
    }
    if (k & BW_KEY_A) {
        chosen = g_upd_cur;
    }
    if ((k & BW_KEY_B) || eidos_ui_right_click()) {
        chosen = nch - 1;
    }
    if (chosen == 0 && nch == 2 && eidos_platform_open_url(BW_UPDATE_PAGE_URL) != 0) {
        g_upd_failed = 1;               /* no browser: the page's address in its place */
        g_upd_cur = 0;
    } else if (chosen >= 0) {
        g_title_upd_open = 0;
        g_title_upd_cool = 15;
        eidos_ui_sound(chosen == nch - 1 ? 0x551 : 0x54C);
        eidos_ui_crossfade();
    }
    if (!styled) {
        ui_hints(c, H - bar, W, hints, nh, hint_keys);
    }
    return 1;
}

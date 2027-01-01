/*
 * engine/ui/title/version.c -- the other games.
 */

#include "title.h"

/* eidos_boot_game_add_state's answers */
enum { VADD_NONE, VADD_CHOOSING, VADD_CHECKING, VADD_WRITING, VADD_FAILED, VADD_DONE };

static int g_ver_cur;           /* the window's choice, from the left */
static int g_ver_game;          /* the game whose ROM the window asks for; 0: it asks which game */

const char *title_ver_name(int game)
{
    static const char *const name[VER_GAMES] = { "", "BLACK", "WHITE", "BLACK 2", "WHITE 2" };

    return ui_tr(name[game > 0 && game < VER_GAMES ? game : 0]);
}

/* The flag: VERSION over the name of the game played.  With only its pair's
 * other game to go to, both names stand there, the one played white over a
 * line, the other grey (dark when its data is not in the install yet).
 * The style flag's own box, hung from the window's top or standing on the
 * hint bar.  Returns its box for the pointer. */
EidosUiRect title_ver_flag(EidosUiCtx *c, int W, int H, int hot)
{
    EidosUiRect r = ver_flag_box(c, W, H);
    int low = r.y != 0;
    int other[VER_GAMES], shown[2];
    UiPart flag;
    int lean = 0, left, cwid, i, n = 1, wide = 0, x;

    shown[0] = eidos_boot_game();
    if (ver_others(other) == 1) {
        n = 2;
        shown[other[0] > shown[0]] = other[0];
        shown[other[0] <= eidos_boot_game()] = eidos_boot_game();
    }
    flag = (UiPart){ r, hot, 0, 0, 0 };
    if (!low && ui_part(c, "style-flag", &flag)) {
        left = flag.r.x;
        lean = flag.lean;
        cwid = r.w - 22;
    } else {
        /* (hung from the top: its head is past the window's edge; on the
         * bar: its foot is under the bar, which is drawn after it) */
        ui_panel(c, r.x, low ? r.y : r.y - 8, r.w, r.h + 8, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY,
                 hot ? UI_CYAN : UI_EDGE, 240);
        left = r.x + 8;
        cwid = r.w - 16;
    }
#define FLAG_X(row) (left + lean * (r.h - (row)) / r.h)
    ui_text(c, FLAG_X(6) + (cwid - ui_text_w(ui_tr("VERSION"), UI_FONT_SMALL)) / 2, r.y + 3, ui_tr("VERSION"),
            UI_RAW(0xF8F8F8u), (s32)UI_RAW(0x101014u), UI_FONT_SMALL, 1);
    for (i = 0; i < n; i++) {
        wide += ui_text_w(title_ver_name(shown[i]), UI_FONT_SMALL) + (i > 0 ? 8 : 0);
    }
    x = FLAG_X(19) + (cwid - wide) / 2;
    for (i = 0; i < n; i++) {
        const char *name = title_ver_name(shown[i]);
        const int state = eidos_boot_game_state(shown[i]), wd = ui_text_w(name, UI_FONT_SMALL);

        ui_text(c, x, r.y + 15, name, UI_RAW(state == VER_NOW ? 0xF8F8F8u : state == VER_THERE ? 0xBEC4D0u : 0x70768Au),
                (s32)UI_RAW(0x101014u), UI_FONT_SMALL, 1);
        if (state == VER_NOW) {
            ui_fill(c, x, r.y + 12 + 14, wd, 1, UI_RAW(0xFFFFFFu), 255);
        }
        x += wd + 8;
    }
#undef FLAG_X
    return r;
}

static void ver_open(int game)
{
    g_title_ver_open = 1;
    g_ver_game = game;
    g_ver_cur = 0;
    eidos_ui_sound(0x54C);
    eidos_ui_crossfade();
}

/* A game was chosen: it starts at once when its data is there, else the
 * window asks for its ROM. */
static void ver_go(int game)
{
    if (eidos_boot_game_state(game) != VER_THERE) {
        ver_open(game);
    } else if (eidos_boot_game_switch(game) == 0) {
        g_title_ver_open = 0;
        eidos_ui_sound(0x54C);
        eidos_ui_crossfade();
        g_title_ver_cool = 30;            /* the menu is the other game's from the next frames on */
    }
}

/* The flag was chosen: with one other game it is that one, else the window
 * asks which. */
void title_ver_press(void)
{
    int other[VER_GAMES];

    if (ver_others(other) == 1) {
        ver_go(other[0]);
    } else {
        ver_open(0);
    }
}

static void ver_close(void)
{
    g_title_ver_open = 0;
    g_title_ver_cool = 15;
    eidos_ui_sound(0x551);
    eidos_ui_crossfade();
}

/* The window asks which game: the others by name, a line of buttons.  A game
 * whose data is not in the install yet is dark; it can be chosen too. */
static void ver_choose(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, u32 k)
{
    static const char *const hints[6] = { "A", "Confirm", "\xE2\x86\x90\xE2\x86\x92", "Choose", "B", "Back" };
    static const u32 hint_keys[3] = { BW_KEY_A, BW_KEY_RIGHT, BW_KEY_B };
    const char *msg = ui_tr("Choose a game."), *ch[VER_GAMES];
    const int bar = ui_bar_h(c);
    int other[VER_GAMES], n = ver_others(other), i, chosen = -1, w = W - 80 < 320 ? W - 80 : 320, h, x, y, row;
    UiAskIn ask = { 0 };
    int styled;

    k = ui_ask_keys(k);
    for (i = 0; i < n; i++) {
        ch[i] = title_ver_name(other[i]);
        ask.away |= eidos_boot_game_state(other[i]) == VER_MISSING ? 1u << i : 0u;
    }
    ch[n] = ui_tr("BACK");
    row = (n + 1) * (ui_dialog_choice_w(ch, n + 1, 58) + 6) + 14;       /* the buttons in one line */
    w = w > row ? w : row < W - 8 ? row : W - 8;
    h = 14 + 15 * ui_wrap(msg, w - 20, UI_FONT_LARGE, NULL, NULL) + 26;
    x = (W - w) / 2;
    y = (H - bar - h) / 2;
    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        g_ver_cur = (g_ver_cur + ((k & BW_KEY_LEFT) ? n : 1)) % (n + 1);
        eidos_ui_sound(0x548);
    }
    title_backdrop(c, W, H, (int)in->frame);
    ask.words = msg;
    ask.choice = ch;
    ask.n = n + 1;
    ask.cur = g_ver_cur;
    ask.follow = &g_ver_cur;
    ask.hint = hints;
    ask.n_hint = 3;
    styled = ui_ask(c, &ask, &chosen);
    if (!styled) {
        ui_dialog(c, x, y, w, msg, ch, n + 1, g_ver_cur, UI_CYAN);
    }
    for (i = 0; i <= n && !styled; i++) {
        const EidosUiRect r = ui_dialog_button(i);
        const int st = eidos_ui_hit(r);

        if (i < n && i != g_ver_cur && eidos_boot_game_state(other[i]) == VER_MISSING) {
            ui_fill(c, r.x, r.y, r.w, r.h, UI_INK, 80);
        }
        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, r.x, r.y, r.w, r.h, UI_CYAN2, 90);
        }
        if (st & EIDOS_UI_CLICK) {
            chosen = i;
        }
    }
    if (k & BW_KEY_A) {
        chosen = g_ver_cur;
    }
    if ((k & BW_KEY_B) || eidos_ui_right_click()) {
        chosen = n;
    }
    if (!styled) {
        ui_hints(c, H - bar, W, hints, 3, hint_keys);
    }
    if (chosen == n) {
        ver_close();
    } else if (chosen >= 0) {
        ver_go(other[chosen]);
    }
}

/* The window in the menu's place.  Returns whether it is up. */
int title_ver_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready)
{
    const char *hints[6];
    u32 hint_keys[3];
    u32 k = eidos_ui_keys_pressed();
    /* the versions' names as the games' text has them (Black's a/0/0/2 72/13 and 72/14) */
    static const char *const title[VER_GAMES] = { "", "Black Version", "White Version", "Black Version 2", "White Version 2" };
    const char *other, *why = "", *ch[2];
    const char *rom_folder = getenv("EIDOS_ROM_FOLDER");     /* a console's (host/main.c, vita_args) */
    char msg[1200];
    int bar = ui_bar_h(c), state, permille = 0, dw, dh, dx, dy, lines, nch = 0, chosen = -1, ans, busy, styled, nh;
    UiAskIn ask = { 0 };

    (void)view;
    if (rom_folder != NULL && rom_folder[0] == '\0') {
        rom_folder = NULL;
    }
    if (!ver_on()) {
        g_title_ver_open = 0;
        return 0;
    }
    eidos_ui_take_keys(BW_KEY_X);
    if (g_title_ver_cool > 0) {
        g_title_ver_cool--;                   /* the key that closed it is not the menu's */
        eidos_ui_take_keys(BW_KEY_GAME);
    }
    if (!g_title_ver_open) {
        if (ready && g_title_ver_cool == 0 && (k & BW_KEY_X)) {
            title_ver_press();
        }
        if (!g_title_ver_open) {
            return 0;
        }
        k = 0;
    }
    eidos_ui_take_keys(BW_KEY_GAME);
    if (g_ver_game == 0) {
        ver_choose(c, in, W, H, k);
        return 1;
    }
    state = eidos_boot_game_add_state(&permille, &why);
    if (state == VADD_NONE && eidos_boot_game_state(g_ver_game) != VER_MISSING) {
        /* the data was made and the run went to that game: the window
         * has nothing left to ask */
        g_title_ver_open = 0;
        g_title_ver_cool = 15;
        return 0;
    }
    k = ui_ask_keys(k);
    busy = state == VADD_CHOOSING || state == VADD_CHECKING || state == VADD_WRITING || state == VADD_DONE;
    other = ui_tr(title[g_ver_game]);

    title_backdrop(c, W, H, (int)in->frame);
    switch (state) {
    case VADD_CHOOSING:
        snprintf(msg, sizeof msg, "%s", ui_tr("Select the ROM in the file dialog."));
        break;
    case VADD_CHECKING:
        snprintf(msg, sizeof msg, "%s", ui_tr("Checking ROM..."));
        break;
    case VADD_WRITING:
        snprintf(msg, sizeof msg, "%s", ui_tr("Writing game data..."));
        break;
    case VADD_DONE:
        snprintf(msg, sizeof msg, ui_trf("Starting Pok\xC3\xA9mon %s."), other);
        break;
    case VADD_FAILED: {
        /* the installer's own sentence, which is plain ASCII for a
         * terminal: the game's name as this window spells it */
        static const char plain[] = "Pokemon", name[] = "Pok\xC3\xA9mon";
        size_t n = 0;

        while (*why != '\0' && n + sizeof name < sizeof msg) {
            if (strncmp(why, plain, sizeof plain - 1) == 0) {
                memcpy(msg + n, name, sizeof name - 1);
                n += sizeof name - 1;
                why += sizeof plain - 1;
            } else {
                msg[n++] = *why++;
            }
        }
        msg[n] = '\0';
        ch[nch++] = rom_folder != NULL ? ui_tr("SCAN") : ui_tr("CHOOSE");
        ch[nch++] = ui_tr("BACK");
        break;
    }
    default:
        if (rom_folder != NULL) {
            /* a console: no file dialog, the ROM is looked for in its
             * folder (engine/boot/, EIDOS_ROM_FOLDER) */
            snprintf(msg, sizeof msg,
                     ui_trf("Pok\xC3\xA9mon %s is not installed. Copy its .nds ROM to %s, then select SCAN."),
                     other, rom_folder);
        } else {
            snprintf(msg, sizeof msg,
                     ui_trf("Pok\xC3\xA9mon %s is not installed. Select your Pok\xC3\xA9mon %s ROM (.nds)."),
                     other, other);
        }
        ch[nch++] = rom_folder != NULL ? ui_tr("SCAN") : ui_tr("CHOOSE");
        ch[nch++] = ui_tr("BACK");
        break;
    }
    dw = W - 80 < 320 ? W - 80 : 320;
    lines = ui_wrap(msg, dw - 20, UI_FONT_LARGE, NULL, NULL);
    dh = 14 + 15 * lines + 26;
    dx = (W - dw) / 2;
    dy = (H - bar - dh) / 2;
    if (nch == 2 && (k & (BW_KEY_LEFT | BW_KEY_RIGHT))) {
        g_ver_cur = (k & BW_KEY_LEFT) ? 0 : 1;
        eidos_ui_sound(0x548);
    }
    nh = 0;
    if (nch == 2) {
        hints[0] = "A";
        hints[1] = "Confirm";
        hints[2] = "\xE2\x86\x90\xE2\x86\x92";
        hints[3] = "Choose";
        hints[4] = "B";
        hints[5] = "Back";
        hint_keys[0] = BW_KEY_A;
        hint_keys[1] = BW_KEY_RIGHT;
        hint_keys[2] = BW_KEY_B;
        nh = 3;
    } else if (state == VADD_CHECKING || state == VADD_WRITING) {
        hints[0] = "B";
        hints[1] = "Stop";
        hint_keys[0] = BW_KEY_B;
        nh = 1;
        ask.done = (state == VADD_WRITING ? 1000 : 0) + permille;
        ask.of = 2000;
    }
    ask.words = msg;
    ask.choice = ch;
    ask.n = nch;
    ask.cur = g_ver_cur;
    ask.follow = &g_ver_cur;
    ask.hint = hints;
    ask.n_hint = nh;
    styled = ui_ask(c, &ask, &chosen);
    if (!styled) {
        ui_dialog(c, dx, dy, dw, msg, ch, nch, g_ver_cur, UI_CYAN);
    }
    if (!styled && (state == VADD_CHECKING || state == VADD_WRITING)) {
        /* the bar in the place of the choices, the two steps one after the other */
        ui_progress(c, dx + 10, dy + dh - 16, dw - 20, (state == VADD_WRITING ? 1000 : 0) + permille, 2000, UI_CYAN);
    }
    for (ans = 0; ans < nch && !styled; ans++) {
        const EidosUiRect br = ui_dialog_button(ans);
        const int st = eidos_ui_hit(br);

        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, br.x, br.y, br.w, br.h, UI_CYAN2, 90);
        }
        if (st & EIDOS_UI_CLICK) {
            chosen = ans;
        }
    }
    if (nch == 2 && (k & BW_KEY_A)) {
        chosen = g_ver_cur;
    }
    if ((k & BW_KEY_B) || eidos_ui_right_click()) {
        chosen = busy ? 2 : 1;
    }
    if (chosen == 0) {
        /* (a failure's message is put away, then the dialog is asked for) */
        eidos_boot_game_add_cancel();
        (void)eidos_boot_game_add(g_ver_game);
        eidos_ui_sound(0x54C);
    } else if (chosen == 1) {
        eidos_boot_game_add_cancel();
        ver_close();
    } else if (chosen == 2 && (state == VADD_CHECKING || state == VADD_WRITING)) {
        eidos_boot_game_add_cancel();   /* nothing stays behind; the question comes back */
        eidos_ui_sound(0x551);
    }
    if (!styled) {
        ui_hints(c, H - bar, W, hints, nh, hint_keys);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The saves: import and export                                        */
/* ------------------------------------------------------------------ */

/*
 * A standalone game's SAVES window (sdk/save_move.h): the save on the
 * Continue card, which left and right change as on the card, and two
 * actions.  IMPORT adds a save file as a new save (never in the place of
 * one); EXPORT copies the save shown to a file.  The system's own file
 * dialog chooses the file; a system with none (a console) uses two folders
 * on the memory card, which the window names.  R or the SAVES tab on the
 * card opens it, B closes it.
 *
 * The dialog is opened here, on the interface's thread (the frame after
 * the press, so the press is seen first); the import itself runs on the
 * game's thread, where the game's loader judges the file first.
 */

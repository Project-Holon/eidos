/*
 * engine/ui/title/version.c -- the other version of the game.
 */

#include "title.h"

/* eidos_boot_game_add_state's answers */
enum { VADD_NONE, VADD_CHOOSING, VADD_CHECKING, VADD_WRITING, VADD_FAILED, VADD_DONE };

static int g_ver_cur;           /* the window's choice: 0 the first, 1 BACK */

/* The flag: VERSION over the two games' names, the one played white over a
 * line, the other grey (dark when its data is not in the install yet).
 * The style flag's own box, hung from the window's top or standing on the
 * hint bar.  Returns its box for the pointer. */
EidosUiRect title_ver_flag(EidosUiCtx *c, int W, int H, int hot)
{
    EidosUiRect r = ver_flag_box(c, W, H);
    int low = r.y != 0;
    int white = eidos_boot_game() == VER_WHITE, there = eidos_boot_other_game() == 1;
    int fx, fy, fw, fh, lean = 0, left, cwid, i, w0, w1, x;
    const char *name[2];

    name[0] = ui_tr("BLACK");
    name[1] = ui_tr("WHITE");
    fx = r.x;
    fy = r.y;
    fw = r.w;
    fh = hot ? -r.h : r.h;
    if (!low && ui_app_window(c, "style-flag", &fx, &fy, &fw, &fh)) {
        left = fx;
        lean = fw;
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
    w0 = ui_text_w(name[0], UI_FONT_SMALL);
    w1 = ui_text_w(name[1], UI_FONT_SMALL);
    x = FLAG_X(19) + (cwid - (w0 + 8 + w1)) / 2;
    for (i = 0; i < 2; i++) {
        int now = i == white;
        int wd = i == 0 ? w0 : w1;

        ui_text(c, x, r.y + 15, name[i], UI_RAW(now ? 0xF8F8F8u : there ? 0xBEC4D0u : 0x70768Au),
                (s32)UI_RAW(0x101014u), UI_FONT_SMALL, 1);
        if (now) {
            ui_fill(c, x, r.y + 12 + 14, wd, 1, UI_RAW(0xFFFFFFu), 255);
        }
        x += wd + 8;
    }
#undef FLAG_X
    return r;
}

/* The flag was chosen: the other version at once when its data is there,
 * else the window that asks for its ROM. */
void title_ver_press(void)
{
    if (eidos_boot_other_game() == 1) {
        if (eidos_boot_game_switch() == 0) {
            eidos_ui_sound(0x54C);
            eidos_ui_crossfade();
            g_title_ver_cool = 30;            /* the menu is the other game's from the next frames on */
        }
        return;
    }
    g_title_ver_open = 1;
    g_ver_cur = 0;
    eidos_ui_sound(0x54C);
    eidos_ui_crossfade();
}

static void ver_close(void)
{
    g_title_ver_open = 0;
    g_title_ver_cool = 15;
    eidos_ui_sound(0x551);
    eidos_ui_crossfade();
}

/* The window in the menu's place.  Returns whether it is up. */
int title_ver_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready)
{
    const char *hints[6];
    u32 hint_keys[3];
    u32 k = eidos_ui_keys_pressed();
    const char *other, *why = "", *ch[2];
    const char *rom_folder = getenv("EIDOS_ROM_FOLDER");     /* a console's (host/main.c, vita_args) */
    char msg[1200];
    int bar = ui_bar_h(c), state, permille = 0, dw, dh, dx, dy, lines, nch = 0, chosen = -1, ans, busy;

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
    state = eidos_boot_game_add_state(&permille, &why);
    if (state == VADD_NONE && eidos_boot_other_game() == 1) {
        /* the data was made and the game went to that version: the window
         * has nothing left to ask */
        g_title_ver_open = 0;
        g_title_ver_cool = 15;
        return 0;
    }
    busy = state == VADD_CHOOSING || state == VADD_CHECKING || state == VADD_WRITING || state == VADD_DONE;
    /* the version's name as the game's text has it (a/0/0/2 72/13 and 72/14) */
    other = ui_tr(eidos_boot_game() == VER_WHITE ? "Black Version" : "White Version");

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
             * folder (demo/eidos_boot.c, EIDOS_ROM_FOLDER) */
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
    ui_dialog(c, dx, dy, dw, msg, ch, nch, g_ver_cur, UI_CYAN);
    if (state == VADD_CHECKING || state == VADD_WRITING) {
        /* the bar in the place of the choices, the two steps one after the other */
        ui_progress(c, dx + 10, dy + dh - 16, dw - 20, (state == VADD_WRITING ? 1000 : 0) + permille, 2000, UI_CYAN);
    }
    /* the two buttons ui_dialog draws: 56 wide, right aligned */
    for (ans = 0; ans < nch; ans++) {
        EidosUiRect br;
        int st;

        br.x = dx + dw - 10 - 62 * (nch - ans) + 6;
        br.y = dy + dh - 24;
        br.w = 56;
        br.h = 18;
        st = eidos_ui_hit(br);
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
        (void)eidos_boot_game_add();
        eidos_ui_sound(0x54C);
    } else if (chosen == 1) {
        eidos_boot_game_add_cancel();
        ver_close();
    } else if (chosen == 2 && (state == VADD_CHECKING || state == VADD_WRITING)) {
        eidos_boot_game_add_cancel();   /* nothing stays behind; the question comes back */
        eidos_ui_sound(0x551);
    }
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
        ui_hints(c, H - bar, W, hints, 3, hint_keys);
    } else if (state == VADD_CHECKING || state == VADD_WRITING) {
        hints[0] = "B";
        hints[1] = "Stop";
        hint_keys[0] = BW_KEY_B;
        ui_hints(c, H - bar, W, hints, 1, hint_keys);
    } else {
        ui_hints(c, H - bar, W, hints, 0, hint_keys);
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

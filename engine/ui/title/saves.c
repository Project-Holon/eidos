/*
 * engine/ui/title/saves.c -- the save files: import and export.
 */

#include "title.h"
#include "../theme_pages.h"

extern void bw_slots_label(char *out, u32 size) TT_WEAK;

extern int  bw_slots_current(void) TT_WEAK;
extern int  bw_slots_current_hidden(void) TT_WEAK;
extern int  bw_saves_folders(char *import_dir, char *export_dir, size_t n) TT_WEAK;
extern int  bw_saves_pick_import(char *out, size_t n) TT_WEAK;
extern int  bw_saves_pick_export(const char *src, const char *name, char *out, size_t n) TT_WEAK;
extern int  bw_saves_import_folder(const char *dir, int *added, char *note, size_t note_size) TT_WEAK;
extern int  bw_saves_export_prepare(int slot, const char *player, char *src, size_t src_size, char *name,
                                    size_t name_size, int *staged) TT_WEAK;
extern int  bw_saves_export_copy(const char *src, const char *dest) TT_WEAK;
extern int  bw_saves_export_to_folder(const char *src, const char *dir, const char *name, char *out,
                                      size_t out_size) TT_WEAK;
extern void bw_saves_export_done(const char *src, int staged) TT_WEAK;
extern int  bw_slots_used(int n) TT_WEAK;
extern int  bw_slots_flip(int d) TT_WEAK;
extern void bw_slots_set_changed(void) TT_WEAK;

/* sdk/save_move.h's answers */
enum { SVM_OK, SVM_NOT_SAVE, SVM_OTHER_GAME, SVM_READ, SVM_WRITE, SVM_TAKEN, SVM_BUSY, SVM_NONE };
enum { SVP_OK, SVP_CANCELLED, SVP_UNAVAILABLE, SVP_FOLDER, SVP_DONE };
/* what the window is doing */
enum { SVJ_NONE, SVJ_ASK_IMPORT, SVJ_IMPORTING, SVJ_ASK_EXPORT };

#define SAVES_ROW 44

int g_title_sv_open, g_title_sv_cool, g_title_sv_cur, g_title_sv_bad, g_title_sv_folders;
static volatile int g_sv_job;
static char g_sv_note[1300];
static char g_sv_path[1200];
static char g_sv_in[1024], g_sv_out[1024];      /* a console's two folders */

/* The save shown is one of the player's own.  (Whether its file is there is
 * asked when the save shown changes and three times a second: the menu asks
 * here several times a frame, and each answer opens the file.) */
static int saves_has(void)
{
    static int slot, used;
    static u32 asked;
    const u32 now = bw_input_frame_number();
    int cur;

    if (bw_slots_current == NULL || bw_slots_used == NULL || (cur = bw_slots_current()) <= 0) {
        return 0;
    }
    if (cur != slot || now - asked >= 20u) {
        slot = cur;
        asked = now;
        used = bw_slots_used(cur);
    }
    return used && !(bw_slots_current_hidden != NULL && bw_slots_current_hidden());
}

void title_saves_show(void)
{
    g_title_sv_open = 1;
    g_title_sv_cur = 0;
    g_sv_note[0] = '\0';
    g_title_sv_bad = 0;
    g_title_sv_folders = bw_saves_folders != NULL && bw_saves_folders(g_sv_in, g_sv_out, sizeof g_sv_in);
    eidos_ui_sound(0x54C);
    eidos_ui_crossfade();
}

static void saves_close(void)
{
    g_title_sv_open = 0;
    g_title_sv_cool = 15;
    eidos_ui_sound(0x551);
    eidos_ui_crossfade();
}

/* On the game's thread: the file, or a console's folder, as new saves. */
static void saves_import_call(void *arg)
{
    char note[sizeof g_sv_note];
    int r;

    note[0] = '\0';
    if (arg != NULL) {
        r = bw_saves_import_folder(g_sv_path, NULL, note, sizeof note);
    } else {
        r = bw_saves_import_file(g_sv_path, NULL, note, sizeof note);
    }
    memcpy(g_sv_note, note, sizeof g_sv_note);
    g_title_sv_bad = r != SVM_OK;
    g_sv_job = SVJ_NONE;
}

/* On the game's thread: the next save of the player's own on the card. */
static void saves_flip_call(void *arg)
{
    if (bw_slots_flip((int)(intptr_t)arg) && bw_slots_set_changed != NULL) {
        bw_slots_set_changed();         /* the menu's rows follow the card */
    }
}

/* The dialog, on this thread. */
static void saves_ask_import(void)
{
    int r = bw_saves_pick_import(g_sv_path, sizeof g_sv_path);

    if (r == SVP_OK || r == SVP_FOLDER) {
        g_sv_note[0] = '\0';
        g_sv_job = SVJ_IMPORTING;
        if (!eidos_ui_game_call(saves_import_call, r == SVP_FOLDER ? (void *)1 : NULL)) {
            g_sv_job = SVJ_NONE;
        }
        return;
    }
    g_sv_job = SVJ_NONE;
    if (r == SVP_UNAVAILABLE) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", g_sv_path);
        g_title_sv_bad = 1;
    }
}

static void saves_ask_export(void)
{
    char src[1200], name[160], dest[1200];
    int staged = 0, r, w = SVM_OK;

    g_sv_job = SVJ_NONE;
    g_title_sv_bad = 1;
    if (bw_saves_export_prepare(bw_slots_current(), g_title_info.ok ? g_title_info.name : "", src, sizeof src, name,
                                sizeof name, &staged) != SVM_OK) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", ui_tr("The save could not be read."));
        return;
    }
    r = bw_saves_pick_export(src, name, dest, sizeof dest);
    if (r == SVP_OK) {
        w = bw_saves_export_copy(src, dest);
    } else if (r == SVP_FOLDER) {
        char at[1200];

        w = bw_saves_export_to_folder(src, dest, name, at, sizeof at);
        snprintf(dest, sizeof dest, "%s", at);
    }
    bw_saves_export_done(src, staged);
    if (r == SVP_CANCELLED) {
        g_sv_note[0] = '\0';
    } else if (r == SVP_UNAVAILABLE) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", dest);
    } else if (w == SVM_TAKEN) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", ui_tr("A file with that name is already there. Choose another name."));
    } else if (w != SVM_OK) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", ui_tr("The file could not be written."));
    } else if (r == SVP_DONE) {
        snprintf(g_sv_note, sizeof g_sv_note, "%s", ui_tr("Save exported."));
        g_title_sv_bad = 0;
    } else {
        snprintf(g_sv_note, sizeof g_sv_note, ui_trf("Saved to %s"), dest);
        g_title_sv_bad = 0;
    }
    fprintf(stderr, "eidos: saves: export: %s\n", g_sv_note[0] != '\0' ? g_sv_note : "cancelled");
}

/* Text that may hold a path, in lines of at most `w`: a line breaks at a
 * space, or in a long path after a '/', or anywhere when neither comes.
 * Returns the y under the last line. */
static int saves_lines(EidosUiCtx *c, int x, int y, int w, int max_y, const char *text, u32 ink)
{
    char line[256];
    const char *p = text;

    while (*p != '\0' && y + 16 <= max_y) {
        size_t n = 0, cut = 0;

        while (p[n] != '\0' && n + 1 < sizeof line) {
            size_t m = n + 1;

            while ((p[m] & 0xC0) == 0x80) {
                m++;                    /* (a whole character) */
            }
            memcpy(line, p, m);
            line[m] = '\0';
            if (ui_text_w(line, UI_FONT_LARGE) > w) {
                break;
            }
            n = m;
            if (p[n - 1] == ' ' || p[n - 1] == '/') {
                cut = n;
            }
        }
        if (p[n] != '\0' && cut > 0) {
            n = cut;
        }
        if (n == 0) {
            n = 1;
        }
        memcpy(line, p, n);
        line[n] = '\0';
        ui_text(c, x, y, line, ink, UI_EDGE, UI_FONT_LARGE, 1);
        y += 16;
        p += n;
        while (*p == ' ') {
            p++;
        }
    }
    return y;
}

/* For engine/access: what the window is doing (0 nothing, 1 and 3 the file
 * dialog, 2 an import) and what it last said. */
int title_saves_look(const char **note)
{
    *note = g_sv_note;
    return g_sv_job;
}

const char *title_saves_folder(int out)
{
    return out ? g_sv_out : g_sv_in;
}

/* What stands in the two rows. */
static const char *saves_row_note(int i)
{
    if (g_title_sv_folders) {
        return i == 0 ? ui_tr("Add from the import folder.") : ui_tr("Copy to the export folder.");
    }
    return i == 0 ? ui_tr("Add a save file as a new save.") : ui_tr("Copy this save to a file.");
}

/* The window as the theme's page: what was pressed on it. */
static int saves_page(EidosUiCtx *c, const EidosUiFrame *in, const char *right, const char *label, int has, int count,
                      int busy)
{
    static UiSavesPage page;
    TitleMenuNow now;
    int act;

    memset(&now, 0, sizeof now);
    now.info = &g_title_info;
    now.card = has ? 0 : -1;
    now.slots = count;
    now.slot = label;
    now.in = in;
    page.top.title = ui_tr("SAVES");
    page.top.right = right;
    page.row[UI_SAVES_IMPORT].label = ui_tr("IMPORT");
    page.row[UI_SAVES_IMPORT].note = saves_row_note(0);
    page.row[UI_SAVES_IMPORT].off = 0;
    page.row[UI_SAVES_EXPORT].label = ui_tr("EXPORT");
    page.row[UI_SAVES_EXPORT].note = saves_row_note(1);
    page.row[UI_SAVES_EXPORT].off = !has;
    page.cur = g_title_sv_cur;
    page.busy = busy;
    page.say = !busy ? g_sv_note : g_sv_job == SVJ_IMPORTING ? ui_tr("Adding the save...") : ui_tr("Waiting for the file dialog...");
    page.say_bad = !busy && g_title_sv_bad;
    page.n_folder = g_title_sv_folders ? 2 : 0;
    page.folder_label[0] = ui_tr("Import folder:");
    page.folder_label[1] = ui_tr("Export folder:");
    page.folder[0] = g_sv_in;
    page.folder[1] = g_sv_out;
    act = title_saves_page(c, &page, &now);
    g_title_sv_cur = page.cur;
    return act;
}

/* The window in the menu's place.  1 while it is up. */
int title_saves_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready,
                        const void *work, int state)
{
    const char *hints[8];
    u32 hint_keys[4];
    u32 k = eidos_ui_keys_pressed();
    int bar = ui_bar_h(c), x0, y0, ww, wh, top, foot, lx, lw, px, pw, i, nh = 0, act = -1, has, busy, count;
    int paged;
    const int chip = ui_theme_active() != NULL && ui_theme_active()->mp_part != NULL;
    const int tpad = chip ? 5 + (ui_theme_active()->mp_pad > 0 ? ui_theme_active()->mp_pad : 8) + 4 : 10;
    char right[40], label[24] = "";

    (void)view;
    if (!saves_on()) {
        g_title_sv_open = 0;
        return 0;
    }
    eidos_ui_take_keys(BW_KEY_R);
    if (g_title_sv_cool > 0) {
        g_title_sv_cool--;                    /* the key that closed it is not the menu's */
        eidos_ui_take_keys(BW_KEY_GAME);
    }
    if (!g_title_sv_open) {
        if (ready && g_title_sv_cool == 0 && (k & BW_KEY_R)) {
            title_saves_show();
        } else {
            return 0;
        }
        k = 0;
    }
    eidos_ui_take_keys(BW_KEY_GAME);

    /* the dialogs asked for in the frame before */
    if (g_sv_job == SVJ_ASK_IMPORT) {
        saves_ask_import();
    } else if (g_sv_job == SVJ_ASK_EXPORT) {
        saves_ask_export();
    }
    busy = g_sv_job != SVJ_NONE;
    has = saves_has();
    count = title_slot_count();
    if (has && work != NULL) {
        (void)title_info_get((void *)work, in, state);
    }
    if (bw_slots_label != NULL) {
        title_slots_label(label, sizeof label);
    }

    if (!has || count == 0) {
        snprintf(right, sizeof right, "%s", ui_tr("NO SAVES"));
    } else if (count == 1) {
        snprintf(right, sizeof right, "%s", ui_tr("1 SAVE"));
    } else {
        snprintf(right, sizeof right, ui_trf("%d SAVES"), count);
    }
    if (!has && g_title_sv_cur == 1) {
        g_title_sv_cur = 0;
    }
    if (!busy && (k & (BW_KEY_UP | BW_KEY_DOWN)) && has) {
        g_title_sv_cur = (k & BW_KEY_UP) ? 0 : 1;
        eidos_ui_sound(0x548);
    }
    paged = UI_THEME_PAGE(saves);
    if (paged) {
        act = saves_page(c, in, right, label, has, count, busy);
        goto pressed;
    }

    title_backdrop(c, W, H, (int)in->frame);
    ui_fill(c, 0, 0, W, H, UI_RAW(0x000000u), title_dim(150));
    x0 = 10 + c->safe_l;
    y0 = 8;
    ww = W - 20 - c->safe_l - c->safe_r;
    wh = H - bar - 16;
    ui_panel(c, x0, y0, ww, wh, UI_CUT_TL | UI_CUT_BR, 9, UI_BODY, UI_EDGE, 246);
    ui_header(c, x0 + 4, y0 + 4, ww - 8, ui_tr("SAVES"), "", right, UI_CYAN);
    top = y0 + 4 + 22 + 8;
    foot = y0 + wh - 8;
    lx = x0 + 8;
    lw = (ww - 16) * 52 / 100;

    /* the save shown: the Continue card, its slots changed with left and right */
    if (has && g_title_info.ok) {
        int ch = ui_clamp(foot - top, 112, 150), a;

        g_title_card_lr = 1;
        a = title_card_draw(c, lx, top, lw, ch, &g_title_info, 0, 0, label, count, in);
        if (a == ACT_LEFT || a == ACT_RIGHT) {
            act = a == ACT_LEFT ? 'L' : 'R';
        }
    } else {
        int ch = ui_clamp(foot - top, 112, 150);

        ui_panel(c, lx, top, lw, ch, CUT_DEF, 8, UI_NAVY, UI_NAVY2, 245);
        ui_text(c, lx + (lw - ui_text_w(ui_tr("No save yet."), UI_FONT_LARGE)) / 2, top + ch / 2 - 6,
                ui_tr("No save yet."), UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
    }

    /* the two actions */
    px = lx + lw + 12;
    pw = x0 + ww - 8 - px;
    for (i = 0; i < 2; i++) {
        static const char *const title[2] = { "IMPORT", "EXPORT" };
        const char *line = saves_row_note(i);
        EidosUiRect r;
        int st, sel = i == g_title_sv_cur, off = i == 1 && !has;
        char fit[200];

        r.x = px;
        r.y = top + i * (SAVES_ROW + 6);
        r.w = pw;
        r.h = SAVES_ROW;
        st = busy || off ? 0 : eidos_ui_hit(r);
        if (chip) {
            ui_theme_active()->mp_part(c, 0, r.x + 5, r.y, r.w - 10, r.h, sel && !off, (st & EIDOS_UI_HOVER) != 0, 1);
        } else {
            ui_row(c, r.x, r.y, r.w, r.h, sel && !off, (st & EIDOS_UI_HOVER) != 0, &UI_THEME_MENU);
        }
        ui_text(c, r.x + tpad, r.y + 5, ui_tr(title[i]), off ? UI_GREY : UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_text(c, r.x + tpad, r.y + 23, title_mods_fit(line, r.w - 2 * tpad, UI_FONT_LARGE, fit, sizeof fit), UI_GREY,
                UI_EDGE, UI_FONT_LARGE, 1);
        if (st & EIDOS_UI_CLICK) {
            g_title_sv_cur = i;
            act = 'A';
        }
    }

    /* what happened, or what is going on; a console's folders */
    {
        int ny = top + 2 * (SAVES_ROW + 6) + 6, tx = px + 4, tw = pw - 8;

        if (busy) {
            ui_spinner(c, px + 4, ny + 2, (int)(in->frame / 6u), UI_CYAN);
            ui_text(c, px + 22, ny, g_sv_job == SVJ_IMPORTING ? ui_tr("Adding the save...")
                                                               : ui_tr("Waiting for the file dialog..."),
                    UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
            ny += 20;
        } else if (g_sv_note[0] != '\0') {
            ny = saves_lines(c, tx, ny, tw, foot, g_sv_note, g_title_sv_bad ? UI_PINK : UI_WHITE) + 6;
        }
        if (g_title_sv_folders) {
            /* where a system with no dialog takes and puts the files */
            ny = saves_lines(c, tx, ny, tw, foot, ui_tr("Import folder:"), UI_GREY);
            ny = saves_lines(c, tx, ny, tw, foot, g_sv_in, UI_WHITE) + 4;
            ny = saves_lines(c, tx, ny, tw, foot, ui_tr("Export folder:"), UI_GREY);
            (void)saves_lines(c, tx, ny, tw, foot, g_sv_out, UI_WHITE);
        }
    }

pressed:
    /* the keys */
    if (!busy) {
        if (k & BW_KEY_A) {
            act = 'A';
        } else if (k & BW_KEY_LEFT) {
            act = 'L';
        } else if (k & BW_KEY_RIGHT) {
            act = 'R';
        }
    }
    if (!busy && act == 'A') {
        if (g_title_sv_cur == 0) {
            g_sv_job = SVJ_ASK_IMPORT;
        } else if (has) {
            g_sv_job = SVJ_ASK_EXPORT;
        }
        g_sv_note[0] = '\0';
        eidos_ui_sound(0x54C);
    } else if (!busy && (act == 'L' || act == 'R') && has && count > 1 && bw_slots_flip != NULL) {
        g_sv_note[0] = '\0';
        (void)eidos_ui_game_call(saves_flip_call, (void *)(intptr_t)(act == 'L' ? -1 : 1));
        eidos_ui_sound(0x548);
    }

    if (!busy) {
        hints[nh] = "A";
        hints[nh + 1] = g_title_sv_cur == 0 ? "Import" : "Export";
        hint_keys[nh / 2] = BW_KEY_A;
        nh += 2;
        if (has) {
            hints[nh] = "\xE2\x86\x91\xE2\x86\x93";
            hints[nh + 1] = "Choose";
            hint_keys[nh / 2] = BW_KEY_DOWN;
            nh += 2;
        }
        if (has && count > 1) {
            hints[nh] = "\xE2\x86\x90\xE2\x86\x92";
            hints[nh + 1] = "Save";
            hint_keys[nh / 2] = BW_KEY_RIGHT;
            nh += 2;
        }
        hints[nh] = "B";
        hints[nh + 1] = "Back";
        hint_keys[nh / 2] = BW_KEY_B;
        nh += 2;
        if ((k & BW_KEY_B) || eidos_ui_right_click()) {
            saves_close();
        }
    }
    if (paged) {
        return 1;                   /* the page drew its own */
    }
    ui_hints(c, H - bar, W, hints, nh / 2, hint_keys);
    return 1;
}

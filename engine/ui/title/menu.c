/*
 * engine/ui/title/menu.c -- the title menu: the saves' cards and its rows.
 */

#include "title.h"

extern void  *SYSTEM_DATA_GetPlayTime(void *save) TT_WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) TT_WEAK;
extern u32    MYSTATUS_GetSex(const void *status) TT_WEAK;
extern u16    PLAYTIME_GetHours(const void *t) TT_WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) TT_WEAK;
extern u32    MISC_CountBadges(void *misc) TT_WEAK;
extern u8     MISC_GetSlotState(void *misc, unsigned slot) TT_WEAK;
extern void  *ZUKAN_SAVE_GetBlock(void *save) TT_WEAK;
extern u32    ZUKAN_SAVE_CountSeen(void *zukan, u32 heap) TT_WEAK;
extern u32    ZONEDATA_CheckEventFlag(void *ev, s32 flag) TT_WEAK;
extern void  *POKEPARTY_GetSaveData(void *save) TT_WEAK;
extern u32    POKEPARTY_GetCount(const void *party) TT_WEAK;
extern void  *POKEPARTY_GetMember(void *party, u32 pos) TT_WEAK;
extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) TT_WEAK;

/* The port's title-menu hooks (sdk/mod_title.h, sdk/save_slots.h). */
extern int  bw_mod_title_settings_on(void) TT_WEAK;
extern int  bw_mod_title_in_settings(void) TT_WEAK;
extern void bw_slots_label(char *out, u32 size) TT_WEAK;
extern int  bw_slots_count(void) TT_WEAK;

/* ------------------------------------------------------------------ */
/* The title menu                                                      */
/* ------------------------------------------------------------------ */

/* The row kinds (StartMenuWork.rowIds) and their labels; the game's own
 * list, in the order it built them, kind 8 is the blank. */
static const char *kind_label(int kind, int hook, int settings_row)
{
    switch (kind) {
    case 0: return "CONTINUE";
    case 1: return "NEW GAME";
    case 2: return "MYSTERY GIFT";
    case 3: return "BATTLE COMPETITION";
    case 4: return "GAME SYNC SETTINGS";
    case 5: return "NINTENDO WFC SETTINGS";
    case 6: return hook ? "MULTIPLAYER" : "MIC TEST";
    case 7: return hook && settings_row ? "SETTINGS" : "RELOCATOR";
    default: return "";
    }
}

SaveInfo g_title_info;
static char g_info_key[32];
static u32 g_info_frame;
static void *g_info_work;

static void info_read(void *work)
{
    void *save = rdp(work, SM_SAVE), *player = rdp(work, SM_PLAYER);
    void *misc = rdp(work, SM_UNLOCK), *ev = rdp(work, SM_EVENT);
    SaveInfo *s = &g_title_info;
    const u16 *nm;
    void *t, *party;
    u32 i, n;

    memset(s, 0, sizeof *s);
    if (save == NULL || player == NULL || MYSTATUS_GetName == NULL) {
        return;
    }
    nm = MYSTATUS_GetName(player);
    if (nm != NULL) {
        (void)ui_utf8(nm, 12, s->name, (int)sizeof s->name, 0);
    }
    s->sex = MYSTATUS_GetSex != NULL ? (int)MYSTATUS_GetSex(player) : 0;
    if (SYSTEM_DATA_GetPlayTime != NULL && PLAYTIME_GetHours != NULL &&
        PLAYTIME_GetMinutes != NULL) {
        t = SYSTEM_DATA_GetPlayTime(save);
        if (t != NULL) {
            s->hours = PLAYTIME_GetHours(t);
            s->minutes = PLAYTIME_GetMinutes(t);
        }
    }
    if (MISC_CountBadges != NULL && misc != NULL) {
        s->badges = (int)MISC_CountBadges(misc);
    }
    if (ZONEDATA_CheckEventFlag != NULL && ev != NULL && ZUKAN_SAVE_GetBlock != NULL &&
        ZUKAN_SAVE_CountSeen != NULL) {
        s->seen_on = ZONEDATA_CheckEventFlag(ev, 0x962) == 1;
        if (s->seen_on) {
            s->seen = (int)ZUKAN_SAVE_CountSeen(ZUKAN_SAVE_GetBlock(save), 11);
        }
    }
    if (POKEPARTY_GetSaveData != NULL && POKEPARTY_GetCount != NULL &&
        POKEPARTY_GetMember != NULL && POKE_TOOL_GetPartyValue != NULL) {
        party = POKEPARTY_GetSaveData(save);
        if (party != NULL) {
            n = POKEPARTY_GetCount(party);
            for (i = 0; i < n && i < 6; i++) {
                void *pp = POKEPARTY_GetMember(party, i);

                if (pp == NULL) {
                    break;
                }
                s->mon[i].species = (u16)POKE_TOOL_GetPartyValue(pp, 0x05, 0);
                s->mon[i].form = (u8)POKE_TOOL_GetPartyValue(pp, 0x6F, 0);
                s->mon[i].egg = (u8)(POKE_TOOL_GetPartyValue(pp, 0x4C, 0) != 0);
                s->nmon++;
            }
        }
    }
    s->ok = 1;
}

extern int  bw_slots_current(void) TT_WEAK;
extern int  bw_slots_current_hidden(void) TT_WEAK;

/*
 * The saves' label ("< 1/3 >") and their count.  Each answer lists the saves'
 * folder and opens every save's file, and the menu asks several times a
 * frame: so they are asked when the save shown changes, in the half second
 * after a button press (what changes a save is done by the player), and else
 * three times a second.
 */
static struct {
    int ok, slot, hidden, count;
    u32 asked, pressed;
    char label[32];
} g_slots;

static void slots_look(void)
{
    const u32 now = bw_input_frame_number();
    const int slot = bw_slots_current != NULL ? bw_slots_current() : 0;
    const int hid = bw_slots_current_hidden != NULL ? bw_slots_current_hidden() : 0;

    if (eidos_ui_keys_pressed() != 0u) {
        g_slots.pressed = now;
    }
    if (g_slots.ok && g_slots.slot == slot && g_slots.hidden == hid && now - g_slots.asked < 20u
        && (g_slots.asked == now || now - g_slots.pressed > 30u)) {
        return;
    }
    g_slots.ok = 1;
    g_slots.slot = slot;
    g_slots.hidden = hid;
    g_slots.asked = now;
    g_slots.label[0] = '\0';
    if (bw_slots_label != NULL) {
        bw_slots_label(g_slots.label, sizeof g_slots.label);
    }
    g_slots.count = bw_slots_count != NULL ? bw_slots_count() : 1;
}

void title_slots_label(char *out, u32 size)
{
    slots_look();
    snprintf(out, size, "%s", g_slots.label);
}

/* The card's facts, read again when the save slot or the menu changes (only
 * while the menu waits for input: its heap is alive then). */
const SaveInfo *title_info_get(void *work, const EidosUiFrame *in, int state)
{
    char key[32] = "";

    if (bw_slots_label != NULL) {
        title_slots_label(key, sizeof key);
    }
    if ((work != g_info_work || strcmp(key, g_info_key) != 0 || !g_title_info.ok) &&
        state >= 4 && state <= 6) {
        g_info_work = work;
        memcpy(g_info_key, key, sizeof g_info_key);
        g_info_frame = in->frame;
        info_read(work);
    }
    return &g_title_info;
}

int title_slot_count(void)
{
    slots_look();
    return g_slots.count;
}

/* What a click asked of the menu, carried out one press at a time. */
#define ACT_A     0
int g_title_target = -1, g_title_act, g_title_wait, g_title_age;
int g_title_ver_open, g_title_ver_cool;      /* (the other version's window, below) */

static void menu_reset(void)
{
    g_title_mods_open = 0;
    g_title_mods_cool = 0;
    g_title_sv_open = 0;
    g_title_sv_cool = 0;
    g_title_ver_open = 0;
    g_title_ver_cool = 0;
    g_title_target = -1;
    g_title_wait = 0;
    g_title_age = 0;
    g_title_info.ok = 0;
    g_info_work = NULL;
}

static int menu_match(void)
{
    TtProc *mp = NULL;

    if (title_scene(&mp) != TT_SCENE_MENU) {
        return 0;
    }
    (void)mp;   /* the notices are long: they keep the interface's size */
    /* the settings screens of the port keep the DS screens */
    if (bw_mod_title_in_settings != NULL && bw_mod_title_settings_on != NULL &&
        bw_mod_title_settings_on() && bw_mod_title_in_settings()) {
        return 0;
    }
    return 1;
}

static int logo_over(int avail, int tot, int *lw, int *lh, int *ly, int min_w)
{
    int w0 = *lw, h0 = *lh, w = w0, h = h0, rest, under;

    while (h > 0 && w - 4 >= min_w && avail - tot - h < LOGO_REST) {
        w -= 4;
        h = h0 * w / w0;
    }
    rest = avail - tot - h;
    if (h <= 0 || rest < LOGO_REST) {
        *lh = 0;
        return 6 + (avail - tot) / 2;
    }
    *lw = w;
    *lh = h;
    *ly = 6 + rest / 8;
    under = 6 + avail - (*ly + h);
    return *ly + h + (under - tot) / 2;
}

/* The logo kept clear of the flags that hang from the window's top (MODS at
 * the left, the style at the right, VERSION in the middle): where its box
 * reaches into a flag's, its top comes down under the flag and it gets
 * smaller to fit; its foot stays where it was, so nothing under it moves.
 * (With six rows on a 960 x 544 screen, Kosmos put the logo's corner under
 * the MODS flag.) */
static void logo_clear_flags(EidosUiCtx *c, int W, int H, int *x, int *y, int *w, int *h)
{
    EidosUiRect f[3];
    int nf = 0, i, foot = *y + *h, mid = *x + *w / 2;

    f[nf].x = W - STYLE_FLAG_W - 10 - c->safe_r;
    f[nf].w = STYLE_FLAG_W;
    f[nf].y = 0;
    f[nf++].h = STYLE_FLAG_H;
    if (mods_on()) {
        f[nf].x = 24 + c->safe_l;
        f[nf].w = STYLE_FLAG_W;
        f[nf].y = 0;
        f[nf++].h = STYLE_FLAG_H;
    }
    if (ver_on()) {
        f[nf++] = ver_flag_box(c, W, H);
    }
    for (i = 0; i < nf; i++) {
        const int below = f[i].y + f[i].h + 2;

        if (f[i].y == 0 && *y < below && *x < f[i].x + f[i].w && *x + *w > f[i].x && foot - below > 0) {
            int nh = foot - below;

            *w = *w * nh / *h;
            *h = nh;
            *y = below;
            *x = mid - *w / 2;
        }
    }
}

static void menu_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    TtProc *p = NULL;
    EidosUiCanvas *cv = c->canvas;
    int W = cv->w, H = cv->h;
    const void *work;
    int kinds[8], n = 0, i, cursor, state, card = -1, nrows, hook, settings_row;
    int top, avail, slots, wide, row_h, card_h = 0, left_x, left_w, right_x, right_w, y;
    int logo_h = 0, logo_w = 0, logo_y = 0, rows_y, rows_h;
    int hover_card = 0;
    const SaveInfo *info = NULL;
    char label[24] = "";
    static const char *const hints_one[] = { "A", "Choose", "B", "Back" };
    static const char *const hints_slots[] = { "A", "Choose", "\xE2\x86\x91\xE2\x86\x93", "Save",
                                               "B", "Back" };
    static const char *const hints_slots_lr[] = { "A", "Choose", "\xE2\x86\x90\xE2\x86\x92", "Save",
                                                  "B", "Back" };
    static const char *const hints_ask[] = { "A", "Confirm", "B", "Cancel" };
    static const u32 keys_one[] = { BW_KEY_A, BW_KEY_B };
    static const u32 keys_slots[] = { BW_KEY_A, BW_KEY_RIGHT, BW_KEY_B };
    EidosUiRect all;
    char *dbg;
    UiTitleMenuLayout tl;
    const UiThemeOps *theme = ui_theme_active();
    int stacked = 0, across = 0, logo_x = 0;

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = title_zoom(in);
    view->blur = 0;
    view->hide_2d = 1;
    view->black_world = 1;
    title_scene(&p);
    work = p != NULL ? p->work : NULL;
    if (work == NULL || p->seq < 2) {
        title_backdrop(c, W, H, (int)in->frame);
        return;
    }
    state = *(const int *)((const char *)work + SM_STATE);
    all.x = 0;
    all.y = 0;
    all.w = W;
    all.h = H - ui_bar_h(c);
    if (!g_title_mods_open && !g_title_sv_open && title_style_screen(c, view, in, W, H, state == SM_STATE_SELECT, state <= SM_STATE_SELECT)) {
        return;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_prep_screen(c, in, W, H, state == SM_STATE_SELECT, state <= SM_STATE_SELECT)) {
        return;
    }
    if (!g_title_style_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_mods_screen(c, view, in, W, H, state == SM_STATE_SELECT)) {
        return;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_ver_screen(c, view, in, W, H, state == SM_STATE_SELECT)) {
        return;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_ver_open && eidos_ui_try_state() == 0
        && title_saves_screen(c, view, in, W, H, state == SM_STATE_SELECT, work, state)) {
        return;
    }

    /* the game's own questions and notices (states 7 to 10): its windows stay
     * visible, only the keys are offered.  CONTINUE passes through them for
     * a frame on its way out: a state counts once it has held, or the
     * game's DS screen would flash in for that frame. */
    {
        static int ask_for;

        ask_for = state >= 7 && state <= 10 ? ask_for + 1 : 0;
        if (ask_for > 0 && ask_for < 4) {
            state = 0;
        }
    }
    if (state >= 7 && state <= 10) {
        /* the game's questions and notices as the interface's system box
         * over the menu's floor, dimmed (mock-up n9): the message window
         * (StartMenuWork windows[13] 0xE8), the information window
         * (descWindow 0xF0) when it holds text, and the yes/no
         * (yesNoMenu 0x7C, a BmpMenu: items 0x00, selected 0x2D) as a list
         * in the same style */
        const u8 *msgw = *(const u8 *const *)((const char *)work + 0xE8);
        const u8 *desc = *(const u8 *const *)((const char *)work + 0xF0);
        const u8 *yn = *(const u8 *const *)((const char *)work + 0x7C);
        int bw = H * 4 / 3 - 8, bx = (W - bw) / 2, by;
        int lift = 0;

        title_backdrop(c, W, H, (int)in->frame);
        ui_fill(c, 0, 0, W, H, 0x000000u, 150);
        by = H - ui_bar_h(c) - 4 - 42;
        if (msgw != NULL && (*(const u16 *)msgw & 0x7FFFu) == 0x7FB2u) {
            by = H - ui_bar_h(c) - 4 - (msgw[6] * 8 + 10);
            ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, bx, by, bw, msgw, -1, -1);
            if (ui_textbox_band() && ui_textbox_h(msgw) > 0) {
                /* a band is docked on the bottom edge wherever it was asked for: the yes/no
                 * goes by where it is, and the notice's band stands on it, not under it */
                by = ui_textbox_place(c, UI_TEXTBOX_SYSTEM, by, ui_textbox_h(msgw));
                lift = ui_textbox_h(msgw) + 6;
            }
        }
        if (desc != NULL && (*(const u16 *)desc & 0x7FFFu) == 0x7FB2u) {
            ui_textbox_band_lift(lift);
            ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, bx, 8, bw, desc, -1, -1);
            ui_textbox_band_lift(0);
        }
        /* the connect prompt asks at its step 3 (STARTMENU_StateConnectPrompt) */
        if (yn != NULL && state == 7 && *((const u8 *)work + 0x12A) == 3) {
            title_yes_no(c, in, yn, bx + bw, by - 2);
        }
        ui_hints(c, H - ui_bar_h(c), W, hints_ask, 2, keys_one);
        return;
    }
    title_backdrop(c, W, H, (int)in->frame);

    for (i = 0; i < 8; i++) {
        int k = rd8(work, SM_ROWS + (u32)i);

        if (k == 8) {
            break;
        }
        kinds[n++] = k;
    }
    cursor = rd8(work, SM_CURSOR);
    hook = bw_mod_title_settings_on != NULL && bw_mod_title_settings_on();
    /* kind 7 is the port's SETTINGS row while the game's own use of it is off */
    settings_row = hook && MISC_GetSlotState != NULL && rdp(work, SM_UNLOCK) != NULL &&
                   !MISC_GetSlotState(rdp(work, SM_UNLOCK), 3);
    for (i = 0; i < n; i++) {
        if (kinds[i] == 0) {
            card = i;
        }
    }
    nrows = n - (card >= 0 ? 1 : 0);
    if (card >= 0) {
        info = title_info_get((void *)work, in, state);
    }
    slots = title_slot_count();
    memset(&tl, 0, sizeof tl);
    tl.w = W;
    tl.h = H - ui_bar_h(c);
    tl.n_rows = nrows;
    tl.has_card = card >= 0;
    if (theme->title_menu_layout != NULL && W * 10 >= H * 15) {
        theme->title_menu_layout(&tl, 0);
        stacked = tl.stacked;
        across = stacked ? 0 : tl.across;   /* the rows side by side: this many a row */
    }

    if (across) {
        /* the rows side by side under the card: left and right move among
         * them (on the card they choose the save, the game's own keys), up
         * and down go between the card and the rows */
        static int last_row = -1;
        u32 k = state == SM_STATE_SELECT ? eidos_ui_keys_pressed() : 0;
        int to = cursor;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (cursor != card) {
            last_row = cursor;
        }
        if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
            /* a row's place among the rows, the card apart */
            int j = cursor - (card >= 0 && cursor > card ? 1 : 0);

            if (card >= 0 && cursor == card && (k & BW_KEY_DOWN)) {
                to = last_row >= 0 && last_row < n && last_row != card ? last_row : (card == 0 ? 1 : 0);
            } else if (cursor != card && (k & BW_KEY_UP)) {
                if (j >= across) {
                    j -= across;                /* the row of chips above */
                    to = j + (card >= 0 && j >= card ? 1 : 0);
                } else if (card >= 0) {
                    to = card;
                }
            } else if (cursor != card && (k & BW_KEY_DOWN) && j + across < nrows) {
                j += across;
                to = j + (card >= 0 && j >= card ? 1 : 0);
            }
        } else if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
            int d = (k & BW_KEY_LEFT) ? -1 : 1;

            if (cursor == card) {
                if (slots > 1) {
                    eidos_ui_press(d < 0 ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
                }
            } else {
                to = cursor + d;
                if (to == card) {
                    to += d;
                }
            }
        }
        if (to >= 0 && to < n && to != cursor) {
            *((u8 *)work + SM_CURSOR) = (u8)to;
            cursor = to;
            eidos_ui_sound(0x548);  /* the menu's cursor sound */
        }
    } else
    /* Two columns, moved like two columns: left and right go between the
     * card and the rows, up and down move inside a column; on the card up
     * and down choose the save (the game's left and right). */
    if (card >= 0 && W * 10 >= H * 15 && !stacked) {
        static int last_row = -1;
        /* the arrows are the interface's in every state of the menu (a key
         * that reached the game while it scrolls would cross columns); they
         * act only while it waits for a choice */
        u32 k = state == SM_STATE_SELECT ? eidos_ui_keys_pressed() : 0;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (cursor != card) {
            last_row = cursor;
        }
        if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
            int to = card;

            if (cursor == card) {
                to = last_row >= 0 && last_row < n && last_row != card ? last_row
                                                                         : (card == 0 ? 1 : 0);
            }
            if (to >= 0 && to < n && to != cursor) {
                *((u8 *)work + SM_CURSOR) = (u8)to;
                cursor = to;
                eidos_ui_sound(0x548);  /* the menu's cursor sound */
            }
        } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
            int up = (k & BW_KEY_UP) != 0;

            if (cursor == card) {
                if (slots > 1) {
                    eidos_ui_press(up ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
                }
            } else {
                /* the cursor is written here, as for left and right: a press
                 * handed to the game would be read a frame later, and a
                 * second key in that frame would step from a stale row
                 * (and wrap onto the card) */
                int to = cursor + (up ? -1 : 1);

                if (to != card && to >= 0 && to < n) {
                    *((u8 *)work + SM_CURSOR) = (u8)to;
                    cursor = to;
                    eidos_ui_sound(0x548);
                }
            }
        }
    }
    if (bw_slots_label != NULL) {
        title_slots_label(label, sizeof label);
    }

    /* the layout: two columns on a wide canvas (the logo and the card, the
     * rows), one column otherwise */
    avail = H - ui_bar_h(c) - 12;
    wide = W * 10 >= H * 15 && n > 0 && !stacked;
    title_logo_load();
    if (g_title_logo_have == 1) {
        int x0, y0, x1, y1;

        if (title_logo_bounds(&x0, &y0, &x1, &y1)) {
            logo_w = ui_clamp(W * 26 / 100, 90, 170);
            logo_h = (y1 - y0) * logo_w / (x1 - x0);
        }
    }
    tl.logo_w = logo_w;
    tl.logo_h = logo_h;
    if (wide) {
        int total_w = ui_clamp(W * 84 / 100, 380, 600);
        int block_h, gap = 8;

        left_w = total_w * 50 / 100;
        right_w = total_w * 46 / 100;
        left_x = (W - total_w) / 2;
        right_x = left_x + total_w - right_w;
        if (card >= 0 && logo_h > 0 && avail - logo_h - gap >= 128) {
            card_h = ui_clamp(avail - logo_h - gap, 128, 150);
        } else {
            logo_h = 0;
            card_h = card >= 0 ? ui_clamp(avail - 8, 112, 150) : 0;
        }
        block_h = logo_h > 0 ? logo_h + gap + card_h : card_h;
        if (card < 0) {
            /* no save: the rows alone, in the middle, under the logo */
            int tot = nrows * 26 + (nrows - 1) * 5;

            right_w = ui_clamp(W * 42 / 100, 190, 280);
            right_x = (W - right_w) / 2;
            left_x = right_x;
            left_w = right_w;
            logo_h = tl.logo_h;         /* (the card's case above left it out) */
            card_h = tot;
            top = y = logo_over(avail, tot, &logo_w, &logo_h, &logo_y, 90);
        } else {
            top = 6 + (avail - block_h) / 2;
            logo_y = top;
            y = top + (logo_h > 0 ? logo_h + gap : 0);        /* the card's top */
        }
        rows_h = card_h;
        row_h = nrows > 0 ? ui_clamp((rows_h - (nrows - 1) * 5) / nrows, 20, 34) : 26;
        logo_x = left_x + (left_w - logo_w) / 2;
        rows_y = y + (rows_h - (nrows * row_h + (nrows - 1) * 5)) / 2;
    } else {
        int tot, gap = 4;

        left_w = right_w = ui_clamp(W * 60 / 100, 250, 340);
        left_x = right_x = (W - left_w) / 2;
        row_h = 26;
        card_h = card >= 0 ? 92 : 0;
        for (;;) {
            tot = (card >= 0 ? card_h + gap : 0) + nrows * (row_h + 3);
            if (tot <= avail || (row_h <= 20 && card_h <= 74)) {
                break;
            }
            if (row_h > 20) {
                row_h -= 2;
            } else {
                card_h -= 4;
            }
        }
        {
            /* Where the logo goes, in this order: over the column at its
             * full size; beside the column's head, in the room at the left
             * (a save's card and its rows fill the height), when that room
             * is 100 wide; over the column made narrower, down to 90;
             * beside it down to 70; nowhere. */
            int lw = logo_w, lh = logo_h, sl = ui_safe_left(c);
            int side = left_x - sl - 16 < logo_w ? left_x - sl - 16 : logo_w;
            int beside = 0;

            top = logo_over(avail, tot, &lw, &lh, &logo_y, logo_w);
            if (lh == 0 && logo_h > 0) {
                if (side >= 100) {
                    beside = 1;
                } else {
                    lw = logo_w;
                    lh = logo_h;
                    top = logo_over(avail, tot, &lw, &lh, &logo_y, 90);
                    beside = lh == 0 && side >= 70;
                }
            }
            if (lh > 0) {
                logo_w = lw;
                logo_h = lh;
                logo_x = (W - logo_w) / 2;
            } else if (beside) {
                int head = card >= 0 ? card_h : tot;

                logo_h = logo_h * side / logo_w;
                logo_w = side;
                /* in the middle of that room, but no farther than 24 from
                 * the column (a very wide window has room for five logos) */
                logo_x = sl + (left_x - sl - logo_w) / 2;
                if (logo_x < left_x - 24 - logo_w) {
                    logo_x = left_x - 24 - logo_w;
                }
                logo_y = top + (head - logo_h) / 2;
                logo_y = logo_y < 6 ? 6 : logo_y;
            } else {
                logo_h = 0;
            }
        }
        y = top;
        rows_y = y + (card >= 0 ? card_h + gap : 0);
        rows_h = 0;
    }
    (void)rows_h;

    /* the places, then the theme's own */
    {
        int ry = rows_y, j = 0;

        if (logo_h > 0) {
            logo_clear_flags(c, W, H, &logo_x, &logo_y, &logo_w, &logo_h);
            tl.logo.x = logo_x;
            tl.logo.y = logo_y;
            tl.logo.w = logo_w;
            tl.logo.h = logo_h;
        }
        tl.card.x = left_x;
        tl.card.y = y;
        tl.card.w = left_w;
        tl.card.h = card_h;
        for (i = 0; i < n; i++) {
            if (kinds[i] == 0) {
                continue;
            }
            tl.row[j].x = right_x;
            tl.row[j].y = ry;
            tl.row[j].w = right_w;
            tl.row[j].h = row_h;
            j++;
            ry += row_h + (wide ? 5 : 3);
        }
        {
            int jj = 0;

            for (i = 0; i < n && jj < 8; i++) {
                if (kinds[i] != 0) {
                    tl.label[jj++] = kind_label(kinds[i], hook, settings_row);
                }
            }
        }
        if (theme->title_menu_layout != NULL && W * 10 >= H * 15) {
            theme->title_menu_layout(&tl, 1);
        }
        if (theme->title_menu_backdrop != NULL) {
            theme->title_menu_backdrop(c, &tl);
        }
        if (tl.logo.w > 0) {
            title_logo_draw(c, tl.logo.x, tl.logo.y, tl.logo.w, 255);
        }
    }

    /* the card */
    if (card >= 0) {
        EidosUiRect r;
        int st, act;

        EidosUiRect sv;
        int sv_st = 0;

        r = tl.card;
        /* the SAVES tab beside the card's title (a standalone game): the
         * player's figure may rise over the header's right end */
        sv.w = ui_text_w(ui_tr("SAVES"), UI_FONT_SMALL) + 16;
        sv.h = 14;
        sv.x = r.x + 10 + ui_text_w(ui_tr("CONTINUE"), UI_FONT_LARGE) + 10;
        sv.y = r.y + 4;
        if (saves_on()) {
            sv_st = eidos_ui_hit(sv);
        }
        st = eidos_ui_hit(r);
        hover_card = (st & EIDOS_UI_HOVER) != 0 && !(sv_st & EIDOS_UI_HOVER);
        if ((st & EIDOS_UI_CLICK) && !(sv_st & EIDOS_UI_CLICK)) {
            title_request(card, ACT_A);
        }
        g_title_card_lr = stacked || across || !wide;
        act = title_card_draw(c, tl.card.x, tl.card.y, tl.card.w, tl.card.h, info, card == cursor, hover_card,
                        label, slots, in);
        if (act >= 0) {
            title_request(card, act);
        }
        if (saves_on()) {
            (void)ui_tab(c, sv.x, sv.y, ui_tr("SAVES"), (sv_st & EIDOS_UI_HOVER) != 0, UI_CYAN, UI_CYAN2);
            if ((sv_st & EIDOS_UI_CLICK) && state == SM_STATE_SELECT && g_title_sv_cool == 0 && eidos_ui_try_state() == 0) {
                title_saves_show();
            }
        }
    }

    /* the other rows */
    {
        int j = 0;

        for (i = 0; i < n; i++) {
            EidosUiRect r;
            int st;

            if (kinds[i] == 0) {
                continue;
            }
            r = tl.row[j++];
            st = eidos_ui_hit(r);
            if (st & EIDOS_UI_CLICK) {
                title_request(i, ACT_A);
            }
            if (theme->title_menu_row != NULL) {
                theme->title_menu_row(c, r.x, r.y, r.w, r.h, ui_tr(kind_label(kinds[i], hook, settings_row)),
                                      i == cursor && eidos_ui_keys_lit(), (st & EIDOS_UI_HOVER) != 0);
            } else {
                title_row_draw(c, r.x, r.y, r.w, r.h, ui_tr(kind_label(kinds[i], hook, settings_row)),
                         i == cursor && eidos_ui_keys_lit(), (st & EIDOS_UI_HOVER) != 0);
            }
        }
    }

    /* the wheel moves the game's cursor; a right click is B */
    if (state == SM_STATE_SELECT && g_title_target < 0) {
        int wh = eidos_ui_wheel(all);

        if (wh != 0) {
            int t = ui_clamp(cursor - (wh > 0 ? 1 : -1), 0, n - 1);

            if (t != cursor) {
                title_request(t, -1);
            }
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
    }

    /* carry a click out: one press per game step, only while the menu waits
     * for input */
    if (g_title_wait > 0) {
        g_title_wait--;
    }
    if (g_title_target >= 0) {
        g_title_age++;
        if (g_title_age > 240 || g_title_target >= n) {
            g_title_target = -1;
        } else if (state == SM_STATE_SELECT && g_title_wait == 0) {
            if (cursor != g_title_target) {
                /* the cursor goes straight to the row, as the keys above do:
                 * a press per row would play the cursor sound for each row
                 * passed */
                *((u8 *)work + SM_CURSOR) = (u8)g_title_target;
                if (g_title_act < 0) {
                    eidos_ui_sound(0x548);  /* the wheel's one step */
                }
                g_title_wait = 2;
            } else {
                if (g_title_act == ACT_A) {
                    eidos_ui_press(BW_KEY_A, 2);
                } else if (g_title_act == ACT_LEFT) {
                    eidos_ui_press(BW_KEY_LEFT, 1);
                } else if (g_title_act == ACT_RIGHT) {
                    eidos_ui_press(BW_KEY_RIGHT, 1);
                }
                g_title_target = -1;
                g_title_wait = 10;
            }
        }
    }

    {
        /* the flag of the interface's style, and its key in the bar */
        const char *const *base = slots > 1 && card >= 0 ? (stacked || across || !wide ? hints_slots_lr : hints_slots)
                                                          : hints_one;
        const u32 *bk = slots > 1 && card >= 0 ? keys_slots : keys_one;
        int bn = slots > 1 && card >= 0 ? 3 : 2, j;
        const char *hp[14];
        u32 hk[7];
        EidosUiRect fr;
        int hn;

        fr.w = STYLE_FLAG_W;
        fr.h = STYLE_FLAG_H;
        fr.x = W - fr.w - 10 - c->safe_r;
        fr.y = 0;
        j = eidos_ui_hit(fr);
        (void)title_style_flag(c, W, (j & EIDOS_UI_HOVER) != 0);
        if ((j & EIDOS_UI_CLICK) && state == SM_STATE_SELECT && g_title_style_cool == 0 && eidos_ui_try_state() == 0) {
            title_style_show();
            g_title_style_before = title_style_now();
            eidos_ui_sound(0x54C);
            eidos_ui_crossfade();
        }
        for (j = 0; j < bn; j++) {
            hp[2 * j] = base[2 * j];
            hp[2 * j + 1] = base[2 * j + 1];
            hk[j] = bk[j];
        }
        hp[2 * bn] = "SELECT";
        hp[2 * bn + 1] = "Style";
        hk[bn] = BW_KEY_SELECT;
        hn = bn + 1;
        if (ver_on()) {
            /* the other version's flag, between the two, and its key */
            EidosUiRect vr = ver_flag_box(c, W, H);

            j = eidos_ui_hit(vr);
            (void)title_ver_flag(c, W, H, (j & EIDOS_UI_HOVER) != 0);
            if ((j & EIDOS_UI_CLICK) && state == SM_STATE_SELECT && g_title_ver_cool == 0 && eidos_ui_try_state() == 0) {
                title_ver_press();
            }
            hp[2 * hn] = "X";
            hp[2 * hn + 1] = "Version";
            hk[hn] = BW_KEY_X;
            hn++;
        }
        if (mods_on()) {
            /* the mod manager's flag, at the other corner, and its key */
            u32 mi[MODS_MAX];
            int on = 0;
            EidosUiRect mr;

            (void)title_mods_listed(mi, &on);
            mr.w = STYLE_FLAG_W;
            mr.h = STYLE_FLAG_H;
            mr.x = 24 + c->safe_l;
            mr.y = 0;
            j = eidos_ui_hit(mr);
            (void)title_mods_flag(c, (j & EIDOS_UI_HOVER) != 0, on);
            if ((j & EIDOS_UI_CLICK) && state == SM_STATE_SELECT && g_title_mods_cool == 0 && eidos_ui_try_state() == 0) {
                title_mods_show();
            }
            hp[2 * hn] = "Y";
            hp[2 * hn + 1] = "Mods";
            hk[hn] = BW_KEY_Y;
            hn++;
        }
        if (saves_on()) {
            /* the SAVES window's key (the tab on the card, or with no save the key alone) */
            hp[2 * hn] = "R";
            hp[2 * hn + 1] = "Saves";
            hk[hn] = BW_KEY_R;
            hn++;
        }
        ui_hints(c, H - ui_bar_h(c), W, hp, hn, hk);
    }
    dbg = getenv("EIDOS_TITLE_DEBUG");
    if (dbg != NULL && (in->frame % 30) == 0) {
        fprintf(stderr, "menu: frame %u state %d cursor %d n %d card %d target %d\n", in->frame,
                state, cursor, n, card, g_title_target);
    }
}

const EidosUiRecipe title_recipe_menu = {
    "title_menu", menu_match, menu_run, menu_reset, 0
};

/*
 * engine/ui/title/menu.c -- the title menu: the saves' cards and its rows.
 */

#include "title.h"
#include "../theme_pages.h"
#include "style_plain.h"

extern void  *SYSTEM_DATA_GetPlayTime(void *save) TT_WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) TT_WEAK;
extern u32    MYSTATUS_GetSex(const void *status) TT_WEAK;
extern u16    PLAYTIME_GetHours(const void *t) TT_WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) TT_WEAK;
extern u32    MISC_CountBadges(void *misc) TT_WEAK;
extern void  *ZUKAN_SAVE_GetBlock(void *save) TT_WEAK;
extern u32    ZUKAN_SAVE_CountSeen(void *zukan, u32 heap) TT_WEAK;
extern u32    ZONEDATA_CheckEventFlag(void *ev, s32 flag) TT_WEAK;
extern void  *PLAYER_LOCATION_GetData(void *save) TT_WEAK;
extern void  *PLAYER_LOCATION_GetLocationA(void *data) TT_WEAK;
extern void   PLAYER_LOCATION_CopyRecord(void *save, void *record) TT_WEAK;
extern u32    PLAYTIME_GetStampYear(const void *t) TT_WEAK;
extern u32    PLAYTIME_GetStampMonth(const void *t) TT_WEAK;
extern u32    PLAYTIME_GetStampDay(const void *t) TT_WEAK;
extern u32    PLAYTIME_GetStampHour(const void *t) TT_WEAK;
extern u32    PLAYTIME_GetStampMinute(const void *t) TT_WEAK;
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

/* Black and White's list ends at kind 8. The sequel binding uses kind 9. */
#define TITLE_ROW_NONE 8

/* Labels of the game's own row kinds (StartMenuWork.rowIds). */
static const char *kind_label(int kind, int hook)
{
    switch (kind) {
    case 0: return "CONTINUE";
    case 1: return "NEW GAME";
    case 2: return "MYSTERY GIFT";
    case 3: return "BATTLE COMPETITION";
    case 4: return "GAME SYNC SETTINGS";
    case 5: return hook ? "SETTINGS" : "NINTENDO WFC SETTINGS";
    case 6: return hook ? "MULTIPLAYER" : "MIC TEST";
    case 7: return "RELOCATOR";
    default: return "";
    }
}

SaveInfo g_title_info;
static char g_info_key[32];
static u32 g_info_frame;
static void *g_info_work;

/* The event flag that says the place of the save is where the player goes next (STARTMENU_PrintSaveInfo). */
#define FLAG_NEXT_PLACE 0x966

/* The zone the save's card names, as the game chooses it. */
static int save_zone(void *save, void *ev)
{
    u32 record[16];                 /* LocationRecord, 0x1C bytes: the zone comes first */

    if (ev == NULL || ZONEDATA_CheckEventFlag == NULL || PLAYER_LOCATION_CopyRecord == NULL
        || PLAYER_LOCATION_GetData == NULL || PLAYER_LOCATION_GetLocationA == NULL) {
        return -1;
    }
    if (ZONEDATA_CheckEventFlag(ev, FLAG_NEXT_PLACE) == 1u) {
        return rd16(PLAYER_LOCATION_GetLocationA(PLAYER_LOCATION_GetData(save)), 4);
    }
    PLAYER_LOCATION_CopyRecord(save, record);
    return rd16(record, 0);
}

static void info_read(void *work)
{
    void *save = rdp(work, SM_SAVE), *player = rdp(work, SM_PLAYER);
    void *misc = rdp(work, SM_UNLOCK), *ev = rdp(work, SM_EVENT);
    SaveInfo *s = &g_title_info;
    const u16 *nm;
    void *t, *party;
    u32 i, n;

    memset(s, 0, sizeof *s);
    s->zone = -1;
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
            if (PLAYTIME_GetStampYear != NULL && PLAYTIME_GetStampMonth != NULL && PLAYTIME_GetStampDay != NULL
                && PLAYTIME_GetStampHour != NULL && PLAYTIME_GetStampMinute != NULL) {
                s->saved[0] = (int)PLAYTIME_GetStampMonth(t);
                s->saved[1] = (int)PLAYTIME_GetStampDay(t);
                s->saved[2] = (int)PLAYTIME_GetStampYear(t);
                s->saved[3] = (int)PLAYTIME_GetStampHour(t);
                s->saved[4] = (int)PLAYTIME_GetStampMinute(t);
            }
        }
    }
    s->zone = save_zone(save, ev);
    s->nkey = title_keys_read != NULL ? title_keys_read(work, s->key) : 0;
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
                s->mon[i].gender = (u8)POKE_TOOL_GetPartyValue(pp, 0x6E, 0);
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
    static u32 last;
    const u32 now = bw_input_frame_number();
    const int slot = bw_slots_current != NULL ? bw_slots_current() : 0;
    const int hid = bw_slots_current_hidden != NULL ? bw_slots_current_hidden() : 0;

    if (eidos_ui_keys_seen(&last) != 0u) {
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

/* The card's facts, read again when the save slot or the menu changes or the menu starts (menu_run), and only
 * while the menu waits for input: its heap is alive then. */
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
    if (g_title_style_open && style_cards_there()) {
        eidos_ui_want_fine();           /* (the pages on the cards are small: at the window's own pixels) */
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
    EidosUiRect f[4];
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
    if (title_upd_on()) {
        f[nf++] = title_upd_box(c, W, H);
    }
    for (i = 0; i < nf; i++) {
        const int below = f[i].y + f[i].h + 2;

        if (f[i].y < H / 2 && *y < below && *x < f[i].x + f[i].w && *x + *w > f[i].x && foot - below > 0) {
            int nh = foot - below;

            *w = *w * nh / *h;
            *h = nh;
            *y = below;
            *x = mid - *w / 2;
        }
    }
}

static const char *const hints_one[] = { "A", "Choose", "B", "Back" };
static const char *const hints_slots[] = { "A", "Choose", "\xE2\x86\x91\xE2\x86\x93", "Save",
                                           "B", "Back" };
static const char *const hints_slots_lr[] = { "A", "Choose", "\xE2\x86\x90\xE2\x86\x92", "Save",
                                              "B", "Back" };
static const char *const hints_ask[] = { "A", "Confirm", "B", "Cancel" };
static const u32 keys_one[] = { BW_KEY_A, BW_KEY_B };
static const u32 keys_slots[] = { BW_KEY_A, BW_KEY_RIGHT, BW_KEY_B };

/* One frame of the title menu: the game's rows as read, and where everything goes. */
typedef struct {
    EidosUiCtx *c;
    EidosUiView *view;
    const EidosUiFrame *in;
    TtProc *p;
    const void *work;                   /* the game's own menu (StartMenuWork) */
    int kinds[TITLE_MENU_MAX_ROWS];     /* its rows, by kind */
    int n;                              /* how many */
    int cursor;                         /* the row the game's cursor is on */
    int state;                          /* what the menu is doing (SM_STATE) */
    int card;                           /* the row that is the save's card, or -1 */
    int nrows;                          /* the rows without it */
    int slots;                          /* how many saves */
    int wide;                           /* two columns */
    int W, H, hook, top, avail, row_h, card_h, left_x, left_w, right_x, right_w, y, logo_h, logo_w, logo_y;
    const SaveInfo *info;               /* the save's */
    int rows_y, rows_h;
    EidosUiRect all;                    /* the screen over the bar */
    char *dbg;
    UiTitleMenuLayout tl;               /* the places, as the style may change them */
    const UiThemeOps *theme;
    int stacked;                        /* the style's: the card over the rows */
    int across;                         /* the style's: so many rows side by side */
    char label[24];
    int logo_x;
    const TitleWay *way;                /* NULL: the menu stands */
} MenuFrame;

static void keys_across(MenuFrame *mf)
{
    const void *work = mf->work;
    const int n = mf->n, state = mf->state, card = mf->card, nrows = mf->nrows, slots = mf->slots;
    const int across = mf->across;
    /* the rows side by side under the card: left and right move among
     * them (on the card they choose the save, the game's own keys), up
     * and down go between the card and the rows */
    static int last_row = -1;
    u32 k = state == SM_STATE_SELECT ? eidos_ui_keys_pressed() : 0;
    int to = mf->cursor;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (mf->cursor != card) {
        last_row = mf->cursor;
    }
    if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        /* a row's place among the rows, the card apart */
        int j = mf->cursor - (card >= 0 && mf->cursor > card ? 1 : 0);

        if (card >= 0 && mf->cursor == card && (k & BW_KEY_DOWN)) {
            to = last_row >= 0 && last_row < n && last_row != card ? last_row : (card == 0 ? 1 : 0);
        } else if (mf->cursor != card && (k & BW_KEY_UP)) {
            if (j >= across) {
                j -= across;                /* the row of chips above */
                to = j + (card >= 0 && j >= card ? 1 : 0);
            } else if (card >= 0) {
                to = card;
            }
        } else if (mf->cursor != card && (k & BW_KEY_DOWN) && j + across < nrows) {
            j += across;
            to = j + (card >= 0 && j >= card ? 1 : 0);
        }
    } else if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        int d = (k & BW_KEY_LEFT) ? -1 : 1;

        if (mf->cursor == card) {
            if (slots > 1) {
                eidos_ui_press(d < 0 ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
            }
        } else {
            to = mf->cursor + d;
            if (to == card) {
                to += d;
            }
        }
    }
    if (to >= 0 && to < n && to != mf->cursor) {
        *((u8 *)work + SM_CURSOR) = (u8)to;
        mf->cursor = to;
        eidos_ui_sound(0x548);  /* the menu's cursor sound */
    }
}

static void keys_columns(MenuFrame *mf)
{
    const void *work = mf->work;
    const int n = mf->n, state = mf->state, card = mf->card, slots = mf->slots;
    static int last_row = -1;
    /* the arrows are the interface's in every state of the menu (a key
     * that reached the game while it scrolls would cross columns); they
     * act only while it waits for a choice */
    u32 k = state == SM_STATE_SELECT ? eidos_ui_keys_pressed() : 0;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (mf->cursor != card) {
        last_row = mf->cursor;
    }
    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        int to = card;

        if (mf->cursor == card) {
            to = last_row >= 0 && last_row < n && last_row != card ? last_row
                                                                     : (card == 0 ? 1 : 0);
        }
        if (to >= 0 && to < n && to != mf->cursor) {
            *((u8 *)work + SM_CURSOR) = (u8)to;
            mf->cursor = to;
            eidos_ui_sound(0x548);  /* the menu's cursor sound */
        }
    } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        int up = (k & BW_KEY_UP) != 0;

        if (mf->cursor == card) {
            if (slots > 1) {
                eidos_ui_press(up ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
            }
        } else {
            /* the cursor is written here, as for left and right: a press
             * handed to the game would be read a frame later, and a
             * second key in that frame would step from a stale row
             * (and wrap onto the card) */
            int to = mf->cursor + (up ? -1 : 1);

            if (to != card && to >= 0 && to < n) {
                *((u8 *)work + SM_CURSOR) = (u8)to;
                mf->cursor = to;
                eidos_ui_sound(0x548);
            }
        }
    }
}

/* Two columns: the logo over the card, the rows. */
static void layout_columns(MenuFrame *mf)
{
    const int W = mf->W, card = mf->card, nrows = mf->nrows, avail = mf->avail;
    int total_w = ui_clamp(W * 84 / 100, 380, 600);
    int block_h, gap = 8;

    mf->left_w = total_w * 50 / 100;
    mf->right_w = total_w * 46 / 100;
    mf->left_x = (W - total_w) / 2;
    mf->right_x = mf->left_x + total_w - mf->right_w;
    if (card >= 0 && mf->logo_h > 0 && avail - mf->logo_h - gap >= 128) {
        mf->card_h = ui_clamp(avail - mf->logo_h - gap, 128, 150);
    } else {
        mf->logo_h = 0;
        mf->card_h = card >= 0 ? ui_clamp(avail - 8, 112, 150) : 0;
    }
    block_h = mf->logo_h > 0 ? mf->logo_h + gap + mf->card_h : mf->card_h;
    if (card < 0) {
        /* no save: the rows alone, in the middle, under the logo */
        int tot = nrows * 26 + (nrows - 1) * 5;

        mf->right_w = ui_clamp(W * 42 / 100, 190, 280);
        mf->right_x = (W - mf->right_w) / 2;
        mf->left_x = mf->right_x;
        mf->left_w = mf->right_w;
        mf->logo_h = mf->tl.logo_h;         /* (the card's case above left it out) */
        mf->card_h = tot;
        mf->top = mf->y = logo_over(avail, tot, &mf->logo_w, &mf->logo_h, &mf->logo_y, 90);
    } else {
        mf->top = 6 + (avail - block_h) / 2;
        mf->logo_y = mf->top;
        mf->y = mf->top + (mf->logo_h > 0 ? mf->logo_h + gap : 0);        /* the card's top */
    }
    mf->rows_h = mf->card_h;
    mf->row_h = nrows > 0 ? ui_clamp((mf->rows_h - (nrows - 1) * 5) / nrows, 20, 34) : 26;
    mf->logo_x = mf->left_x + (mf->left_w - mf->logo_w) / 2;
    mf->rows_y = mf->y + (mf->rows_h - (nrows * mf->row_h + (nrows - 1) * 5)) / 2;
}

/* One column. */
static void layout_one(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int W = mf->W, card = mf->card, nrows = mf->nrows, avail = mf->avail;
    int tot, gap = 4;

    mf->left_w = mf->right_w = ui_clamp(W * 60 / 100, 250, 340);
    mf->left_x = mf->right_x = (W - mf->left_w) / 2;
    mf->row_h = 26;
    mf->card_h = card >= 0 ? 92 : 0;
    for (;;) {
        tot = (card >= 0 ? mf->card_h + gap : 0) + nrows * (mf->row_h + 3);
        if (tot <= avail || (mf->row_h <= 20 && mf->card_h <= 74)) {
            break;
        }
        if (mf->row_h > 20) {
            mf->row_h -= 2;
        } else {
            mf->card_h -= 4;
        }
    }
    {
        /* Where the logo goes, in this order: over the column at its
         * full size; beside the column's head, in the room at the left
         * (a save's card and its rows fill the height), when that room
         * is 100 wide; over the column made narrower, down to 90;
         * beside it down to 70; nowhere. */
        int lw = mf->logo_w, lh = mf->logo_h, sl = ui_safe_left(c);
        int side = mf->left_x - sl - 16 < mf->logo_w ? mf->left_x - sl - 16 : mf->logo_w;
        int beside = 0;

        mf->top = logo_over(avail, tot, &lw, &lh, &mf->logo_y, mf->logo_w);
        if (lh == 0 && mf->logo_h > 0) {
            if (side >= 100) {
                beside = 1;
            } else {
                lw = mf->logo_w;
                lh = mf->logo_h;
                mf->top = logo_over(avail, tot, &lw, &lh, &mf->logo_y, 90);
                beside = lh == 0 && side >= 70;
            }
        }
        if (lh > 0) {
            mf->logo_w = lw;
            mf->logo_h = lh;
            mf->logo_x = (W - mf->logo_w) / 2;
        } else if (beside) {
            int head = card >= 0 ? mf->card_h : tot;

            mf->logo_h = mf->logo_h * side / mf->logo_w;
            mf->logo_w = side;
            /* in the middle of that room, but no farther than 24 from
             * the column (a very wide window has room for five logos) */
            mf->logo_x = sl + (mf->left_x - sl - mf->logo_w) / 2;
            if (mf->logo_x < mf->left_x - 24 - mf->logo_w) {
                mf->logo_x = mf->left_x - 24 - mf->logo_w;
            }
            mf->logo_y = mf->top + (head - mf->logo_h) / 2;
            mf->logo_y = mf->logo_y < 6 ? 6 : mf->logo_y;
        } else {
            mf->logo_h = 0;
        }
    }
    mf->y = mf->top;
    mf->rows_y = mf->y + (card >= 0 ? mf->card_h + gap : 0);
    mf->rows_h = 0;
}

/* A style's own question leaves the title's scene in sight, also in an upright window, whose menu has no page of the
 * style and covers it. */
static void scene_behind_ask(EidosUiView *view)
{
    if (ui_ask_styled() && title_scene_behind()) {
        view->black_world = 0;
    }
}

/* The windows that stand in the menu's place: 1 while one is up. */
static int menu_windows(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    EidosUiView *view = mf->view;
    const EidosUiFrame *in = mf->in;
    const int W = mf->W, H = mf->H;
    const void *work = mf->work;
    const int state = mf->state;

    if (!g_title_mods_open && !g_title_sv_open && title_style_screen(c, view, in, W, H, state == SM_STATE_SELECT, state <= SM_STATE_SELECT)) {
        return 1;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_prep_screen(c, in, W, H, state == SM_STATE_SELECT, state <= SM_STATE_SELECT)) {
        scene_behind_ask(view);
        return 1;
    }
    if (!g_title_style_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_mods_screen(c, view, in, W, H, state == SM_STATE_SELECT)) {
        return 1;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_sv_open && eidos_ui_try_state() == 0
        && title_ver_screen(c, view, in, W, H, state == SM_STATE_SELECT)) {
        scene_behind_ask(view);
        return 1;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_sv_open && !g_title_ver_open
        && eidos_ui_try_state() == 0 && title_upd_screen(c, in, W, H, state == SM_STATE_SELECT)) {
        scene_behind_ask(view);
        return 1;
    }
    if (!g_title_style_open && !g_title_mods_open && !g_title_ver_open && eidos_ui_try_state() == 0
        && title_saves_screen(c, view, in, W, H, state == SM_STATE_SELECT, work, state)) {
        return 1;
    }
    return 0;
}

static int menu_question(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const EidosUiFrame *in = mf->in;
    const int W = mf->W, H = mf->H;
    const void *work = mf->work;
    const int state = mf->state;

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
        ui_fill(c, 0, 0, W, H, 0x000000u, title_dim(150));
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
        return 1;
    }
    return 0;
}

/* The game's rows, and what the style makes of them. */
static void menu_read(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const EidosUiFrame *in = mf->in;
    const int W = mf->W, H = mf->H;
    const void *work = mf->work;
    const int state = mf->state;
    const UiThemeOps *theme = mf->theme;
    int i;

    mf->n = title_menu_rows(work, mf->kinds);
    mf->cursor = rd8(work, SM_CURSOR);
    mf->hook = bw_mod_title_settings_on != NULL && bw_mod_title_settings_on();
    for (i = 0; i < mf->n; i++) {
        if (mf->kinds[i] == 0) {
            mf->card = i;
        }
    }
    mf->nrows = mf->n - (mf->card >= 0 ? 1 : 0);
    if (mf->card >= 0) {
        mf->info = title_info_get((void *)work, in, state);
    }
    mf->slots = title_slot_count();
    memset(&mf->tl, 0, sizeof mf->tl);
    mf->tl.w = W;
    mf->tl.h = H - ui_bar_h(c);
    mf->tl.n_rows = mf->nrows;
    mf->tl.has_card = mf->card >= 0;
    if (theme->title_menu_layout != NULL && W * 10 >= H * 15) {
        theme->title_menu_layout(&mf->tl, 0);
        mf->stacked = mf->tl.stacked;
        mf->across = mf->stacked ? 0 : mf->tl.across;   /* the rows side by side: this many a row */
    }
}

static void menu_layout(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int W = mf->W, H = mf->H, n = mf->n, stacked = mf->stacked;

    /* the layout: two columns on a wide canvas (the logo and the card, the
     * rows), one column otherwise */
    mf->avail = H - ui_bar_h(c) - 12;
    mf->wide = W * 10 >= H * 15 && n > 0 && !stacked;
    title_logo_load();
    if (g_title_logo_have == 1) {
        int x0, y0, x1, y1;

        if (title_logo_bounds(&x0, &y0, &x1, &y1)) {
            mf->logo_w = ui_clamp(W * 26 / 100, 90, 170);
            mf->logo_h = (y1 - y0) * mf->logo_w / (x1 - x0);
        }
    }
    mf->tl.logo_w = mf->logo_w;
    mf->tl.logo_h = mf->logo_h;
    if (mf->wide) {
        layout_columns(mf);
    } else {
        layout_one(mf);
    }
    (void)mf->rows_h;
}

static void menu_places(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int W = mf->W, H = mf->H, n = mf->n, hook = mf->hook, wide = mf->wide;
    const int row_h = mf->row_h, card_h = mf->card_h, left_x = mf->left_x, left_w = mf->left_w;
    const int right_x = mf->right_x, right_w = mf->right_w, y = mf->y, rows_y = mf->rows_y;
    const UiThemeOps *theme = mf->theme;
    int i;
    /* the places, then the theme's own */
    int ry = rows_y, j = 0;

    if (mf->logo_h > 0) {
        logo_clear_flags(c, W, H, &mf->logo_x, &mf->logo_y, &mf->logo_w, &mf->logo_h);
        mf->tl.logo.x = mf->logo_x;
        mf->tl.logo.y = mf->logo_y;
        mf->tl.logo.w = mf->logo_w;
        mf->tl.logo.h = mf->logo_h;
    }
    mf->tl.card.x = left_x;
    mf->tl.card.y = y;
    mf->tl.card.w = left_w;
    mf->tl.card.h = card_h;
    for (i = 0; i < n; i++) {
        if (mf->kinds[i] == 0) {
            continue;
        }
        mf->tl.row[j].x = right_x;
        mf->tl.row[j].y = ry;
        mf->tl.row[j].w = right_w;
        mf->tl.row[j].h = row_h;
        j++;
        ry += row_h + (wide ? 5 : 3);
    }
    {
        int jj = 0;

        for (i = 0; i < n && jj < 8; i++) {
            if (mf->kinds[i] != 0) {
                mf->tl.label[jj++] = kind_label(mf->kinds[i], hook);
            }
        }
    }
    if (theme->title_menu_layout != NULL && W * 10 >= H * 15) {
        theme->title_menu_layout(&mf->tl, 1);
    }
    if (theme->title_menu_backdrop != NULL) {
        theme->title_menu_backdrop(c, &mf->tl);
    }
    if (mf->tl.logo.w > 0) {
        title_logo_draw(c, mf->tl.logo.x, mf->tl.logo.y, mf->tl.logo.w, 255);
    }
}

static void menu_card(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const EidosUiFrame *in = mf->in;
    const int cursor = mf->cursor, state = mf->state, card = mf->card, slots = mf->slots, wide = mf->wide;
    const SaveInfo *info = mf->info;
    const int stacked = mf->stacked, across = mf->across;
    int hover_card = 0;

    /* the card */
    if (card >= 0) {
        EidosUiRect r;
        int st, act;

        EidosUiRect sv;
        int sv_st = 0;

        r = mf->tl.card;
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
        act = title_card_draw(c, mf->tl.card.x, mf->tl.card.y, mf->tl.card.w, mf->tl.card.h, info, card == cursor, hover_card,
                        mf->label, slots, in);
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
}

static void menu_rows(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int n = mf->n, cursor = mf->cursor, hook = mf->hook;
    const UiThemeOps *theme = mf->theme;
    int i;
    /* the other rows */
    int j = 0;

    for (i = 0; i < n; i++) {
        EidosUiRect r;
        int st;

        if (mf->kinds[i] == 0) {
            continue;
        }
        r = mf->tl.row[j++];
        st = eidos_ui_hit(r);
        if (st & EIDOS_UI_CLICK) {
            title_request(i, ACT_A);
        }
        if (theme->title_menu_row != NULL) {
            theme->title_menu_row(c, r.x, r.y, r.w, r.h, ui_tr(kind_label(mf->kinds[i], hook)),
                                  i == cursor && eidos_ui_keys_lit(), (st & EIDOS_UI_HOVER) != 0);
        } else {
            title_row_draw(c, r.x, r.y, r.w, r.h, ui_tr(kind_label(mf->kinds[i], hook)),
                     i == cursor && eidos_ui_keys_lit(), (st & EIDOS_UI_HOVER) != 0);
        }
    }
}

static void menu_wheel(MenuFrame *mf)
{
    const int n = mf->n, cursor = mf->cursor, state = mf->state;

    /* the wheel moves the game's cursor; a right click is B */
    if (state == SM_STATE_SELECT && g_title_target < 0) {
        int wh = eidos_ui_wheel(mf->all);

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
}

static void menu_carry(MenuFrame *mf)
{
    const void *work = mf->work;
    const int n = mf->n, cursor = mf->cursor, state = mf->state;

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
}

/* Closing the game from its menu (#118), at the bar's right end: START or a click asks, A or a second click does it, and
 * B or three seconds of nothing takes the question back.  The window closes as its own close button closes it.  Not on a
 * phone or a console, whose system closes its programs. */
extern int field_small_button(EidosUiCtx *c, int *x, int y, const char *label, int h, const char *key);
extern void eidos_platform_ask_quit(void) TT_WEAK;
static struct {
    u32 last;           /* the frame the button was last there */
    u32 asked;          /* ... and the question began: 0 not asked */
    u32 quiet;          /* A and B stay from the menu until this frame: the answer's key is not a press of its own */
} g_quit;

int title_quit_asked(void)
{
    return g_quit.asked != 0u;
}

int title_quit_on(void)
{
#ifdef EIDOS_PS4
    return 0;
#else
    return eidos_platform_ask_quit != NULL && getenv("EIDOS_PHONE") == NULL && getenv("EIDOS_CONSOLE") == NULL;
#endif
}

/* The question's clock: 1 while the menu has the button.  START is then its own, `*k`: the keys of this frame. */
static int quit_there(const EidosUiFrame *in, int state, u32 *k)
{
    const u32 now = in->frame != 0u ? in->frame : 1u;

    if (!title_quit_on() || state != SM_STATE_SELECT || eidos_ui_try_state() != 0) {
        g_quit.asked = 0;
        return 0;
    }
    if (now - g_quit.last > 20u) {
        g_quit.asked = 0;               /* (the menu was away) */
    }
    g_quit.last = now;
    if (g_quit.asked != 0u && now - g_quit.asked >= 180u) {
        g_quit.asked = 0;
    }
    *k = eidos_ui_keys_pressed();
    eidos_ui_take_keys(BW_KEY_START);
    return 1;
}

/* What the keys and a click on the button, or on the question's two, do. */
static void quit_answer(const EidosUiFrame *in, u32 k, int yes, int no)
{
    const u32 now = in->frame != 0u ? in->frame : 1u;

    if (g_quit.asked == 0u) {
        if (yes || (k & BW_KEY_START)) {
            g_quit.asked = now;
            eidos_ui_sound(0x54C);
        }
    } else if (no || (k & BW_KEY_B)) {
        g_quit.asked = 0;
        g_quit.quiet = now + 20u;
        eidos_ui_sound(0x551);
    } else if (yes || (k & BW_KEY_A)) {
        g_quit.asked = 0;
        g_quit.quiet = now + 60u;
        eidos_platform_ask_quit();
    }
    if (g_quit.asked != 0u || (s32)(g_quit.quiet - now) > 0) {
        eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);
    }
}

/* For the menu as a theme's page, whose hints press their keys: 1 while it has the button. */
int title_quit_keys(const EidosUiFrame *in, int state)
{
    u32 k;

    if (!quit_there(in, state, &k)) {
        return 0;
    }
    quit_answer(in, k, 0, 0);
    return 1;
}

/* `used`: how far the bar's other keys reach.  The button leaves its key out where it is short of room, and stays away
 * where there is none: START asks all the same. */
static void menu_quit(MenuFrame *mf, int used)
{
    EidosUiCtx *c = mf->c;
    int bh, top = ui_bottom_bar(c, mf->H - ui_bar_h(c), 17, &bh);
    int tx = mf->W - 4 - c->safe_r, by = top + (bh - 17) / 2, yes, no = 0;
    u32 k;

    if (!quit_there(mf->in, mf->state, &k)) {
        return;
    }
    if (g_quit.asked == 0u) {
        const int w = ui_text_w(ui_tr("Quit"), UI_FONT_SMALL) + 12, key = ui_keycap_w("START") + 3;

        yes = tx - w < used ? 0 : field_small_button(c, &tx, by, "Quit", 17, tx - w - key < used ? NULL : "START");
    } else {
        no = field_small_button(c, &tx, by, "Cancel", 17, "B");
        yes = field_small_button(c, &tx, by, "Quit the game?", 17, "A");
    }
    quit_answer(mf->in, k, (yes & EIDOS_UI_CLICK) != 0, (no & EIDOS_UI_CLICK) != 0);
}

static void menu_foot(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int W = mf->W, H = mf->H, state = mf->state, card = mf->card, slots = mf->slots, wide = mf->wide;
    const int stacked = mf->stacked, across = mf->across;
    /* the flag of the interface's style, and its key in the bar */
    const char *const *base = slots > 1 && card >= 0 ? (stacked || across || !wide ? hints_slots_lr : hints_slots)
                                                      : hints_one;
    const u32 *bk = slots > 1 && card >= 0 ? keys_slots : keys_one;
    int bn = slots > 1 && card >= 0 ? 3 : 2, j;
    const char *hp[16];
    u32 hk[8];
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
    if (title_upd_on()) {
        /* a newer eidos: its flag beside the mod manager's, and its key */
        j = eidos_ui_hit(title_upd_box(c, W, H));
        title_upd_flag(c, W, H, (j & EIDOS_UI_HOVER) != 0);
        if ((j & EIDOS_UI_CLICK) && state == SM_STATE_SELECT && eidos_ui_try_state() == 0) {
            title_upd_show();
        }
        hp[2 * hn] = "L";
        hp[2 * hn + 1] = "Update";
        hk[hn] = BW_KEY_L;
        hn++;
    }
    if (saves_on()) {
        /* the SAVES window's key (the tab on the card, or with no save the key alone) */
        hp[2 * hn] = "R";
        hp[2 * hn + 1] = "Saves";
        hk[hn] = BW_KEY_R;
        hn++;
    }
    if (title_quit_asked()) {
        hn = 0;                         /* A and B are the question's */
    }
    {
        int used = 6 + ui_safe_left(c);

        for (j = 0; j < hn; j++) {
            const int kw = ui_keycap_w(hp[2 * j]);

            used += (kw < 13 ? 13 : kw) + 4 + ui_text_w(ui_tr(hp[2 * j + 1]), UI_FONT_SMALL) + 10;
        }
        ui_hints(c, H - ui_bar_h(c), W, hp, hn, hk);
        menu_quit(mf, used);
    }
}

/* The rows one under the other with the card first: LEFT and RIGHT choose the save, the game's own keys. */
static void keys_list(MenuFrame *mf)
{
    const u32 k = mf->state == SM_STATE_SELECT ? eidos_ui_keys_pressed() : 0;
    int to = mf->cursor;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN);
    if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        to += (k & BW_KEY_UP) != 0 ? -1 : 1;
    }
    if (to >= 0 && to < mf->n && to != mf->cursor) {
        *((u8 *)mf->work + SM_CURSOR) = (u8)to;
        mf->cursor = to;
        eidos_ui_sound(0x548);
    }
}

/* What the theme's page is told of the menu. */
static void page_now(MenuFrame *mf, TitleMenuNow *now)
{
    int i;

    if (bw_slots_label != NULL) {
        title_slots_label(mf->label, sizeof mf->label);
    }
    memset(now, 0, sizeof *now);
    now->n = mf->n;
    for (i = 0; i < mf->n; i++) {
        now->kinds[i] = mf->kinds[i];
    }
    now->cursor = mf->cursor;
    now->state = mf->state;
    now->card = mf->card;
    now->info = mf->info;
    now->slots = mf->slots;
    now->slot = mf->label;
    now->in = mf->in;
    now->way = mf->way;
}

static const MenuFrame *g_menu_now;     /* the menu of this frame, for title_menu_card */

/* The menu as it stands (menu_read), over its floor. */
static void menu_draw(MenuFrame *mf)
{
    if (bw_slots_label != NULL) {
        title_slots_label(mf->label, sizeof mf->label);
    }
    menu_layout(mf);
    menu_places(mf);
    menu_card(mf);
    menu_rows(mf);
    menu_foot(mf);
}

int title_menu_card(EidosUiCtx *c)
{
    TitleMenuNow now;
    MenuFrame mf;

    if (!UI_THEME_PAGE(title_menu)) {
        return -1;
    }
    if (g_menu_now == NULL || g_menu_now->state != SM_STATE_SELECT) {
        return 0;
    }
    mf = *g_menu_now;
    mf.c = c;
    mf.W = c->canvas->w;
    mf.H = c->canvas->h;
    mf.way = NULL;                  /* (as it stands, also while the title still turns into the menu) */
    menu_read(&mf);
    if (mf.n == 0 || (mf.card >= 0 && mf.info == NULL)) {
        return 0;
    }
    page_now(&mf, &now);
    now.still = 1;
    title_menu_page(c, &now);
    return 1;
}

/* The same in the plain arrangement or the theme's pieces, without its
 * floor (style_plain.h). */
int title_menu_plain(EidosUiCtx *c)
{
    MenuFrame mf;

    if (g_menu_now == NULL || g_menu_now->state != SM_STATE_SELECT) {
        return 0;
    }
    mf = *g_menu_now;
    mf.c = c;
    mf.way = NULL;
    mf.theme = ui_theme_active();       /* (the card's, not the one the menu itself is in) */
    menu_read(&mf);
    if (mf.n == 0 || (mf.card >= 0 && mf.info == NULL)) {
        return 0;
    }
    menu_draw(&mf);
    return 1;
}

/* The menu as the theme's page. */
static void menu_page(MenuFrame *mf)
{
    TitleMenuNow now;

    menu_read(mf);
    if (title_menu_page_list()) {
        g_title_keys = 0;
        keys_list(mf);
    } else if (mf->card >= 0) {
        g_title_keys = 1;
        keys_columns(mf);
    } else {
        g_title_keys = 0;
        keys_list(mf);
    }
    page_now(mf, &now);
    title_menu_page(mf->c, &now);
    if (mf->way == NULL || !mf->way->back) {
        menu_wheel(mf);
        menu_carry(mf);
    }
}

static void menu_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    MenuFrame mf;
    const int paged = UI_THEME_PAGE(title_menu);
    TitleWay way;
    int on_way, i;

    memset(&mf, 0, sizeof mf);
    mf.c = c;
    mf.view = view;
    mf.in = in;
    mf.W = c->canvas->w;
    mf.H = c->canvas->h;
    mf.card = -1;
    mf.theme = ui_theme_active();
    mf.view->mode = EIDOS_VIEW_WORLD;
    mf.view->zoom = title_zoom(mf.in);
    mf.view->blur = 0;
    mf.view->hide_2d = 1;
    mf.view->black_world = !paged || !title_scene_behind();     /* a page leaves the title's scene in sight */
    title_scene(&mf.p);
    mf.work = mf.p != NULL ? mf.p->work : NULL;
    on_way = title_way(&way, view);
    if (on_way) {
        mf.way = &way;
        mf.view->black_world = 0;
    }
    if (mf.work == NULL || mf.p->seq < 2) {
        g_title_info.ok = 0;        /* the menu starts, maybe in the memory of the one before: after a save, a reset */
        title_way_keys(&way, 0);
        if (on_way) {               /* (the title's last picture stands) */
            int x, y, w;

            title_logo_place(mf.W, &x, &y, &w);
            title_logo_draw(c, x, y, w, 255);
            return;
        }
        title_backdrop(mf.c, mf.W, mf.H, (int)mf.in->frame);
        return;
    }
    mf.state = *(const int *)((const char *)mf.work + SM_STATE);
    title_way_keys(&way, mf.state == SM_STATE_SELECT && !way.back);
    if (way.back && mf.state == SM_STATE_SELECT) {
        mf.state = SM_STATE_READY;  /* it goes: nothing is taken any more */
    }
    mf.all.x = 0;
    mf.all.y = 0;
    mf.all.w = mf.W;
    mf.all.h = mf.H - ui_bar_h(mf.c);
    g_menu_now = &mf;
    i = menu_windows(&mf);
    g_menu_now = NULL;
    if (i) {
        return;
    }
    /* the game's own questions and notices (states 7 to 10): its windows stay
     * visible, only the keys are offered.  CONTINUE passes through them for
     * a frame on its way out: a state counts once it has held, or the
     * game's DS screen would flash in for that frame. */
    {
        static int ask_for;

        ask_for = mf.state >= 7 && mf.state <= 10 ? ask_for + 1 : 0;
        if (ask_for > 0 && ask_for < 4) {
            mf.state = 0;
        }
    }
    if (menu_question(&mf)) {
        return;
    }
    if (paged) {
        menu_page(&mf);
        return;
    }
    title_backdrop(mf.c, mf.W, mf.H, (int)mf.in->frame);
    menu_read(&mf);
    g_title_keys = mf.across ? 2 : mf.card >= 0 && mf.W * 10 >= mf.H * 15 && !mf.stacked ? 1 : 0;
    if (mf.across) {
        keys_across(&mf);
    } else
    /* Two columns, moved like two columns: left and right go between the
     * card and the rows, up and down move inside a column; on the card up
     * and down choose the save (the game's left and right). */
    if (mf.card >= 0 && mf.W * 10 >= mf.H * 15 && !mf.stacked) {
        keys_columns(&mf);
    }
    menu_draw(&mf);
    menu_wheel(&mf);
    menu_carry(&mf);
    mf.dbg = getenv("EIDOS_TITLE_DEBUG");
    if (mf.dbg != NULL && (mf.in->frame % 30) == 0) {
        fprintf(stderr, "menu: frame %u state %d cursor %d n %d card %d target %d\n", mf.in->frame,
                mf.state, mf.cursor, mf.n, mf.card, g_title_target);
    }
}

const EidosUiRecipe title_recipe_menu = {
    "title_menu", menu_match, menu_run, menu_reset, 0
};

/* ---- for the speech (engine/access/front_title.c) ---- */

/* How the arrows move here: 0 as the game does (up and down), 1 two columns
 * (the card, the rows), 2 the rows side by side under the card. */
int g_title_keys;

int title_menu_rows(const void *work, int kinds[TITLE_MENU_MAX_ROWS])
{
    int n;

    for (n = 0; n < TITLE_ROW_NONE; n++) {
        const int kind = rd8(work, SM_ROWS + (u32)n);

        if (kind == TITLE_ROW_NONE) {
            break;
        }
        kinds[n] = kind;
    }
    return n;
}

const char *title_menu_label(int kind)
{
    return ui_tr(kind_label(kind, bw_mod_title_settings_on != NULL && bw_mod_title_settings_on()));
}

/*
 * engine/ui/field/menu.c -- the X menu.
 */

#include "field.h"
#include "../title/style_plain.h"
#include "../key_move.h"

/* The game system's global and the accessors the recipes call. */
extern void *GAME_DATA_GetMyParty(const void *gd) WEAK;
extern u32   POKEPARTY_GetCount(const void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern u32   POKE_TOOL_GetPartyValue(void *pp, u32 paramId, u32 arg) WEAK;
extern const u16 *MYSTATUS_GetName(const void *mystatus) WEAK;

/* ------------------------------------------------------------------ */
/* The menu                                                            */
/* ------------------------------------------------------------------ */

/* The game's slots, as the touch table has them (section 2). */
static const int k_slot_cx[7] = { 64, 192, 64, 192, 64, 192, 236 };
static const int k_slot_cy[7] = { 44, 44, 92, 92, 140, 140, 180 };
/* The buttons' rectangles on the bottom screen (x, y of the top left). */
static const int k_slot_x[6] = { 8, 136, 8, 136, 8, 136 };
static const int k_slot_y[6] = { 24, 24, 72, 72, 120, 120 };

#define ICON_W 30
#define ICON_H 40              /* tall enough for the tallest (the Bag, female) */

typedef struct MenuIcon {
    int ok;
    int w, h;                       /* the cropped picture                  */
    u8 px[ICON_W * ICON_H * 4];     /* RGBA, A 0 around the picture         */
    int lit;                        /* taken while its button was lit       */
} MenuIcon;

static MenuIcon g_icons[8];         /* by button id                         */

/* The button's picture: the game draws it as sprites over the button's
 * plate (a BG), so the bottom screen's OBJ layer alone (objs, from
 * eidos_ui_want_objs) holds just the picture, whatever the plate looks
 * like (a lit button is cyan). */
/* The Pokedex's and the Bag's pictures stand taller than the others and
 * than the button: those are shrunk a little to this height (each output
 * pixel the average of the input pixels it covers, so it stays smooth);
 * the others are left as the game draws them. */
#define ICON_TALL 26

static void icon_shrink(MenuIcon *ic, int th)
{
    static u8 out[ICON_W * ICON_H * 4];
    int tw = (ic->w * th + ic->h / 2) / ic->h, x, y;

    if (tw < 1) {
        tw = 1;
    }
    for (y = 0; y < th; y++) {
        for (x = 0; x < tw; x++) {
            /* the source box of this pixel, in 1/256ths */
            int sx0 = x * ic->w * 256 / tw, sx1 = (x + 1) * ic->w * 256 / tw;
            int sy0 = y * ic->h * 256 / th, sy1 = (y + 1) * ic->h * 256 / th;
            int64_t acc[4] = { 0, 0, 0, 0 }, area = 0;
            int u, v;

            for (v = sy0 / 256; v * 256 < sy1; v++) {
                int wy = (v * 256 + 256 < sy1 ? v * 256 + 256 : sy1) - (v * 256 > sy0 ? v * 256 : sy0);

                for (u = sx0 / 256; u * 256 < sx1; u++) {
                    int wx = (u * 256 + 256 < sx1 ? u * 256 + 256 : sx1) - (u * 256 > sx0 ? u * 256 : sx0);
                    const u8 *p = ic->px + ((size_t)v * (size_t)ic->w + (size_t)u) * 4;
                    int64_t wgt = (int64_t)wx * wy, aw = wgt * p[3];

                    acc[0] += aw * p[0];
                    acc[1] += aw * p[1];
                    acc[2] += aw * p[2];
                    acc[3] += aw;
                    area += wgt;
                }
            }
            {
                u8 *d = out + ((size_t)y * (size_t)tw + (size_t)x) * 4;

                if (acc[3] > 0) {
                    d[0] = (u8)(acc[0] / acc[3]);
                    d[1] = (u8)(acc[1] / acc[3]);
                    d[2] = (u8)(acc[2] / acc[3]);
                    d[3] = (u8)(acc[3] / area);
                } else {
                    d[0] = d[1] = d[2] = d[3] = 0;
                }
            }
        }
    }
    memcpy(ic->px, out, (size_t)tw * (size_t)th * 4);
    ic->w = tw;
    ic->h = th;
}

static void icon_grab(MenuIcon *ic, const u8 *objs, int sx, int sy)
{
    int x, y, x0 = ICON_W, y0 = ICON_H, x1 = -1, y1 = -1;

    if (objs == NULL || sx < 0 || sy < 0 || sx + ICON_W > 256 || sy + ICON_H > 192) {
        return;
    }
    for (y = 0; y < ICON_H; y++) {
        for (x = 0; x < ICON_W; x++) {
            if (objs[((size_t)(sy + y) * 256 + (size_t)(sx + x)) * 4 + 3] != 0) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < x0) {
        return;
    }
    /* the picture alone, trimmed to what the game draws */
    ic->w = x1 - x0 + 1;
    ic->h = y1 - y0 + 1;
    for (y = 0; y < ic->h; y++) {
        memcpy(ic->px + (size_t)y * (size_t)ic->w * 4,
               objs + ((size_t)(sy + y0 + y) * 256 + (size_t)(sx + x0)) * 4, (size_t)ic->w * 4);
    }
    if (ic->h > ICON_TALL) {
        icon_shrink(ic, ICON_TALL);
    }
    ic->ok = 1;
}

/* The button shape: a folder tab at the top left (its right edge slants),
 * then the body.  Row y of the shape, shrunk by `ins` on every side: the
 * span [*x0, *x1), or 0 when the row is outside. */
static int btn_span(int w, int h, int t, int tw, int ins, int y, int *x0, int *x1)
{
    int e;

    if (y < ins || y >= h - ins) {
        return 0;
    }
    *x0 = ins;
    e = tw + (y < t ? y : t) - ins;
    *x1 = e;
    if (y >= t + ins) {
        *x1 = w - ins;
    }
    if (*x1 > w - ins) {
        *x1 = w - ins;
    }
    return *x1 > *x0;
}

/* state: 0 plain, 1 hover, 2 selected. */
static void draw_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                        const MenuIcon *icon, int state)
{
    const int t = 5;
    int tw = w * 42 / 100, r, x0, x1;
    u32 outline, edge, light, dark, spine;

    if (state == 2) {
        outline = UI_CYAN_EDGE;
        edge = UI_INK;
        light = UI_CYAN;
        dark = UI_CYAN2;
        spine = 0x7CF2E6u;
    } else if (state == 1) {
        outline = UI_CYAN2;
        edge = UI_INK;
        light = UI_CYAN;
        dark = UI_CYAN2;
        spine = 0x7CF2E6u;
    } else {
        outline = UI_INK;
        edge = UI_EDGE;
        light = 0x2E2E2Eu;
        dark = 0x151515u;
        spine = UI_EDGE2;
    }
    for (r = 0; r < h; r++) {                       /* the outline          */
        if (btn_span(w, h, t, tw, 0, r, &x0, &x1)) {
            ui_fill(c, x + x0, y + r, x1 - x0, 1, outline, 255);
        }
    }
    for (r = 0; r < h; r++) {                       /* the edge             */
        if (btn_span(w, h, t, tw, 1, r, &x0, &x1)) {
            ui_fill(c, x + x0, y + r, x1 - x0, 1, edge, 255);
        }
    }
    for (r = 0; r < h; r++) {                       /* the face, two tones  */
        int sx;

        if (!btn_span(w, h, t, tw, 2, r, &x0, &x1)) {
            continue;
        }
        sx = w * 40 / 100 + r * 8 / 10;             /* the diagonal         */
        if (sx > x1) {
            sx = x1;
        }
        if (sx < x0) {
            sx = x0;
        }
        if (sx > x0) {
            ui_fill(c, x + x0, y + r, sx - x0, 1, light, 255);
        }
        if (x1 > sx) {
            ui_fill(c, x + sx, y + r, x1 - sx, 1, dark, 255);
        }
        if (sx > x0 && sx < x1) {
            ui_fill(c, x + sx, y + r, 1, 1, spine, 255);
        }
        if (r == 2 && x1 > x0 + 2) {                /* the top highlight    */
            ui_fill(c, x + x0 + 1, y + r, sx - x0 > 2 ? sx - x0 - 1 : 1, 1,
                    state ? 0x9CFFF2u : UI_EDGE2, 255);
        }
    }
    if (icon != NULL && icon->ok) {
        UiImage im;
        int iy = y + (h - icon->h) / 2 + 1;
        EidosUiRect saved;

        im.w = icon->w;
        im.h = icon->h;
        im.rgba = icon->px;
        ui_push(c, 0, 0, &saved);
        /* inside the button: the tall pictures are shrunk to fit it */
        ui_clip(c, x + 3, y + 2, 40, h - 4);
        ui_image(c, x + 6 + (ICON_W - icon->w) / 2, iy, &im, 1);
        ui_pop(c, 0, 0, &saved);
    }
    ui_text(c, x + 6 + ICON_W + 6, y + t + ui_text_y(h - t, UI_FONT_LARGE), label,
            UI_WHITE, state ? (s32)UI_CYAN_EDGE : (s32)UI_EDGE, UI_FONT_LARGE, 1);
}

typedef struct PartyLine {
    char name[40];
    int gender, level, hp, maxhp, species, form, egg;
    int status, held;           /* for a theme's page (theme_pages.h's UiPageMon) */
} PartyLine;

/* The game's condition number (1 paralysis, 2 sleep, 3 freeze, 4 burn, 5
 * poison, 6 bad poison) as the interface counts them. */
static int status_shown(u32 s, int hp)
{
    static const signed char kit[7] = { UI_NO_VALUE, 1, 3, 4, 2, 0, 0 };

    return hp == 0 ? 5 : s < 7u ? kit[s] : UI_NO_VALUE;
}

static int read_party(const FieldNow *f, PartyLine *out, int max)
{
    void *party;
    u32 i, n;
    u8 *gd;
    int k = 0;

    if (GAME_DATA_GetMyParty == NULL || POKEPARTY_GetCount == NULL ||
        POKEPARTY_GetMember == NULL || POKE_TOOL_GetPartyValue == NULL) {
        return 0;
    }
    gd = rdp(f->gs, 0x1C);
    if (gd == NULL) {
        return 0;
    }
    party = GAME_DATA_GetMyParty(gd);
    if (party == NULL) {
        return 0;
    }
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < n && k < max; i++) {
        void *pp = POKEPARTY_GetMember(party, i);
        u16 nick[48];
        PartyLine *l = &out[k];

        if (pp == NULL) {
            continue;
        }
        memset(nick, 0xFF, sizeof(nick));
        (void)POKE_TOOL_GetPartyValue(pp, P_NICKNAME, (u32)(uintptr_t)nick);
        (void)ui_utf8(nick, 48, l->name, (int)sizeof(l->name), UI_TEXT_LINES);
        l->egg = POKE_TOOL_GetPartyValue(pp, P_IS_EGG, 0) != 0;
        l->species = (int)POKE_TOOL_GetPartyValue(pp, P_SPECIES, 0);
        l->form = (int)POKE_TOOL_GetPartyValue(pp, P_FORM, 0);
        l->gender = (int)POKE_TOOL_GetPartyValue(pp, P_GENDER, 0);
        l->level = (int)POKE_TOOL_GetPartyValue(pp, P_LEVEL, 0);
        l->hp = (int)POKE_TOOL_GetPartyValue(pp, P_HP, 0);
        l->maxhp = (int)POKE_TOOL_GetPartyValue(pp, P_MAX_HP, 0);
        l->status = status_shown(POKE_TOOL_GetPartyValue(pp, P_STATUS, 0), l->hp);
        l->held = ui_held_kind(POKE_TOOL_GetPartyValue(pp, P_ITEM, 0));
        if (l->name[0] == '\0') {
            snprintf(l->name, sizeof(l->name), "?");
        }
        k++;
    }
    return k;
}

static int menu_match(void)
{
    FieldNow f;

    if (!field_now(&f)) {
        return 0;
    }
    if (f.mode == 1 && f.panel != NULL) {
        field_logf_scene("field-menu");
        return 1;
    }
    return 0;
}

static int g_menu_frame_open;
static int g_menu_primed;           /* this opening chose its first entry   */
static int g_menu_last_slot = -1;   /* the entry the cursor was on last      */
static int g_menu_leaving;          /* the menu is closing or opening an app */
static int g_menu_shown;            /* its panels are on show                */
u32 g_field_menu_last_frame;       /* the last frame it ran                 */
static int g_menu_closing;          /* closing to the field (not to an app)  */
static int g_scrim;
static u32 g_menu_back_frame;       /* the frame the menu came back from an app */
#define MENU_BACK_HOLD 20u                 /* the world's dimming behind it, 0..90  */

/* The X menu's places: Kosmos's (the party top left, the buttons a column
 * at the right, as menu_run lays them), then the theme's changes. */
static void menu_places(EidosUiCtx *c, int n, const int *slot_of, int np, UiFieldMenuLayout *l)
{
    int cw = c->canvas->w, ch = c->canvas->h, i, gap = 4;
    int colw = ui_clamp(cw * 30 / 100, 118, 168), colx = cw - colw - 8;
    int avail = ch - ui_bar_h(c) - 16, bh = n > 0 ? (avail - (n - 1) * gap) / n : 30, top;
    const UiThemeOps *t = ui_theme_active();

    bh = ui_clamp(bh, 24, 44);
    top = 8 + (avail - (n * bh + (n - 1) * gap)) / 2;
    if (top < 8) {
        top = 8;
    }
    memset(l, 0, sizeof(*l));
    l->w = cw;
    l->h = ch - ui_bar_h(c);
    l->n = n;
    for (i = 0; i < n && i < 6; i++) {
        l->slot[i] = slot_of[i];
        l->btn[i].x = colx;
        l->btn[i].y = top + i * (bh + gap);
        l->btn[i].w = colw;
        l->btn[i].h = bh;
    }
    l->party_x = 8;
    l->party_y = 8;
    l->party_w = ui_clamp(cw * 30 / 100, 118, 168);
    l->party_pitch = 32;
    l->np = np;
    if (t->field_menu_layout != NULL) {
        t->field_menu_layout(l);
    }
}

static const char *const hints[] = { "X", "Close", "A", "Open", "Arrows", "Move" };

/* One frame of the menu: the game's, its buttons, the party beside them, what was clicked. */
typedef struct {
    EidosUiCtx *c;
    EidosUiView *view;
    const EidosUiFrame *in;
    FieldNow f;
    u8 *menu;                           /* the game's menu (FieldMenu) */
    int ready;                          /* it waits for a choice */
    int n;                              /* how many buttons */
    int sel;                            /* the slot the game's cursor is on, or -1 */
    int slot_of[6];                     /* each button's slot and its icon */
    char label[6][40];                  /* its words */
    PartyLine party[6];                 /* the party, and how many */
    int click_slot;                     /* the slot clicked (6: back), or -1 */
    int click_party;                    /* the Pokemon clicked, or -1 */
    int hint;                           /* the key of the bar clicked, or -1 (-2: the Title screen button) */
    EidosUiRect col_rect;               /* the buttons' area */
    EidosUiRect party_rect;             /* the party's */
    UiFieldMenuLayout fl;               /* the places */
    const UiThemeOps *theme;
    const MenuIcon *icon;               /* the buttons' pictures, by button id */
    const UiStyleSample *sample;        /* a made-up player's menu (field_menu_plain), or NULL */
    int cw, ch, btn_of[6], np, colw, colx, bh, gap, top, px, py, pw;
} MenuFrame;

static void keys_places(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    u8 *menu = mf->menu;
    const int n = mf->n;
    int i;
    /* a theme's places: the nearest button in the arrow's direction */
    u32 k = eidos_ui_keys_pressed();
    int dx, dy;

    eidos_ui_take_keys(UI_KEY_ARROWS);
    if (ui_key_arrow(k, &dx, &dy)) {
        int at = menu[0x1E] + 2 * menu[0x1F], pos = -1, best;

        menu_places(c, n, mf->slot_of, 0, &mf->fl);
        for (i = 0; i < n; i++) {
            if (mf->slot_of[i] == at) {
                pos = i;
            }
        }
        best = pos < 0 ? 0 : ui_key_nearest(mf->fl.btn, NULL, n, pos, dx, dy, 2, 0);
        if (best >= 0) {
            menu[0x1E] = (u8)(mf->slot_of[best] & 1);
            menu[0x1F] = (u8)(mf->slot_of[best] >> 1);
            wr32(menu, 0x24, 1);                  /* cursorDirty      */
            wr32(menu, 0x2C, 1);                  /* keyCursorActive  */
            eidos_ui_sound(0x548);  /* SE_FIELD_MENU_MOVE */
            mf->sel = mf->slot_of[best];
        }
    }
}

/* The buttons one under the other. */
static void keys_column(MenuFrame *mf)
{
    u8 *menu = mf->menu;
    const int n = mf->n;
    int i;
    u32 k = eidos_ui_keys_pressed();

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        int pos = -1, to;

        /* from the game's cursor slot, shown or not (the first key
         * moves at once instead of only showing the cursor) */
        int at = menu[0x1E] + 2 * menu[0x1F];

        for (i = 0; i < n; i++) {
            if (mf->slot_of[i] == at) {
                pos = i;
            }
        }
        to = pos < 0 ? 0 : pos + ((k & BW_KEY_UP) ? -1 : 1);
        if (to >= 0 && to < n && to != pos) {
            /* FieldMenu.cursorCol / cursorRow: slot = col + 2 * row
             * (FIELD_MENU_GetSlotIndex); FIELD_MENU_UpdateSelection
             * picks selectedItem from them on the game's next frame */
            menu[0x1E] = (u8)(mf->slot_of[to] & 1);
            menu[0x1F] = (u8)(mf->slot_of[to] >> 1);
            wr32(menu, 0x24, 1);                  /* cursorDirty      */
            wr32(menu, 0x2C, 1);                  /* keyCursorActive  */
            eidos_ui_sound(0x548);  /* SE_FIELD_MENU_MOVE */
            mf->sel = mf->slot_of[to];
        }
    }
}

static int menu_leaving(MenuFrame *mf)
{
    const EidosUiFrame *in = mf->in;
    u8 *menu = mf->menu;
    /* The bottom screen's own animations (the back button, the pressed
     * icon) are not shown here: the menu skips the back button's, and once it is
     * leaving it is not drawn, so a close or a choice takes effect at
     * once.  FieldMenu.state (+0x0C): 4 back anim, 5 decide, 6 press anim,
     * 7 / 8 notify, 9 slide out, 10 done. */
    u32 st = rd32(menu, 0x0C);

    if (st == 4) {
        wr32(menu, 0x0C, 5);           /* BACK_ANIM -> DECIDE        */
        g_menu_closing = 1;
    }
    if (st >= 4) {
        g_menu_shown = 0;
        if (g_menu_closing) {
            /* back to the field: the menu fades out at once, the
             * dimming with it; the next opening eases in again */
            if (!g_menu_leaving) {
                eidos_ui_crossfade();
            }
            g_scrim = 0;
        } else {
            /* opening an app: the menu's last picture stays until the
             * app is up and crossfades from it */
            eidos_ui_hold_canvas();
        }
        g_menu_leaving = 1;
        return 1;
    }
    if (g_menu_leaving && !g_menu_closing) {
        g_menu_back_frame = in->frame;  /* back from an app */
    }
    g_menu_leaving = 0;
    g_menu_closing = 0;
    /* Back from an app: one app may open the next at once (the party
     * list, then the summary to forget a move, then the list again),
     * passing through the menu for a few frames.  The app's last
     * picture stands that long, so the menu does not flash in between;
     * a menu the player came back to shows after. */
    if (in->frame - g_menu_back_frame < MENU_BACK_HOLD) {
        eidos_ui_hold_canvas();
        return 1;
    }
    return 0;
}

static void menu_slots(MenuFrame *mf)
{
    u8 *menu = mf->menu;
    int i;

    /* Which slots hold a button, and which one the game's cursor is on. */
    for (i = 0; i < 6; i++) {
        const u8 *it = menu + 0x34 + (size_t)i * 0x1C;
        u32 id = rd32(it, 8);

        if (rd32(it, 0) != 0 && id >= 1 && id <= 6) {
            mf->slot_of[mf->n] = i;
            mf->btn_of[mf->n] = (int)id;
            mf->n++;
        }
    }
    /* The menu opens on the entry used last (the first one, POKEMON, when
     * there is none yet), its cursor shown. */
    if (mf->ready && mf->n > 0 && !g_menu_primed) {
        int want = mf->slot_of[0];

        g_menu_primed = 1;
        for (i = 0; i < mf->n; i++) {
            if (mf->slot_of[i] == g_menu_last_slot) {
                want = g_menu_last_slot;
            }
        }
        menu[0x1E] = (u8)(want & 1);
        menu[0x1F] = (u8)(want >> 1);
        wr32(menu, 0x24, 1);                  /* cursorDirty      */
        wr32(menu, 0x2C, 1);                  /* keyCursorActive  */
    }
    /* the cursor's slot from cursorCol / cursorRow, which a move (the
     * game's or ours) sets at once; selectedItem follows a frame later */
    if (rd32(menu, 0x2C) != 0 && menu[0x1E] + 2 * menu[0x1F] < 6) {
        mf->sel = menu[0x1E] + 2 * menu[0x1F];
        if (g_menu_primed) {
            g_menu_last_slot = mf->sel;
        }
    }
}

/* A button's words: the game's own text (bank 34); "" for the trainer card, which has the player's name. */
void field_menu_label(int id, char *out, int cap)
{
    static const u8 msg_of[7] = { 7, 2, 1, 3, 4, 5, 6 };
    static const char *const dflt[7] = { "", "POKeMON", "POKeDEX", "BAG", "",
                                         "SAVE", "OPTIONS" };

    out[0] = '\0';
    if (id != 4) {
        msg_text(34, msg_of[id], out, cap);
        if (out[0] == '\0') {
            snprintf(out, (size_t)cap, "%s", ui_tr(dflt[id]));
        }
    }
}

static void menu_labels(MenuFrame *mf)
{
    u8 *menu = mf->menu;
    const int n = mf->n;
    int i;

    for (i = 0; i < n; i++) {
        field_menu_label(mf->btn_of[i], mf->label[i], 40);
        if (mf->btn_of[i] == 4) {
            u8 *ms = rdp(menu, 0x18);

            if (ms != NULL && MYSTATUS_GetName != NULL) {
                (void)ui_utf8(MYSTATUS_GetName(ms), 16, mf->label[i], 40, UI_TEXT_LINES);
            }
        }
    }
}

static void menu_icons(MenuFrame *mf)
{
    const EidosUiFrame *in = mf->in;
    const int n = mf->n, sel = mf->sel;
    int i;

    /* The icons: taken from the game's sprites once the menu has settled;
     * the lit button's picture may be mid-animation, so it is taken again
     * once that button is no longer lit. */
    {
        /* the sprites are drawn for the interface only while an icon
         * still has to be cut from them (eidos_ui_want_objs: a whole
         * screen's OBJs a frame) */
        int need = 0;

        for (i = 0; i < n; i++) {
            const MenuIcon *ic = &g_icons[mf->btn_of[i]];

            if (!ic->ok || (ic->lit && mf->slot_of[i] != sel)) {
                need = 1;
            }
        }
        if (need) {
            eidos_ui_want_objs(1);
        }
    }
    if (mf->ready && in->objs_rgba[1] != NULL) {
        for (i = 0; i < n; i++) {
            int s = mf->slot_of[i];
            MenuIcon *ic = &g_icons[mf->btn_of[i]];

            if (!ic->ok || (ic->lit && s != sel)) {
                icon_grab(ic, in->objs_rgba[1], k_slot_x[s] + 2, k_slot_y[s] + 2);
                ic->lit = s == sel;
            }
        }
    }
}

static int menu_shown(MenuFrame *mf)
{
    const int n = mf->n;
    int i;
    /* The panels show once the game's menu has settled and every icon is
     * cut from it, and then fade in together (the first opening of a
     * session waits the few frames the game's menu takes to slide in). */
    int all = n > 0;

    for (i = 0; i < n; i++) {
        if (!g_icons[mf->btn_of[i]].ok) {
            all = 0;
        }
    }
    if (!all) {
        g_menu_shown = 0;
        return 1;
    }
    if (!g_menu_shown) {
        g_menu_shown = 1;
        if (g_menu_frame_open > 1) {
            eidos_ui_crossfade();
        }
    }
    return 0;
}

static void menu_layout(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int cw = mf->cw, ch = mf->ch, n = mf->n, gap = mf->gap;
    const UiThemeOps *theme = mf->theme;
    int i, avail;

    /* Layout. */
    mf->colw = ui_clamp(cw * 30 / 100, 118, 168);
    mf->colx = cw - mf->colw - 8;
    avail = ch - ui_bar_h(c) - 16;
    mf->bh = n > 0 ? (avail - (n - 1) * gap) / n : 30;
    mf->bh = ui_clamp(mf->bh, 24, 44);
    mf->top = 8 + (avail - (n * mf->bh + (n - 1) * gap)) / 2;
    if (mf->top < 8) {
        mf->top = 8;
    }
    mf->col_rect.x = mf->colx - 10;
    mf->col_rect.y = 0;
    mf->col_rect.w = mf->colw + 18;
    mf->col_rect.h = ch - ui_bar_h(c);

    if (mf->sample == NULL) {
        mf->np = read_party(&mf->f, mf->party, 6);
    }
    menu_places(c, n, mf->slot_of, mf->np, &mf->fl);
    mf->px = mf->fl.party_x;
    mf->py = mf->fl.party_y;
    mf->pw = mf->fl.party_w;
    mf->party_rect.x = mf->px;
    mf->party_rect.y = mf->py;
    mf->party_rect.w = mf->pw;
    mf->party_rect.h = 22 + mf->np * mf->fl.party_pitch;
    if (theme->field_menu_layout != NULL && n > 0) {
        /* the buttons' own area (a click in it is not a click outside) */
        int x0 = mf->fl.btn[0].x, y0 = mf->fl.btn[0].y, x1 = x0 + mf->fl.btn[0].w, y1 = y0 + mf->fl.btn[0].h;

        for (i = 1; i < n; i++) {
            x0 = mf->fl.btn[i].x < x0 ? mf->fl.btn[i].x : x0;
            y0 = mf->fl.btn[i].y < y0 ? mf->fl.btn[i].y : y0;
            x1 = mf->fl.btn[i].x + mf->fl.btn[i].w > x1 ? mf->fl.btn[i].x + mf->fl.btn[i].w : x1;
            y1 = mf->fl.btn[i].y + mf->fl.btn[i].h > y1 ? mf->fl.btn[i].y + mf->fl.btn[i].h : y1;
        }
        mf->col_rect.x = x0 - 6;
        mf->col_rect.y = y0 - 6;
        mf->col_rect.w = x1 - x0 + 12;
        mf->col_rect.h = y1 - y0 + 12;
    }
}

static void menu_party(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int np = mf->np, px = mf->px, py = mf->py, pw = mf->pw;
    int i;

    /* The party (the game's data; a click on a row opens the party list). */
    {
        char cnt[16];

        snprintf(cnt, sizeof(cnt), "%d/6", np);
        ui_header(c, px, py, pw, ui_tr("PARTY"), NULL, cnt, UI_SKY);
    }
    for (i = 0; i < np; i++) {
        const PartyLine *l = &mf->party[i];
        EidosUiRect r;
        int st;
        const UiImage *ic = l->egg ? ui_mon_icon(l->species == 490 ? 651 : 650, 0, 2, 0)
                                    : ui_mon_icon((u16)l->species, (u8)l->form, l->gender, 0);

        r.x = px;
        r.y = py + (mf->fl.party_pitch < 32 ? 23 : 24) + i * mf->fl.party_pitch;
        r.w = pw;
        r.h = mf->fl.party_pitch - 2;
        st = eidos_ui_hit(r);
        if (st & EIDOS_UI_CLICK) {
            mf->click_party = i;
        }
        ui_party_row_height(r.h);
        ui_party_row(c, px, r.y, pw, i, l->egg ? ui_tr("Egg") : l->name,
                     l->egg ? 2 : l->gender, l->egg ? 0 : l->level,
                     l->egg ? 0 : l->hp, l->egg ? 0 : l->maxhp, ic,
                     (st & EIDOS_UI_HOVER) != 0);
    }
    ui_party_row_height(0);
}

static void menu_buttons(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    u8 *menu = mf->menu;
    const int n = mf->n, sel = mf->sel, colw = mf->colw, colx = mf->colx, bh = mf->bh, gap = mf->gap;
    const int top = mf->top;
    const UiThemeOps *theme = mf->theme;
    int i, hover_any = 0;

    /* The buttons.  While the mouse is over one, it alone is lit (the
     * keys' cursor shows again with the next key). */
    for (i = 0; i < n; i++) {
        EidosUiRect r = { colx - 8, top + i * (bh + gap), colw + 8, bh };

        if (theme->field_menu_layout != NULL) {
            r = mf->fl.btn[i];
        }
        if (eidos_ui_hit(r) & EIDOS_UI_HOVER) {
            hover_any = 1;
        }
    }
    for (i = 0; i < n; i++) {
        EidosUiRect r;
        int st, state, bx = colx, by = top + i * (bh + gap);

        state = mf->slot_of[i] == sel && !hover_any ? 2 : 0;
        r.x = bx - 8;
        r.y = by;
        r.w = colw + 8;
        r.h = bh;
        if (theme->field_menu_layout != NULL) {
            r = mf->fl.btn[i];
        }
        st = eidos_ui_hit(r);
        if (st & EIDOS_UI_HOVER) {
            state = 2;
            if (mf->ready && mf->slot_of[i] != menu[0x1E] + 2 * menu[0x1F]) {
                /* the game's cursor follows the mouse, so a key goes on
                 * from the button the mouse was on */
                menu[0x1E] = (u8)(mf->slot_of[i] & 1);
                menu[0x1F] = (u8)(mf->slot_of[i] >> 1);
                wr32(menu, 0x24, 1);              /* cursorDirty      */
            }
        }
        if (st & EIDOS_UI_CLICK) {
            mf->click_slot = mf->slot_of[i];
        }
        if (state == 2) {
            bx -= 8;
        } else if (state == 1) {
            bx -= 4;
        }
        if (theme->field_menu_button != NULL) {
            const MenuIcon *mi = &mf->icon[mf->btn_of[i]];
            UiImage im;

            im.w = mi->w;
            im.h = mi->h;
            im.rgba = mi->px;
            theme->field_menu_button(c, mf->fl.btn[i].x, mf->fl.btn[i].y, mf->fl.btn[i].w, mf->fl.btn[i].h, mf->label[i],
                                     mi->ok ? &im : NULL, state);
        } else {
            draw_button(c, bx, by, colw + (colx - bx), bh, mf->label[i], &mf->icon[mf->btn_of[i]], state);
        }
    }
}

static void menu_title_button(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const EidosUiFrame *in = mf->in;
    const int cw = mf->cw, ch = mf->ch;
    /* Title screen: what the DS's soft reset does (L + R + START +
     * SELECT), which a touch screen has no keys for.  A second click
     * within three seconds confirms: unsaved progress is lost. */
    static u32 armed_at;
#ifdef EIDOS_PS4
    /* START does it too; then A is yes and B is no, kept from the game (and for a moment after: a key still
     * held is not a press of the menu's). */
    static u32 last, quiet_until;
    const u32 pressed = eidos_ui_try_state() == 0 && mf->ready ? eidos_ui_keys_pressed() : 0u;

    if (in->frame - last > 20u) {
        armed_at = quiet_until = 0;         /* (the menu was closed since: not asked any more) */
    }
    last = in->frame;
#endif
    int armed = armed_at != 0u && in->frame - armed_at < 180u;
    int bh, top = ui_bottom_bar(c, ch - ui_bar_h(c), 17, &bh);
    int tx = cw - 4 - c->safe_r;
    /* in the bar's middle, as its keys are (taller on a phone) */
    /* (not in the style chooser's preview: its own keys stand there, START goes back) */
    int st = eidos_ui_try_state() != 0 ? 0
             : field_small_button(c, &tx, top + (bh - 17) / 2,
#ifdef EIDOS_PS4
                            armed ? ui_tr("Sure? Unsaved progress is lost") : ui_tr("Title screen"), 17,
                            armed ? "A" : "START");
#else
                            armed ? ui_tr("Sure? Unsaved progress is lost") : ui_tr("Title screen"), 17, NULL);
#endif

#ifdef EIDOS_PS4
    if (eidos_ui_try_state() == 0) {
        eidos_ui_take_keys(BW_KEY_START);
        if (armed || in->frame < quiet_until) {
            eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);
        }
    }
    if (armed) {
        const int no = field_small_button(c, &tx, top + (bh - 17) / 2, "Cancel", 17, "B");

        quiet_until = in->frame + 20u;
        if ((pressed & BW_KEY_B) || (no & EIDOS_UI_CLICK)) {
            armed_at = 0;
            armed = 0;
            st = 0;
            mf->hint = -2;
            eidos_ui_sound(0x551);
        } else if (pressed & BW_KEY_A) {
            st = EIDOS_UI_CLICK;
        }
    } else if (pressed & BW_KEY_START) {
        st = EIDOS_UI_CLICK;
        eidos_ui_sound(0x54C);
    }
#endif
    /* a phone's controller button, left of it */
    (void)ui_touchpad_hint_button(c, tx, top, bh);

    if (st & EIDOS_UI_CLICK) {
        if (armed) {
            armed_at = 0;
            if (bw_mod_restart != NULL) {
                /* the reset belongs to the game's thread (a phone runs
                 * the game on its own thread, not the interface's) */
                eidos_ui_game_call(title_restart, NULL);
            }
        } else {
            armed_at = in->frame != 0u ? in->frame : 1u;
        }
        mf->hint = -2;                      /* not a click on the menu      */
    }
}

/* What the chosen click does to the game's menu. */
static void menu_act(MenuFrame *mf)
{
    const int n = mf->n;
    int i;

    if (mf->click_party >= 0) {
        /* open the party list on that Pokemon: the POKEMON button, then
         * the party recipe picks the row (eidos_ui_take_intent) */
        for (i = 0; i < n; i++) {
            if (mf->btn_of[i] == 1) {
                mf->click_slot = mf->slot_of[i];
            }
        }
        eidos_ui_set_intent(EIDOS_UI_INTENT_PARTY_PICK, mf->click_party, 240);
    }
    if (field_right_click(mf->in)) {
        mf->click_slot = 6;
    }
    if (mf->ready) {
        /* the style chooser's preview goes on to the party or the Bag (engine/ui/core/);
         * the ask is taken when the menu can act on it */
        int want = eidos_ui_try_menu_want();

        for (i = 0; want > 0 && i < n; i++) {
            if (mf->btn_of[i] == want) {
                mf->click_slot = mf->slot_of[i];
            }
        }
    }
    if (mf->click_slot >= 0 && mf->ready) {
        eidos_ui_tap(k_slot_cx[mf->click_slot], k_slot_cy[mf->click_slot], 3);
    }
}

static void menu_clicks(MenuFrame *mf)
{
    EidosUiCtx *c = mf->c;
    const int cw = mf->cw, ch = mf->ch, sel = mf->sel, click_party = mf->click_party, hint = mf->hint;
    int in_panel = 0;

    /* What a click does. */
    in_panel = 0;
    {
        EidosUiRect whole;

        whole.x = 0;
        whole.y = 0;
        whole.w = cw;
        whole.h = ch;
        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            EidosUiRect hb;

            hb.x = 0;
            hb.y = ch - ui_bar_h(c);
            hb.w = cw;
            hb.h = 17;
            in_panel = (eidos_ui_hit(mf->col_rect) & EIDOS_UI_CLICK) != 0 ||
                       (eidos_ui_hit(mf->party_rect) & EIDOS_UI_CLICK) != 0 ||
                       (eidos_ui_hit(hb) & EIDOS_UI_CLICK) != 0;
            if (!in_panel && mf->click_slot < 0 && click_party < 0 && hint < 0) {
                mf->click_slot = 6;                     /* outside: back        */
            }
        }
    }
    if (hint == 0) {
        mf->click_slot = 6;
    } else if (hint == 1 && sel >= 0) {
        mf->click_slot = sel;
    }
    menu_act(mf);
}

/* ------------------------------------------------------------------ */
/* The menu as a theme's page (theme_pages.h's field_menu)              */
/* ------------------------------------------------------------------ */

#define PAGE_OUT 12u                /* frames a page may take to go */

static UiFieldMenu g_page;          /* what it shows, and where things were on the last frame */
static char g_page_label[6][40], g_page_name[6][40];
static u32 g_page_last;             /* the last frame it was drawn          */
static u32 g_page_open, g_page_cur_at, g_page_press, g_page_close;     /* frames */
static int g_page_pressed, g_page_going;
static u32 g_page_armed;            /* the title screen was asked for, then */

/* A button id's kind (menu_labels' order; 8 is Black 2's way out of the
 * Black Tower and White Treehollow). */
static int page_kind(int id)
{
    static const u8 kind[9] = { UI_ENTRY_LEAVE, UI_ENTRY_POKEMON, UI_ENTRY_DEX, UI_ENTRY_BAG, UI_ENTRY_CARD,
                                UI_ENTRY_SAVE, UI_ENTRY_OPTIONS, UI_ENTRY_LEAVE, UI_ENTRY_LEAVE };

    return id >= 0 && id < 9 ? kind[id] : UI_ENTRY_LEAVE;
}

static void page_draw(EidosUiCtx *c, const EidosUiFrame *in)
{
    UiFieldMenu *m = &g_page;

    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_page_open;
    m->in.closing = g_page_going ? in->frame - g_page_close : UI_NEVER;
    m->cur_age = in->frame - g_page_cur_at;
    m->press_age = g_page_pressed ? in->frame - g_page_press : UI_NEVER;
    ui_theme_pages()->field_menu(c, m);
    g_page_last = in->frame;
    if (m->in.age < 30u || g_page_going) {
        ui_page_own_motion();
    }
}

void field_menu_tail(EidosUiCtx *c, const EidosUiFrame *in)
{
    if (g_page_going && in->frame - g_page_close < PAGE_OUT && UI_THEME_PAGE(field_menu)) {
        page_draw(c, in);
    } else {
        g_page_going = 0;
    }
}

static void page_fill(MenuFrame *mf);

/* The game's menu is closing or opening an app: 1, and the page goes on. */
static int page_leaving(MenuFrame *mf)
{
    u8 *menu = mf->menu;
    const EidosUiFrame *in = mf->in;
    u32 st = rd32(menu, 0x0C);

    if (st == 4) {
        wr32(menu, 0x0C, 5);           /* BACK_ANIM -> DECIDE (menu_leaving) */
        g_menu_closing = 1;
    }
    if (st >= 4) {
        if (g_menu_closing && !g_page_going) {
            g_page_going = 1;
            g_page_close = in->frame;
        } else if (!g_menu_closing && !g_page_pressed) {
            g_page_pressed = 1;
            g_page_press = in->frame;
        }
        g_menu_leaving = 1;
        if (g_page.n == 0) {
            /* B or a button right after an app closed: the page is new since
             * then (page_run) and was only held, never filled */
            MenuFrame now = *mf;

            menu_slots(&now);
            menu_labels(&now);
            menu_icons(&now);
            page_fill(&now);
        }
        page_draw(mf->c, in);
        return 1;
    }
    if (g_menu_leaving && !g_menu_closing) {
        g_menu_back_frame = in->frame;  /* back from an app */
        g_page_open = in->frame - 60u;  /* it stands already */
    }
    g_menu_leaving = 0;
    g_menu_closing = 0;
    g_page_going = 0;
    g_page_pressed = 0;
    if (in->frame - g_menu_back_frame < MENU_BACK_HOLD) {
        eidos_ui_hold_canvas();         /* (menu_leaving: an app may open the next at once) */
        return 1;
    }
    return 0;
}

static void page_fill(MenuFrame *mf)
{
    UiFieldMenu *m = &g_page;
    const int armed = g_page_armed != 0u && mf->in->frame - g_page_armed < 180u;
    int i, cur = -1;

    m->n = mf->n;
    for (i = 0; i < mf->n; i++) {
        UiFieldMenuEntry *e = &m->entry[i];
        static UiImage im[6];
        const MenuIcon *mi = &g_icons[mf->btn_of[i]];

        snprintf(g_page_label[i], sizeof g_page_label[i], "%s", mf->label[i]);
        e->kind = page_kind(mf->btn_of[i]);
        e->place = mf->slot_of[i];
        e->label = g_page_label[i];
        im[i].w = mi->w;
        im[i].h = mi->h;
        im[i].rgba = mi->px;
        e->icon = mi->ok ? &im[i] : NULL;
        if (mf->slot_of[i] == mf->sel) {
            cur = i;
        }
    }
    if (cur != m->cur) {
        g_page_cur_at = mf->in->frame;
    }
    m->cur = cur;
    m->n_mon = mf->np = read_party(&mf->f, mf->party, 6);
    for (i = 0; i < mf->np; i++) {
        const PartyLine *l = &mf->party[i];
        const u16 species = (u16)(l->egg ? (l->species == 490 ? 651 : 650) : l->species);
        const u8 form = (u8)(l->egg ? 0 : l->form);
        const int gender = l->egg ? 2 : l->gender;
        UiPageMon *p = &m->mon[i];

        snprintf(g_page_name[i], sizeof g_page_name[i], "%s", l->egg ? ui_tr("Egg") : l->name);
        p->name = g_page_name[i];
        p->species = l->species;
        p->form = l->form;
        p->gender = gender > 1 ? 2 : gender;
        p->shiny = 0;
        p->egg = l->egg;
        p->level = l->egg ? 0 : l->level;
        p->hp = l->egg ? 0 : l->hp;
        p->maxhp = l->egg ? 0 : l->maxhp;
        p->status = l->egg ? UI_NO_VALUE : l->status;
        p->held = l->egg ? 0 : l->held;
        p->icon = ui_mon_icon(species, form, gender, 0);
        p->icon2 = ui_mon_icon(species, form, gender, 1);
        p->hover = (ui_spot_hit(&p->spot) & EIDOS_UI_HOVER) != 0;
    }
    m->hints.n = 3;
    m->hints.hint[0].key = "B";
    m->hints.hint[0].what = ui_tr("Close");
    m->hints.hint[1].key = "A";
    m->hints.hint[1].what = ui_tr("Open");
    m->hints.hint[2].key = ui_page_list_arrows();
    m->hints.hint[2].what = ui_tr("Move");
    m->hints.hint[2].off = 0;
    m->asking = armed;
    m->hints.right = eidos_ui_try_state() != 0 ? "" : armed ? ui_tr("Sure? Unsaved progress is lost") : ui_tr("Title screen");
    m->hints.right_button = eidos_ui_try_state() == 0;
}

/* The pointer on last frame's places, before this frame is drawn. */
static void page_pointer(MenuFrame *mf)
{
    u8 *menu = mf->menu;
    int i;

    for (i = 0; i < mf->n && i < g_page.n; i++) {
        if ((ui_spot_hit(&g_page.entry[i].spot) & EIDOS_UI_HOVER) != 0 && mf->ready && mf->slot_of[i] != mf->sel) {
            /* the game's cursor follows the mouse (menu_buttons) */
            menu[0x1E] = (u8)(mf->slot_of[i] & 1);
            menu[0x1F] = (u8)(mf->slot_of[i] >> 1);
            wr32(menu, 0x24, 1);                  /* cursorDirty      */
            wr32(menu, 0x2C, 1);                  /* keyCursorActive  */
            mf->sel = mf->slot_of[i];
            g_menu_last_slot = mf->sel;
        }
    }
}

/* The arrows, when the entries do not stand as on the DS: to the nearest
 * one that way. */
static void page_keys(MenuFrame *mf)
{
    EidosUiRect box[6];
    u8 *menu = mf->menu;
    int i, dx, dy, pos = -1, best;
    const u32 k = eidos_ui_keys_pressed();

    eidos_ui_take_keys(UI_KEY_ARROWS);
    if (!ui_key_arrow(k, &dx, &dy)) {
        return;
    }
    for (i = 0; i < mf->n; i++) {
        box[i] = ui_spot_box(&g_page.entry[i].spot);
        if (mf->slot_of[i] == mf->sel) {
            pos = i;
        }
    }
    best = pos < 0 ? 0 : ui_key_nearest(box, NULL, mf->n, pos, dx, dy, 2, 0);
    if (best >= 0) {
        menu[0x1E] = (u8)(mf->slot_of[best] & 1);
        menu[0x1F] = (u8)(mf->slot_of[best] >> 1);
        wr32(menu, 0x24, 1);                      /* cursorDirty      */
        wr32(menu, 0x2C, 1);                      /* keyCursorActive  */
        eidos_ui_sound(0x548);                    /* SE_FIELD_MENU_MOVE */
        mf->sel = mf->slot_of[best];
    }
}

/* What was clicked, on the places of the picture just drawn. */
static void page_clicks(MenuFrame *mf, const FieldBarHits *bar)
{
    const EidosUiRect whole = { 0, 0, mf->cw, mf->ch };
    const int hint = ui_page_hints_tapped(&g_page.hints);
    int i, on = 0;

    for (i = 0; i < mf->n; i++) {
        if (ui_spot_hit(&g_page.entry[i].spot) & EIDOS_UI_CLICK) {
            mf->click_slot = mf->slot_of[i];
        }
    }
    for (i = 0; i < g_page.n_mon; i++) {
        if (ui_spot_hit(&g_page.mon[i].spot) & EIDOS_UI_CLICK) {
            mf->click_party = i;
        }
    }
    if (hint == UI_HINT_RIGHT) {
        if (g_page.asking) {
            g_page_armed = 0;
            if (bw_mod_restart != NULL) {
                eidos_ui_game_call(title_restart, NULL);    /* (on the game's thread: menu_title_button) */
            }
        } else {
            g_page_armed = mf->in->frame != 0u ? mf->in->frame : 1u;
        }
    } else if (hint == 0) {
        mf->click_slot = 6;
    } else if (hint == 1 && mf->sel >= 0) {
        mf->click_slot = mf->sel;
    }
    if (bar->button[UI_BAR_MENU] & EIDOS_UI_CLICK) {
        mf->click_slot = 6;
    }
    on = (ui_spot_hit(&g_page.panel) & EIDOS_UI_CLICK) != 0 || (ui_spot_hit(&g_page.hints.pad_spot) & EIDOS_UI_CLICK) != 0;
    if (!on && hint == -1 && mf->click_slot < 0 && mf->click_party < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK) != 0) {
        mf->click_slot = 6;                       /* outside: back    */
    }
    menu_act(mf);
}

static void page_run(MenuFrame *mf)
{
    FieldBarHits bar;

    if (mf->in->frame - g_page_last > 90u || g_page_going) {
        if (rd32(mf->menu, 0x0C) < 4u) {
            g_page_open = mf->in->frame;          /* opened from the field */
            g_page_cur_at = mf->in->frame;
            g_page_armed = 0;
            g_page_going = 0;
            g_page_pressed = 0;
            memset(&g_page, 0, sizeof g_page);
            g_page.cur = -1;
        }
    }
    if (page_leaving(mf)) {
        (void)field_bar_page(mf->c, mf->in, &mf->f, 0, &bar);
        return;
    }
    menu_slots(mf);
    if (mf->ready && mf->n > 0 && !g_page.by_place && g_page.n > 0) {
        page_keys(mf);
    }
    page_pointer(mf);
    menu_labels(mf);
    menu_icons(mf);
    page_fill(mf);
    page_draw(mf->c, mf->in);
    /* the bar stays while the menu is up, over the darkened field */
    (void)field_bar_page(mf->c, mf->in, &mf->f, 0, &bar);
    page_clicks(mf, &bar);
}

/* The menu itself, over the darkened field. */
static void menu_draw(MenuFrame *mf)
{
    menu_layout(mf);
    if (mf->theme->field_menu_backdrop != NULL) {
        mf->theme->field_menu_backdrop(mf->c, &mf->fl);
    }
    menu_party(mf);
    menu_buttons(mf);
    mf->hint = field_hint_bar(mf->c, mf->ch - ui_bar_h(mf->c), mf->cw, hints, 3);
    menu_title_button(mf);
}

static void menu_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    MenuFrame mf;

    memset(&mf, 0, sizeof mf);
    mf.c = c;
    mf.view = view;
    mf.in = in;
    mf.cw = c->canvas->w;
    mf.ch = c->canvas->h;
    mf.sel = -1;
    mf.gap = 4;
    mf.click_slot = -1;
    mf.click_party = -1;
    mf.hint = -1;
    mf.theme = ui_theme_active();
    mf.icon = g_icons;
    mf.view->mode = EIDOS_VIEW_WORLD;
    mf.view->hide_2d = 1;          /* the game's own empty message frame     */
    mf.view->no_fade = 1;          /* a fade from here opens an app over it  */
    mf.view->keep_world = 1;
    g_menu_frame_open++;
    g_field_menu_last_frame = mf.in->frame;
    if (!field_now(&mf.f) || mf.f.panel == NULL) {
        return;
    }
    /* back from an app that closed the field (the Bag, the trainer card):
     * until the field runs again its 3D is empty (the sky's clear colour),
     * so the last picture of the field stands, and is not kept from */
    {
        /* the game fades its own screen in from black as the field comes
         * back (master brightness, BLDY): its 3D may still be empty then */
        u32 mb = bw_io_read16(0x0400006Cu);
        int faded = ((mb >> 14) & 3u) == 2u && (mb & 0x1Fu) != 0u;

        if (mf.f.main_state != 1 || faded) {
            mf.view->hold_world = 1;
            mf.view->keep_world = 0;
        }
    }
    mf.menu = mf.f.panel;
    mf.ready = rd32(mf.menu, 0x0C) == 3 && mf.f.sstate == 0;
    if (UI_THEME_PAGE(field_menu)) {
        page_run(&mf);
        return;
    }
    if (menu_leaving(&mf)) {
        return;
    }
    {
        /* the world steps back a little while the menu is up, easing in
         * when it opens from the field; back from an app it is already
         * there, so the world does not light up and dim again */
        if (g_scrim < 90) {
            g_scrim = g_scrim + 12 > 90 ? 90 : g_scrim + 12;
        }
        ui_fill(mf.c, 0, 0, mf.cw, mf.ch, 0x000008u, g_scrim);
    }
    menu_slots(&mf);
    /* The keys follow the column the buttons are drawn in: up and down go
     * to the previous and next button in it (the game's own cursor, moved
     * the way FIELD_MENU_MoveCursor moves it, with its sound), left and
     * right do nothing. */
    if (mf.ready && mf.n > 0 && mf.theme->field_menu_layout != NULL) {
        keys_places(&mf);
    } else if (mf.ready && mf.n > 0) {
        keys_column(&mf);
    }
    menu_labels(&mf);
    menu_icons(&mf);
    if (menu_shown(&mf)) {
        return;
    }
    menu_draw(&mf);
    menu_clicks(&mf);
}

static void menu_reset(void)
{
    memset(g_icons, 0, sizeof(g_icons));
    g_menu_frame_open = 0;
    g_menu_primed = 0;
    g_menu_shown = 0;
    g_menu_closing = 0;
    g_scrim = 0;
}

/*
 * The menu of a made-up player (engine/ui/title/style_plain.h), without the
 * game's.  The buttons' pictures are the game's own, from the file its menu
 * loads them from (FIELD_MENU_CreateItems: gFieldMenuIconRes, the first of
 * their two sequences), cut as those on its screen are.
 */
static int plain_icon(MenuIcon *ic, u8 *screen, int id, int girl)
{
    static const u8 chr[7] = { 0, 8, 11, 6, 10, 9, 5 };
    const int of = girl && id == 3 ? 7 : girl && id == 2 ? 12 : chr[id];
    const UiSheet sheet = { "a/0/7/1", of, 1, of + 15, of + 25 };
    int ox = 0, oy = 0, x, y;
    const UiImage *im = ui_cell_picture(&sheet, 0, 0, 4096, &ox, &oy);

    if (im == NULL) {
        return 0;
    }
    memset(screen, 0, 256u * 192u * 4u);
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            const int sx = 32 + ox + x, sy = 44 + oy + y;      /* (the first button's sprite stands at 32, 44) */

            if (sx >= 0 && sy >= 0 && sx < 256 && sy < 192) {
                memcpy(screen + ((size_t)sy * 256u + (size_t)sx) * 4u, im->rgba + ((size_t)y * (size_t)im->w + (size_t)x) * 4u, 4);
            }
        }
    }
    icon_grab(ic, screen, k_slot_x[0] + 2, k_slot_y[0] + 2);
    return ic->ok;
}

int field_menu_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon)
{
    MenuFrame mf;
    MenuIcon *icon = (MenuIcon *)calloc(8, sizeof *icon);
    u8 *screen = (u8 *)malloc(256u * 192u * 4u);
    int i, ok = icon != NULL && screen != NULL;

    memset(&mf, 0, sizeof mf);
    mf.c = c;
    mf.in = eidos_ui_frame_in();
    mf.cw = c->canvas->w;
    mf.ch = c->canvas->h;
    mf.gap = 4;
    mf.click_slot = mf.click_party = mf.hint = -1;
    mf.theme = ui_theme_active();
    mf.sample = s;
    mf.icon = icon;
    mf.n = 6;                           /* (the first one is chosen, as when it opens) */
    for (i = 0; i < 6; i++) {
        mf.slot_of[i] = i;
        mf.btn_of[i] = i + 1;
        field_menu_label(i + 1, mf.label[i], 40);
        if (i + 1 == 4) {
            snprintf(mf.label[i], 40, "%s", s->player);
        }
        ok = ok && plain_icon(&icon[i + 1], screen, i + 1, s->girl);
    }
    for (i = 0; i < 6; i++) {
        const UiStyleSampleMon *p = &s->party[i];
        PartyLine *l = &mf.party[mf.np];

        if (p->species != 0) {
            l->species = p->species;
            l->gender = p->gender;
            l->level = p->level;
            snprintf(l->name, sizeof l->name, "%s", mon[i].name);
            l->hp = mon[i].hp;
            l->maxhp = mon[i].maxhp;
            mf.np++;
        }
    }
    if (ok && mf.in != NULL) {
        ui_fill(c, 0, 0, mf.cw, mf.ch, 0x000008u, 90);
        menu_draw(&mf);
    }
    free(icon);
    free(screen);
    return ok ? 1 : -1;
}

const EidosUiRecipe field_recipe_menu = {
    "field-menu", menu_match, menu_run, menu_reset, 0
};
extern u16 bw_io_read16(u32 addr) WEAK;

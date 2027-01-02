/*
 * engine/ui/field/field.c -- the walk: where the field is in the game's memory, what
 * stands over it, and the list of its screens.
 */

#include "field.h"
#include "cgear_page.h"
#include "plat_fps.h"
#include "settings.h"

extern u32   ZONEDATA_GetPlaceNameId(u32 id) WEAK;
extern u32   ZONEDATA_IsUnionRoom(u32 id) WEAK;
extern void *GAMESYSTEM_GetGameData(const void *gs) WEAK;
extern void *GAME_DATA_GetMiscSave(void *gd) WEAK;
extern u32   MISC_GetMoney(void *misc) WEAK;
extern void  GF_STANDARD_GetCachedTime(u32 *time) WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

int field_now(FieldNow *f)
{
    memset(f, 0, sizeof(*f));
    f->gs = ui_game_system();
    if (f->gs == NULL) {
        return 0;
    }
    f->fm = rdp(f->gs, 0x20);
    if (f->fm == NULL) {
        return 0;
    }
    f->main_state = rd32(f->fm, 0xC0);
    f->sub = rdp(f->fm, 0x24);
    if (f->sub == NULL) {
        return 0;
    }
    f->mode = rd32(f->sub, 0);
    f->sstate = rd32(f->sub, 8);
    f->panel = rdp(f->sub, 0x20);
    return 1;
}

/* The field's zone (fieldMap + 0xD8), -1 while no field map is up: engine/ui/core/
 * covers the field's fade-in after an app with its last picture only on the
 * map that picture shows. */
int eidos_ui_field_zone(void)
{
    FieldNow f;

    return field_now(&f) ? (int)rd16(f.fm, 0xD8) : -1;
}

/*
 * The C-Gear switched on for the first time (the scientist's scene in
 * Striaton): the game opens it in its intro (C_GEAR_Open with introMode,
 * ov029 c_gear.c), whose steps C_GEAR_StepOpen and then C_GEAR_StepIntroEnd
 * play its start-up on the lower screen (the board lights up, the GEAR
 * logo, the tiles) before it rests in C_GEAR_StepIdle.  On a DS the player
 * watches that screen while the music gives way to its sound.  The
 * one-screen field has no lower screen: the top bar comes down and its
 * C-Gear sheet unfolds and lights up instead (field_cgear_intro_sheet) until the
 * intro ends.  The intro's IntroEnd only: the same step closes a power
 * change (C_GEAR_StepClose), which a dropped link can start in the middle
 * of play, and that stays as it was.
 */

extern void ov029_C_GEAR_StepOpen(void *work) WEAK;
extern void ov029_C_GEAR_StepIntroEnd(void *work) WEAK;

static int cgear_intro(const FieldNow *f)
{
    static int in_intro;
    const void *step;

    if (f->mode != 0 || f->panel == NULL || ov029_C_GEAR_StepOpen == NULL || !bw_overlay_is_loaded(29)) {
        in_intro = 0;
        return 0;
    }
    step = rdp(f->panel, 0);               /* CGearWork.stepFunc (0x000) */
    if (step == (const void *)ov029_C_GEAR_StepOpen) {
        in_intro = 1;
    } else if (step != (const void *)ov029_C_GEAR_StepIntroEnd) {
        in_intro = 0;                   /* (at rest, or another step) */
    }
    return in_intro;
}

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static int g_test_right_frame = -2;

/* B: a right click.  EIDOS_UI_FIELD_RIGHT=<frame> fakes one for scripted
 * checks (the scripted mouse has no right button). */
int field_right_click(const EidosUiFrame *in)
{
    if (g_test_right_frame == -2) {
        const char *e = getenv("EIDOS_UI_FIELD_RIGHT");

        g_test_right_frame = e != NULL ? atoi(e) : -1;
    }
    return eidos_ui_right_click() ||
           (g_test_right_frame >= 0 && in->frame == (u32)g_test_right_frame);
}

static int g_log = -1;

void field_logf_scene(const char *what)
{
    static const char *last;

    if (g_log < 0) {
        g_log = getenv("EIDOS_UI_FIELD_LOG") != NULL;
    }
    if (g_log && what != last) {
        fprintf(stderr, "eidos: ui field: %s\n", what);
        last = what;
    }
}

/* Hint bar with actions: like ui_hints, but each hint carries an action
 * code the caller handles (a key the game may swallow cannot be pressed
 * from here, so the caller taps instead).  Returns the clicked index, or
 * -1. */
int field_hint_bar(EidosUiCtx *c, int y, int w, const char *const *pairs, int n)
{
    int bh, top = ui_bottom_bar(c, y, 17, &bh), lift = bh - 17, i, x = 6 + ui_safe_left(c);
    int clicked = -1;

    /* on the bottom edge, taller on a phone, the keys in its middle; it
     * lies over the world (no bar_top), so opening and closing the field's
     * menu does not move the world */
    y = top + lift / 2;
    if (ui_theme_active()->strip != NULL) {
        ui_theme_active()->strip(c, top, w, bh, 1, 0);
    } else {
        ui_fill(c, 0, top, w, bh, UI_BODY2, 235);
        ui_fill(c, 0, top, w, 1, UI_EDGE, 255);
    }
    for (i = 0; i < n; i++) {
        const char *key = pairs[2 * i], *what = ui_tr(pairs[2 * i + 1]);
        int kw = ui_keycap_w(key);
        int aw = ui_text_w(what, UI_FONT_SMALL);
        EidosUiRect r;
        int st;

        if (kw < 13) {
            kw = 13;
        }
        r.x = x - 2;
        r.y = top;
        r.w = kw + 4 + aw + 4;
        r.h = bh;
        st = eidos_ui_hit(r);
        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, x - 2, top + 1, r.w, bh - 2, UI_EDGE, 255);
        }
        if (st & EIDOS_UI_CLICK) {
            clicked = i;
        }
        ui_keycap(c, x, y + 2, key);
        x += kw + 4;
        x = ui_text(c, x, y + 2 + ui_text_y(13, UI_FONT_SMALL), what, UI_LIGHT,
                    UI_EDGE, UI_FONT_SMALL, 1) + 10;
    }
    return clicked;
}

/* ------------------------------------------------------------------ */
/* The field: the C-Gear bar                                           */
/* ------------------------------------------------------------------ */

int g_field_show_cgear;            /* the C-Gear's sheet is open          */
int g_ui_tracker_want;                  /* engine/access asks for the Tracker, which has only a mouse button */
static int g_show_tracker;          /* the Tracker panel is up (engine/ui/tracker.c) */
/* pixels the bar is slid up; it starts out of sight, so a field that opens
 * with an event (the season card after loading a save) never shows it */
#define BAR_HIDDEN 17
static int g_bar_slide = BAR_HIDDEN;

/* The place-name banner (FIELD_PLACE_NAME): the game draws it across the
 * top of the screen when the player enters a town or a route.  Its state
 * (+0x3C) is 0 while it is idle. */
extern void *FIELDMAP_GetPlaceName(void *fieldMap) __attribute__((weak));
/* A character's close-up is up (N's, in story scenes): 0 no, 1 yes, 2 yes with its wide background (sdk/closeup.c). */
extern int eidos_closeup_up(void) __attribute__((weak));
extern void g2d_hw_stand_in_main_bgs(u32 mask) __attribute__((weak));
/* An event runs (a script, the season card when a save is loaded): the
 * player has no menu then, and the bar keeps out of the way. */
extern int GAMESYSTEM_IsEventActive(void *gameSystem) __attribute__((weak));

/* The place's name in the bar, and the name before it while the bar's
 * name changes: the old one fades out over NAME_OUT frames, the new one in
 * over NAME_IN (only when the words change: a building's own floor and its
 * town have the same name, and nothing moves). */
#define NAME_OUT 16u
#define NAME_IN  24u
static char g_bar_name[64], g_bar_prev[64];

const char *ui_page_place(void)
{
    return g_bar_name;
}

static u32 g_bar_fade = NAME_OUT + NAME_IN;

static int banner_shown(const FieldNow *f)
{
    const u8 *pn;

    if (FIELDMAP_GetPlaceName == NULL || f->fm == NULL) {
        return 0;
    }
    pn = (const u8 *)FIELDMAP_GetPlaceName(f->fm);
    return pn != NULL && rd32(pn, 0x3C) != 0;
}

/* A text that holds the game (a talk, a scene, the Union Room's talks, which run with no event): not the
 * balloon of a passer-by, under which the player walks on. */
static int text_holds(const FieldNow *f)
{
    return f->mode != 0 || (GAMESYSTEM_IsEventActive != NULL && GAMESYSTEM_IsEventActive(f->gs) != 0);
}

static int field_match(void)
{
    FieldNow f;

    if (!field_now(&f)) {
        return 0;
    }
    /* mode 7 is the save report; the start menu's save has its own recipe
     * (engine/ui/menus/, before this one), so a mode 7 here is a script's
     * save (a receptionist's "Would you like to save the game?"): the
     * world, its yes/no as a choice list, the report left out */
    if (f.mode == 0 || f.mode == 5 || f.mode == 7 || f.mode == 8) {
        u8 *list, *win;

        field_logf_scene("field");
        cgear_page_want();
        /* the game's text at the game's own size (not while the C-Gear's
         * start-up shows on the bar: the bar keeps its size until it goes) */
        if (!field_intro_showing() && ((ui_textbox_field_active(f.fm) && text_holds(&f)) || field_choices_now(&f, &list, &win)
                                 || field_item_show_active())) {
            eidos_ui_want_ds_scale();
        }
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The field's choice lists                                            */
/* ------------------------------------------------------------------ */

/*
 * A script's list menu (a receptionist's "Enter the Union Room / Info /
 * Cancel") and its yes/no window are overlay 21's FieldMenuFunc: a window
 * on the upper screen, a BmpMenuList the keys move.  In the one-screen view
 * that window is covered by a list in the interface's own style, at the
 * same place and with the same rows.  The game's cursor is the marked row
 * and moves only by UP and DOWN presses, so the game plays its own sound
 * and prints the row's help as it does for the keys.  The mouse: the cursor
 * follows the pointer and a click picks the row (A).  A finger: a tap on
 * another row moves the cursor there, a tap on the cursor's row picks it.
 * A tap outside the list does nothing; a right click is B.
 *
 * The open window is found from the game's current event: the script's
 * list event (SCRCMD_MSGWIN_MenuEventMain: the menu is in the script's
 * common work, ScrcmdCommonWork.menu.fieldMenu) or its yes/no event
 * (SCRCMD_MSGWIN_YesNoEventMain: YesNoEventWork.menu), each at its waiting
 * step (2).
 */

extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));
extern int ov021_SCRCMD_MSGWIN_MenuEventMain(void *ev, int *seq, void *work) __attribute__((weak));
extern int ov021_SCRCMD_MSGWIN_YesNoEventMain(void *ev, int *seq, void *work) __attribute__((weak));

/* Finds the script's open list and its window (overlay 21's FieldMenuFunc:
 * bmpWin +0x08, menuList +0x10). */
extern int bw_ui_field_menu_now(const void **menuList, const void **bmpWin) WEAK;

int field_choices_now(const FieldNow *f, u8 **list, u8 **win)
{
    u8 *ev, *work, *fmf = NULL;
    uintptr_t func;

    *list = *win = NULL;
    /* any list the field runs (stubs/ov/patch_ov021_field_msgbg.c): the
     * Union Room's talk menu, the Battle Subway's, the scripts' */
    if (bw_ui_field_menu_now != NULL) {
        const void *l, *w;

        if (bw_ui_field_menu_now(&l, &w) && w != NULL && (rd16((const u8 *)w, 0) & 0x7FFFu) == 0x7FB2u) {
            *list = (u8 *)l;
            *win = (u8 *)w;
            return 1;
        }
    }
    if (GAMESYSTEM_GetEvent == NULL) {
        return 0;
    }
    ev = (u8 *)GAMESYSTEM_GetEvent(f->gs);
    if (ev == NULL || rd32(ev, 8) != 2u) {
        return 0;
    }
    func = (uintptr_t)rd32(ev, 4);
    work = rdp(ev, 0x0C);
    if (work == NULL) {
        return 0;
    }
    if (ov021_SCRCMD_MSGWIN_MenuEventMain != NULL
        && func == (uintptr_t)ov021_SCRCMD_MSGWIN_MenuEventMain) {
        u8 *cmd = rdp(work, 0), *common = cmd != NULL ? rdp(cmd, 0x20) : NULL;

        fmf = common != NULL ? rdp(common, 0x34 + 0x1C) : NULL;
    } else if (ov021_SCRCMD_MSGWIN_YesNoEventMain != NULL
               && func == (uintptr_t)ov021_SCRCMD_MSGWIN_YesNoEventMain) {
        fmf = rdp(work, 8);
    }
    if (fmf == NULL) {
        return 0;
    }
    *list = rdp(fmf, 0x10);
    *win = rdp(fmf, 0x08);
    return *list != NULL && *win != NULL && (*win)[2] < 4;   /* the upper screen */
}

/*
 * Draws the open choice list, if there is one (engine/ui/choice_list.h),
 * over the world's DS screen: the window's height, centred.  Returns 1
 * while one is open (the caller's own clicks on the world wait).
 */

extern void g2d_hw_hide_main_bgs(u32 mask) WEAK;
extern void bw_ui_text_set_own(int on) WEAK;

/* A text box of the field is up this frame (field_text drew it). */
int g_field_text_up;

/* Where the world's DS screen sits on the canvas (engine/platform/
 * geometry.c): the window's height, centred, on a window 4:3 or wider; the
 * window's width, centred, on a narrower one (a tablet held upright). */
void field_world_place(const EidosUiCtx *c, float *s, float *ox, float *oy)
{
    float cw = (float)c->canvas->w, ch = (float)c->canvas->h;

    if (cw * 3.0f >= ch * 4.0f) {
        *s = ch / 192.0f;
        *ox = (cw - 256.0f * *s) * 0.5f;
        *oy = 0.0f;
    } else {
        *s = cw / 256.0f;
        *ox = 0.0f;
        *oy = (ch - 192.0f * *s) * 0.5f;
    }
}

/* The bar a theme draws (theme_pages.h).  Its spots are the last frame's
 * until it is drawn again: the pointer's light comes from them. */
static UiFieldBar g_bar_page;
static char g_bar_clock[8];

static int page_bar_h(void)
{
    return g_bar_page.height > 0 ? g_bar_page.height : ui_top_bar_h();
}

/* What is said, when the theme draws it (theme_pages.h's field_talk):
 * field_text reads the windows, field_talk_page draws them with the answers. */
static UiFieldTalk g_talk;
static u32 g_talk_open, g_talk_seen;
static int g_talk_hint;                 /* the key hint tapped on it, -1 none  */

/* The clerk's question, "Buy" and "Sell": only Black and White open a window
 * with the money beside it. */
static int talk_of_shop(const UiAnswers *a)
{
    enum { TEXT_SCRIPT = 3, BANK_SHOP = 424, LINE_BUY = 5, LINE_SELL = 6 };

    return a->n >= 2 && a->first == 0 && a->label[0] != NULL && a->label[1] != NULL && a->label[0][0] != '\0'
        && strcmp(a->label[0], ui_game_line(TEXT_SCRIPT, BANK_SHOP, LINE_BUY)) == 0
        && strcmp(a->label[1], ui_game_line(TEXT_SCRIPT, BANK_SHOP, LINE_SELL)) == 0;
}

/* `keys`: it waits for the player (a passer-by's words do not). */
/* The first row the words take now, or the canvas's end. */
int field_talk_top(const EidosUiCtx *c)
{
    return (g_talk.n > 0 || g_talk.ask.n > 0) && g_talk.top > 0 ? g_talk.top : c->canvas->h;
}

void field_talk_page(EidosUiCtx *c, const EidosUiFrame *in, int keys)
{
    UiPageHints *h = &g_talk.hints;

    g_talk_hint = -1;
    if (g_talk.n == 0 && g_talk.ask.n == 0 && g_talk.money == NULL) {
        return;
    }
    if (in->frame - g_talk_seen > 2u) {
        g_talk_open = in->frame;
    }
    g_talk_seen = in->frame;
    ui_page_in(c, in, &g_talk.in);
    g_talk.in.age = in->frame - g_talk_open;
    g_talk.in.closing = UI_NEVER;
    g_talk.bar = g_bar_slide > page_bar_h() ? 0 : page_bar_h() - g_bar_slide;
    h->n = 0;
    h->right = "";
    h->right_button = 0;
    if (g_talk.ask.n > 0) {
        h->hint[0].key = "A";
        h->hint[0].what = ui_tr("Choose");
        h->hint[1].key = "B";
        h->hint[1].what = ui_tr("Back");
        h->hint[2].key = "Up Down";
        h->hint[2].what = ui_tr("Move");
        h->n = 3;
    } else if (keys) {
        h->hint[0].key = "A";
        h->hint[0].what = ui_tr("Next");
        h->n = 1;
    }
    {
        void *gd = GAMESYSTEM_GetGameData != NULL && ui_game_system() != NULL ? GAMESYSTEM_GetGameData(ui_game_system()) : NULL;

        g_talk.purse = (g_talk.money != NULL || talk_of_shop(&g_talk.ask)) && gd != NULL && GAME_DATA_GetMiscSave != NULL && MISC_GetMoney != NULL
                     ? (int)MISC_GetMoney(GAME_DATA_GetMiscSave(gd)) : UI_NO_VALUE;
    }
    ui_theme_pages()->field_talk(c, &g_talk);
    g_talk_hint = ui_page_hints_input(h);
}

int field_text(EidosUiCtx *c, const FieldNow *f)
{
    u8 *list = NULL, *win = NULL;
    float s, ox, oy;
    u32 hide;
    int text;

    field_world_place(c, &s, &ox, &oy);
    if (bw_ui_text_set_own != NULL) {
        bw_ui_text_set_own(1);
    }
    (void)field_choices_now(f, &list, &win);
    if (UI_THEME_PAGE(field_talk)) {
        hide = ui_textbox_field_said(f->fm, ox, oy, s, win, g_talk.said, UI_SAID_MAX, &g_talk.n, &g_talk.money);
    } else {
        hide = ui_textbox_field(c, f->fm, ox, oy, s, win);
    }
    if (win != NULL && win[2] < 4) {
        hide |= 1u << win[2];           /* an open list's window: ours shows */
    }
    /* the card goes with the box: not while the game holds its window open
     * with the text already cleared (it closes it some frames later) */
    field_item_card(c, f, hide != 0 && ui_textbox_field_drawn() > 0);
    text = hide != 0;
    /* the season's scoreboard stays the game's own (the player prefers it);
     * the game's place-name banner is left out: the bar's name changes
     * instead */
    if (banner_shown(f)) {
        hide |= 0x8u | 0x10u;           /* the game's banner: BG3, its letters */
    }
    {
        static u32 s_last_hide;
        static int s_hide_hold;

        if (hide != 0) {
            s_last_hide = hide;
            s_hide_hold = 2;
        } else if (s_hide_hold > 0) {
            hide = s_last_hide;
            s_hide_hold--;
        }
    }
    if (g2d_hw_hide_main_bgs != NULL) {
        g2d_hw_hide_main_bgs(hide);
    }
    return text;
}

/*
 * The item a script just gave (mock-up "item_get"): while the game's
 * "obtained" message is up, a card above it with the item's icon, its
 * name and its pocket (the Bag's own words).  The script command that puts
 * the item in the Bag tells the port which one (bw_ui_item_got,
 * stubs/ov/patch_ov021_scrcmd_trainer_audio_item.c); the card shows from
 * that moment until the message closes.
 */

/* The registered items as the theme's page; 0: there is no list yet. */
static int items_page(EidosUiCtx *c, const EidosUiFrame *in, const void *list, u32 age)
{
    static UiFieldList m;
    int i;

    if (!ui_answers_read(list, in, &m.list)) {
        return 0;
    }
    for (i = 0; i < m.list.n; i++) {
        m.list.icon[i] = field_shortcut_icon(m.list.label[i]);
    }
    ui_page_in(c, in, &m.in);
    m.in.age = age;
    m.in.closing = UI_NEVER;
    m.title = ui_tr("REGISTERED");
    m.from = g_bar_page.button[UI_BAR_ITEM].spot;
    m.bar = page_bar_h();
    m.hints.hint[0].key = "A";
    m.hints.hint[0].what = ui_tr("Use");
    m.hints.hint[1].key = "B";
    m.hints.hint[1].what = ui_tr("Close");
    m.hints.hint[2].key = "SELECT";
    m.hints.hint[2].what = ui_tr("Reorder");
    m.hints.n = 3;
    m.hints.right = "";
    ui_theme_pages()->field_list(c, &m);
    (void)ui_page_hints_input(&m.hints);
    ui_answers_input(list, in, &m.list);
    return 1;
}

static int field_choices(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f)
{
    u8 *list, *win;
    float s, ox, oy;
    int style;

    field_world_place(c, &s, &ox, &oy);
    g_field_shortcut_was = g_field_shortcut_open;
    g_field_shortcut_open = 0;
    {
        u8 *sm = field_shortcut_now(f);

        if (sm != NULL) {
            /* under the top bar's Item button; it unrolls from the button */
            int x = g_field_item_btn_x >= 0 ? g_field_item_btn_x + 4 : c->canvas->w / 2 - 110;     /* the button's left edge */
            int top = g_field_item_btn_bh > 0 ? g_field_item_btn_bh : 14, drawn;                   /* the bar's foot */
            u32 age;
            EidosUiRect saved;

            if (!g_field_shortcut_was) {
                g_field_shortcut_since = in->frame;
            }
            age = in->frame - g_field_shortcut_since;
            if (UI_THEME_PAGE(field_list)) {
                if (items_page(c, in, rdp(sm, 4), age)) {
                    g_field_shortcut_open = 1;
                    if (field_right_click(in)) {
                        eidos_ui_press(BW_KEY_B, 2);
                    }
                    return 1;
                }
                return 0;
            }
            ui_push(c, 0, 0, &saved);
            if (age < 8u) {
                /* a sheet that grows down from the button: its foot comes
                 * down, its rows stay in place */
                ui_clip(c, 0, top, c->canvas->w, 4 + (int)(age + 1u) * (int)(age + 1u) * 3);
            }
            ui_choice_list_place(x, top, 132, ui_tr("REGISTERED"), field_shortcut_icon);
            drawn = ui_choice_list(c, in, rdp(sm, 4), rdp(sm, 8), ox, oy, s, UI_CHOICE_SYSTEM);
            ui_pop(c, 0, 0, &saved);
            if (drawn) {
                static const char *const hints[] = { "A", "Use", "B", "Close", "SELECT", "Reorder" };
                static const u32 keys[] = { BW_KEY_A, BW_KEY_B, BW_KEY_SELECT };

                ui_hints(c, c->canvas->h - ui_bar_h(c), c->canvas->w, hints, 3, keys);
                g_field_shortcut_open = 1;
                if (field_right_click(in)) {
                    eidos_ui_press(BW_KEY_B, 2);
                }
                return 1;
            }
        }
    }
    if (UI_THEME_PAGE(field_talk)) {
        const int open = field_choices_now(f, &list, &win) && ui_answers_read(list, in, &g_talk.ask);

        if (!open) {
            g_talk.ask.n = 0;
            ui_choice_list_idle();
        }
        field_talk_page(c, in, open || text_holds(f));
        field_note_page(c, in, field_talk_top(c));
        if (open) {
            ui_answers_input(list, in, &g_talk.ask);
            if (field_right_click(in)) {
                eidos_ui_press(BW_KEY_B, 2);
            }
        }
        return open;
    }
    if (!field_choices_now(f, &list, &win)) {
        ui_choice_list_idle();
        return 0;
    }
    /* the list takes the style of the box it answers */
    style = ui_textbox_field_kind(f->fm, win) == UI_TEXTBOX_SYSTEM ? UI_CHOICE_SYSTEM : UI_CHOICE_WHITE;
    if (!ui_choice_list(c, in, list, win, ox, oy, s, style)) {
        return 0;
    }
    if (field_right_click(in)) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    return 1;
}

/* The game's screen capture on the top screen's 2D: a door (and other
 * scene changes) captures the old picture and shows it as a bitmap BG2
 * (BG mode 5) blended over the new world.  That picture is the DS's
 * 256x192 only, so in the wide view it is not shown: the world (or its
 * kept picture) is. */
static int capture_bg_shown(void)
{
    u32 dispcnt = bw_io_read32(0x04000000u);

    return (dispcnt & 7u) >= 3u && (dispcnt & 0x400u) != 0u;
}

/* How much of the captured picture covers the world, 0..16: all of it
 * while the 3D layer is off (the new scene loads behind it), then the
 * first-target weight of the game's blend while it fades out. */
static int capture_mix(void)
{
    u32 dispcnt = bw_io_read32(0x04000000u), bldcnt, eva;

    if (!capture_bg_shown()) {
        return 0;
    }
    if ((dispcnt & 0x100u) == 0u) {
        return 16;
    }
    bldcnt = bw_io_read16(0x04000050u);
    if (((bldcnt >> 6) & 3u) != 1u || (bldcnt & 0x04u) == 0u) {
        return 16;
    }
    eva = bw_io_read16(0x04000052u) & 0x1Fu;
    return eva > 16u ? 16 : (int)eva;
}
extern int ov020_EL_SCOREBOARD_EventMain(void *ev, int *seq, void *work) __attribute__((weak));

static int season_sign_shown(void)
{
    void *gs = ui_game_system();
    const u8 *ev = gs != NULL && GAMESYSTEM_GetEvent != NULL ? (const u8 *)GAMESYSTEM_GetEvent(gs) : NULL;
    u32 dispcnt = bw_io_read32(0x04000000u);

    return ev != NULL && ov020_EL_SCOREBOARD_EventMain != NULL
           && (uintptr_t)rd32(ev, 4) == (uintptr_t)ov020_EL_SCOREBOARD_EventMain
           && (dispcnt & 0x100u) == 0u && (dispcnt & 0x800u) != 0u;
}

/* The field's draw mode (FIELDMAP_GetDrawMode): 2 while an encounter
 * effect draws its model over a capture of the screen (ov076
 * ENCEFF_ModelSceneEventMain, ov075's screen texture). */
extern int ov021_FIELDMAP_GetDrawMode(void *fieldMap) __attribute__((weak));

/* Whether the renderer draws an effect's capture from the wide picture
 * (engine/g3d/hw3d.h): then the effect widens itself and needs no stretch. */
extern int g3d_hw_wide_capture(void);

static int encounter_effect(void)
{
    void *gs = ui_game_system();
    void *fm = gs != NULL ? *(void **)((u8 *)gs + 0x20) : NULL;

    return fm != NULL && ov021_FIELDMAP_GetDrawMode != NULL && ov021_FIELDMAP_GetDrawMode(fm) == 2;
}

/* The button unfolds the Tracker's sheet, and folds it again. */
static void tracker_button(void)
{
    g_show_tracker = !g_show_tracker;
    if (g_show_tracker) {
        g_field_show_cgear = 0;
        ui_tracker_open();
        eidos_ui_sound(0x54C);
    } else {
        eidos_ui_sound(0x551);
    }
}

/* What the bar tells: the place, the time, the links. */
#define GEAR_LIGHT  0x26C          /* u16: the colours the infrared, online and wireless hexagons glow in */
#define GEAR_GLOW   0x44A          /* u8: how they glow, 0 not yet */

typedef struct BarNow {
    char place[64];
    int hour, minute, second;
    int radio;                      /* the C-Gear's radio is on */
    int infrared, online, wireless; /* and hears something of the kind */
} BarNow;

/*
 * A lamp of the bar is on while the C-Gear's hexagons of its kind glow for something heard: people or a connection
 * close by (wireless), an access point (online).  Colours 0 to 4 are those, 5 to 8 the resting ones.  The bar over the
 * DS's other screens (infowin) lights its lamps for the same.
 */
static int gear_hears(const u8 *gear, int kind)
{
    return gear[0x45A] != 0 && gear[GEAR_GLOW + kind] != 0 && rd16(gear, GEAR_LIGHT + 2 * kind) < 5;
}

static void bar_read(const FieldNow *f, const EidosUiFrame *in, BarNow *b)
{
    const u32 zone = rd16(f->fm, 0xD8);
    u32 t3[3] = { 0, 0, 0 };
    int have_time = 0;

    memset(b, 0, sizeof *b);
    if (ZONEDATA_GetPlaceNameId != NULL) {
        if (ZONEDATA_GetPlaceNameId(zone) != 0u) {
            msg_text(0x59, ZONEDATA_GetPlaceNameId(zone), b->place, (int)sizeof(b->place));
        } else if (ZONEDATA_IsUnionRoom != NULL && ZONEDATA_IsUnionRoom(zone) == 1u) {
            snprintf(b->place, sizeof b->place, "%s", ui_tr("Union Room"));     /* (its name in the game is a line of dashes) */
        }
        if (getenv("EIDOS_UI_FIELD_DEBUG") != NULL && (in->frame % 100) == 0) {
            fprintf(stderr, "eidos: ui field: zone %u place id %u '%s'\n", zone,
                    ZONEDATA_GetPlaceNameId(zone), b->place);
        }
    }
    if (GF_STANDARD_GetCachedTime != NULL) {
        GF_STANDARD_GetCachedTime(t3);
        have_time = t3[0] < 24 && t3[1] < 60;
    }
    if (!have_time) {
        time_t tt = time(NULL);
        struct tm tmb;
        struct tm *tmv = bw_localtime((long long)tt, &tmb) == 0 ? &tmb : NULL;

        if (tmv != NULL) {
            t3[0] = (u32)tmv->tm_hour;
            t3[1] = (u32)tmv->tm_min;
            t3[2] = (u32)tmv->tm_sec;
        }
    }
    b->hour = (int)(t3[0] % 100u);
    b->minute = (int)(t3[1] % 100u);
    b->second = (int)t3[2];
    g_field_cgear_panel = f->mode == 0 ? (void *)f->panel : NULL;
    if (f->panel != NULL && (f->mode == 0 || f->mode == 8)) {
        b->radio = f->panel[0x45A] != 0;
        b->infrared = gear_hears((const u8 *)f->panel, 0);
        b->online = gear_hears((const u8 *)f->panel, 1);
        b->wireless = gear_hears((const u8 *)f->panel, 2);
    }
}

/* The bar's name is `place` from now on: another one than before fades in. */
static void bar_name(const char *place)
{
    if (strcmp(place, g_bar_name) != 0) {
        if (g_bar_name[0] != '\0') {
            snprintf(g_bar_prev, sizeof g_bar_prev, "%s", g_bar_name);
            g_bar_fade = 0;
        }
        snprintf(g_bar_name, sizeof g_bar_name, "%s", place);
    }
}

static void bar_fill(const EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f, int slide)
{
    UiFieldBar *m = &g_bar_page;
    static const char *const lamps[UI_BAR_LAMPS] = { "IR", "ONLINE", "WIRELESS" };
    static u32 since, last;
    UiSpot was[UI_BAR_BUTTONS];
    BarNow now;
    int i;

    bar_read(f, in, &now);
    bar_name(now.place);
    if (in->frame - last > 2u) {
        since = in->frame;
    }
    last = in->frame;
    snprintf(g_bar_clock, sizeof g_bar_clock, "%02d:%02d", now.hour, now.minute);
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - since;
    m->in.closing = UI_NEVER;
    m->away = slide * 256 / (page_bar_h() + 1);
    m->bare = g_field_bar_bare;
    m->place = g_bar_name;
    m->place_before = g_bar_prev;
    m->place_mix = (int)(g_bar_fade * 256u / (NAME_OUT + NAME_IN));
    if (g_bar_fade < NAME_OUT + NAME_IN) {
        g_bar_fade++;
    }
    m->clock = g_bar_clock;
    m->colon = (now.second & 1) == 0;
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        UiFieldBarButton *b = &m->button[i];

        was[i] = b->spot;
        memset(b, 0, sizeof *b);
        b->key = "";
        b->shown = !g_field_bar_bare;
        b->lit = b->shown && (ui_spot_hit(&was[i]) & EIDOS_UI_HOVER) != 0;
    }
    m->button[UI_BAR_GEAR].label = ui_tr("C-GEAR");
    m->button[UI_BAR_GEAR].shown = !g_field_bar_bare && (f->mode == 0 || f->mode == 8);     /* this save has a C-Gear */
    m->button[UI_BAR_GEAR].lit |= g_field_show_cgear != 0;
    m->button[UI_BAR_ITEM].label = ui_tr("Item");
    m->button[UI_BAR_ITEM].key = "Y";
    /* with the Dowsing Machine on, X puts it away and no menu opens */
    m->button[UI_BAR_MENU].label = ui_tr(f->mode == 6 ? "Close" : "Menu");
    m->button[UI_BAR_MENU].key = "X";
    m->button[UI_BAR_TRACKER].label = ui_tr("Tracker");
    m->button[UI_BAR_TRACKER].shown = !g_field_bar_bare && ui_tracker_available();
    m->button[UI_BAR_TRACKER].lit |= g_show_tracker != 0;
    for (i = 0; i < UI_BAR_LAMPS; i++) {
        m->lamp[i].name = ui_tr(lamps[i]);
    }
    m->lamp[UI_LAMP_WIRELESS].on = now.wireless;
    m->lamp[UI_LAMP_ONLINE].on = now.online;
    m->lamp[UI_LAMP_INFRARED].on = now.infrared;
    m->battery = 3;
}

UiFieldBar *ui_page_field_bar(const EidosUiCtx *c, const EidosUiFrame *in)
{
    FieldNow f;
    int i;

    if (!field_now(&f)) {
        return NULL;
    }
    bar_fill(c, in, &f, 0);
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        g_bar_page.button[i].off = 1;
        g_bar_page.button[i].lit = 0;
    }
    return &g_bar_page;
}

const UiFieldBar *field_bar_page(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f, int slide, FieldBarHits *hit)
{
    UiFieldBar *m = &g_bar_page;
    EidosUiRect whole = { 0, 0, 0, 0 };
    int i;

    bar_fill(c, in, f, slide);
    ui_theme_pages()->field_bar(c, m);

    memset(hit, 0, sizeof *hit);
    whole.w = m->in.w;
    whole.h = m->height;
    hit->bar = slide == 0 && !g_field_bar_bare ? eidos_ui_hit(whole) : 0;
    for (i = 0; i < UI_BAR_BUTTONS && hit->bar != 0; i++) {
        hit->button[i] = m->button[i].shown && !m->button[i].off ? ui_spot_hit(&m->button[i].spot) : 0;
    }
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        if (hit->button[i] != 0) {
            hit->bar = 0;               /* a click on a button is not one on the bar */
        }
    }
    return m;
}

static void field_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    FieldNow f;
    int cw = c->canvas->w, ch = c->canvas->h;
    const int paged = UI_THEME_PAGE(field_bar), bh = paged ? page_bar_h() : ui_top_bar_h();
    int held = 0;                   /* the bar stands, but something holds the game */
    char place[64], clock[8], s_m[4];
    BarNow now;
    EidosUiRect bar;
    int st_bar, x, open_menu = 0, use_item = 0, st, choosing;
    int wide = cw >= 400, tab_w, tab_l, tab_r, tracker_w = 0;
    EidosUiRect saved_clip;

    if (getenv("EIDOS_UI_FIELD_DEBUG") != NULL) {
        int ok = field_now(&f);
        fprintf(stderr, "eidos: ui field %u ok %d main %u dispcnt %08x bldcnt %04x alpha %04x cap %08x\n", in->frame, ok, ok ? f.main_state : 0u, (unsigned)bw_io_read32(0x04000000u), (unsigned)bw_io_read16(0x04000050u), (unsigned)bw_io_read16(0x04000052u), (unsigned)bw_io_read32(0x04000064u));
    }
    if (season_sign_shown()) {
        /* the game's own screen, its word on black, not the field's last
         * picture faded to black over it; no bar */
        view->mode = EIDOS_VIEW_WORLD;
        (void)eidos_ui_screen(in, 0);
        return;
    }
    /* right after the menu the field is still settling (its main state
     * is not back to running for some 20 frames): the bar stays all the
     * same, so it does not blink out between the menu and the field */
    if (!field_now(&f) || (f.main_state != 1 && in->frame - g_field_menu_last_frame > 90u)) {
        /* not running yet (the start sequence, the season card) or closing
         * (a zone change, a door): the world alone, no bar, so nothing
         * flashes; while the game shows no wide world (a door shows a
         * capture of its screen) its last picture stands, faded */
        view->mode = EIDOS_VIEW_WORLD;
        view->keep_world = 1;
        view->hide_2d = capture_bg_shown();
        view->cap_mix = capture_mix();
        view->stretch = encounter_effect() && !g3d_hw_wide_capture();
        if (field_cutin_other(&f)) {
            /* a cut-in as the battle starts (the VS banner) */
            field_cutin_view(view, &f, cw, ch);
        }
        return;
    }
    {
        /* EIDOS_UI_FIELD_CGEAR=<frame>: the C-GEAR button is clicked at
         * that frame (scripted runs have no pointer) */
        const char *e = getenv("EIDOS_UI_FIELD_CGEAR");

        if (e != NULL && in->frame == (u32)atoi(e) && (f.mode == 0 || f.mode == 8)) {
            g_field_show_cgear = 1;
        }
    }
    if (getenv("EIDOS_UI_EVENT_LOG") != NULL && GAMESYSTEM_IsEventActive != NULL) {
        static int last = -1;
        int ev = GAMESYSTEM_IsEventActive(f.gs) != 0;

        if (ev != last) {
            fprintf(stderr, "eidos: ui field %u event %d mode %u\n", in->frame, ev, f.mode);
            last = ev;
        }
    }
    if (g_field_show_cgear && f.mode != 0 && f.mode != 8) {
        g_field_show_cgear = 0;                   /* no C-Gear panel here         */
    }
    /* the C-Gear's first start-up: the bar's sheet shows it */
    if (cgear_intro(&f)) {
        if (g_field_intro_t < 0) {
            g_field_intro_t = 0;
            g_field_intro_shown = 0;
            g_field_intro_fold = 0;
            g_field_intro_done = 0;
            g_field_show_cgear = 0;               /* the sheet is the start-up's  */
            g_show_tracker = 0;
        } else {
            g_field_intro_t++;
        }
    } else if (g_field_intro_t >= 0) {
        g_field_intro_t = -1;
        if (!g_field_intro_done) {
            g_field_intro_fold = INTRO_UNFOLD;    /* it folds back into the bar   */
            g_field_intro_done = 1;
        }
    }
    if (g_field_intro_t >= 0 && g_field_intro_done && f.panel != NULL && rdp(f.panel, 0) == (const void *)ov029_C_GEAR_StepOpen) {
        /* Our sheet has shown the start-up and folded; the game's own goes on
         * some six seconds on the lower screen, which this view has not, and
         * the scientist waits for it.  It is ended now by the game's own short
         * way (C_GEAR_StepOpen's phase 7, the way it takes when it finds a GBA
         * cartridge: the splash goes, the board flashes and settles, the intro
         * ends): CGearWork.phase at 0x455, once the splash is up (phase 1). */
        u8 phase = f.panel[0x455];

        if (phase >= 1 && phase <= 5) {
            f.panel[0x455] = 7;
        }
    }

    {
        /* EIDOS_UI_FIELD_TRACKER=<frame>: the Tracker button is clicked at
         * that frame (scripted runs have no pointer) */
        const char *e = getenv("EIDOS_UI_FIELD_TRACKER");

        if ((g_ui_tracker_want || (e != NULL && in->frame == (u32)atoi(e))) && ui_tracker_available()) {
            g_show_tracker = 1;
            ui_tracker_open();
        }
        g_ui_tracker_want = 0;
    }
    if (g_show_tracker && !ui_tracker_available()) {
        g_show_tracker = 0;                 /* the mod's data went away     */
    }

    view->mode = EIDOS_VIEW_WORLD;
    view->keep_world = 1;
    if (eidos_closeup_up != NULL && eidos_closeup_up() == 2 && g2d_hw_stand_in_main_bgs != NULL) {
        g2d_hw_stand_in_main_bgs(1u << 2);      /* the game's background, one DS screen wide: ours is the 3D (#99) */
    } else {
        view->ds_only = eidos_closeup_up != NULL && eidos_closeup_up() != 0;    /* black beside it, not the map */
    }
    view->hide_2d = capture_bg_shown();
    view->cap_mix = capture_mix();
    view->stretch = encounter_effect() && !g3d_hw_wide_capture();

    if (g_field_show_cgear == 2) {
        /* the page of the C-Gear's colours, over the field; an event ends it */
        if (f.mode != 0 || (GAMESYSTEM_IsEventActive != NULL && GAMESYSTEM_IsEventActive(f.gs) != 0)) {
            g_field_show_cgear = 0;
        } else {
            if (cgear_page_custom(c, view, in)) {
                g_field_show_cgear = 1;     /* back to the menu it was opened from */
            }
            return;
        }
    }

    /* While an event runs, the bar slides up out of the way and comes back
     * after.  It stays through the game's place-name banner: its own name
     * changes instead. */
    g_field_text_up = 0;
    g_field_item_card_drawn = 0;
    g_talk_hint = -1;
    if (!view->hide_2d) {
        field_weather(c, &f);           /* (under everything of ours) */
    }
    if (!plain_field()) {
        g_field_text_up = field_text(c, &f);
    }
    if (field_item_show(c, &f) || field_mon_show(c, &f)) {
        /* the game's cut-in freezes its screen (a capture behind its 3D)
         * and flashes it white: the world holds its last wide picture from
         * the cut-in's start instead, under ours, so the kept picture is
         * never the white flash */
        view->hide_2d = 1;
        view->cap_mix = 0;
        view->hold_world = 1;
    } else if (field_cutin_other(&f)) {
        /* another cut-in (a VS banner) */
        field_cutin_view(view, &f, cw, ch);
    }
    choosing = !plain_field() && field_choices(c, in, &f);
    if (g_field_shortcut_open || field_shortcut_any(&f)) {
        /* the game's own list on its screen: hidden for as long as the shortcut's events run, also while the
         * list slides in before ours shows, out after B, and while the field fades to a chosen screen (#72) */
        view->hide_2d = 1;
    }
    if (choosing || g_talk_hint != -1) {
        /* a choice list is open: its own clicks (field_choices); or a key hint was tapped */
    } else if (GAMESYSTEM_IsEventActive != NULL && GAMESYSTEM_IsEventActive(f.gs) != 0) {
        /* An event (a talk, a scene): the game's speech bubbles go on
         * with A or B only (FIELD_MSGBG_KeyWaitCheckAdvance), so a click
         * on the world is A and a right click is B. */
        EidosUiRect all = { 0, 0, cw, ch };

        if ((eidos_ui_hit(all) & EIDOS_UI_CLICK) && !(g_field_stick.on && g_field_stick.moved)) {
            eidos_ui_press(BW_KEY_A, 4);
        } else if (field_right_click(in)) {
            eidos_ui_press(BW_KEY_B, 4);
        }
    }
    /* an event with no text leaves the stick: some want a direction held (the honey walls of Castelia's Gym) */
    field_stick(c, in, bh - g_bar_slide, choosing || (g_field_text_up && text_holds(&f)));
    /* Opening and closing the menu are events too: right after the menu
     * the bar is simply there, fading in with the menu fading out. */
    if (in->frame - g_field_menu_last_frame <= 90u || g_field_shortcut_open || field_shortcut_event(&f)) {
        g_bar_slide = 0;                /* the shortcut list hangs from the bar */
    } else if (field_intro_showing()) {
        /* the C-Gear's start-up comes down from the bar, scene or not */
        g_bar_slide = g_bar_slide > 3 ? g_bar_slide - 3 : 0;
    } else if (choosing || (g_field_text_up && text_holds(&f)) || (GAMESYSTEM_IsEventActive != NULL
                                                                   && GAMESYSTEM_IsEventActive(f.gs) != 0)) {
        /* a list or a text box (the Union Room's talks run with no
         * event; its battle rule card stands at the top of the screen):
         * the bar makes room for them too, but stays for a passer-by's balloon,
         * and where the theme's bar stands through a talk */
        held = paged && g_bar_page.stays && (f.mode == 0 || f.mode == 5 || f.mode == 8     /* the C-Gear, none yet, off */
                                             || (f.mode == 9 && field_power_want()));      /* its power's question, a page */
        g_bar_slide = held ? 0 : g_bar_slide + 3 < bh + 1 ? g_bar_slide + 3 : bh + 1;
    } else {
        g_bar_slide = g_bar_slide > 2 ? g_bar_slide - 2 : 0;
    }
    if (g_bar_slide >= bh + 1) {
        return;
    }

    bar_read(&f, in, &now);
    snprintf(place, sizeof place, "%s", now.place);
    snprintf(clock, sizeof(clock), "%02d", now.hour);
    snprintf(s_m, sizeof(s_m), "%02d", now.minute);
    if (paged) {
        /* the theme draws the bar: what was pressed on it */
        FieldBarHits hit;
        const UiFieldBar *m = field_bar_page(c, in, &f, g_bar_slide, &hit);

        if (held) {
            memset(&hit, 0, sizeof hit);
        }
        g_field_item_btn_x = m->button[UI_BAR_ITEM].spot.r.x;
        g_field_item_btn_bh = bh;
        g_field_cgear_btn_x = m->button[UI_BAR_GEAR].spot.r.x;
        st_bar = hit.bar;
        if (g_field_bar_bare) {
            g_field_show_cgear = 0;
            g_show_tracker = 0;
        }
        open_menu = (hit.button[UI_BAR_MENU] & EIDOS_UI_CLICK) != 0;
        use_item = (hit.button[UI_BAR_ITEM] & EIDOS_UI_CLICK) != 0;
        if (hit.button[UI_BAR_TRACKER] & EIDOS_UI_CLICK) {
            tracker_button();
        }
        if (hit.button[UI_BAR_GEAR] & EIDOS_UI_CLICK) {
            g_field_show_cgear = !g_field_show_cgear;
            g_show_tracker = 0;             /* one sheet at a time */
        }
        goto drawn;
    }

    /* The bar. */
    ui_push(c, 0, -g_bar_slide, &saved_clip);
    bar.x = 0;
    bar.y = 0;
    bar.w = cw;
    bar.h = bh;
    st_bar = eidos_ui_hit(bar);
    if (ui_theme_active()->strip != NULL) {
        ui_theme_active()->strip(c, 0, cw, bh, 0, (st_bar & EIDOS_UI_HOVER) != 0);
    } else {
        ui_fill(c, 0, 0, cw, bh, UI_INK, st_bar & EIDOS_UI_HOVER ? 205 : 170);
        ui_fill(c, 0, bh, cw, 1, UI_EDGE, 200);
    }

    /* The time on its slanted tab in the middle, Menu right of it, Item
     * and the C-Gear left of it: the buttons keep their places whatever
     * the width, and never run under the time.  Buttons come before the
     * bar's own click, so a click on one is not also a click on the bar. */
    tab_w = ui_text_w("00:00", UI_FONT_LARGE) + 24;
    tab_l = cw / 2 - tab_w / 2;
    tab_r = cw / 2 + tab_w / 2;
    st = 0;
    if (g_field_bar_bare) {
        st_bar = 0;
        g_field_show_cgear = 0;
        g_show_tracker = 0;
    } else {
        /* with the Dowsing Machine on, X puts it away and no menu opens */
        const char *menu = f.mode == 6 ? "Close" : "Menu";

        x = tab_r + 6 + small_button_w(menu, "X");
        st = field_small_button(c, &x, 0, menu, bh, "X");
    }
    if (st & EIDOS_UI_CLICK) {
        open_menu = 1;
    }
    if (st & EIDOS_UI_HOVER) {
        st_bar = 0;
    }
    /* the Tracker, right of Menu, while a mod tracks this game */
    tracker_w = 0;
    if (!g_field_bar_bare && ui_tracker_available()) {
        int tst;

        tracker_w = small_button_w("Tracker", NULL) + 4;
        x = tab_r + 6 + small_button_w("Menu", "X") + tracker_w;
        tst = field_small_button(c, &x, 0, "Tracker", bh, NULL);
        if (tst & EIDOS_UI_CLICK) {
            tracker_button();
        }
        if (tst & EIDOS_UI_HOVER) {
            st_bar = 0;
        }
    }

    /* the right group, from the right edge: the battery and the three
     * link lights, their names only while they clear Menu */
    x = cw - 6 - c->safe_r;     /* clear of a phone's notch and corners */
    battery(c, x - 17, 3);
    x -= 24;
    {
        static const char *const names[3] = { "WIRELESS", "ONLINE", "IR" };
        int lit[3];
        int i, named = wide, need = 0;

        for (i = 0; i < 3; i++) {
            need += ui_text_w(ui_tr(names[i]), UI_FONT_SMALL) + 13;
        }
        if (x - need < tab_r + 6 + small_button_w("Menu", "X") + tracker_w + 8) {
            named = 0;
        }
        lit[0] = now.wireless;
        lit[1] = now.online;
        lit[2] = now.infrared;
        for (i = 0; i < 3; i++) {
            int tw = named ? ui_text_w(ui_tr(names[i]), UI_FONT_SMALL) : 0;
            int ty = ui_text_y(bh, UI_FONT_SMALL);

            x -= tw;
            if (named) {
                ui_text(c, x, ty, ui_tr(names[i]), lit[i] ? UI_WHITE : UI_EDGE2, -1, UI_FONT_SMALL, 1);
            }
            x -= 7;
            ui_fill(c, x, bh / 2 - 1, 3, 3, lit[i] ? UI_CYAN : UI_EDGE2, 255);
            x -= 6;
        }
        /* the pictures a second (Display > FPS counter), before the lights */
        if (eidos_settings_get(EIDOS_OPT_FPS) != 0) {
            char fps[16];
            int fw;

            snprintf(fps, sizeof fps, "%d FPS", eidos_shown_fps());
            fw = ui_text_w(fps, UI_FONT_SMALL);
            if (x - 4 - fw >= tab_r + 6 + small_button_w("Menu", "X") + tracker_w + 4) {
                ui_text(c, x - 4 - fw, ui_text_y(bh, UI_FONT_SMALL), fps, UI_WHITE, -1, UI_FONT_SMALL, 1);
                UI_FPS_SEEN();
            }
        }
    }

    /* left of the time: Y, the registered item (the Bicycle, the Dowsing
     * Machine: a touch screen has no key for it), then the C-Gear */
    x = tab_l - 6;
    st = g_field_bar_bare ? 0 : field_small_button(c, &x, 0, "Item", bh, "Y");
    g_field_item_btn_x = x;
    g_field_item_btn_bh = bh;
    if (st & EIDOS_UI_CLICK) {
        use_item = 1;
    }
    if (st & EIDOS_UI_HOVER) {
        st_bar = 0;
    }
    if (f.mode == 0 || f.mode == 8) {           /* this save has a C-Gear */
        /* a narrow window (an iPad): when the place name would not fit
         * beside the full button, the button is the C-Gear's mark alone */
        int name_room = x - small_button_w("C-GEAR", NULL) - 4 - 2 - (14 + c->safe_l);

        if (ui_text_w(place, UI_FONT_LARGE) > name_room) {
            st = field_cgear_mark_button(c, &x, bh);
        } else {
            st = field_small_button(c, &x, 0, "C-GEAR", bh, NULL);
        }
        g_field_cgear_btn_x = x + 4;
        if (st & EIDOS_UI_CLICK) {
            g_field_show_cgear = g_field_show_cgear ? 0 : 1;
            g_show_tracker = 0;             /* one sheet at a time */
            st_bar = 0;
        } else if (st & EIDOS_UI_HOVER) {
            st_bar = 0;
        }
    }

    /* the left: the cursor mark and the place, cut off before the
     * buttons */
    {
        EidosUiRect saved;
        int i, px = 14 + c->safe_l;

        for (i = 0; i < 4; i++) {
            ui_fill(c, 5 + c->safe_l + i, 4 + i, 1, 9 - 2 * i, UI_CYAN, 255);
        }
        bar_name(place);
        if (x - 2 > px) {
            const char *shown = place;
            int a = 255;

            if (g_bar_fade < NAME_OUT + NAME_IN) {
                shown = g_bar_fade < NAME_OUT ? g_bar_prev : place;
                a = g_bar_fade < NAME_OUT ? 255 - (int)(g_bar_fade * 255u / NAME_OUT)
                                          : (int)((g_bar_fade - NAME_OUT) * 255u / NAME_IN);
                g_bar_fade++;
            }
            /* a name still too long for the room takes the small font */
            int font = ui_text_w(shown, UI_FONT_LARGE) > x - 2 - px ? UI_FONT_SMALL : UI_FONT_LARGE;

            ui_push(c, 0, 0, &saved);
            ui_clip(c, px, 0, x - 2 - px, bh);
            ui_text(c, px, ui_text_y(bh, font), shown, mix_rgb(UI_WHITE, BAR_INK, a),
                    a < 128 ? (s32)BAR_INK : (s32)UI_EDGE, font, 1);
            ui_pop(c, 0, 0, &saved);
        }
    }
    /* the middle: the time on its slanted tab */
    field_bar_trapezoid(c, cw / 2, tab_w, bh - 1, st_bar & EIDOS_UI_HOVER);
    {
        /* Clock: hours and minutes at fixed anchored positions so the
         * digits never drift when the colon blinks.  The colon sits at
         * the centre of the tab; h is to its left, m to its right. */
        int colon_w = ui_text_w(":", UI_FONT_LARGE);
        int h_w     = ui_text_w(clock, UI_FONT_LARGE);
        int cy      = ui_text_y(bh - 1, UI_FONT_LARGE);
        int colon_x = cw / 2 - colon_w / 2;
        int h_x     = colon_x - h_w;          /* (the letters' own spacing, as "12:34" in one piece) */
        int m_x     = colon_x + colon_w;

        ui_text(c, h_x, cy, clock, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_text(c, m_x, cy, s_m,   UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        if ((now.second & 1) == 0) {
            ui_text(c, colon_x, cy, ":", UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        }
    }
    ui_pop(c, 0, -g_bar_slide, &saved_clip);
drawn:
    if (g_bar_slide > 0 || held) {
        return;                             /* no clicks while it moves or rests */
    }
    if (g_show_tracker) {
        /* the Tracker: a sheet unfolding from the bar, the keys its own
         * until B */
        if (ui_tracker_run(c, in, cw, ch, bh) || field_right_click(in)) {
            g_show_tracker = 0;
        }
        return;                             /* the bar's clicks wait        */
    }
    if (field_intro_showing()) {
        field_cgear_intro_sheet(c, in, cw, bh);
        if (g_field_intro_fold > 0) {
            g_field_intro_fold--;
        }
        return;                             /* no clicks while it shows     */
    }
    if (g_field_show_cgear == 1) {
        static u32 prev_b;
        int b = (in->buttons & BW_KEY_B) != 0;
        int what;

        if (cgear_page_on()) {
            const CgearLinks l = { now.wireless, now.online, now.radio ? 15 : 0 };

            what = cgear_page_menu(c, in, bh, &l);
            if (what != 0) {
                g_field_show_cgear = what == 2 ? 2 : 0;
            }
            return;                         /* the bar's clicks wait        */
        }
        what = field_cgear_drop(c, in, cw, bh, now.wireless, now.online, now.radio ? 15 : 0);

        if (what == 1 || field_right_click(in) || (b && !prev_b)) {
            g_field_show_cgear = 0;
        }
        prev_b = (u32)b;
        return;                             /* the bar's clicks wait        */
    }
    if ((st_bar & EIDOS_UI_CLICK) || open_menu) {
        eidos_ui_press(BW_KEY_X, 10);
    }
    if (use_item) {
        eidos_ui_press(BW_KEY_Y, 10);
    }
}

void field_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    field_draw(c, view, in);
    field_menu_tail(c, in);
    cgear_page_tail(c, in);
}

static void field_reset(void)
{
    cgear_page_reset();
    g_field_show_cgear = 0;
    g_show_tracker = 0;
    g_field_intro_t = -1;
    g_field_intro_fold = 0;
    g_field_intro_done = 0;
    g_bar_slide = BAR_HIDDEN;
    g_field_stick.on = 0;
}

static const EidosUiRecipe recipe_field = {
    "field", field_match, field_run, field_reset, 0
};
extern u16 bw_io_read16(u32 addr) WEAK;

const EidosUiRecipe *const ui_recipes_field[] = { &field_recipe_menu, &recipe_field, &field_recipe_lower };
const u32 ui_recipes_field_count = 3;

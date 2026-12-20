/*
 * engine/ui/party/list.c -- the party list.
 */

#include "party.h"

extern u32   POKEPARTY_GetCount(const void *party) BW_WEAK;
extern u8    APP_TASKMENU_GetCursorPos(const void *menu) BW_WEAK;

/* The game's touch centres of the six plates (DS pixels). */
static const int k_plate_tap[6][2] = {
    { 64, 32 }, { 192, 40 }, { 64, 80 }, { 192, 88 }, { 64, 128 }, { 192, 136 }
};

typedef struct PartyView {
    const void *work;
    const void *arg;
    int phase, stage, mode, selected, swap_src, touch_mode, switch_enabled;
    int count;                  /* party size                               */
} PartyView;

static int party_read(PartyView *v)
{
    const void *w = party_app_work(91, NULL, NULL);
    const void *arg;
    void *party;

    if (w == NULL) {
        return 0;
    }
    arg = rdp(w, PL_ARG);
    if (arg == NULL) {
        return 0;
    }
    party = rdp(arg, PA_PARTY);
    if (party == NULL) {
        return 0;
    }
    v->work = w;
    v->arg = arg;
    v->phase = (int)rd8(w, PL_PHASE);
    v->stage = (int)rd8(w, PL_INPUTSTAGE);
    v->mode = rds32(arg, PA_MODE);
    v->selected = rds32(w, PL_SELECTED);
    v->swap_src = rds32(w, PL_SWAPSRC);
    v->touch_mode = rds32(w, PL_TOUCHMODE);
    v->switch_enabled = rds32(w, PL_SWITCH_EN);
    v->count = (int)POKEPARTY_GetCount(party);
    return v->count >= 0 && v->count <= 6;
}

/*
 * The labels the teach list (mode 6: a TM or a tutor's move, "ABLE" /
 * "NOT ABLE" / "LEARNED") and the evolution-stone list (mode 16: "ABLE" /
 * "NOT ABLE") print in place of a Pokemon's HP (PLIST_PLATE_DrawMonInfo).
 * The game's own checks decide them (POKELIST_GetMoveLearnStatus,
 * POKELIST_CheckEvolution); they read the personal data and allocate, so
 * they run on the game's thread and the answers are kept here, per plate:
 * the message of bank 157 to print, 0 while not known.
 */

extern int ov091_POKELIST_GetMoveLearnStatus(const void *work, void *mon, u8 slot) BW_WEAK;
extern u32 ov091_POKELIST_CheckEvolution(const void *work, void *mon, u32 item) BW_WEAK;

#define PA_ITEM 0x44            /* PokelistArg.itemId (u16)                  */

static volatile u16 g_pl_label[6];
static const void *volatile g_pl_label_work;
static volatile int g_pl_label_asked;

static int plate_is_mon(const void *work, int i, void **mon);

static void party_labels_game(void *arg)
{
    const void *work = arg;
    const void *pa = rdp(work, PL_ARG);
    int mode = pa != NULL ? rds32(pa, PA_MODE) : -1;
    int teach = mode == 6 || rds32(work, PL_RESTORE18) == 1;
    int i;

    for (i = 0; i < 6; i++) {
        void *mon = NULL;
        u16 msg = 0;

        if (plate_is_mon(work, i, &mon)) {
            if (teach && ov091_POKELIST_GetMoveLearnStatus != NULL) {
                int st = ov091_POKELIST_GetMoveLearnStatus(work, mon, (u8)i);

                msg = st <= 1 ? 0x89 : st == 2 ? 0x8A : 0x8B;
            } else if (mode == 16 && ov091_POKELIST_CheckEvolution != NULL) {
                msg = ov091_POKELIST_CheckEvolution(work, mon, rd16(pa, PA_ITEM)) != 0 ? 0x8C : 0x8D;
            }
        }
        g_pl_label[i] = msg;
    }
    g_pl_label_work = work;
    g_pl_label_asked = 0;
}

/* The label of plate i, or 0; asks the game for the list's labels the first
 * time and again every 30 frames (a Pokemon that learnt the move turns to
 * LEARNED). */
static u16 party_label(const PartyView *v, int i, u32 frame)
{
    static u32 last;

    if (v->mode != 6 && v->mode != 16 && rds32(v->work, PL_RESTORE18) != 1) {
        return 0;
    }
    if (!g_pl_label_asked && (g_pl_label_work != v->work || frame - last >= 30u)) {
        last = frame;
        g_pl_label_asked = eidos_ui_game_call(party_labels_game, (void *)v->work);
    }
    return g_pl_label_work == v->work ? g_pl_label[i] : 0;
}

static int party_match(void)
{
    PartyView v;

    if (!party_read(&v)) {
        return 0;
    }
    /* The plain list, the use-an-item list and the give-an-item list; the
     * list that teaches a move, the battle order list and the like keep
     * the DS screens. */
    if (v.mode != 0 && v.mode != 1 && v.mode != 3 && v.mode != 5 && v.mode != 6 && v.mode != 7 && v.mode != 8
        && v.mode != 9
        && v.mode != 16
        && v.mode != 21 && v.mode != 22 && v.mode != 23 && v.mode != 25 && rds32(v.work, PL_RESTORE18) == 0) {
        /* a mode with no screen here (POKELIST_StartMode has 3, 10 to 12,
         * 14 and 18 besides; giving an item from the party's menu and
         * from the Bag was tried and showed none of them): named in the log
         * once, the two screens show */
        static u32 told;

        if (v.mode >= 0 && v.mode < 32 && (told & (1u << v.mode)) == 0) {
            told |= 1u << v.mode;
            fprintf(stderr, "eidos: one screen: the party list's mode %d has no screen: the two screens show\n", v.mode);
        }
        return 0;
    }
    /* modes 7 and 8: the list back from the summary's "forget a move"
     * after a TM (7; #50: it was not taken, so the list's messages after
     * the move screen showed on the two screens) or another item (8: a
     * Rare Candy's level) taught one, with the game's message
     * ("... did not learn ...", "... forgot ..."); PL_RESTORE18 the same
     * on the way through mode 3; modes 22 and 23: the Pokemon a battle
     * facility enters (the Battle Subway), with CONFIRM and CANCEL;
     * mode 1: the Pokemon a link battle enters (the Union Room's
     * Colosseum), with CONFIRM alone;
     * mode 21: the Egg the Spin Trade takes (no back button);
     * mode 3: the Pokemon a script takes (EVENT_POKE_STATUS_CreatePokeSelectEvent:
     * an in-game trade's, #77);
     * mode 25: the Pokemon a script takes with CONFIRM, SUMMARY and QUIT
     * (the Musical's dress-up; #50's log line named it);
     * mode 9: the Pokemon the Bag gives an item to (pokelist.c: the
     * prompt is message 0xC, "Give to which Pokemon?");
     * mode 6: the Pokemon a TM or a tutor teaches (message 0xE), each with
     * ABLE, NOT ABLE or LEARNED; mode 16: the Pokemon an evolution stone is
     * used on (message 0xD), each with ABLE or NOT ABLE (#24) */
    return 1;
}

/* Plate i of the list's work holds a Pokemon (*mon then); the game's
 * thread asks it (party_labels_game). */
static int plate_is_mon(const void *work, int i, void **mon)
{
    const void *pl = rdp(work, PL_PLATES + 4u * (u32)i);

    if (pl == NULL || rds32(pl, PP_ISEMPTY) != 0 || rdp(pl, PP_MON) == NULL) {
        return 0;
    }
    *mon = rdp(pl, PP_MON);
    return 1;
}

/* The mon of plate i (the plate follows the swap animation), or NULL. */
static void *plate_mon(const PartyView *v, int i)
{
    const void *pl = rdp(v->work, PL_PLATES + 4u * (u32)i);

    if (pl == NULL || rds32(pl, PP_ISEMPTY) != 0) {
        return NULL;
    }
    return rdp(pl, PP_MON);
}

static u32 plate_hp(const PartyView *v, int i, void *mon)
{
    const void *pl = rdp(v->work, PL_PLATES + 4u * (u32)i);

    if (pl != NULL && rds32(pl, PP_ISEMPTY) == 0 && rdp(pl, PP_MON) == mon) {
        return rd16(pl, PP_HP);
    }
    return pv(mon, P_HP);
}

/* The prompt line for the phase (the game prints it in its own window). */
static void party_prompt(const PartyView *v, void *sel_mon, char *out, int cap)
{
    char tmp[256];
    int idx = -1;

    out[0] = '\0';
    switch (v->phase) {
    case 6: {
        const void *menu = rdp(v->work, PL_MENU);
        u32 first = (menu != NULL && rd32(menu, PM_COUNT) & 0xFF) ? rd16(menu, PM_IDS) : 0;

        u16 species = 0;
        int page = bw_egg_menu_now(&species);

        if (page == BW_EGG_PAGE_CONFIRM) {
            /* a Bad Egg's species picked (sdk/egg_menu.h) */
            (void)msg_text(BANK_SPECIES, species, tmp, (int)sizeof tmp, 0);
            snprintf(out, (size_t)cap, ui_trf("Do what with %s?"), tmp);
            return;
        }
        if (page == BW_EGG_PAGE_LIST) {
            idx = 0x57;                 /* Choose a Pokemon. */
        } else if (v->mode == 21) {
            idx = 0xA2;                 /* What will you do with the Egg? */
        } else if (first == 0 || first == 3 || first == 6 || (first >= 16 && first <= 19)
            || v->mode == 1 || v->mode == 3 || v->mode == 22 || v->mode == 23 || v->mode == 25) {
            idx = 18;
        } else {
            idx = 19;
        }
        break;
    }
    case 3: idx = 11; break;
    case 2:
        idx = v->mode == 5 || v->mode == 16 ? 13 : v->mode == 9 ? 12 : v->mode == 6 ? 14
              : (v->mode == 21 ? 0xA3 : 9);
        break;
    default:
        break;
    }
    if (idx < 0) {
        return;
    }
    (void)msg_text(BANK_PARTY, (u32)idx, tmp, (int)sizeof tmp, 0);
    if (idx == 18 && sel_mon != NULL) {
        char nick[32];

        mon_nick(sel_mon, nick, (int)sizeof nick);
        /* "Do what with<nl>[name]?": the name takes the placeholder's place */
        snprintf(out, (size_t)cap, ui_trf("Do what with %s?"), nick);
        return;
    }
    snprintf(out, (size_t)cap, "%s", tmp);
}

static int g_party_hover = -1;

/* The stats window after a Rare Candy (PLIST_MENU_UpdateLevelUp, phase 13):
 * the gains first (input stages 1 and 2), then the new totals (3 to 5),
 * each waiting for A as on the DS.  Drawn as the battle draws its own,
 * at the right over the message box. */
static int party_levelup(EidosUiCtx *c, const PartyView *v, void *mon, int right, int bottom)
{
    const u16 *ids = (const u16 *)bw_ds_try_ptr(PLIST_STAT_IDS);
    int rh = 13, pw = 150, h = 6 * rh + 8, px = right - pw, py = bottom - h, i;
    int totals = v->stage >= 3, ty = ui_text_y(rh, UI_FONT_SMALL);

    if (v->phase != 13 || v->stage < 1 || v->stage > 5 || mon == NULL || ids == NULL
        || rdp(v->work, PL_LVWINDOW) == NULL) {
        return 0;
    }
    ui_panel(c, px, py, pw, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 235);
    for (i = 0; i < 6; i++) {
        char name[32], val[16];
        u32 now = pv(mon, ids[i]);
        u32 before = rd16(v->work, PL_LVSTATS + 2u * (u32)i);
        int ry = py + 4 + i * rh;

        (void)msg_text(BANK_PARTY, 0x95 + (u32)i, name, (int)sizeof name, 0);
        snprintf(val, sizeof val, totals ? "%u" : "+%u", totals ? (unsigned)now : (unsigned)(now - before));
        ui_text(c, px + 10, ry + ty, name, UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
        ui_text(c, px + pw - 10 - ui_text_w(val, UI_FONT_SMALL), ry + ty, val,
                totals ? UI_WHITE : UI_HP_G, UI_EDGE, UI_FONT_SMALL, 1);
        if (i > 0) {
            ui_fill(c, px + 8, ry - 1, pw - 16, 1, UI_EDGE, 160);
        }
    }
    return 1;
}

static int g_detail_at = -1;     /* the slot the theme's pane showed last */
static u32 g_menu_turn_at;       /* the frame the menu opened (the plate turned) */
static int g_menu_was_open;

/* One Pokemon of the party as a theme's plate takes it. */
static void party_mon_fill(const PartyView *v, int i, const EidosUiFrame *in, int sel, int entry, UiPartyMon *m,
                           char *nick, int nick_n, char *note, int note_n)
{
    void *mon = plate_mon(v, i);

    memset(m, 0, sizeof(*m));
    m->slot = i;
    m->status = -1;
    m->sel = sel;
    if (mon == NULL) {
        return;
    }
    {
        u32 hp = plate_hp(v, i, mon);
        u16 species = (u16)pv(mon, P_SPECIES);
        int egg = pv(mon, P_IS_EGG) != 0;
        u16 lm;

        if (egg) {
            (void)msg_text(BANK_SPECIES, 650, nick, nick_n, 0);
        } else {
            mon_nick(mon, nick, nick_n);
        }
        m->name = nick;
        m->icon = ui_mon_icon(egg ? (u16)(species == 490 ? 651 : 650) : species, egg ? 0 : (u8)pv(mon, P_FORM),
                              sel ? (int)((in->frame / 24) & 1) : 0);
        m->gender = egg ? 2 : gender_of(mon);
        m->moving = v->phase == 3 && i == v->swap_src;
        if (egg) {
            return;
        }
        m->level = (int)pv(mon, P_LEVEL);
        m->hp = (int)hp;
        m->maxhp = (int)pv(mon, P_MAXHP);
        m->status = mon_status(mon, hp);
        m->item = ui_held_kind(pv(mon, P_ITEM));
        m->shiny = mon_shiny(mon);
        m->front = ui_mon_front(species, (u8)pv(mon, P_FORM), m->shiny);
        m->species = species;
        m->form = (int)pv(mon, P_FORM);
        m->type1 = kit_type((int)pv(mon, P_TYPE1));
        m->type2 = kit_type((int)pv(mon, P_TYPE2));
        lm = party_label(v, i, in->frame);
        if (lm != 0) {
            (void)msg_text(BANK_PARTY, lm, note, note_n, 0);
            m->note = note;
            m->note_rgb = lm == 0x89 || lm == 0x8C ? UI_SKY : (lm == 0x8B ? UI_GREY : UI_PINK);
        }
        if (entry) {
            const void *pl = rdp(v->work, PL_PLATES + 4u * (u32)i);
            int label = pl != NULL ? rds32(pl, PP_LABEL) : 8;

            if (label >= 0 && label <= 7) {
                (void)msg_text(BANK_PARTY, label <= 5 ? 0x83u + (u32)label : (label == 6 ? 0x81u : 0x82u), note,
                               note_n, 0);
                m->note = note;
                m->note_rgb = label <= 5 ? UI_SKY : (label == 6 ? UI_GREY : UI_PINK);
            }
        }
    }
}

static void party_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    PartyView v;
    UiPartyLayout pl;
    const UiThemeOps *theme = ui_theme_active();
    int mx, my, mw, mh;
    int i, rowh = 30, gap = 7, colw, x0, y0;
    int phase_pick, menu_open, msg_open, stream_msg;
    void *sel_mon;
    char prompt[160], right[16];
    const void *menu = NULL;
    int menu_n = 0;
    int click_slot = -1, back_click = 0, entry;
    static const char *const hints[] = { "A", "Choose", "B", "Back", ARROWS, "Move" };
    static const u32 hint_keys[] = { BW_KEY_A, BW_KEY_B, 0 };

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    view->zoom = 1.0f;

    if (!party_read(&v)) {
        return;
    }
    party_modal_rect(c, &mx, &my, &mw, &mh);

    phase_pick = v.phase == 2 || v.phase == 3;
    /* phase 9: a menu opened with a callback (POKELIST_OpenMenuWithCallback:
     * the question after a Rare Candy, "forget a move?"), under its message */
    menu_open = v.phase == 6 || v.phase == 9;
    msg_open = v.phase == 7;
    if (menu_open) {
        menu = rdp(v.work, PL_MENU);
        menu_n = menu != NULL ? (int)rd8(menu, PM_COUNT) : 0;
        if (menu_n < 1 || menu_n > 8) {
            menu = NULL;
            menu_n = 0;
        }
    }
    sel_mon = (v.selected >= 0 && v.selected <= 5) ? plate_mon(&v, v.selected) : NULL;

    entry = v.mode == 1 || v.mode == 22 || v.mode == 23;
    if (entry) {
        const void *reg = rdp(v.arg, PA_REGULATION);

        snprintf(right, sizeof right, "%d/%d", (int)rd8(v.work, PL_SELCOUNT),
                 reg != NULL ? (int)rd8(reg, 3) : 6);
    } else {
        snprintf(right, sizeof right, "%d/6", v.count);
    }
    /* The places: Kosmos's (two columns, three rows, in the game's plate
     * order; the prompt under them; the menu at the lower right), then the
     * theme's. */
    colw = (mw - 8 * 2 - 6) / 2;
    x0 = mx + 8;
    y0 = my + 4 + 22 + 7;
    memset(&pl, 0, sizeof pl);
    pl.w = c->canvas->w;
    pl.h = c->canvas->h - FOOTER_H;
    pl.menu_n = menu_n;
    pl.sel = v.selected >= 0 && v.selected <= 5 ? v.selected : -1;
    pl.frame.x = mx;
    pl.frame.y = my;
    pl.frame.w = mw;
    pl.frame.h = mh;
    pl.header = 1;
    for (i = 0; i < 6; i++) {
        pl.slot[i].x = x0 + (i & 1) * (colw + 6);
        pl.slot[i].y = y0 + (i >> 1) * (rowh + gap);
        pl.slot[i].w = colw;
        pl.slot[i].h = rowh;
    }
    pl.msg.x = mx + 8;
    pl.msg.y = y0 + 3 * (rowh + gap) + 1;
    pl.msg.w = mw - 16;
    pl.msg.h = my + mh - 6 - pl.msg.y;
    pl.menu.w = 112;
    pl.menu_eh = 17;
    pl.menu.x = mx + mw - 8 - pl.menu.w;
    pl.menu.y = y0 + 28;
    pl.menu.h = my + mh - 6 - pl.menu.y;
    if (theme->party_layout != NULL) {
        theme->party_layout(&pl);
    }
    mx = pl.frame.x;
    my = pl.frame.y;
    mw = pl.frame.w;
    mh = pl.frame.h;
    if (pl.header) {
        draw_modal(c, mx, my, mw, mh);
        ui_header(c, mx + 4, my + 4, mw - 8, ui_tr("POK\xC3\x89MON"), entry ? ui_tr("ENTRY") : ui_tr("PARTY"), right, UI_SKY);
    }
    if (theme->party_backdrop != NULL) {
        theme->party_backdrop(c, &pl, ui_tr("POK\xC3\x89MON"), entry ? ui_tr("ENTRY") : ui_tr("PARTY"), right);
    }

    if (pl.column && phase_pick && !entry) {
        /* one column: up and down go through the party in order (the game's
         * own keys move in its two columns) */
        u32 k = eidos_ui_keys_pressed();
        int d = (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (d != 0 && v.selected >= 0 && v.selected <= 5) {
            int to = v.selected + d;

            if (to >= 0 && to <= 5 && plate_mon(&v, to) != NULL) {
                s32 slot = to;
                s32 key_mode = 0;

                memcpy((u8 *)v.work + PL_SELECTED, &slot, sizeof slot);
                memcpy((u8 *)v.work + PL_TOUCHMODE, &key_mode, sizeof key_mode);
                v.selected = to;
                v.touch_mode = 0;
                eidos_ui_sound(0x548);
            }
        } else if (d != 0) {
            eidos_ui_press(d > 0 ? BW_KEY_DOWN : BW_KEY_UP, 2);     /* the buttons under the party */
        }
    }
    if (menu_open && menu != NULL && !g_menu_was_open) {
        g_menu_turn_at = in->frame;
    }
    g_menu_was_open = menu_open && menu != NULL;
    if (pl.menu_cols > 0 && menu_open && menu != NULL) {
        /* a grid: the arrows move in it (the game's menu is a column) */
        const void *tm = rdp(menu, PM_TASKMENU);
        u32 k = eidos_ui_keys_pressed();
        int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL) ? (int)APP_TASKMENU_GetCursorPos(tm) : 0;
        int to = cur;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & BW_KEY_LEFT) to = cur - 1;
        if (k & BW_KEY_RIGHT) to = cur + 1;
        if (k & BW_KEY_UP) to = cur - pl.menu_cols;
        if (k & BW_KEY_DOWN) to = cur + pl.menu_cols;
        if (to != cur && to >= 0 && to < menu_n && tm != NULL && v.stage == 1) {
            *((u8 *)tm + 0) = (u8)to;
            eidos_ui_sound(0x548);
        }
    }
    if (pl.menu_across && menu_open && menu != NULL) {
        /* the menu side by side: left and right are the game's up and down */
        u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & BW_KEY_LEFT) {
            eidos_ui_press(BW_KEY_UP, 2);
        } else if (k & BW_KEY_RIGHT) {
            eidos_ui_press(BW_KEY_DOWN, 2);
        }
    }
    g_party_hover = -1;
    for (i = 0; i < 6; i++) {
        int x = pl.slot[i].x, y = pl.slot[i].y;
        void *mon = plate_mon(&v, i);
        int sel = 0, st;
        EidosUiRect r;
        int hit = 0;

        colw = pl.slot[i].w;
        r = pl.slot[i];
        if (phase_pick && mon != NULL) {
            hit = eidos_ui_hit(r);
            if (hit & EIDOS_UI_HOVER) {
                g_party_hover = i;
                if (i != v.selected || v.touch_mode != 0) {
                    /* the game's cursor follows the mouse (and the key
                     * mode is on), so a key goes on from the Pokemon the
                     * mouse was on */
                    s32 slot = i;
                    s32 key_mode = 0;

                    memcpy((u8 *)v.work + PL_SELECTED, &slot, sizeof slot);
                    memcpy((u8 *)v.work + PL_TOUCHMODE, &key_mode, sizeof key_mode);
                }
            }
            if (hit & EIDOS_UI_CLICK) {
                click_slot = i;
            }
        }
        if (mon == NULL) {
            if (theme->party_plate != NULL) {
                UiPartyMon pm;

                memset(&pm, 0, sizeof pm);
                pm.slot = i;
                theme->party_plate(c, &pl.slot[i], &pm);
            } else {
                ui_party_row(c, x, y, colw, i, NULL, 0, 0, 0, 0, NULL, 0);
            }
            continue;
        }
        if (v.phase == 3 && i == v.swap_src) {
            sel = 1;
        } else if (v.phase == 6 && i == v.selected) {
            sel = 1;
        } else if (v.touch_mode == 0 && i == v.selected && phase_pick && eidos_ui_keys_lit()) {
            sel = 1;
        } else if (i == g_party_hover) {
            sel = 1;
        }
        if (theme->party_plate != NULL) {
            UiPartyMon pm;
            char nick[40], note[32];

            party_mon_fill(&v, i, in, sel, entry, &pm, nick, (int)sizeof nick, note, (int)sizeof note);
            if (pl.menu_cols > 0 && menu_open && menu != NULL && i == v.selected) {
                pm.turned = (int)(in->frame - g_menu_turn_at) + 1;
            }
            theme->party_plate(c, &pl.slot[i], &pm);
            continue;
        }
        {
            char nick[40];
            u32 hp = plate_hp(&v, i, mon), maxhp = pv(mon, P_MAXHP);
            u16 species = (u16)pv(mon, P_SPECIES);
            int egg = pv(mon, P_IS_EGG) != 0;
            const UiImage *icon = ui_mon_icon(egg ? (u16)(species == 490 ? 651 : 650) : species,
                                              egg ? 0 : (u8)pv(mon, P_FORM),
                                              sel ? (int)((in->frame / 24) & 1) : 0);

            if (egg) {
                /* the game's word for an Egg (the species bank's 650),
                 * as its plate prints it */
                (void)msg_text(BANK_SPECIES, 650, nick, (int)sizeof nick, 0);
            } else {
                mon_nick(mon, nick, (int)sizeof nick);
            }
            if (egg) {
                ui_party_row(c, x, y, colw, i, nick, 2, 0, 0, 0, icon, sel);
            } else {
                int lvw;
                char lv[16];

                ui_party_row_held(ui_held_kind(pv(mon, P_ITEM)));  /* its mark, on the icon's feet */
                ui_party_row(c, x, y, colw, i, nick, gender_of(mon), (int)pv(mon, P_LEVEL),
                             (int)hp, (int)maxhp, icon, sel);
                st = mon_status(mon, hp);
                if (st >= 0) {
                    snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), (int)pv(mon, P_LEVEL));
                    lvw = ui_text_w(lv, UI_FONT_SMALL);
                    ui_status_badge(c, x + colw - 9 - lvw - 28, y + 3, st);
                }
            }
            if (v.phase == 3 && i == v.swap_src) {
                ui_text(c, x + colw - 78, y + 3, ui_tr("MOVE"), UI_CYAN, UI_NAVY, UI_FONT_SMALL, 1);
            }
            {
                /* the teach and evolution lists: the game's label in place
                 * of the HP (ABLE in blue, NOT ABLE in pink, LEARNED in grey) */
                u16 lm = egg ? 0 : party_label(&v, i, in->frame);
                char lt[32];

                if (lm != 0) {
                    (void)msg_text(BANK_PARTY, lm, lt, (int)sizeof lt, 0);
                    ui_fill(c, x + 40, y + 15, colw - 46, 13, sel ? UI_NAVY2 : UI_NAVY, 255);
                    ui_text(c, x + 40, y + 15, lt,
                            lm == 0x89 || lm == 0x8C ? UI_SKY : (lm == 0x8B ? UI_GREY : UI_PINK),
                            UI_EDGE, UI_FONT_SMALL, 1);
                }
            }
            if (entry && !egg) {
                /* the game's label in place of the HP: the entry order,
                 * NOT ENTERED or BANNED (bank 157: 0x83 + order, 0x81, 0x82) */
                const void *pl = rdp(v.work, PL_PLATES + 4u * (u32)i);
                int label = pl != NULL ? rds32(pl, PP_LABEL) : 8;
                char lt[32];

                if (label >= 0 && label <= 7) {
                    (void)msg_text(BANK_PARTY, label <= 5 ? 0x83u + (u32)label : (label == 6 ? 0x81u : 0x82u),
                                   lt, (int)sizeof lt, 0);
                    ui_fill(c, x + 40, y + 15, colw - 46, 13, sel ? UI_NAVY2 : UI_NAVY, 255);
                    ui_text(c, x + 40, y + 15, lt, label <= 5 ? UI_SKY : (label == 6 ? UI_GREY : UI_PINK),
                            UI_EDGE, UI_FONT_SMALL, 1);
                }
            }
        }
    }

    if (pl.detail.w > 0 && theme->party_detail != NULL) {
        int at = g_party_hover >= 0 ? g_party_hover : v.selected;

        if (at >= 0 && at <= 5 && plate_mon(&v, at) != NULL) {
            UiPartyMon pm;
            char nick[40], note[32];

            party_mon_fill(&v, at, in, 1, entry, &pm, nick, (int)sizeof nick, note, (int)sizeof note);
            /* its cry when the choice moves to it (not as the screen opens) */
            if (g_detail_at >= 0 && g_detail_at != at && pm.species > 0 && pm.level > 0) {
                eidos_ui_cry((u32)pm.species);
            }
            g_detail_at = at;
            theme->party_detail(c, &pl.detail, &pm, in->frame);
        } else {
            theme->party_detail(c, &pl.detail, NULL, in->frame);
        }
    }

    /* The message line and the menu. */
    {
        int bh = pl.msg.h;
        int msgw = pl.msg.w, menu_x = 0, menu_y = 0, menu_w = 0, menu_h = 0;
        int msx = pl.msg.x, msb = pl.msg.y + pl.msg.h;      /* the prompt's left and foot */

        if (v.switch_enabled && v.phase == 2) {
            msgw -= 52;
        }
        if (entry && v.phase == 2) {
            msgw -= 2 * 72 + 2;
        }
        party_prompt(&v, sel_mon, prompt, (int)sizeof prompt);
        /* a message the game prints (after a Rare Candy, a move to learn):
         * as the battle shows its own, page by page as the game prints it */
        stream_msg = v.phase == 7 || v.phase == 9 || v.phase == 10 || v.phase == 11;
        if (menu_open && menu != NULL) {
            int eh, n = menu_n;

            /* a full column (eight rows) fits by lower rows */
            while (!pl.menu_across && pl.menu_cols == 0 && pl.menu_eh > 13
                   && n * (pl.menu_eh + 2) + 8 > pl.menu.h) {
                pl.menu_eh--;
            }
            eh = pl.menu_eh;
            menu_w = pl.menu.w;
            menu_h = n * (eh + 2) + 8;
            menu_x = pl.menu.x;
            menu_y = pl.menu.y + pl.menu.h - menu_h;
            if (menu_y < pl.menu.y) {
                menu_y = pl.menu.y;
            }
            if (!pl.menu_apart) {
                msgw = menu_x - msx - 6;
            }
        }
        if (party_levelup(c, &v, sel_mon, msx + pl.msg.w, msb - 40 - 4)) {
            /* a click anywhere goes on, as A does */
            EidosUiRect all = { mx, my, mw, mh };

            if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
                eidos_ui_press(BW_KEY_A, 3);
            }
        }
        if (stream_msg && bh >= 30) {
            /* the game's two lines need the 40 rows up from the place's
             * foot.  A style's own message place may be lower (Plasma's
             * band 38, Harmonia's box 32): the message's box then rises
             * over its top, into the band's own margin and the gap under
             * the plates (#50: at 40 rows and up only, so those two styles
             * showed no message at all: an item's effect, a move's question
             * had no words) */
            int mh3 = 40;
            EidosUiRect rr;

            rr.x = msx; rr.y = msb - mh3; rr.w = msgw; rr.h = mh3;
            if (party_game_message(c, 0xFFFFFFFFu, rr.x, rr.y, rr.w, rr.h) && msg_open
                && (eidos_ui_hit(rr) & EIDOS_UI_CLICK)) {
                eidos_ui_press(BW_KEY_A, 3);
            }
        } else if (prompt[0] != '\0' && bh >= 18) {
            int ty, mh2 = bh < 30 ? bh : 30;

            if (theme->party_prompt != NULL) {
                EidosUiRect pr;

                pr.x = msx;
                pr.y = msb - mh2;
                pr.w = msgw;
                pr.h = mh2;
                theme->party_prompt(c, &pr, prompt);
            } else {
                ui_panel(c, msx, msb - mh2, msgw, mh2, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 235);
                ty = ui_text_y(mh2, UI_FONT_LARGE);
                ui_text(c, msx + 8, msb - mh2 + ty, prompt, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
            }
        }
        if (menu_open && menu != NULL) {
            const void *tm = rdp(menu, PM_TASKMENU);
            int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL)
                          ? (int)APP_TASKMENU_GetCursorPos(tm) : -1;
            int ey = menu_y + 4, ew = menu_w - 8;
            int cancel = menu_n - 1;        /* the game's cancel is the last entry */
            int across = pl.menu_across, aw = across ? pl.menu.w / menu_n : 0;

            for (i = 0; i < menu_n; i++) {
                if (rd16(menu, PM_IDS + 2u * (u32)i) == 6) {
                    cancel = i;
                }
            }

            if (!across && pl.menu_cols == 0) {
                /* (solid in a theme of slanted rows too: the column stands on
                 * the plate and its name) */
                ui_panel(c, menu_x, menu_y, menu_w, menu_h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY2, UI_SKY,
                         theme->party_menu_entry == NULL ? 245 : 255);
            }
            for (i = 0; i < menu_n; i++) {
                const void *e = (const u8 *)menu + PM_ENTRIES + 12u * (u32)i;
                char label[48];
                EidosUiRect rr;
                int hit, sel, ty;

                (void)strbuf_text(rdp(e, 0), label, (int)sizeof label, 0);
                rr.x = menu_x + 4; rr.y = ey; rr.w = ew; rr.h = pl.menu_eh;
                if (across) {
                    rr.x = pl.menu.x + i * aw;
                    rr.y = pl.menu.y;
                    rr.w = aw - 4;
                    rr.h = pl.menu.h;
                }
                if (pl.menu_cols > 0) {
                    int rows = (menu_n + pl.menu_cols - 1) / pl.menu_cols;
                    int gw = pl.menu.w / pl.menu_cols, gh = pl.menu.h / rows;

                    rr.x = pl.menu.x + (i % pl.menu_cols) * gw + 1;
                    rr.y = pl.menu.y + (i / pl.menu_cols) * gh + 1;
                    rr.w = gw - 2;
                    rr.h = gh - 2;
                    if (in->frame - g_menu_turn_at < 6u) {
                        continue;                   /* the plate is still turning */
                    }
                }
                hit = eidos_ui_hit(rr);
                sel = (hit & EIDOS_UI_HOVER) || (i == cur && eidos_ui_keys_lit());
                if ((hit & EIDOS_UI_HOVER) && i != cur && v.stage == 1 && tm != NULL) {
                    /* the game's cursor follows the mouse, so a key goes
                     * on from the entry the mouse was on */
                    *((u8 *)tm + 0) = (u8)i;
                }
                if (theme->party_menu_entry != NULL) {
                    theme->party_menu_entry(c, rr.x, rr.y, rr.w, rr.h, label, sel, across);
                } else {
                    ui_panel(c, rr.x, rr.y, rr.w, rr.h, UI_CUT_TL | UI_CUT_BR, 4,
                             sel ? UI_NAVY2 : UI_BODY, sel ? UI_SKY : UI_EDGE, 255);
                    ty = ui_text_y(rr.h, UI_FONT_LARGE);
                    ui_text(c, rr.x + 8, rr.y + ty, label, UI_WHITE,
                            sel ? (s32)UI_NAVY : (s32)UI_EDGE, UI_FONT_LARGE, 1);
                }
                (void)ty;
                if ((hit & EIDOS_UI_CLICK) && v.stage == 1) {
                    /* the game's own rectangle of entry i of n (docs 0.5) */
                    eidos_ui_tap(203, (24 - 3 * menu_n) * 8 + 24 * i + 12, 3);
                }
                if (i == cancel && eidos_ui_right_click() && v.stage == 1) {
                    eidos_ui_tap(203, (24 - 3 * menu_n) * 8 + 24 * i + 12, 3);
                }
                ey += pl.menu_eh + 2;
            }
            if (party_click_outside(c, mx, my, mw, mh) && v.stage == 1) {
                /* a click outside the modal is B: the CANCEL entry */
                eidos_ui_tap(203, (24 - 3 * menu_n) * 8 + 24 * cancel + 12, 3);
            }
        }
    }

    /* The bottom screen's buttons as the game offers them: back (B), and the red cross that
     * leaves for the field at once (the game's "switch" command, selectedIndex 8). */
    if (phase_pick) {
        if (eidos_ui_right_click() || party_click_outside(c, mx, my, mw, mh)) {
            back_click = 1;
        }
        if (v.mode != 21 && back_click) {
            eidos_ui_tap(236, 180, 3);
        }
        if (click_slot < 0) {
            /* the start menu's party row: pick that Pokemon now */
            int want;

            if (eidos_ui_scene_age() >= 20 &&
                eidos_ui_take_intent(EIDOS_UI_INTENT_PARTY_PICK, &want) &&
                want >= 0 && want < 6) {
                click_slot = want;
            }
        }
        if (click_slot >= 0) {
            eidos_ui_tap(k_plate_tap[click_slot][0], k_plate_tap[click_slot][1], 3);
        }
        if (entry && v.phase == 2) {
            /* CONFIRM and CANCEL, the game's two buttons (touch rects
             * 96..176 and 176..255 on rows 168..191; keys: slots 6 and 7);
             * a link battle has CONFIRM alone, in CANCEL's place */
            int b, nb = v.mode == 1 ? 1 : 2;

            for (b = 0; b < nb; b++) {
                EidosUiRect rr;
                char bt[24];
                int hit, lit;

                rr.w = 68;
                rr.h = 18;
                rr.x = pl.msg.x + pl.msg.w - (nb - b) * (rr.w + 4) + 4;
                rr.y = pl.msg.y + pl.msg.h - 30 + 6;
                hit = eidos_ui_hit(rr);
                lit = (hit & EIDOS_UI_HOVER) || (v.selected == 6 + b && v.touch_mode == 0 && eidos_ui_keys_lit());
                (void)msg_text(BANK_PARTY, (u32)b, bt, (int)sizeof bt, 0);
                ui_panel(c, rr.x, rr.y, rr.w, rr.h, UI_CUT_TL | UI_CUT_BR, 4,
                         lit ? UI_NAVY2 : UI_BODY, lit ? UI_SKY : UI_EDGE, 255);
                ui_text(c, rr.x + (rr.w - ui_text_w(bt, UI_FONT_SMALL)) / 2,
                        rr.y + ui_text_y(rr.h, UI_FONT_SMALL), bt, UI_WHITE, UI_EDGE,
                        UI_FONT_SMALL, 1);
                if (hit & EIDOS_UI_CLICK) {
                    eidos_ui_tap(b == 0 && nb == 2 ? 136 : 216, 180, 3);
                }
            }
        }
        if (v.switch_enabled && v.phase == 2 && !pl.no_exit) {
            EidosUiRect rr;
            int sw = 46;

            rr.x = pl.msg.x + pl.msg.w - sw; rr.y = pl.msg.y + pl.msg.h - 30 + 7; rr.w = sw; rr.h = 16;
            {
                int hit = eidos_ui_hit(rr);

                ui_panel(c, rr.x, rr.y, rr.w, rr.h, UI_CUT_TL | UI_CUT_BR, 4,
                         (hit & EIDOS_UI_HOVER) ? UI_NAVY2 : UI_BODY,
                         (hit & EIDOS_UI_HOVER) ? UI_SKY : UI_EDGE, 255);
                ui_text(c, rr.x + (sw - ui_text_w(ui_tr("EXIT"), UI_FONT_SMALL)) / 2,
                        rr.y + ui_text_y(16, UI_FONT_SMALL), ui_tr("EXIT"), UI_WHITE, UI_EDGE,
                        UI_FONT_SMALL, 1);
                if (hit & EIDOS_UI_CLICK) {
                    eidos_ui_tap(212, 180, 3);
                }
            }
        }
    }
    if (msg_open && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_A, 3);
    }
    draw_hints(c, hints, hint_keys, 3);
}

static void party_reset(void)
{
    g_detail_at = -1;
    g_party_hover = -1;
}

const EidosUiRecipe party_recipe_list = {
    "party list", party_match, party_run, party_reset, 0
};
#define SP_CONFIG      0x08
/* PStaSkillWork */
#define SK_ISMOVEHELD  0x14

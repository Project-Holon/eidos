/*
 * engine/ui/party/list.c -- the party list.
 */

#include "party.h"
#include "../title/style_plain.h"
#include "../choice_list.h"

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


static volatile u16 g_pl_label[6];
static const void *volatile g_pl_label_work;
static volatile int g_pl_label_asked;

static int plate_is_mon(const void *work, int i, void **mon);

static void party_labels_game(void *arg)
{
    const void *work = arg, *proc = NULL;
    const void *pa;
    int mode, teach, i;

    /* Asked a frame ago: the list may have been left since.  Its heap is gone then, and the checks below, which
     * allocate on it, would end the game (one time in thirty, on leaving the list of a TM or a stone). */
    if (party_app_work(91, &proc, NULL) != work || rds32(proc, 0x08) != 2) {
        g_pl_label_asked = 0;
        return;
    }
    pa = rdp(work, PL_ARG);
    mode = pa != NULL ? rds32(pa, PA_MODE) : -1;
    teach = mode == 6 || rds32(work, PL_RESTORE18) == 1;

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
    /* The plain list, the lists that use an item, teach a move or give an
     * item (10 to 12 and 14: back from the Bag to an item or a Mail given
     * from the party's menu); the battle order list keeps the DS screens. */
    if (v.mode != 0 && v.mode != 1 && v.mode != 3 && v.mode != 5 && v.mode != 6 && v.mode != 7 && v.mode != 8
        && v.mode != 9 && v.mode != 10 && v.mode != 11 && v.mode != 12 && v.mode != 14
        && v.mode != 16 && v.mode != 18
        && !party_wants_egg(v.mode) && v.mode != 22 && v.mode != 23 && v.mode != 25 && rds32(v.work, PL_RESTORE18) == 0) {
        /* a mode with no screen here: named in the log once, the two screens show */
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
     * mode 18: the Pokemon left at the Day Care, with STORE, SUMMARY and QUIT (message 0x10, #114);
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

/* A second Pokemon is being chosen: the first one, swap_src, waits for its new place. */
int party_second_pick(int phase)
{
    return phase == 3;
}

/* What the game asks for then. */
void party_second_prompt(int phase, char *out, int cap)
{
    (void)phase;
    (void)msg_text(BANK_PARTY, 11, out, cap, 0);
}

/* The list asks for an Egg (the Day Care's): it cannot be left without one. */
int party_wants_egg(int mode)
{
    return mode == 21;
}

/* The prompt line for the phase (the game prints it in its own window). */
static void party_prompt(const PartyView *v, void *sel_mon, char *out, int cap)
{
    char tmp[256];
    int idx = -1;

    out[0] = '\0';
    if (party_second_pick(v->phase)) {
        party_second_prompt(v->phase, out, cap);
        return;
    }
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
            || v->mode == 1 || v->mode == 3 || v->mode == 18 || v->mode == 22 || v->mode == 23 || v->mode == 25) {
            idx = 18;
        } else {
            idx = 19;
        }
        break;
    }
    case 2:
        idx = v->mode == 5 || v->mode == 16 ? 13 : (v->mode == 9 || v->mode == 14) ? 12 : v->mode == 6 ? 14
              : v->mode == 18 ? 16 : (party_wants_egg(v->mode) ? 0xA3 : 9);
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
        {
            const UiTextTags tags = { .any = nick };

            if (ui_bank_text(2, BANK_PARTY, 18, out, cap, 0, &tags) <= 0) {
                snprintf(out, (size_t)cap, ui_trf("Do what with %s?"), nick);
            }
        }
        return;
    }
    snprintf(out, (size_t)cap, "%s", tmp);
}

void party_words(char *choose, char *nothing, char *next, int cap)
{
    (void)msg_text(BANK_PARTY, 9, choose, cap, 0);
    (void)msg_text(BANK_SUMMARY, 6, nothing, cap, 0);
    (void)msg_text(BANK_SUMMARY, 19, next, cap, 0);
}

/* For the spoken list (engine/access/menus_party.c): the prompt, and plate
 * i's label as a message of bank 157 (0: none, -1: the game was asked). */
void party_prompt_now(void *sel_mon, char *out, int cap)
{
    PartyView v;

    out[0] = '\0';
    if (party_read(&v)) {
        party_prompt(&v, sel_mon, out, cap);
    }
}

int party_label_now(int i, u32 frame)
{
    PartyView v;

    if (!party_read(&v) || (v.mode != 6 && v.mode != 16 && rds32(v.work, PL_RESTORE18) != 1)) {
        return 0;
    }
    (void)party_label(&v, i, frame);
    return g_pl_label_work == v.work ? (int)g_pl_label[i] : -1;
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
                              egg ? 2 : (int)pv(mon, P_GENDER), sel ? (int)((in->frame / 24) & 1) : 0);
        m->gender = egg ? 2 : gender_of(mon);
        m->moving = party_second_pick(v->phase) && i == v->swap_src;
        if (egg) {
            return;
        }
        m->level = (int)pv(mon, P_LEVEL);
        m->hp = (int)hp;
        m->maxhp = (int)pv(mon, P_MAXHP);
        m->status = mon_status(mon, hp);
        m->item = ui_held_kind(pv(mon, P_ITEM));
        m->shiny = mon_shiny(mon);
        if (ui_theme_active()->party_plate != NULL) {
            m->front = ui_mon_front(species, (u8)pv(mon, P_FORM), m->gender, m->shiny);
        }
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

/* The same of a made-up player's. */
static void party_mon_sample(const UiStyleSample *s, const StylePlainMon *mon, int i, const EidosUiFrame *in, int sel,
                             UiPartyMon *m)
{
    const UiStyleSampleMon *p = &s->party[i];

    memset(m, 0, sizeof *m);
    m->slot = i;
    m->status = -1;
    m->sel = sel;
    if (p->species == 0) {
        return;
    }
    m->hp = mon[i].hp;
    m->maxhp = mon[i].maxhp;
    m->name = mon[i].name;
    m->icon = ui_mon_icon(p->species, 0, p->gender, sel ? (int)((in->frame / 24) & 1) : 0);
    m->gender = p->gender;
    m->level = p->level;
    if (ui_theme_active()->party_plate != NULL) {
        m->front = ui_mon_front(p->species, 0, p->gender, 0);
    }
    m->species = p->species;
    ui_species_form_types(p->species, 0, &m->type1, &m->type2);
    m->type1 = kit_type(m->type1);
    m->type2 = kit_type(m->type2);
}

static const char *const hints[] = { "A", "Choose", "B", "Back", ARROWS, "Move" };
static const u32 hint_keys[] = { BW_KEY_A, BW_KEY_B, 0 };

/* One frame of the list: the game's, the places, what was clicked. */
typedef struct {
    EidosUiCtx *c;
    EidosUiView *view;
    const EidosUiFrame *in;
    int msgw;                           /* the message's width, its left and its foot */
    int entry_y;                        /* the top of CONFIRM and CANCEL (a list to enter Pokemon from) */
    int menu_x;                         /* the menu's box */
    PartyView v;                        /* the game's list, as read */
    const UiStyleSample *sample;        /* a made-up player's in its place (party_plain), or NULL */
    const StylePlainMon *sample_mon;    /* ... their names and HP */
    UiPartyLayout pl;                   /* the places */
    const UiThemeOps *theme;
    int mx;                             /* the window */
    int phase_pick;                     /* a Pokemon is being chosen */
    int menu_open;                      /* a Pokemon's menu is up */
    int msg_open;                       /* a message waits for A */
    int stream_msg;                     /* the game prints a message */
    void *sel_mon;                      /* the chosen Pokemon */
    char prompt[160];                   /* the line under the party */
    char right[16];                     /* the header's count */
    const void *menu;                   /* the menu (NULL: none), its entries */
    int click_slot;                     /* the Pokemon clicked, or -1 */
    int entry;                          /* choosing who takes part */
    int bh, menu_y, menu_w, menu_h, msx, msb, my, mw, mh, colw, menu_n;
} PartyFrame;

static void party_places(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const UiThemeOps *theme = pf->theme;
    const int menu_n = pf->menu_n;
    int i, rowh = 30, gap = 7, x0, y0;

    /* The places: Kosmos's (two columns, three rows, in the game's plate
     * order; the prompt under them; the menu at the lower right), then the
     * theme's. */
    pf->colw = (pf->mw - 8 * 2 - 6) / 2;
    x0 = pf->mx + 8;
    y0 = pf->my + 4 + 22 + 7;
    memset(&pf->pl, 0, sizeof pf->pl);
    pf->pl.w = c->canvas->w;
    pf->pl.h = c->canvas->h - ui_bar_h(c);
    pf->pl.menu_n = menu_n;
    pf->pl.sel = pf->v.selected >= 0 && pf->v.selected <= 5 ? pf->v.selected : -1;
    pf->pl.frame.x = pf->mx;
    pf->pl.frame.y = pf->my;
    pf->pl.frame.w = pf->mw;
    pf->pl.frame.h = pf->mh;
    pf->pl.header = 1;
    for (i = 0; i < 6; i++) {
        pf->pl.slot[i].x = x0 + (i & 1) * (pf->colw + 6);
        pf->pl.slot[i].y = y0 + (i >> 1) * (rowh + gap);
        pf->pl.slot[i].w = pf->colw;
        pf->pl.slot[i].h = rowh;
    }
    pf->pl.msg.x = pf->mx + 8;
    pf->pl.msg.y = y0 + 3 * (rowh + gap) + 1;
    pf->pl.msg.w = pf->mw - 16;
    pf->pl.msg.h = pf->my + pf->mh - 6 - pf->pl.msg.y;
    pf->pl.menu.w = 112;
    pf->pl.menu_eh = 17;
    pf->pl.menu.x = pf->mx + pf->mw - 8 - pf->pl.menu.w;
    pf->pl.menu.y = y0 + 28;
    pf->pl.menu.h = pf->my + pf->mh - 6 - pf->pl.menu.y;
    if (theme->party_layout != NULL) {
        theme->party_layout(&pf->pl);
    }
    pf->mx = pf->pl.frame.x;
    pf->my = pf->pl.frame.y;
    pf->mw = pf->pl.frame.w;
    pf->mh = pf->pl.frame.h;
}

/* Whether the menu over the list takes an answer now: the context menu once it
 * is open (stage 1), and the YES / NO after a TM or an item (phase 9), which
 * has no stage of its own. */
static int menu_takes(const PartyFrame *pf)
{
    return pf->v.phase == 9 || pf->v.stage == 1;
}

/* The game's cursor goes to a place. */
static void party_select(PartyFrame *pf, int to)
{
    const s32 slot = to, key_mode = 0;

    memcpy((u8 *)pf->v.work + PL_SELECTED, &slot, sizeof slot);
    memcpy((u8 *)pf->v.work + PL_TOUCHMODE, &key_mode, sizeof key_mode);
    pf->v.selected = to;
    pf->v.touch_mode = 0;
}

/* A page with its places in one line: `ahead` and `back` go through them in
 * order, `down` goes to the buttons.  The game's own cursor moves in two
 * columns, so from a place its keys are not used; on a button they are. */
static void party_line_keys(PartyFrame *pf, u32 back, u32 ahead, u32 down)
{
    const u32 all = BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT;
    const u32 k = eidos_ui_keys_pressed();
    const int at = pf->v.selected;
    int last = 5, to;

    if (at < 0 || at > 5) {
        return;
    }
    eidos_ui_take_keys(all);
    while (last > 0 && plate_mon(&pf->v, last) == NULL) {
        last--;
    }
    to = (k & ahead) ? at + 1 : (k & back) ? at - 1 : at;
    if (to != at && to >= 0 && to <= last) {
        party_select(pf, to);
        eidos_ui_sound(0x548);
    } else if ((k & down) || to > last) {
        /* The game's own DOWN (POKELIST_ReadCursorKeys) goes two places on and has buttons after the last place in
         * two cases only: one while an item is given out (mode 1), two while who takes part is chosen (22 and 23). */
        const int mode = pf->v.mode, from = mode == 1 ? last : last & ~1;

        if (mode == 1 || mode == 22 || mode == 23) {
            if (at != from) {
                party_select(pf, from);
            }
            eidos_ui_press(BW_KEY_DOWN, 2);
        }
    }
}

/* The arrows where the style's places are not the game's. */
static void party_keys(PartyFrame *pf)
{
    const EidosUiFrame *in = pf->in;
    const int phase_pick = pf->phase_pick, menu_open = pf->menu_open;
    const void *menu = pf->menu;
    const int menu_n = pf->menu_n, entry = pf->entry;

    if (pf->pl.column && phase_pick && !entry) {
        /* one column: up and down go through the party in order (the game's
         * own keys move in its two columns) */
        u32 k = eidos_ui_keys_pressed();
        int d = (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (d != 0 && pf->v.selected >= 0 && pf->v.selected <= 5) {
            int to = pf->v.selected + d;

            if (to >= 0 && to <= 5 && plate_mon(&pf->v, to) != NULL) {
                party_select(pf, to);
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
    if (pf->pl.menu_cols > 0 && menu_open && menu != NULL) {
        /* a grid: the arrows move in it (the game's menu is a column) */
        const void *tm = rdp(menu, PM_TASKMENU);
        u32 k = eidos_ui_keys_pressed();
        int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL) ? (int)APP_TASKMENU_GetCursorPos(tm) : 0;
        int to = cur;

        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & BW_KEY_LEFT) to = cur - 1;
        if (k & BW_KEY_RIGHT) to = cur + 1;
        if (k & BW_KEY_UP) to = cur - pf->pl.menu_cols;
        if (k & BW_KEY_DOWN) to = cur + pf->pl.menu_cols;
        if (to != cur && to >= 0 && to < menu_n && tm != NULL && menu_takes(pf)) {
            *((u8 *)tm + 0) = (u8)to;
            eidos_ui_sound(0x548);
        }
    }
    if (pf->pl.menu_across && menu_open && menu != NULL) {
        /* the menu side by side: left and right are the game's up and down */
        u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & BW_KEY_LEFT) {
            eidos_ui_press(BW_KEY_UP, 2);
        } else if (k & BW_KEY_RIGHT) {
            eidos_ui_press(BW_KEY_DOWN, 2);
        }
    }
}

static int frame_mon_there(const PartyFrame *pf, int i)
{
    return pf->sample != NULL ? pf->sample->party[i].species != 0 : plate_mon(&pf->v, i) != NULL;
}

static void frame_mon_fill(const PartyFrame *pf, int i, int sel, UiPartyMon *m, char *nick, int nick_n, char *note, int note_n)
{
    if (pf->sample != NULL) {
        party_mon_sample(pf->sample, pf->sample_mon, i, pf->in, sel, m);
    } else {
        party_mon_fill(&pf->v, i, pf->in, sel, pf->entry, m, nick, nick_n, note, note_n);
    }
}

/* A Pokemon of the plain arrangement. */
static void party_plate_plain(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m)
{
    const int x = r->x, y = r->y, w = r->w;

    ui_party_row_held(m->item);         /* its mark, on the icon's feet */
    ui_party_row(c, x, y, w, m->slot, m->name, m->gender, m->level, m->hp, m->maxhp, m->icon, m->sel);
    if (m->status >= 0) {
        char lv[16];

        snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), m->level);
        ui_status_badge(c, x + w - 9 - ui_text_w(lv, UI_FONT_SMALL) - 28, y + 3, m->status);
    }
    if (m->moving) {
        ui_text(c, x + w - 78, y + 3, ui_tr("MOVE"), UI_CYAN, UI_NAVY, UI_FONT_SMALL, 1);
    }
    if (m->note != NULL) {
        /* the game's label in place of the HP */
        ui_fill(c, x + 40, y + 15, w - 46, 13, m->sel ? UI_NAVY2 : UI_NAVY, 255);
        ui_text(c, x + 40, y + 15, m->note, m->note_rgb, UI_EDGE, UI_FONT_SMALL, 1);
    }
}

static void party_plates(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const EidosUiFrame *in = pf->in;
    const UiThemeOps *theme = pf->theme;
    const int phase_pick = pf->phase_pick, menu_open = pf->menu_open;
    const void *menu = pf->menu;
    int i;

    g_party_hover = -1;
    for (i = 0; i < 6; i++) {
        int x = pf->pl.slot[i].x, y = pf->pl.slot[i].y;
        const int mon = frame_mon_there(pf, i);
        int sel = 0;
        EidosUiRect r;
        int hit = 0;

        pf->colw = pf->pl.slot[i].w;
        r = pf->pl.slot[i];
        if (phase_pick && mon) {
            hit = eidos_ui_hit(r);
            if (hit & EIDOS_UI_HOVER) {
                g_party_hover = i;
                if (i != pf->v.selected || pf->v.touch_mode != 0) {
                    /* the game's cursor follows the mouse (and the key
                     * mode is on), so a key goes on from the Pokemon the
                     * mouse was on */
                    s32 slot = i;
                    s32 key_mode = 0;

                    memcpy((u8 *)pf->v.work + PL_SELECTED, &slot, sizeof slot);
                    memcpy((u8 *)pf->v.work + PL_TOUCHMODE, &key_mode, sizeof key_mode);
                }
            }
            if (hit & EIDOS_UI_CLICK) {
                pf->click_slot = i;
            }
        }
        if (!mon) {
            if (theme->party_plate != NULL) {
                UiPartyMon pm;

                memset(&pm, 0, sizeof pm);
                pm.slot = i;
                theme->party_plate(c, &pf->pl.slot[i], &pm);
            } else {
                ui_party_row(c, x, y, pf->colw, i, NULL, 0, 0, 0, 0, NULL, 0);
            }
            continue;
        }
        if (party_second_pick(pf->v.phase) && i == pf->v.swap_src) {
            sel = 1;
        } else if (pf->v.phase == 6 && i == pf->v.selected) {
            sel = 1;
        } else if (pf->v.touch_mode == 0 && i == pf->v.selected && phase_pick && eidos_ui_keys_lit()) {
            sel = 1;
        } else if (i == g_party_hover) {
            sel = 1;
        }
        if (theme->party_plate != NULL) {
            UiPartyMon pm;
            char nick[40], note[32];

            frame_mon_fill(pf, i, sel, &pm, nick, (int)sizeof nick, note, (int)sizeof note);
            if (pf->pl.menu_cols > 0 && menu_open && menu != NULL && i == pf->v.selected) {
                pm.turned = (int)(in->frame - g_menu_turn_at) + 1;
            }
            theme->party_plate(c, &pf->pl.slot[i], &pm);
            continue;
        }
        {
            UiPartyMon pm;
            char nick[40], note[32];

            frame_mon_fill(pf, i, sel, &pm, nick, (int)sizeof nick, note, (int)sizeof note);
            party_plate_plain(c, &pf->pl.slot[i], &pm);
        }
    }
}

static void party_detail(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const EidosUiFrame *in = pf->in;
    const UiThemeOps *theme = pf->theme;

    if (pf->pl.detail.w > 0 && theme->party_detail != NULL) {
        int at = g_party_hover >= 0 ? g_party_hover : pf->v.selected;

        if (at >= 0 && at <= 5 && frame_mon_there(pf, at)) {
            UiPartyMon pm;
            char nick[40], note[32];

            frame_mon_fill(pf, at, 1, &pm, nick, (int)sizeof nick, note, (int)sizeof note);
            /* its cry when the choice moves to it (not as the screen opens) */
            if (g_detail_at >= 0 && g_detail_at != at && pm.species > 0 && pm.level > 0) {
                eidos_ui_cry((u32)pm.species);
            }
            g_detail_at = at;
            theme->party_detail(c, &pf->pl.detail, &pm, in->frame);
        } else {
            theme->party_detail(c, &pf->pl.detail, NULL, in->frame);
        }
    }
}

static void party_message_place(PartyFrame *pf)
{
    const int menu_open = pf->menu_open;
    void *sel_mon = pf->sel_mon;
    const void *menu = pf->menu;
    const int menu_n = pf->menu_n, entry = pf->entry;

    /* The message line and the menu. */
    pf->bh = pf->pl.msg.h;
    if (entry && pf->v.phase == 2 && pf->pl.column) {
        /* a band across the window (Plasma's): CONFIRM and CANCEL stand at
         * its right end, not on the message */
        pf->pl.msg.w = pf->pl.frame.w - 2 * pf->pl.msg.x;
    }
    pf->msgw = pf->pl.msg.w;
    pf->entry_y = pf->pl.msg.y + pf->pl.msg.h - 30 + 6;
    pf->menu_x = 0;
    pf->menu_y = 0;
    pf->menu_w = 0;
    pf->menu_h = 0;
    pf->msx = pf->pl.msg.x;
    pf->msb = pf->pl.msg.y + pf->pl.msg.h;
    if (pf->v.switch_enabled && pf->v.phase == 2) {
        pf->msgw -= 52;
    }
    if (entry && pf->v.phase == 2) {
        pf->msgw -= 2 * 72 + 2;
    }
    party_prompt(&pf->v, sel_mon, pf->prompt, (int)sizeof pf->prompt);
    if (entry && pf->v.phase == 2 && ui_text_w(pf->prompt, UI_FONT_LARGE) + 20 > pf->msgw) {
        /* no room for the message beside the two buttons (Harmonia in a 4:3
         * window): they stand over it when the plates leave the room */
        int i, foot = 0;

        for (i = 0; i < 6; i++) {
            if (pf->pl.slot[i].y + pf->pl.slot[i].h > foot) {
                foot = pf->pl.slot[i].y + pf->pl.slot[i].h;
            }
        }
        if (foot + 4 <= pf->pl.msg.y - 22) {
            pf->entry_y = pf->pl.msg.y - 22;
            pf->msgw = pf->pl.msg.w;
        }
    }
    /* a message the game prints (after a Rare Candy, a move to learn):
     * as the battle shows its own, page by page as the game prints it */
    pf->stream_msg = pf->v.phase == 7 || pf->v.phase == 9 || pf->v.phase == 10 || pf->v.phase == 11;
    if (menu_open && menu != NULL) {
        int eh, n = menu_n;

        /* a full column (eight rows) fits by lower rows */
        while (!pf->pl.menu_across && pf->pl.menu_cols == 0 && pf->pl.menu_eh > 13
               && n * (pf->pl.menu_eh + 2) + 8 > pf->pl.menu.h) {
            pf->pl.menu_eh--;
        }
        eh = pf->pl.menu_eh;
        pf->menu_w = pf->pl.menu.w;
        pf->menu_h = n * (eh + 2) + 8;
        pf->menu_x = pf->pl.menu.x;
        pf->menu_y = pf->pl.menu.y + pf->pl.menu.h - pf->menu_h;
        if (pf->menu_y < pf->pl.menu.y) {
            pf->menu_y = pf->pl.menu.y;
        }
        if (!pf->pl.menu_apart) {
            pf->msgw = pf->menu_x - pf->msx - 6;
        }
    }
}

static void party_message(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const int bh = pf->bh, msgw = pf->msgw, msx = pf->msx, msb = pf->msb;
    const UiThemeOps *theme = pf->theme;
    const int mx = pf->mx, my = pf->my, mw = pf->mw, mh = pf->mh, msg_open = pf->msg_open;
    const int stream_msg = pf->stream_msg;
    void *sel_mon = pf->sel_mon;

    if (party_levelup(c, &pf->v, sel_mon, msx + pf->pl.msg.w, msb - 40 - 4)) {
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
    } else if (pf->prompt[0] != '\0' && bh >= 18) {
        int ty, mh2 = bh < 30 ? bh : 30;

        if (theme->party_prompt != NULL) {
            EidosUiRect pr;

            pr.x = msx;
            pr.y = msb - mh2;
            pr.w = msgw;
            pr.h = mh2;
            theme->party_prompt(c, &pr, pf->prompt);
        } else {
            ui_panel(c, msx, msb - mh2, msgw, mh2, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 235);
            ty = ui_text_y(mh2, UI_FONT_LARGE);
            ui_text(c, msx + 8, msb - mh2 + ty, pf->prompt, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        }
    }
}

static void party_menu(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const EidosUiFrame *in = pf->in;
    const int menu_x = pf->menu_x, menu_y = pf->menu_y, menu_w = pf->menu_w, menu_h = pf->menu_h;
    const UiThemeOps *theme = pf->theme;
    const int mx = pf->mx, my = pf->my, mw = pf->mw, mh = pf->mh, menu_open = pf->menu_open;
    const void *menu = pf->menu;
    const int menu_n = pf->menu_n;
    int i;

    if (menu_open && menu != NULL) {
        const void *tm = rdp(menu, PM_TASKMENU);
        int cur = (tm != NULL && APP_TASKMENU_GetCursorPos != NULL)
                      ? (int)APP_TASKMENU_GetCursorPos(tm) : -1;
        int ey = menu_y + 4, ew = menu_w - 8;
        int cancel = menu_n - 1;        /* the game's cancel is the last entry */
        int across = pf->pl.menu_across, aw = across ? pf->pl.menu.w / menu_n : 0;

        for (i = 0; i < menu_n; i++) {
            if (rd16(menu, PM_IDS + 2u * (u32)i) == 6) {
                cancel = i;
            }
        }

        if (!across && pf->pl.menu_cols == 0) {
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
            rr.x = menu_x + 4; rr.y = ey; rr.w = ew; rr.h = pf->pl.menu_eh;
            if (across) {
                rr.x = pf->pl.menu.x + i * aw;
                rr.y = pf->pl.menu.y;
                rr.w = aw - 4;
                rr.h = pf->pl.menu.h;
            }
            if (pf->pl.menu_cols > 0) {
                int rows = (menu_n + pf->pl.menu_cols - 1) / pf->pl.menu_cols;
                int gw = pf->pl.menu.w / pf->pl.menu_cols, gh = pf->pl.menu.h / rows;

                rr.x = pf->pl.menu.x + (i % pf->pl.menu_cols) * gw + 1;
                rr.y = pf->pl.menu.y + (i / pf->pl.menu_cols) * gh + 1;
                rr.w = gw - 2;
                rr.h = gh - 2;
                if (in->frame - g_menu_turn_at < 6u) {
                    continue;                   /* the plate is still turning */
                }
            }
            hit = eidos_ui_hit(rr);
            sel = (hit & EIDOS_UI_HOVER) || (i == cur && eidos_ui_keys_lit());
            if ((hit & EIDOS_UI_HOVER) && i != cur && menu_takes(pf) && tm != NULL) {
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
            if ((hit & EIDOS_UI_CLICK) && menu_takes(pf) && tm != NULL) {
                ui_taskmenu_tap(tm, i);
            }
            if (i == cancel && eidos_ui_right_click() && menu_takes(pf) && tm != NULL) {
                ui_taskmenu_tap(tm, i);
            }
            ey += pf->pl.menu_eh + 2;
        }
        if (party_click_outside(c, mx, my, mw, mh) && menu_takes(pf) && tm != NULL) {
            /* a click outside the modal is B: the CANCEL entry */
            ui_taskmenu_tap(tm, cancel);
        }
    }
}

static void party_bottom(PartyFrame *pf)
{
    EidosUiCtx *c = pf->c;
    const int mx = pf->mx, my = pf->my, mw = pf->mw, mh = pf->mh, phase_pick = pf->phase_pick, entry = pf->entry;
    int back_click = 0;

    /* The bottom screen's buttons as the game offers them: back (B), and the red cross that
     * leaves for the field at once (the game's "switch" command, selectedIndex 8). */
    if (phase_pick) {
        if (eidos_ui_right_click() || party_click_outside(c, mx, my, mw, mh)) {
            back_click = 1;
        }
        if (!party_wants_egg(pf->v.mode) && back_click) {
            eidos_ui_tap(236, 180, 3);
        }
        if (pf->click_slot < 0) {
            /* the start menu's party row: pick that Pokemon now */
            int want;

            if (eidos_ui_scene_age() >= 20 &&
                eidos_ui_take_intent(EIDOS_UI_INTENT_PARTY_PICK, &want) &&
                want >= 0 && want < 6) {
                pf->click_slot = want;
            }
        }
        if (pf->click_slot >= 0) {
            eidos_ui_tap(k_plate_tap[pf->click_slot][0], k_plate_tap[pf->click_slot][1], 3);
        }
        if (entry && pf->v.phase == 2) {
            /* CONFIRM and CANCEL, the game's two buttons (touch rects
             * 96..176 and 176..255 on rows 168..191; keys: slots 6 and 7);
             * a link battle has CONFIRM alone, in CANCEL's place */
            int b, nb = pf->v.mode == 1 ? 1 : 2;

            for (b = 0; b < nb; b++) {
                EidosUiRect rr;
                char bt[24];
                int hit, lit;

                rr.w = 68;
                rr.h = 18;
                rr.x = pf->pl.msg.x + pf->pl.msg.w - (nb - b) * (rr.w + 4) + 4;
                rr.y = pf->entry_y;
                hit = eidos_ui_hit(rr);
                lit = (hit & EIDOS_UI_HOVER) || (pf->v.selected == 6 + b && pf->v.touch_mode == 0 && eidos_ui_keys_lit());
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
        if (pf->v.switch_enabled && pf->v.phase == 2 && !pf->pl.no_exit) {
            EidosUiRect rr;
            int sw = 46;

            rr.x = pf->pl.msg.x + pf->pl.msg.w - sw; rr.y = pf->pl.msg.y + pf->pl.msg.h - 30 + 7; rr.w = sw; rr.h = 16;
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
}

/* ---- the list as a theme's page (theme_pages.h's party) ---- */

static u16 move_word(u32 mv, char *name, int name_n, char *text, int text_n)
{
    const char *modern;

    (void)msg_text(BANK_MOVE, mv, name, name_n, 0);
    modern = ui_move_name_modern((int)mv, name);
    if (modern != NULL) {
        snprintf(name, (size_t)name_n, "%s", modern);
    }
    text[0] = '\0';
    (void)msg_text(BANK_MOVE_DESC, mv, text, text_n, 0);
    return (u16)mv;
}

/* One move as a page takes it; `mv` 0: none. */
void party_page_move(UiPageMove *m, u32 mv, int pp, int maxpp, PartyMoveWords *w)
{
    const UiSpot spot = m->spot;
    MoveInfo mi;

    memset(m, 0, sizeof *m);
    m->spot = spot;
    m->name = m->text = "";
    if (mv == 0) {
        return;
    }
    if (w->move != mv) {
        w->move = move_word(mv, w->name, (int)sizeof w->name, w->text, (int)sizeof w->text);
    }
    party_move_info(mv, &mi);
    m->there = 1;
    m->name = w->name;
    m->text = w->text;
    m->type = mi.type;
    m->kind = kit_class(mi.klass);
    m->pp = pp;
    m->maxpp = maxpp;
    m->power = mi.power > 1 ? mi.power : UI_NO_VALUE;
    m->accuracy = mi.accuracy == 0 || mi.always ? UI_NO_VALUE : mi.accuracy;
}

static void party_page_mon(const PartyView *v, int i, const EidosUiFrame *in, int lit, int entry, UiPartyPlace *p,
                           char *name, int name_n, char *note, int note_n)
{
    void *mon = plate_mon(v, i);
    UiPartyMon pm;
    int species, egg;

    party_mon_fill(v, i, in, lit, entry, &pm, name, name_n, note, note_n);
    p->there = mon != NULL;
    p->moving = party_second_pick(v->phase) && i == v->swap_src;
    p->note = UI_NOTE_NONE;
    p->note_text = "";
    p->mon.name = mon != NULL ? name : "";
    if (mon == NULL) {
        return;
    }
    species = (int)pv(mon, P_SPECIES);
    egg = pv(mon, P_IS_EGG) != 0;
    p->mon.species = species;
    p->mon.form = (int)pv(mon, P_FORM);
    p->mon.gender = pm.gender;
    p->mon.shiny = pm.shiny;
    p->mon.egg = egg;
    p->mon.level = pm.level;
    p->mon.hp = pm.hp;
    p->mon.maxhp = pm.maxhp;
    p->mon.status = pm.status < 0 ? UI_NO_VALUE : pm.status;
    p->mon.held = pm.item;
    {
        const u16 pic = egg ? (u16)(species == 490 ? 651 : 650) : (u16)species;
        const u8 form = egg ? 0 : (u8)p->mon.form;
        const int g = egg ? 2 : (int)pv(mon, P_GENDER);

        p->mon.icon = ui_mon_icon(pic, form, g, 0);
        p->mon.icon2 = ui_mon_icon(pic, form, g, 1);
    }
    if (pm.note != NULL) {
        const u16 lm = party_label(v, i, in->frame);
        const void *pl = rdp(v->work, PL_PLATES + 4u * (u32)i);
        const int order = entry && pl != NULL ? rds32(pl, PP_LABEL) : 8;

        p->note_text = pm.note;
        p->note = order <= 5 ? UI_NOTE_ORDER : order == 6 ? UI_NOTE_OUT : order == 7 ? UI_NOTE_BANNED
                  : lm == 0x89 || lm == 0x8C ? UI_NOTE_ABLE : lm == 0x8B ? UI_NOTE_LEARNED : UI_NOTE_UNABLE;
    }
}

static void party_page_stats(const PartyView *v, void *mon, UiPartyPage *m, char (*name)[32])
{
    const u16 *ids = (const u16 *)bw_ds_try_ptr(PLIST_STAT_IDS);
    int i;

    m->stats = 0;
    if (v->phase != 13 || v->stage < 1 || v->stage > 5 || mon == NULL || ids == NULL || rdp(v->work, PL_LVWINDOW) == NULL) {
        return;
    }
    m->stats = v->stage >= 3 ? 2 : 1;
    for (i = 0; i < UI_PARTY_STATS; i++) {
        const u32 now = pv(mon, ids[i]);

        (void)msg_text(BANK_PARTY, 0x95 + (u32)i, name[i], (int)sizeof name[i], 0);
        m->stat[i].name = name[i];
        m->stat[i].value = (int)(m->stats == 2 ? now : now - rd16(v->work, PL_LVSTATS + 2u * (u32)i));
    }
}

static void party_page(PartyFrame *pf)
{
    static UiPartyPage m;
    static const void *work;
    static u32 seen, opened, cur_at, act_at;
    static char name[6][40], note[6][32], prompt[256], label[UI_ANSWERS_MAX][48], held[48], next_l[32], next[12], clock[8], stat[UI_PARTY_STATS][32],
        item_name[64], b_ok[32], b_no[32];
    static PartyMoveWords words[4], item_words;
    static int act_n;
    const EidosUiFrame *in = pf->in;
    const PartyView *v = &pf->v;
    const int pick = pf->phase_pick;
    const void *tm = pf->menu != NULL ? rdp(pf->menu, PM_TASKMENU) : NULL;
    const int yesno = v->phase == 9;
    int i, cur, hint, over = -1;
    void *mon;

    if (work != v->work || in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        work = v->work;
        opened = cur_at = in->frame;
        m.cur = -1;
        g_detail_at = -1;
        act_n = 0;
    }
    seen = in->frame;
    ui_page_in(pf->c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    ui_page_top(&m.top, pf->entry ? ui_tr("ENTRY") : ui_tr("POK\xC3\x89MON"), pf->right, clock, (int)sizeof clock);

    /* the pointer on the last frame's places: the game's cursor follows it */
    for (i = 0; pick && i < 6; i++) {
        if (m.place[i].there && plate_mon(v, i) != NULL && (ui_spot_hit(&m.place[i].mon.spot) & EIDOS_UI_HOVER)) {
            const s32 slot = i, key_mode = 0;

            over = i;
            if (i != v->selected || v->touch_mode != 0) {
                memcpy((u8 *)(uintptr_t)v->work + PL_SELECTED, &slot, sizeof slot);
                memcpy((u8 *)(uintptr_t)v->work + PL_TOUCHMODE, &key_mode, sizeof key_mode);
                pf->v.selected = i;
            }
        }
    }
    g_party_hover = over;
    if (pick && m.column == UI_PARTY_DOWN) {
        party_line_keys(pf, BW_KEY_UP, BW_KEY_DOWN, 0);
    } else if (pick && m.column == UI_PARTY_ACROSS) {
        party_line_keys(pf, BW_KEY_LEFT, BW_KEY_RIGHT, BW_KEY_DOWN);
    }
    party_keys(pf);
    cur = v->selected >= 0 && v->selected <= 5 ? v->selected : -1;
    if (cur != m.cur) {
        cur_at = in->frame;
    }
    m.cur = cur;
    m.cur_age = in->frame - cur_at;
    m.from = party_second_pick(v->phase) ? v->swap_src : -1;
    for (i = 0; i < 6; i++) {
        party_page_mon(v, i, in, i == cur, pf->entry, &m.place[i], name[i], (int)sizeof name[i], note[i], (int)sizeof note[i]);
        m.place[i].mon.hover = i == over;
    }

    /* the side: the chosen Pokemon */
    if (cur >= 0 && m.place[cur].there) {
        m.detail = cur;
    } else if (m.detail < 0 || !m.place[m.detail].there) {
        m.detail = m.place[0].there ? 0 : -1;
    }
    m.front = NULL;
    m.type1 = m.type2 = UI_NO_VALUE;
    (void)msg_text(BANK_SUMMARY, 6, held, (int)sizeof held, 0);
    (void)msg_text(BANK_SUMMARY, 19, next_l, (int)sizeof next_l, 0);
    m.held = held;
    m.held_icon = NULL;
    m.next_label = next_l;
    m.next = "";
    m.exp_now = m.exp_all = 0;
    mon = m.detail >= 0 ? plate_mon(v, m.detail) : NULL;
    if (mon != NULL && !m.place[m.detail].mon.egg) {
        const UiPageMon *pm = &m.place[m.detail].mon;
        const u32 item = pv(mon, P_ITEM);

        if (g_detail_at >= 0 && g_detail_at != m.detail && pm->level > 0) {
            eidos_ui_cry((u32)pm->species);
        }
        m.front = ui_mon_front_form_anim((u16)pm->species, (u8)pm->form, pm->gender, pm->shiny, m.cur_age, &m.front_ox, &m.front_oy);
        if (item != 0) {
            m.held = ui_item_full_name(item, held, (int)sizeof held);
            m.held_icon = ui_item_icon((u16)item);
        }
        snprintf(next, sizeof next, "%u", (unsigned)party_exp_bar(mon, &m.exp_now, &m.exp_all));
        m.next = next;
        m.type1 = kit_type((int)pv(mon, P_TYPE1));
        m.type2 = pv(mon, P_TYPE2) != pv(mon, P_TYPE1) ? kit_type((int)pv(mon, P_TYPE2)) : UI_NO_VALUE;
    }
    g_detail_at = m.detail;
    for (i = 0; i < 4; i++) {
        const int there = mon != NULL && !m.place[m.detail].mon.egg;

        party_page_move(&m.move[i], there ? pv(mon, P_MOVE1 + (u32)i) : 0, there ? (int)pv(mon, P_PP1 + (u32)i) : 0,
                        there ? (int)pv(mon, P_MAXPP1 + (u32)i) : 0, &words[i]);
    }

    /* what is used, given or taught */
    {
        const u32 item = v->mode == 5 || v->mode == 6 || v->mode == 9 || v->mode == 14 || v->mode == 16 ? rd16(v->arg, PA_ITEM) : 0;
        const u32 mv = v->mode == 6 ? rd16(v->arg, PA_MOVE) : 0;

        m.item.id = (int)item;
        m.item.name = m.item.text = "";
        m.item.icon = NULL;
        m.item.count = UI_NO_VALUE;
        if (item != 0) {
            m.item.name = ui_item_full_name(item, item_name, (int)sizeof item_name);
            m.item.icon = ui_item_icon((u16)item);
            m.item.text = ui_item_desc(item);
        }
        party_page_move(&m.item.move, mv, party_move_pp(mv), party_move_pp(mv), &item_words);
    }

    /* entering a battle */
    m.n_order = m.order_max = 0;
    if (pf->entry) {
        const void *reg = rdp(v->arg, PA_REGULATION);

        m.order_max = reg != NULL ? (int)rd8(reg, 3) : 6;
        for (i = 0; i < 6; i++) {
            const void *pl = rdp(v->work, PL_PLATES + 4u * (u32)i);
            const int at = pl != NULL ? rds32(pl, PP_LABEL) : 8;

            if (m.place[i].there && at >= 0 && at <= 5) {
                m.order[at] = i;
                m.n_order = at + 1 > m.n_order ? at + 1 : m.n_order;
            }
        }
    }
    {
        const int ask = pf->entry && v->phase == 2;

        (void)msg_text(BANK_PARTY, 0, b_ok, (int)sizeof b_ok, 0);
        (void)msg_text(BANK_PARTY, 1, b_no, (int)sizeof b_no, 0);
        m.confirm.label = b_ok;
        m.cancel.label = b_no;
        m.leave.label = ui_tr("EXIT");
        m.confirm.lit = (ui_spot_hit(&m.confirm.spot) & EIDOS_UI_HOVER) != 0 || v->selected == 6;
        m.cancel.lit = (ui_spot_hit(&m.cancel.spot) & EIDOS_UI_HOVER) != 0 || v->selected == 7;
        m.leave.lit = (ui_spot_hit(&m.leave.spot) & EIDOS_UI_HOVER) != 0;
        m.confirm.shown = ask;
        m.cancel.shown = ask && v->mode != 1;       /* (a link battle has CONFIRM alone) */
        m.leave.shown = !ask && v->switch_enabled && v->phase == 2;
    }

    /* the words at the foot */
    party_prompt(v, pf->sel_mon, prompt, (int)sizeof prompt);
    m.said.text = NULL;
    if (v->phase == 7 || v->phase == 9 || v->phase == 10 || v->phase == 11) {
        int lines = 0;

        m.said.text = party_message_picture(0xFFFFFFFFu, &lines);
        m.said.lines = lines;
        m.said.kind = UI_SAID_SYSTEM;
        m.said.more = pf->msg_open;
        m.said.who_x = m.said.who_y = UI_NO_VALUE;
        prompt[0] = '\0';
    }
    m.prompt = prompt;

    /* the menu */
    m.act.n = m.act.total = pf->menu != NULL ? pf->menu_n : 0;
    m.act.first = 0;
    m.act.longest = "";
    if (m.act.n != act_n) {
        act_n = m.act.n;
        act_at = in->frame;
    }
    for (i = 0; i < m.act.n; i++) {
        const int id = (int)rd16(pf->menu, PM_IDS + 2u * (u32)i);

        (void)strbuf_text(rdp((const u8 *)pf->menu + PM_ENTRIES + 12u * (u32)i, 0), label[i], (int)sizeof label[i], 0);
        m.act.label[i] = label[i];
        m.act.icon[i] = NULL;
        if (ui_text_w(label[i], UI_FONT_LARGE) > ui_text_w(m.act.longest, UI_FONT_LARGE)) {
            m.act.longest = label[i];
        }
        m.act_kind[i] = id == 6 ? UI_ACT_BACK : id >= 16 && id <= 19 && v->mode != 5 ? UI_ACT_FIELD_MOVE : UI_ACT_PLAIN;
        if (tm != NULL && menu_takes(pf) && (ui_spot_hit(&m.act.spot[i]) & EIDOS_UI_HOVER)) {
            *((u8 *)(uintptr_t)tm + 0) = (u8)i;         /* the game's cursor follows the pointer */
        }
    }
    i = m.act.n > 0 && tm != NULL && APP_TASKMENU_GetCursorPos != NULL ? (int)APP_TASKMENU_GetCursorPos(tm) : -1;
    if (i != m.act.cur) {
        act_at = in->frame;
    }
    m.act.cur = i;
    m.act.cur_age = in->frame - act_at;
    m.act.press_age = UI_NEVER;
    party_page_stats(v, pf->sel_mon, &m, stat);

    {
        static const char *const keys[3] = { "A", "B", "Arrows" };
        const char *go = v->phase == 3 ? "Switch" : v->mode == 6 ? "Teach" : v->mode == 9 || v->mode == 14 ? "Give"
                         : v->mode == 5 || v->mode == 16 ? "Use" : "Choose";
        const int across = m.column == UI_PARTY_ACROSS && pf->menu == NULL;
        const int speaks = pf->msg_open || m.stats != 0;

        for (i = 0; i < 3; i++) {
            m.hints.hint[i].key = i == 2 && across ? "Left Right"
                                  : i == 2 && (pf->menu != NULL || m.column == UI_PARTY_DOWN) ? ui_page_list_arrows() : keys[i];
        }
        m.hints.hint[0].what = ui_tr(speaks ? "Next" : pf->menu != NULL ? "Choose" : go);
        m.hints.hint[1].what = ui_tr("Back");
        m.hints.hint[2].what = ui_tr("Move");
        m.hints.n = speaks ? 1 : pick || pf->menu != NULL ? 3 : 0;
        m.hints.right = "";
    }
    ui_theme_pages()->party(pf->c, &m);
    hint = ui_page_hints_input(&m.hints);

    /* what was clicked */
    if (m.stats != 0 || pf->msg_open) {
        const EidosUiRect whole = { 0, 0, m.in.w, m.in.h };

        if (hint < 0 && ((eidos_ui_hit(whole) & EIDOS_UI_CLICK) || (pf->msg_open && eidos_ui_right_click()))) {
            eidos_ui_press(BW_KEY_A, 3);
        }
        return;
    }
    if (pf->menu != NULL && tm != NULL && menu_takes(pf)) {
        int cancel = m.act.n - 1, on = -1;

        for (i = 0; i < m.act.n; i++) {
            if (m.act_kind[i] == UI_ACT_BACK) cancel = i;
            if (ui_spot_hit(&m.act.spot[i]) & EIDOS_UI_CLICK) on = i;
        }
        if (on < 0 && (eidos_ui_right_click() || (!yesno && ui_page_beside(&m.in, &m.panel, &m.hints)))) {
            on = cancel;
        }
        if (on >= 0) {
            ui_taskmenu_tap((void *)(uintptr_t)tm, on);
        }
        return;
    }
    if (!pick) {
        return;
    }
    for (i = 0; i < 6; i++) {
        if (m.place[i].there && (ui_spot_hit(&m.place[i].mon.spot) & EIDOS_UI_CLICK)) {
            pf->click_slot = i;
        }
    }
    if (pf->click_slot < 0 && eidos_ui_scene_age() >= 20) {
        int want;

        if (eidos_ui_take_intent(EIDOS_UI_INTENT_PARTY_PICK, &want) && want >= 0 && want < 6) {
            pf->click_slot = want;          /* the X menu's party: this one */
        }
    }
    if (pf->click_slot >= 0) {
        eidos_ui_tap(k_plate_tap[pf->click_slot][0], k_plate_tap[pf->click_slot][1], 3);
    } else if (m.confirm.shown && (ui_spot_hit(&m.confirm.spot) & EIDOS_UI_CLICK)) {
        eidos_ui_tap(m.cancel.shown ? 136 : 216, 180, 3);
    } else if (m.cancel.shown && (ui_spot_hit(&m.cancel.spot) & EIDOS_UI_CLICK)) {
        eidos_ui_tap(216, 180, 3);
    } else if (m.leave.shown && (ui_spot_hit(&m.leave.spot) & EIDOS_UI_CLICK)) {
        eidos_ui_tap(212, 180, 3);
    } else if (!party_wants_egg(v->mode) && (eidos_ui_right_click() || ui_page_beside(&m.in, &m.panel, &m.hints))) {
        eidos_ui_tap(236, 180, 3);
    }
}

static void party_draw(PartyFrame *pf)
{
    const char *title = ui_tr("POK\xC3\x89MON"), *sub = pf->entry ? ui_tr("ENTRY") : ui_tr("PARTY");

    party_places(pf);
    if (pf->pl.header) {
        draw_modal(pf->c, pf->mx, pf->my, pf->mw, pf->mh);
        ui_header(pf->c, pf->mx + 4, pf->my + 4, pf->mw - 8, title, sub, pf->right, UI_SKY);
    }
    if (pf->theme->party_backdrop != NULL) {
        pf->theme->party_backdrop(pf->c, &pf->pl, title, sub, pf->right);
    }
    party_keys(pf);
    party_plates(pf);
    party_detail(pf);
    party_message_place(pf);
    party_message(pf);
    party_menu(pf);
    party_bottom(pf);
}

static void party_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    PartyFrame pf;

    memset(&pf, 0, sizeof pf);
    pf.c = c;
    pf.view = view;
    pf.in = in;
    pf.theme = ui_theme_active();
    pf.click_slot = -1;
    pf.view->mode = EIDOS_VIEW_WORLD;
    pf.view->blur = 1;
    pf.view->hold_world = 1;     /* an app: the field is not running */
    pf.view->hide_2d = 1;
    pf.view->zoom = 1.0f;

    if (!party_read(&pf.v)) {
        return;
    }
    party_modal_rect(pf.c, &pf.mx, &pf.my, &pf.mw, &pf.mh);

    pf.phase_pick = pf.v.phase == 2 || party_second_pick(pf.v.phase);
    /* phase 9: a menu opened with a callback (POKELIST_OpenMenuWithCallback:
     * the question after a Rare Candy, "forget a move?"), under its message */
    pf.menu_open = pf.v.phase == 6 || pf.v.phase == 9;
    pf.msg_open = pf.v.phase == 7;
    if (pf.menu_open) {
        pf.menu = rdp(pf.v.work, PL_MENU);
        pf.menu_n = pf.menu != NULL ? (int)rd8(pf.menu, PM_COUNT) : 0;
        if (pf.menu_n < 1 || pf.menu_n > 8) {
            pf.menu = NULL;
            pf.menu_n = 0;
        }
    }
    pf.sel_mon = (pf.v.selected >= 0 && pf.v.selected <= 5) ? plate_mon(&pf.v, pf.v.selected) : NULL;

    pf.entry = pf.v.mode == 1 || pf.v.mode == 22 || pf.v.mode == 23;
    if (pf.entry) {
        const void *reg = rdp(pf.v.arg, PA_REGULATION);

        snprintf(pf.right, sizeof pf.right, "%d/%d", (int)rd8(pf.v.work, PL_SELCOUNT),
                 reg != NULL ? (int)rd8(reg, 3) : 6);
    } else {
        snprintf(pf.right, sizeof pf.right, "%d/6", pf.v.count);
    }
    if (UI_THEME_PAGE(party)) {
        view->sharp = 1;
        party_page(&pf);
        return;
    }
    party_draw(&pf);
    if (pf.msg_open && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_A, 3);
    }
    draw_hints(pf.c, hints, hint_keys, 3);
}

/* The list of a made-up player (engine/ui/title/style_plain.h), the first
 * Pokemon chosen, as it opens from the X menu. */
int party_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon)
{
    const int hover = g_party_hover, detail = g_detail_at, open = g_menu_was_open;
    PartyFrame pf;
    int i;

    memset(&pf, 0, sizeof pf);
    pf.c = c;
    pf.in = eidos_ui_frame_in();
    pf.theme = ui_theme_active();
    pf.click_slot = -1;
    pf.sample = s;
    pf.sample_mon = mon;
    pf.v.phase = 2;
    pf.v.swap_src = -1;
    pf.v.switch_enabled = 1;
    pf.phase_pick = 1;
    for (i = 0; i < 6; i++) {
        pf.v.count += s->party[i].species != 0;
    }
    if (pf.in == NULL) {
        return -1;
    }
    party_modal_rect(c, &pf.mx, &pf.my, &pf.mw, &pf.mh);
    snprintf(pf.right, sizeof pf.right, "%d/6", pf.v.count);
    g_detail_at = -1;                   /* (no cry) */
    party_draw(&pf);
    draw_hints(c, hints, hint_keys, 3);
    g_party_hover = hover;
    g_detail_at = detail;
    g_menu_was_open = open;
    return 1;
}

static void party_reset(void)
{
    g_detail_at = -1;
    g_party_hover = -1;
}

const EidosUiRecipe party_recipe_list = {
    "party list", party_match, party_run, party_reset, 0
};

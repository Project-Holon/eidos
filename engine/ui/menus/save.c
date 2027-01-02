/*
 * engine/ui/menus/save.c -- the Save screen.
 */

#include "../key_move.h"
#include "menus.h"
#include "../theme_pages.h"

extern void  *GAMESYSTEM_GetMyPlayerWork(const void *gs) MN_WEAK;

extern void  *GAME_DATA_GetMyStatus(void *gd) MN_WEAK;
extern const u16 *MYSTATUS_GetName(const void *mystatus) MN_WEAK;
extern void  *GAME_DATA_GetMiscSave(void *gd) MN_WEAK;
extern u32    MISC_CountBadges(void *misc) MN_WEAK;
extern void  *ZUKAN_SAVE_GetFromGameData(void *gd) MN_WEAK;
extern u32    ZUKAN_SAVE_CountSeen(void *zukan, u32 heap) MN_WEAK;
extern u8    *GAME_DATA_GetEventWork(void *gd) MN_WEAK;
extern u32    ZONEDATA_CheckEventFlag(void *ev, s32 flag) MN_WEAK;
extern void  *GAME_DATA_GetPlayTime(void *gd) MN_WEAK;
extern u16    PLAYTIME_GetHours(const void *t) MN_WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) MN_WEAK;
extern u32    PLAYTIME_GetStampYear(const void *t) MN_WEAK;
extern u32    PLAYTIME_GetStampMonth(const void *t) MN_WEAK;
extern u32    PLAYTIME_GetStampDay(const void *t) MN_WEAK;
extern u32    PLAYTIME_GetStampHour(const void *t) MN_WEAK;
extern u32    PLAYTIME_GetStampMinute(const void *t) MN_WEAK;
extern void  *GAME_DATA_GetSaveControl(void *gd) MN_WEAK;
extern int    SAVE_CONTROL_WouldOverwriteSave(void *sc) MN_WEAK;
extern u8     SAVE_CONTROL_HasFlashSave(const void *sc) MN_WEAK;
extern void  *SYSTEM_DATA_GetPlayTime(void *sc) MN_WEAK;
extern u16    GAME_DATA_GetPlayerZoneId(const void *pw) MN_WEAK;
extern u32    ZONEDATA_GetPlaceNameId(u32 zone) MN_WEAK;
extern void  *GAME_DATA_GetMyParty(const void *gd) MN_WEAK;
extern u32    POKEPARTY_GetCount(const void *party) MN_WEAK;
extern void  *POKEPARTY_GetMember(void *party, u32 pos) MN_WEAK;
extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) MN_WEAK;
extern u8     APP_TASKMENU_GetCursorPos(const void *menu) MN_WEAK;
extern void   STRBUF_ToChars(void *strbuf, u16 *out, u32 max) MN_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

/* ------------------------------------------------------------------ */
/* Save                                                                */
/* ------------------------------------------------------------------ */

/* FieldMap: subscreen 0x24.  FieldSubscreen: mode 0x00, state 0x08, cgear
 * 0x20 (the ReportWork in mode 7).  GameEvent: seq 0x08, work 0x0C.
 * ReportEventWork: gameSystem 0x04, fieldMap 0x08, heapId 0x10 (u16), res
 * 0x18.  ReportEventRes: message 0x18, taskMenu 0x40.  ReportWork:
 * saveCountCurrent 0x114, saveCountMax 0x118 (ov034/report_types.h). */
enum {
    RS_ASK_PRINT = 2, RS_ASK_WAIT = 3, RS_YES_NO = 4, RS_SAVING_PRINT = 5,
    RS_SAVE = 9, RS_SAVED = 10, RS_FAILED = 13, RS_WAIT_MESSAGE = 14,
    RS_WAIT_KEY = 15, RS_WAIT_TIMEOUT = 16, RS_CANCEL = 17
};

typedef struct SaveInfo {
    void *rew;              /* the report event's work                      */
    int   state;
    void *sub;
} SaveInfo;

static int s_save_disp;     /* the save bar's eased fill, 0..1000 */
static char s_save_text[256]; /* the last message line shown while saving */

static int save_read(SaveInfo *s)
{
    void *gs, *fm, *sub, *ev, *rew;

    memset(s, 0, sizeof *s);
    if (!MN_GAME) {
        return 0;
    }
    gs = ui_game_system();
    if (gs == NULL) {
        return 0;
    }
    fm = rdp(gs, 0x20);
    ev = rdp(gs, 0x18);
    if (fm == NULL || ev == NULL) {
        return 0;
    }
    sub = rdp(fm, 0x24);
    if (sub == NULL || rd32(sub, 0x00) != 7u || !bw_overlay_is_loaded(34)) {
        return 0;
    }
    rew = rdp(ev, 0x0C);
    if (rew == NULL || rdp(rew, 0x04) != gs || rdp(rew, 0x08) != fm) {
        return 0;
    }
    s->rew = rew;
    s->sub = sub;
    s->state = (int)rd32(ev, 0x08);
    return 1;
}

/* The game's own bar (ReportWork barPiecesLit 0x124): it lights ten pieces for
 * twice the data a save writes, so the write is done at the fifth piece. */
static int pieces_lit(const SaveInfo *s)
{
    const void *rw = rdp(s->sub, 0x20);
    const int lit = bw_ds_game_ptr(rw) ? (int)rd16(rw, 0x124) : 0;

    return lit > 5 ? 5 : lit;
}

static int save_match(void)
{
    SaveInfo s;

    return save_read(&s);
}

static const char *place_name(void *gs, char *out, int max)
{
    out[0] = '\0';
    if (GAMESYSTEM_GetMyPlayerWork != NULL && GAME_DATA_GetPlayerZoneId != NULL &&
        ZONEDATA_GetPlaceNameId != NULL) {
        void *pw = GAMESYSTEM_GetMyPlayerWork(gs);

        if (pw != NULL) {
            u32 id = ZONEDATA_GetPlaceNameId(GAME_DATA_GetPlayerZoneId(pw));

            (void)ui_bank_text(2, 0x59, id, out, max, UI_TEXT_LINES, NULL);
        }
    }
    return out;
}

/* One row of the info block: label left, value right. */
void menu_info_line(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value)
{
    ui_panel(c, x, y, w, 15, CUT_DEF, 3, UI_BODY2, UI_EDGE, 255);
    menu_box_text(c, x, y, w, 15, label, UI_GREY, UI_EDGE, UI_FONT_LARGE, 0, 6);
    menu_box_text(c, x, y, w, 15, value, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 2, 8);
}

/* The text of the report event's current message, or "" when it has none. */
static void event_message(const SaveInfo *s, char *out, int max)
{
    void *res;

    out[0] = '\0';
    if (s->state >= RS_CANCEL || STRBUF_ToChars == NULL) {
        return;
    }
    res = rdp(s->rew, 0x18);
    if (res != NULL && rdp(res, 0x18) != NULL) {
        u16 chars[256];

        memset(chars, 0xFF, sizeof chars);
        STRBUF_ToChars(rdp(res, 0x18), chars, 255);
        chars[255] = 0xFFFFu;
        (void)ui_utf8(chars, 255, out, max, 0);
    }
}

/* The trainer's picture (the Trainer Card's, below). */
/* whose card the picture is (the save screen's is the player's own) */
extern void avatar_card_owner(int own, const u8 look_bytes[6]) __attribute__((weak));
extern u32 MYSTATUS_GetSex(const void *mystatus) __attribute__((weak));

/* The words that show: `msg` holds the event's (event_message). */
static void save_words(char *msg, int max, int busy, int msgmode)
{
    if (busy) {
        /* the game's own words for the save in progress */
        const char *q = ui_game_text(3, 0x9E, 4);

        snprintf(msg, (size_t)max, "%s", q[0] != '\0' ? q : ui_tr("Saving... Don't turn off the power."));
    } else if (msgmode && msg[0] == '\0' && s_save_text[0] != '\0') {
        /* the game clears its message for a frame or two between the
         * saving line and "saved": keep the last line, not the question */
        snprintf(msg, (size_t)max, "%s", s_save_text);
    } else if (!msgmode || msg[0] == '\0') {
        const char *q = ui_game_text(3, 0x9E, 2);

        snprintf(msg, (size_t)max, "%s", q[0] != '\0' ? q : ui_tr("Would you like to save the game?"));
    }
    if (msgmode) {
        snprintf(s_save_text, sizeof s_save_text, "%s", msg);
    } else {
        s_save_text[0] = '\0';
    }
}

/* The save bar's fill (s_save_disp), eased toward the game's own bar; its lit pieces. */
static int save_bar(const SaveInfo *s, const EidosUiFrame *in)
{
    /* the game's own bar: the fill eases toward it */
    const int lit = pieces_lit(s);
    const int goal = s->state > RS_SAVE ? 1000 : lit * 200;

    if (s_save_disp < goal) {
        s_save_disp += (goal - s_save_disp + 7) / 8;
    } else if (s_save_disp > goal + 180) {
        s_save_disp = goal;
    }
    if (s->state <= RS_SAVE && lit < 5 && s_save_disp >= goal && s_save_disp < goal + 180 && (in->frame % 3u) == 0) {
        s_save_disp++;      /* creeps while the game writes toward its next piece */
    }
    return lit;
}

/* When the game was saved last; 0: never, or in another game's place. */
static int last_save(void *gd, const char *words, char *buf, int max)
{
    if (SAVE_CONTROL_WouldOverwriteSave != NULL && SAVE_CONTROL_HasFlashSave != NULL &&
        GAME_DATA_GetSaveControl != NULL && SYSTEM_DATA_GetPlayTime != NULL && gd != NULL &&
        PLAYTIME_GetStampYear != NULL) {
        void *sc = GAME_DATA_GetSaveControl(gd);

        if (sc != NULL && SAVE_CONTROL_WouldOverwriteSave(sc) == 0 && SAVE_CONTROL_HasFlashSave(sc) == 1) {
            void *pt = SYSTEM_DATA_GetPlayTime(sc);

            if (pt != NULL) {
                snprintf(buf, (size_t)max, words,
                         ui_date_first(PLAYTIME_GetStampMonth(pt), PLAYTIME_GetStampDay(pt)),
                         ui_date_second(PLAYTIME_GetStampMonth(pt), PLAYTIME_GetStampDay(pt)),
                         PLAYTIME_GetStampYear(pt), PLAYTIME_GetStampHour(pt),
                         PLAYTIME_GetStampMinute(pt));
                return 1;
            }
        }
    }
    buf[0] = '\0';
    return 0;
}

static int dex_shown(void *gd)
{
    void *ev = (gd != NULL && GAME_DATA_GetEventWork != NULL) ? GAME_DATA_GetEventWork(gd) : NULL;

    return ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, 0x962) == 1u
           && ZUKAN_SAVE_CountSeen != NULL && ZUKAN_SAVE_GetFromGameData != NULL;
}

/* The question's answer, by the game's own yes/no rectangles. */
static void save_answer(int no)
{
    tap(224, no ? 84 : 60);
}

/* The player's own picture, as the Trainer Card has it. */
static const UiImage *hero_picture(void *gd)
{
    void *me = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;
    const int sex = me != NULL && MYSTATUS_GetSex != NULL && MYSTATUS_GetSex(me) == 1;

    if (avatar_card_owner != NULL) {
        avatar_card_owner(1, NULL);     /* the save screen shows the player's own */
    }
    if (PIC_STALE(sex)) {
        menu_pic_load(sex);
    }
    return g_menu_pic_ok == 1 ? &g_menu_pic_im : NULL;
}

/* The save as a theme's page (theme_pages.h's save). */
static void save_page(EidosUiCtx *c, const EidosUiFrame *in, const SaveInfo *s)
{
    static UiSavePage m;
    static u32 seen, opened, cur_at;
    static char place[64], date[32], clock[8], badges[8], dex[8], played[16], msg[256], last[96], yes[32], no[32], name[32];
    void *gs = ui_game_system(), *gd = game_data(), *res = rdp(s->rew, 0x18), *menu = res != NULL ? rdp(res, 0x40) : NULL;
    void *misc = (gd != NULL && GAME_DATA_GetMiscSave != NULL) ? GAME_DATA_GetMiscSave(gd) : NULL;
    void *party = (gd != NULL && GAME_DATA_GetMyParty != NULL) ? GAME_DATA_GetMyParty(gd) : NULL;
    void *pt = (gd != NULL && GAME_DATA_GetPlayTime != NULL) ? GAME_DATA_GetPlayTime(gd) : NULL;
    const int msgmode = s->state >= RS_SAVING_PRINT, busy = msgmode && s->state <= RS_SAVED + 1;
    const int asks = s->state == RS_YES_NO;
    struct tm tmb, *tm = ui_page_clock(&tmb) ? &tmb : NULL;
    u32 i, n = (party != NULL && POKEPARTY_GetCount != NULL) ? POKEPARTY_GetCount(party) : 0;
    int cur, hint, answer = -1;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = cur_at = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.bar = ui_page_field_bar(c, in);
    m.in.closing = UI_NEVER;
    m.top.title = ui_tr("SAVE");
    m.top.right = m.place = place_name(gs, place, (int)sizeof place);
    m.top.clock = clock;
    clock[0] = date[0] = '\0';
    if (tm != NULL) {
        snprintf(clock, sizeof clock, "%02d:%02d", tm->tm_hour, tm->tm_min);
        char day[16];

        ui_date(day, sizeof day, (unsigned)tm->tm_year + 1900u, (unsigned)tm->tm_mon + 1u, (unsigned)tm->tm_mday, 1);
        snprintf(date, sizeof date, "%s  %02d:%02d", day, tm->tm_hour, tm->tm_min);
        m.top.colon = (tm->tm_sec & 1) == 0;
    }
    m.date = date;
    m.step = busy ? UI_SAVE_BUSY : !msgmode ? UI_SAVE_ASK : s->state == RS_FAILED ? UI_SAVE_FAILED
             : m.step == UI_SAVE_FAILED ? UI_SAVE_FAILED : m.step == UI_SAVE_ASK ? UI_SAVE_ASK : UI_SAVE_DONE;

    m.n_mon = 0;
    for (i = 0; i < n && i < 6u; i++) {
        void *pp = POKEPARTY_GetMember(party, i);
        UiPageMon *p = &m.mon[m.n_mon];

        if (pp == NULL || POKE_TOOL_GetPartyValue == NULL) {
            continue;
        }
        p->name = "";
        p->species = (int)POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0);
        p->form = (int)POKE_TOOL_GetPartyValue(pp, PARAM_FORM, 0);
        p->gender = (int)POKE_TOOL_GetPartyValue(pp, PARAM_GENDER, 0);
        p->status = UI_NO_VALUE;
        p->icon = ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 0);
        p->icon2 = ui_mon_icon((u16)p->species, (u8)p->form, p->gender, 1);
        m.n_mon++;
    }

    name[0] = '\0';
    if (gd != NULL && GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(GAME_DATA_GetMyStatus(gd)), 8, name, (int)sizeof name, 0);
    }
    m.player = name;
    m.hero = hero_picture(gd);
    m.n_fact = 0;
    snprintf(badges, sizeof badges, "%u", (misc != NULL && MISC_CountBadges != NULL) ? MISC_CountBadges(misc) : 0u);
    m.fact[m.n_fact].name = ui_tr("Gym Badges");
    m.fact[m.n_fact++].value = badges;
    if (dex_shown(gd)) {
        snprintf(dex, sizeof dex, "%u", ZUKAN_SAVE_CountSeen(ZUKAN_SAVE_GetFromGameData(gd), rd16(s->rew, 0x10)));
        m.fact[m.n_fact].name = ui_tr("Pok\xC3\xA9" "dex");
        m.fact[m.n_fact++].value = dex;
    }
    if (pt != NULL && PLAYTIME_GetHours != NULL) {
        snprintf(played, sizeof played, "%u:%02u", (unsigned)PLAYTIME_GetHours(pt), (unsigned)PLAYTIME_GetMinutes(pt));
        m.fact[m.n_fact].name = ui_tr("Time");
        m.fact[m.n_fact++].value = played;
    }

    event_message(s, msg, (int)sizeof msg);
    save_words(msg, (int)sizeof msg, busy, msgmode);
    m.message = msg;
    if (!busy) {        /* (the game sets the new time as it begins to write) */
        (void)last_save(gd, ui_trf("Last saved: %u/%u/20%02u  %02u:%02u"), last, (int)sizeof last);
    }
    m.last_saved = last;
    if (busy) {
        (void)save_bar(s, in);
        m.done = s_save_disp;
    } else {
        s_save_disp = 0;
        m.done = msgmode && m.step == UI_SAVE_DONE ? 1000 : m.done;
    }

    cur = asks && menu != NULL && APP_TASKMENU_GetCursorPos != NULL ? APP_TASKMENU_GetCursorPos(menu) != 0 : 0;
    m.ask.n = msgmode ? 0 : 2;
    m.ask.total = m.ask.n;
    snprintf(yes, sizeof yes, "%s", ui_game_text(2, 168, 8));
    snprintf(no, sizeof no, "%s", ui_game_text(2, 168, 9));
    m.ask.label[0] = yes[0] != '\0' ? yes : ui_tr("YES");
    m.ask.label[1] = no[0] != '\0' ? no : ui_tr("NO");
    m.ask.longest = m.ask.label[0];
    for (i = 0; asks && i < 2u; i++) {
        if (ui_spot_hit(&m.ask.spot[i]) & EIDOS_UI_HOVER) {
            cur = (int)i;               /* (the chosen one is the game's cursor, until the mouse is over the other) */
        }
    }
    if (cur != m.ask.cur) {
        cur_at = in->frame;
    }
    m.ask.cur = cur;
    m.ask.cur_age = in->frame - cur_at;
    m.ask.press_age = UI_NEVER;

    m.hints.n = 0;
    m.hints.right = "";
    if (asks) {
        m.hints.hint[0].key = "A";
        m.hints.hint[0].what = ui_tr("Choose");
        m.hints.hint[1].key = "B";
        m.hints.hint[1].what = ui_tr("Back");
        m.hints.hint[2].key = "Up Down";
        m.hints.hint[2].what = ui_tr("Move");
        m.hints.n = 3;
    } else if (msgmode && !busy) {
        m.hints.hint[0].key = "A";
        m.hints.hint[0].what = ui_tr("OK");
        m.hints.n = 1;
    }
    ui_theme_pages()->save(c, &m);

    hint = ui_page_hints_tapped(&m.hints);
    if (asks) {
        const EidosUiRect whole = { 0, 0, m.in.w, m.in.h };

        if (m.ask.spot[0].r.w > 0 && m.ask.spot[0].r.y == m.ask.spot[1].r.y) {
            const u32 key = ui_key_row(cur == 1, cur == 0);

            if (key) eidos_ui_press(key, 2);
        }
        for (i = 0; i < 2u; i++) {
            if (ui_spot_hit(&m.ask.spot[i]) & EIDOS_UI_CLICK) {
                answer = (int)i;
            }
        }
        if (answer >= 0) {
            save_answer(answer);
        } else if (hint == 0) {
            /* after a touch the game's cursor is hidden and the first A only
             * brings it back, so the answer is tapped */
            save_answer(cur);
        } else if (hint == 1 || eidos_ui_right_click()
                   || (hint == -1 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK) != 0 && ui_spot_hit(&m.panel) == 0
                       && ui_spot_hit(&m.hints.pad_spot) == 0)) {
            eidos_ui_press(BW_KEY_B, 2);
        }
    } else if (msgmode && !busy) {
        const EidosUiRect whole = { 0, 0, m.in.w, m.in.h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
}

static void save_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    SaveInfo s;
    Modal m;
    void *gs, *gd, *misc;
    char place[64], buf[96], msg[256];
    int x, y, w, i, st_yes_no, answer = -1, busy, msgmode, compact, save_pic = 0;
    time_t now;
    struct tm tmb, *tm;
    EidosUiRect hr;
    const char *pairs[4];

    g_menu_frame = in->frame;
    menu_pend_pump();
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hide_2d = 1;
    if (!save_read(&s)) {
        return;
    }
    if (UI_THEME_PAGE(save)) {
        view->sharp = 1;
        if (s.state >= RS_SAVE && s.state <= RS_SAVED && g2d_hw_hide_main_bgs != NULL) {
            /* the balloon over the player's head while the game writes
             * (field_saveanime.c) is its BG3: that one alone stays on */
            view->hide_2d = 0;
            g_ui_hidden_bgs = 0x2u | 0x4u | 0x10u;
            g2d_hw_hide_main_bgs(g_ui_hidden_bgs);
        }
        save_page(c, in, &s);
        return;
    }
    gs = ui_game_system();
    gd = game_data();
    misc = (gd != NULL && GAME_DATA_GetMiscSave != NULL) ? GAME_DATA_GetMiscSave(gd) : NULL;

    compact = c->canvas->h - ui_bar_h(c) - 6 < 196;
    m = menu_modal_rect(c, 60, 260, 320, 80, compact ? 162 : 196, 220, compact ? 162 : 196);
    (void)ui_window(c, "save", &m.x, &m.y, &m.w, &m.h, NULL);
    ui_header(c, m.x + 4, m.y + 4, m.w - 8, ui_tr("SAVE"), NULL, NULL, UI_SKY);

    x = m.x + 10;
    w = m.w - 20;
    y = m.y + 29;
    {
        /* a theme's window with the trainer at its right: the rows keep to
         * the left of the picture */
        int px = m.x + m.w - 98, py = m.y + 30, pw = 90, ph = 96;

        save_pic = ui_part_at(c, "save-pic", px, py, pw, ph);
        if (save_pic) {
            const UiImage *hero = hero_picture(gd);

            if (hero != NULL) {
                ui_image(c, px + (pw - hero->w) / 2, py + ph - hero->h - 6, hero, 1);
            }
            w -= 96;
        }
    }
    /* the place and the date */
    ui_text(c, x, y + menu_text_cy(15, UI_FONT_LARGE), place_name(gs, place, (int)sizeof place),
            UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    now = time(NULL);
    tm = bw_localtime((long long)now, &tmb) == 0 ? &tmb : NULL;
    if (tm != NULL) {
        char day[16];

        ui_date(day, sizeof day, (unsigned)tm->tm_year + 1900u, (unsigned)tm->tm_mon + 1u, (unsigned)tm->tm_mday, 1);
        snprintf(buf, sizeof buf, "%s  %02d:%02d", day, tm->tm_hour, tm->tm_min);
        menu_box_text(c, x, y, w, 15, buf, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 2, 0);
    }
    y += 16;

    /* the party (a short canvas leaves it out) */
    if (!compact) {
        void *party = (gd != NULL && GAME_DATA_GetMyParty != NULL) ? GAME_DATA_GetMyParty(gd) : NULL;
        u32 n = (party != NULL && POKEPARTY_GetCount != NULL) ? POKEPARTY_GetCount(party) : 0;
        int frame = (int)((in->frame / 20u) & 1u);

        if (n > 6) n = 6;
        for (i = 0; i < (int)n; i++) {
            void *pp = POKEPARTY_GetMember(party, (u32)i);
            const UiImage *im;

            if (pp == NULL || POKE_TOOL_GetPartyValue == NULL) {
                continue;
            }
            im = ui_mon_icon((u16)POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0),
                             (u8)POKE_TOOL_GetPartyValue(pp, PARAM_FORM, 0),
                             (int)POKE_TOOL_GetPartyValue(pp, PARAM_GENDER, 0), frame);
            if (im != NULL) {
                ui_image(c, x + 2 + i * 34, y + (32 - im->h) / 2, im, 1);
            }
        }
    }
    y += compact ? 2 : 33;

    /* the facts */
    {
        u32 badges = (misc != NULL && MISC_CountBadges != NULL) ? MISC_CountBadges(misc) : 0;
        void *pt = (gd != NULL && GAME_DATA_GetPlayTime != NULL) ? GAME_DATA_GetPlayTime(gd) : NULL;

        snprintf(buf, sizeof buf, "%u", badges);
        menu_info_line(c, x, y, w, ui_tr("GYM BADGES"), buf);
        y += 17;
        if (dex_shown(gd)) {
            snprintf(buf, sizeof buf, "%u", ZUKAN_SAVE_CountSeen(ZUKAN_SAVE_GetFromGameData(gd),
                                                               rd16(s.rew, 0x10)));
            menu_info_line(c, x, y, w, ui_tr("POK\xC3\x89" "DEX"), buf);
            y += 17;
        }
        if (pt != NULL && PLAYTIME_GetHours != NULL) {
            snprintf(buf, sizeof buf, "%u:%02u", (unsigned)PLAYTIME_GetHours(pt),
                     (unsigned)PLAYTIME_GetMinutes(pt));
            menu_info_line(c, x, y, w, ui_tr("TIME"), buf);
            y += 17;
        }
    }

    /* the question, the answers, the progress */
    event_message(&s, msg, (int)sizeof msg);
    msgmode = s.state >= RS_SAVING_PRINT;
    /* states 10 and 11 still hold the question's text: the write is over
     * and the game has not printed "saved" yet, so the bar stays, full */
    busy = s.state >= RS_SAVING_PRINT && s.state <= RS_SAVED + 1;
    if (!busy) {
        s_save_disp = 0;
    }
    y += 2;
    if (save_pic) {
        w += 96;                /* the question and the answers: the whole width */
    }
    save_words(msg, (int)sizeof msg, busy, msgmode);
    {
        int lines = wrapped(c, x, y + 1, w, 15, UI_FONT_LARGE, msg, UI_WHITE, UI_EDGE, 3);

        if (lines < 1) lines = 1;
        y += lines * 15 + 4;
    }
    st_yes_no = s.state == RS_YES_NO;
    if (!msgmode) {
        const char *ch[2];
        u8 cur = 0;
        void *res = rdp(s.rew, 0x18);
        void *menu = res != NULL ? rdp(res, 0x40) : NULL;

        ch[0] = ui_game_text(2, 168, 8);
        ch[1] = ui_game_text(2, 168, 9);
        if (ch[0][0] == '\0') ch[0] = ui_tr("YES");
        if (ch[1][0] == '\0') ch[1] = ui_tr("NO");
        if (st_yes_no && menu != NULL && APP_TASKMENU_GetCursorPos != NULL) {
            cur = APP_TASKMENU_GetCursorPos(menu);
        }
        int other_hover = 0;

        for (i = 0; i < 2 && st_yes_no; i++) {
            hr.x = m.x + m.w - 10 - 62 * (2 - i) + 2; hr.y = y; hr.w = 60; hr.h = 18;
            if (eidos_ui_hit(hr) & EIDOS_UI_HOVER) {
                other_hover = 1;
            }
        }
        for (i = 0; i < 2; i++) {
            int bx = m.x + m.w - 10 - 62 * (2 - i) + 2;
            int st = 0;

            hr.x = bx; hr.y = y; hr.w = 60; hr.h = 18;
            if (st_yes_no) {
                st = eidos_ui_hit(hr);
            }
            /* the chosen one is the game's cursor, until the mouse is over
             * the other */
            menu_pill(c, bx, y, 60, 18, ch[i],
                 (st_yes_no && (int)cur == i && !other_hover) ? 1 : ((st & EIDOS_UI_HOVER) ? 2 : 0),
                 UI_SKY, UI_CYAN2, UI_FONT_LARGE);
            if (st & EIDOS_UI_CLICK) {
                answer = i;
            }
        }
        if (!st_yes_no) {
            ui_spinner(c, x + 2, y + 3, (int)(in->frame / 4u), UI_SKY);
        }
        y += 22;
    } else if (busy) {
        const int lit = save_bar(&s, in);

        ui_spinner(c, x + 2, y + 2, (int)(in->frame / 4u), UI_SKY);
        ui_progress(c, x + 22, y + 5, w - 22, s_save_disp, 1000, UI_SKY);
        if (debug_on()) {
            fprintf(stderr, "ui: save bar lit %d disp %d state %d\n", lit, s_save_disp, s.state);
        }
        y += 22;
    } else {
        /* a message waiting for A or B, or for its own time out */
        hr.x = m.x; hr.y = m.y; hr.w = m.w; hr.h = m.h;
        if (eidos_ui_hit(hr) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        y += 4;
    }

    /* the last save */
    if (last_save(gd, ui_trf("Last saved %u/%u/20%02u  %02u:%02u"), buf, (int)sizeof buf)) {
        ui_text(c, x, m.y + m.h - 6 - 10, buf, UI_EDGE2, -1, UI_FONT_SMALL, 1);
    }

    if (debug_on() && (in->frame % 60u) == 0) {
        fprintf(stderr, "ui: save state %d msg \"%s\"\n", s.state, msg);
    }

    /* the answers: the game's own yes/no rectangles */
    if (answer >= 0) {
        save_answer(answer);
    }

    /* the footer */
    pairs[0] = "A"; pairs[1] = msgmode ? "OK" : "Choose";
    pairs[2] = "B"; pairs[3] = "Back";
    i = menu_hint_bar(c, in, pairs, msgmode ? 1 : 2);
    if (i == 0) {
        /* A decides the game's cursor; after a touch the cursor is hidden
         * and the first A only brings it back, so the answer is tapped */
        if (st_yes_no) {
            void *res = rdp(s.rew, 0x18);
            void *menu = res != NULL ? rdp(res, 0x40) : NULL;
            u8 cur = (menu != NULL && APP_TASKMENU_GetCursorPos != NULL) ? APP_TASKMENU_GetCursorPos(menu) : 0;

            tap(224, cur == 0 ? 60 : 84);
        } else {
            eidos_ui_press(BW_KEY_A, 2);
        }
    } else if (i == 1) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    if (st_yes_no && (eidos_ui_right_click() || menu_outside_click(c, m))) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void save_reset(void)
{
    s_save_disp = 0;
    menu_pend_clear();
}

const EidosUiRecipe menu_recipe_save = {
    "save", save_match, save_run, save_reset, 0
};

/* For the speech (engine/access/front_save.c): how far the bar is meant to be, in
 * percent; -1 while there is none. */
int eidos_ui_save_percent(void)
{
    SaveInfo s;

    if (!save_read(&s) || s.state < RS_SAVING_PRINT || s.state > RS_SAVED + 1) {
        return -1;
    }
    return s.state > RS_SAVE ? 100 : pieces_lit(&s) * 20;
}

/* And the event's work (its records
 * stand above), its step (RS_*) and the place's name; NULL when it is not up. */
const void *eidos_ui_save_now(int *state, char *place, int max)
{
    SaveInfo s;

    if (!save_read(&s)) {
        return NULL;
    }
    *state = s.state;
    (void)place_name(ui_game_system(), place, max);
    return s.rew;
}

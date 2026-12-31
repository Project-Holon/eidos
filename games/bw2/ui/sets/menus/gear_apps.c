/*
 * games/bw2/ui/sets/menus/gear_apps.c -- programs of the C-Gear and the
 * Entralink on Unova Link's page (engine/ui/pages/unova.h): the Pass Powers
 * (ov328 gpower_app.c), the Entree's list of Funfest Missions (ov143
 * monolith_mission_select.c, with what monolith_mission_info.c tells on the
 * upper screen), and the mission itself while it runs and its result (ov309
 * fmission_app.c).
 */

#include "menus/menus.h"
#include "theme_pages.h"
#include "../../own_text.h"

#define OV_POWERS  328
#define OV_MISSION 309
#define OV_ENTREE  143
#define BANK_POWERS   89            /* GPOWER_APP_Init: messageData[0], [1] */
#define BANK_NAMES    263
#define BANK_MISSION  39
#define BANK_MISSIONS 36            /* FUNFEST_MISSION_TEXT_Create: their names and what to do */
#define PASS_ORB      0x23Fu

/* PassPowerApp */
#define P_PARAM   0x38u
#define P_WINDOW  0x4Cu             /* PrintWindow[22], 8 bytes: the last is the message's */
#define P_SEQ     0x148u
#define P_FLAGS   0x14Cu
#define P_CURSOR  0x150u
#define P_COUNT   0x154u
#define P_YESNO   0x164u
#define P_SHORT   0x168u
#define P_PRICES  0x16Cu
#define P_NO_ENTRALINK 4u
/* its param */
#define PP_IDS    0x08u
#define PP_ACTIVE 0x15u
#define PP_ORBS   0x16u
#define PP_POWERS 0x18u             /* u8 id, u16 seconds left */
#define BUTTON_ENTRALINK 3

/* FunfestMissionApp */
#define F_WINDOW  0x9Cu
#define F_PARAM   0x1A8u
#define F_STREAM  0x190u
#define F_MESSAGE 0x198u
#define F_MISSION 0x1B4u            /* FunfestMissionData[], 0x2C bytes */
#define F_RANKING 0x1B8u            /* u8 count, rank, u16 score, total */
#define F_RESULT  0x1C0u
#define F_BEST    0x1D4u            /* name, u16 score */
#define F_MODE    0x208u
#define F_FLAGS   0x20Cu
#define F_STEP    0x218u
#define F_SECONDS 0x21Cu
#define F_ALONE     0x4u
#define F_CLEARED   0x8u
#define F_BONUS     0x10u
#define F_ITEM2     0x20u
#define F_TIMED     0x40u
#define F_NEW_COUNT 0x1000u
#define F_NEW_BEST  0x4000u
#define F_KEY_WAIT  0x400000u
#define F_RESULT_SAID 0x1000000u
#define FP_CONFIG 0x10u             /* FunfestMissionConfig */
#define WINDOW_MESSAGE 21u

/* MonolithToolWork (ov143) */
#define EN_SUB     0x134u
#define EN_SCREEN  0x138u
#define EN_CHOICE  3u               /* the list of missions */
/* MonolithMissionWork */
#define C_MISSIONS 0x10u
#define C_IDS      0x164u           /* s16[57]: an empty row at each end */
#define C_RECORDS  0x1D6u           /* u8 cleared level, flags: 1 new */
#define C_COUNT    0x248u
#define C_WINDOW   0x24Cu
#define C_PRINTER  0x260u
#define C_LEVEL    0x2DCu
#define C_FLAGS    0x2E0u           /* 1: the key code was entered, all at the highest level */
#define C_CURSOR   0x2E8u           /* 0xFFFF: none */
#define C_YESNO    0x308u
#define C_ROWS     57
#define NO_CURSOR  0xFFFFu
/* FunfestMissionData (arm9/funfest_mission_types.h) */
#define D_SIZE     0x2Cu
#define D_KIND     0x09u
#define D_MESSAGE  0x0Au            /* the name's line, and at 0x0B the words' */
#define D_TARGET   0x0Eu
#define D_LEVELS   0x1Cu            /* u16 seconds, u8 count, u8 reward */

extern void *GAME_DATA_GetSaveControl(void *gameData) MN_WEAK;
extern void *FUNFEST_SAVE_GetFromSave(void *save) MN_WEAK;
extern u16   FUNFEST_SAVE_GetMissionCount(void *save, u8 mission) MN_WEAK;
extern u16   FUNFEST_SAVE_GetMissionBest(void *save, u8 mission) MN_WEAK;

const UiUnovaPage *gear_page_now(void);     /* for the spoken words */
const char *gear_said_now(void);

static UiUnovaPage g_m;
static u32 g_seen, g_opened, g_cur_at;
static char g_said[256];

static u8 *powers_work(void)
{
    return (u8 *)ui_game_app(OV_POWERS);
}

static u8 *mission_work(void)
{
    return (u8 *)ui_game_app(OV_MISSION);
}

/* The Entree's list of missions: its lower screen's program. */
static u8 *choice_work(void)
{
    const u8 *w = (const u8 *)ui_game_app(OV_ENTREE);
    const void *sub = w != NULL && rd8(w, EN_SCREEN) == EN_CHOICE && rdp(w, EN_SUB) != NULL ? ui_procsys_top(rdp(w, EN_SUB)) : NULL;

    return sub != NULL && rd32(sub, PROC_SEQ) >= PROC_SEQ_MAIN ? (u8 *)rdp(sub, PROC_WORK) : NULL;
}

const UiUnovaPage *gear_page_now(void)
{
    return (powers_work() != NULL || mission_work() != NULL || choice_work() != NULL) && g_seen != 0u ? &g_m : NULL;
}

/* The line in the message window now; what the game's printer types is heard by itself. */
const char *gear_said_now(void)
{
    return g_said;
}

static const char *line(u32 bank, u32 id)
{
    const char *t = ui_game_line(2, OWN_BANK(bank), id);

    return t != NULL ? t : "";
}

static void page_open(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->hide_2d = 1;
    view->ds_only = 1;
    if (g_seen == 0u || in->frame - g_seen > 2u) {
        memset(&g_m, 0, sizeof g_m);
        g_m.cur = -1;
        g_opened = g_cur_at = in->frame;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &g_m.in);
    g_m.in.age = in->frame - g_opened;
    g_m.in.closing = UI_NEVER;
    g_m.key_label = g_m.head = g_m.info = g_m.say.words = g_m.hints.right = "";
    g_m.hints.n = 0;
    g_m.n_fact = 0;
    g_said[0] = '\0';
}

static void said_read(const u8 *w, u32 windows, int shown)
{
    const void *window = rdp(w, windows + 8u * WINDOW_MESSAGE);

    if (!shown || window == NULL || !ui_textbox_said(window, UI_TEXTBOX_SYSTEM, &g_m.say.said)) {
        memset(&g_m.say.said, 0, sizeof g_m.say.said);
    }
}

static void fact(const char *label, const char *value, int fresh)
{
    UiUnovaFact *f = &g_m.fact[g_m.n_fact];

    if (g_m.n_fact < UI_UNOVA_FACTS) {
        f->label = label;
        f->value = value;
        f->fresh = fresh;
        g_m.n_fact++;
    }
}

/* ---- the Pass Powers ---- */

static int powers_match(void)
{
    return MN_GAME && UI_THEME_PAGE(unova) && powers_work() != NULL;
}

/* The game's words about the chosen power, for the voice: the page shows its window. */
static void powers_said(const u8 *w, const u8 *param, int cursor)
{
    char need[12], held[12];
    const char *slots[3];
    const int little = (rd32(w, P_SHORT) >> cursor & 1u) != 0u;

    snprintf(need, sizeof need, "%u", rd32(w, P_PRICES + 4u * (u32)cursor));
    snprintf(held, sizeof held, "%u", rd16(param, PP_ORBS));
    slots[0] = little ? need : line(BANK_NAMES, rd32(param, PP_IDS + 4u * (u32)cursor));
    slots[1] = little ? held : need;
    slots[2] = held;
    ui_game_text_fill(2, OWN_BANK(BANK_POWERS), little ? 54u : 53u, slots, 3, g_said, (int)sizeof g_said);
}

static void powers_rows(const u8 *w, const u8 *param, int count)
{
    static char price[3][12];
    int i, cur = (int)rd32(w, P_CURSOR);

    memset(g_m.row, 0, sizeof g_m.row);
    for (i = 0; i < count; i++) {
        g_m.row[i].label = line(BANK_NAMES, rd32(param, PP_IDS + 4u * (u32)i));
        snprintf(price[i], sizeof price[i], "\xC3\x97%u", rd32(w, P_PRICES + 4u * (u32)i));
        g_m.row[i].value = price[i];
    }
    g_m.n = count;
    if ((rd32(w, P_FLAGS) & P_NO_ENTRALINK) == 0u) {
        g_m.row[g_m.n++].label = line(BANK_POWERS, 51);
    }
    g_m.total = g_m.n;
    cur = cur == BUTTON_ENTRALINK ? count : cur;
    cur = cur < g_m.n ? cur : -1;
    if (cur != g_m.cur) {
        g_m.cur = cur;
        g_cur_at = g_seen;
    }
}

static void powers_active(const u8 *param)
{
    static char left[UI_UNOVA_FACTS][12];
    const int n = ui_min((int)rd8(param, PP_ACTIVE), 6);
    int i;

    for (i = 0; i < n; i++) {
        const u8 *power = param + PP_POWERS + 4u * (u32)i;

        snprintf(left[i], sizeof left[i], "%u:%02u", rd16(power, 2) / 60u, rd16(power, 2) % 60u);
        fact(line(BANK_NAMES, rd8(power, 0)), left[i], 0);
    }
    g_m.info = n == 0 ? line(BANK_POWERS, 50) : "";
}

static void powers_input(int count, int choosing, int asking)
{
    static const u8 k_at[4][2] = { { 152, 40 }, { 128, 72 }, { 104, 104 }, { 180, 144 } };     /* sPassPowerAppSelectTouchRects */
    static int over = -1, over_ask = -1;
    int i, st, under = -1, under_ask = -1;

    for (i = 0; i < g_m.n && choosing; i++) {
        st = ui_spot_hit(&g_m.row[i].spot);
        under = (st & EIDOS_UI_HOVER) ? i : under;
        if (st & EIDOS_UI_CLICK) {
            const u8 *at = k_at[i < count ? i : BUTTON_ENTRALINK];

            eidos_ui_tap(at[0], at[1], 3);
            over = i;
            return;
        }
    }
    if (under >= 0 && under != over && under != g_m.cur && !eidos_ui_keys_lit()) {
        if (g_seen % 4u == 0u) {
            eidos_ui_press(under < g_m.cur ? BW_KEY_UP : BW_KEY_DOWN, 1);
        }
    } else {
        over = under;
    }
    for (i = 0; i < g_m.say.ask.n && asking; i++) {
        st = ui_spot_hit(&g_m.say.ask.spot[i]);
        under_ask = (st & EIDOS_UI_HOVER) ? i : under_ask;
        if (st & EIDOS_UI_CLICK) {
            eidos_ui_tap(i == 0 ? 160 : 224, 180, 3);
            return;
        }
    }
    if (under_ask >= 0 && under_ask != over_ask && under_ask != g_m.say.ask.cur && !eidos_ui_keys_lit()) {
        eidos_ui_press(under_ask == 0 ? BW_KEY_LEFT : BW_KEY_RIGHT, 1);
    }
    over_ask = under_ask;
}

static void powers_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], orbs[64];
    const u8 *w = powers_work(), *param;
    UiUnovaPage *m = &g_m;
    int seq, count, hint, choosing, asking;

    page_open(c, view, in);
    param = w != NULL ? (const u8 *)rdp(w, P_PARAM) : NULL;
    if (param == NULL) {
        return;
    }
    seq = (int)rd32(w, P_SEQ);
    count = ui_clamp((int)rd32(w, P_COUNT), 0, 3);
    snprintf(orbs, sizeof orbs, "%s \xC3\x97%u", ui_item_name(PASS_ORB), rd16(param, PP_ORBS));
    ui_page_top(&m->top, line(73, 39), orbs, clock, (int)sizeof clock);
    m->part = UI_UNOVA_MEMORY;
    m->head = line(BANK_POWERS, 49);
    powers_rows(w, param, count);
    powers_active(param);
    m->cur_age = in->frame - g_cur_at;
    choosing = seq == 100;
    asking = seq >= 410 && seq < 430;
    m->still = !choosing && seq != 300;
    said_read(w, P_WINDOW, seq >= 310 && seq <= 430 && seq != 330 && seq != 430);
    if (m->say.said.text != NULL) {
        powers_said(w, param, ui_clamp((int)rd32(w, P_CURSOR), 0, 2));
    }
    m->say.ask.n = m->say.ask.total = asking ? 2 : 0;
    m->say.ask.first = 0;
    m->say.ask.label[0] = m->say.ask.longest = line(BANK_POWERS, 32);
    m->say.ask.label[1] = line(BANK_POWERS, 33);
    m->say.ask.cur = (int)(rd32(w, P_YESNO) & 1u);
    m->say.ask.cur_age = m->say.ask.press_age = UI_NEVER;
    if (seq >= 310 && seq < 330) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    } else {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, asking ? "Left Right" : ui_page_list_arrows(), ui_tr("Move"));
    }
    ui_theme_pages()->unova(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (hint < 0 && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    } else if (hint < 0 && seq == 320) {
        const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    } else if (hint < 0) {
        powers_input(count, choosing, seq == 410);
    }
}

/* ---- a Funfest Mission ---- */

static int mission_match(void)
{
    const u8 *w = MN_GAME && UI_THEME_PAGE(unova) ? mission_work() : NULL;
    const u8 *param = w != NULL ? (const u8 *)rdp(w, F_PARAM) : NULL;

    return param != NULL && rdp(param, FP_CONFIG) != NULL;
}

/* A mission's own words: the Pokemon or the item it is about, by its kind, and how many. */
static void mission_words(u32 kind, u32 target, u32 count, u32 id, char *out, int cap)
{
    static const u8 k_word[8] = { 0, 1, 1, 3, 2, 2, 0, 0 };      /* gFunfestMissionTargetWordKinds (ov027): 1 a Pokemon, 2 an item */
    char what[64], many[12];
    const char *slots[2] = { what, many };

    what[0] = '\0';
    if (k_word[kind & 7u] == 1u) {
        (void)ui_species_name((int)target, what, (int)sizeof what);
    } else if (k_word[kind & 7u] == 2u) {
        snprintf(what, sizeof what, "%s", ui_item_name(target));
    }
    snprintf(many, sizeof many, "%u", count);
    ui_game_text_fill(2, OWN_BANK(BANK_MISSIONS), id, slots, 2, out, cap);
}

/* The game breaks its lines for the DS. */
static void one_line(char *t)
{
    for (; *t != '\0'; t++) {
        *t = *t == '\n' ? ' ' : *t;
    }
}

/* So many of what the mission counts, in the game's words for it (sFunfestMissionAppUnitTexts). */
static const char *units(char *room, int cap, u32 kind, u32 n)
{
    static const u8 k_unit[5] = { 90, 75, 81, 88, 89 };
    char number[12];
    const char *slots[1] = { number };

    snprintf(number, sizeof number, "%u", n);
    ui_game_text_fill(2, OWN_BANK(BANK_MISSION), k_unit[kind < 5u ? kind : 0u], slots, 1, room, cap);
    return room;
}

static const char *given(char *room, int cap, u32 item, u32 n)
{
    char name[64];

    snprintf(room, (size_t)cap, "%s \xC3\x97%u", ui_item_full_name(item, name, (int)sizeof name), n);
    return room;
}

static void mission_facts(const u8 *w, const u8 *config, u32 kind)
{
    static char room[10][72], best[48];
    const u32 flags = rd32(w, F_FLAGS);
    const int result = rd32(w, F_MODE) != 0u, step = result ? (int)rd32(w, F_STEP) : 9;
    const u8 *rank = w + F_RANKING, *res = w + F_RESULT, *top = (const u8 *)rdp(w, F_BEST);
    const u32 left = result ? rd16(res, 8) : rd32(w, F_SECONDS);
    char count[12], place[12];
    const char *slots[2] = { count, place };

    if ((!result || ((flags & F_TIMED) != 0u && step >= 4)) && (s32)left >= 0) {
        snprintf(room[0], sizeof room[0], "%u:%02u", left / 60u, left % 60u);
        fact(line(BANK_MISSION, 70), room[0], 0);
    }
    if (step >= 2) {
        snprintf(room[1], sizeof room[1], "%u", rd8(rank, 0));
        fact(line(BANK_MISSION, 71), room[1], 0);
    }
    if (step >= 3) {
        fact(line(BANK_MISSION, 112), units(room[2], (int)sizeof room[2], kind, rd32(config, 4) >> 17 & 0x3FFFu), 0);
    }
    if (step >= 4) {
        fact(line(BANK_MISSION, 73), units(room[3], (int)sizeof room[3], kind, result ? rd32(res, 4) : rd16(rank, 4)), result && (flags & F_NEW_COUNT) != 0u);
    }
    if (step < 5) {
        return;
    }
    if (result || (flags & F_ALONE) == 0u) {
        snprintf(count, sizeof count, "%u", rd8(rank, 0));
        snprintf(place, sizeof place, "%u", rd8(rank, 1));
        ui_game_text_fill(2, OWN_BANK(BANK_MISSION), 82, slots, 2, room[5], (int)sizeof room[5]);
        fact(line(BANK_MISSION, 77), units(room[4], (int)sizeof room[4], kind, rd16(rank, 2)), result && (flags & F_NEW_BEST) != 0u);
        fact(line(BANK_MISSION, 78), room[5], 0);
    }
    if ((flags & F_ALONE) == 0u && top != NULL && rdp(top, 0) != NULL && ui_strbuf_utf8(rdp(top, 0), best, (int)sizeof best, 0) > 0) {
        char many[24];

        snprintf(room[6], sizeof room[6], "%s  %s", best, units(many, (int)sizeof many, kind, rd16(top, 4)));
        fact(line(BANK_MISSION, 79), room[6], 0);
    }
    if (result && (flags & F_CLEARED) != 0u && rd16(res, 0x0C) != 0u) {
        fact(line(BANK_MISSION, 74), given(room[7], (int)sizeof room[7], rd16(res, 0x0A), rd16(res, 0x0C)), 0);
    }
    if (result && (flags & F_BONUS) != 0u) {
        snprintf(room[8], sizeof room[8], "+%u", rd16(res, 0x0E));
        fact(line(BANK_MISSION, 84), room[8], 0);
    }
    if (result && (flags & F_ITEM2) != 0u) {
        fact(line(BANK_MISSION, 85), given(room[9], (int)sizeof room[9], rd16(res, 0x10), rd16(res, 0x12)), 0);
    }
}

/* ---- the choice of a mission ---- */

static int choice_match(void)
{
    const u8 *w = MN_GAME && UI_THEME_PAGE(unova) ? choice_work() : NULL;

    return w != NULL && rdp(w, C_MISSIONS) != NULL;
}

static void choice_words(const u8 *data, int level, int which, char *out, int cap)
{
    mission_words(rd8(data, 0), rd16(data, D_TARGET), rd8(data, D_LEVELS + 4u * (u32)level + 2u), rd8(data, D_MESSAGE + (u32)which), out, cap);
    one_line(out);
}

static void choice_facts(const u8 *data, u32 id, int level)
{
    static const u8 k_unit[5] = { 68, 66, 61, 31, 67 };     /* sTargetMsgIds */
    static char room[4][48];
    const u32 time = rd16(data, D_LEVELS + 4u * (u32)level), kind = rd8(data, D_KIND);
    char number[2][12];
    const char *slots[2] = { number[0], number[1] };
    void *gd = game_data(), *save = gd != NULL && FUNFEST_SAVE_GetFromSave != NULL ? FUNFEST_SAVE_GetFromSave(GAME_DATA_GetSaveControl(gd)) : NULL;
    u32 value[2];
    int i;

    snprintf(number[0], sizeof number[0], "%u", time / 60u);
    snprintf(number[1], sizeof number[1], "%u", time % 60u);
    ui_game_text_fill(2, OWN_BANK(BANK_POWERS), time % 60u != 0u ? 60u : 64u, slots, 2, room[0], (int)sizeof room[0]);
    fact(line(BANK_POWERS, 56), room[0], 0);
    snprintf(number[0], sizeof number[0], "%u", rd8(data, D_LEVELS + 4u * (u32)level + 2u));
    ui_game_text_fill(2, OWN_BANK(BANK_POWERS), k_unit[kind < 5u ? kind : 0u], slots, 1, room[1], (int)sizeof room[1]);
    fact(line(BANK_POWERS, 57), room[1], 0);
    if (save == NULL || FUNFEST_SAVE_GetMissionBest(save, (u8)id) == 0u) {
        return;
    }
    value[0] = FUNFEST_SAVE_GetMissionCount(save, (u8)id);
    value[1] = FUNFEST_SAVE_GetMissionBest(save, (u8)id);
    fact(line(BANK_POWERS, 71), "", 0);
    for (i = 0; i < 2; i++) {
        snprintf(number[0], sizeof number[0], "%u", value[i]);
        ui_game_text_fill(2, OWN_BANK(BANK_POWERS), k_unit[kind < 5u ? kind : 0u], slots, 1, room[2 + i], (int)sizeof room[2 + i]);
        fact(line(BANK_POWERS, 69u + (u32)i), room[2 + i], 0);
    }
}

/* The pointer: the game's own keys walk its cursor to the row, and A on it takes the mission. */
static void choice_input(int cur)
{
    static int to = -1, take, over = -1;
    static u32 at;
    int i, st, under = -1;

    for (i = 0; i < g_m.n; i++) {
        st = ui_spot_hit(&g_m.row[i].spot);
        under = (st & EIDOS_UI_HOVER) ? g_m.first + i : under;
        if (st & EIDOS_UI_CLICK) {
            to = g_m.first + i;
            take = 1;
        }
    }
    if (under != over && under >= 0 && !eidos_ui_keys_lit() && !take) {
        to = under;
    }
    over = under;
    st = eidos_ui_wheel(ui_spot_box(&g_m.panel));
    if (st != 0) {
        to = ui_clamp((to >= 0 ? to : ui_max(cur, 0)) + st, 0, g_m.total - 1);
        take = 0;
    }
    if (to < 0 || g_seen - at < 4u) {
        return;
    }
    at = g_seen;
    if (cur != to) {
        eidos_ui_press(cur > to ? BW_KEY_UP : BW_KEY_DOWN, 1);
        return;
    }
    if (take) {
        eidos_ui_press(BW_KEY_A, 1);
    }
    to = -1;
    take = 0;
}

static void choice_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], level_text[24], name[UI_UNOVA_ROWS][96], words[400], cleared[UI_UNOVA_ROWS][12];
    const u8 *w = choice_work(), *data;
    UiUnovaPage *m = &g_m;
    const void *menu;
    int i, cur, level, hint, levels, talking;

    page_open(c, view, in);
    if (w == NULL || rdp(w, C_MISSIONS) == NULL) {
        return;
    }
    m->total = ui_clamp((int)rd8(w, C_COUNT) - 2, 0, C_ROWS - 2);
    cur = rd32(w, C_CURSOR) != NO_CURSOR ? (int)rd32(w, C_CURSOR) - 1 : -1;
    cur = cur < m->total ? cur : -1;
    level = (rd32(w, C_FLAGS) & 1u) != 0u ? 3 : ui_clamp((int)rd32(w, C_LEVEL), 0, 2);
    if (cur >= 0) {
        m->first = ui_clamp(m->first, cur - UI_UNOVA_ROWS + 1, cur);
    }
    m->first = ui_clamp(m->first, 0, ui_max(0, m->total - UI_UNOVA_ROWS));
    m->n = ui_min(m->total - m->first, UI_UNOVA_ROWS);
    memset(m->row, 0, sizeof m->row);
    for (i = 0; i < m->n; i++) {
        const u32 at = (u32)(m->first + i + 1), id = rd16(w, C_IDS + 2u * at), done = rd8(w, C_RECORDS + 2u * at);

        choice_words((const u8 *)rdp(w, C_MISSIONS) + D_SIZE * id, m->first + i == cur ? level : 0, 0, name[i], (int)sizeof name[i]);
        m->row[i].label = name[i];
        m->row[i].fresh = (rd8(w, C_RECORDS + 2u * at + 1u) & 1u) != 0u;
        if (done != 0u) {
            snprintf(cleared[i], sizeof cleared[i], ui_tr("Lv. %d"), ui_min((int)done, 3));
            m->row[i].value = cleared[i];
        }
    }
    if (cur - m->first != m->cur || cur < 0) {
        m->cur = cur < 0 ? -1 : cur - m->first;
        g_cur_at = in->frame;
    }
    m->cur_age = in->frame - g_cur_at;
    levels = cur >= 0 ? ui_min((int)rd8(w, C_RECORDS + 2u * (u32)(cur + 1)) + 1, 3) : 0;       /* sLevelRanges */
    level_text[0] = '\0';
    if (cur >= 0) {
        snprintf(level_text, sizeof level_text, ui_tr("Lv. %d"), level + 1);
        data = (const u8 *)rdp(w, C_MISSIONS) + D_SIZE * rd16(w, C_IDS + 2u * (u32)(cur + 1));
        choice_words(data, level, 1, words, (int)sizeof words);
        m->head = m->row[m->cur].label;
        m->info = words;
        choice_facts(data, rd16(w, C_IDS + 2u * (u32)(cur + 1)), level);
    } else {
        m->head = line(BANK_POWERS, 44);
    }
    ui_page_top(&m->top, line(BANK_POWERS, 55), level_text, clock, (int)sizeof clock);
    m->part = UI_UNOVA_KEY;
    talking = rdp(w, C_PRINTER) != NULL;
    if (!talking || !ui_textbox_said(rdp(w, C_WINDOW), UI_TEXTBOX_SYSTEM, &m->say.said)) {
        memset(&m->say.said, 0, sizeof m->say.said);
    }
    m->still = talking;
    menu = rdp(w, C_YESNO);
    m->say.ask.n = m->say.ask.total = menu != NULL && ui_taskmenu_count(menu) == 2 ? 2 : 0;
    m->say.ask.first = 0;
    m->say.ask.label[0] = m->say.ask.longest = line(BANK_POWERS, 32);
    m->say.ask.label[1] = line(BANK_POWERS, 33);
    m->say.ask.cur = m->say.ask.n != 0 ? (int)(rd8(menu, 0) & 1u) : -1;
    m->say.ask.cur_age = m->say.ask.press_age = UI_NEVER;
    if (talking && menu == NULL) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    } else {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, ui_page_list_arrows(), ui_tr("Move"));
        if (menu == NULL && levels > 1 && level < 3) {
            ui_page_hint(&m->hints, "Left Right", ui_tr("Level"));
        }
    }
    ui_theme_pages()->unova(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (hint < 0 && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    } else if (hint < 0 && menu != NULL) {
        for (i = 0; i < m->say.ask.n; i++) {
            if (ui_spot_hit(&m->say.ask.spot[i]) & EIDOS_UI_CLICK) {
                ui_taskmenu_tap(menu, i);
            }
        }
    } else if (hint < 0 && talking) {
        const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    } else if (hint < 0) {
        choice_input(cur);
    }
}

/* ---- the mission ---- */

static void mission_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], level[24], name[96], words[400];
    const u8 *w = mission_work(), *param = w != NULL ? (const u8 *)rdp(w, F_PARAM) : NULL;
    const u8 *config = param != NULL ? (const u8 *)rdp(param, FP_CONFIG) : NULL;
    UiUnovaPage *m = &g_m;
    u32 flags, target, count;
    int result, hint;

    page_open(c, view, in);
    if (config == NULL) {
        return;
    }
    flags = rd32(w, F_FLAGS);
    result = rd32(w, F_MODE) != 0u;
    snprintf(level, sizeof level, ui_tr("Lv. %d"), (int)(rd32(config, 0) >> 7 & 7u) + 1);
    ui_page_top(&m->top, line(BANK_POWERS, 55), level, clock, (int)sizeof clock);
    m->part = UI_UNOVA_KEY;
    target = rd32(config, 0) >> 10 & 0x3FFu;
    count = rd32(config, 4) >> 17 & 0x3FFFu;
    mission_words(rd8(config, 0x14), target, count, rd8(config, 0x12), name, (int)sizeof name);
    mission_words(rd8(config, 0x14), target, count, rd8(config, 0x13), words, (int)sizeof words);
    one_line(name);
    one_line(words);
    m->head = name;
    m->info = words;
    m->still = 1;
    mission_facts(w, config, rd16(config, 0x10) >> 6 & 7u);
    said_read(w, F_WINDOW, result && (flags & F_RESULT_SAID) != 0u);
    if (m->say.said.text != NULL && rdp(w, F_MESSAGE) == NULL) {
        snprintf(g_said, sizeof g_said, "%s", line(BANK_MISSION, (flags & F_CLEARED) != 0u ? 103u : 104u));
    }
    m->say.said.more = m->say.said.text != NULL && (flags & F_KEY_WAIT) != 0u;
    m->say.ask.n = 0;
    if (!result) {
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else if (m->say.said.more) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    }
    ui_theme_pages()->unova(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (hint < 0 && !result && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    } else if (hint < 0 && result) {
        const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
}

const EidosUiRecipe powers_recipe = { "pass-powers", powers_match, powers_run, NULL, 0 };
const EidosUiRecipe mission_recipe = { "funfest-mission", mission_match, mission_run, NULL, 0 };
const EidosUiRecipe choice_recipe = { "mission-choice", choice_match, choice_run, NULL, 0 };

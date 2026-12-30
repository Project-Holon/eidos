/*
 * games/bw2/ui/sets/menus/rally.c -- the Medal Rally of one player (ov187
 * medal_info_viewer.c) as a theme's page: opened from the Tag Log, where the
 * arrows go through all who passed by, from the Trainer Card and by people.
 * A theme without that page leaves it to the DS's screens.
 *
 * The keys are the game's own (UP, DOWN, X, B); LEFT and RIGHT and what the
 * page shows as pressed become those.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "assets.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "port.h"
#include "overlay.h"
#include "input.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../../own_text.h"
#include "medals.h"

#define WEAK __attribute__((weak))

#define OV_RALLY 187
#define OV_CARD  186                /* the Trainer Card runs its screens on a ProcSys of its own */
#define CARD_CHILD 0x08             /* TrainerCardWork.childProc                                 */

#define BANK_DOES  80
#define BANK_RALLY 82               /* 0 whose, 1 how many, 2 the favorite, 4 received, 5 the date, 7 none */
#define BANK_NAMES 83
#define MEDAL_FILE "a/2/3/5"        /* a member a Medal: its picture's sequence at 9 */
#define PICTURE_AT 9u

/* MedalInfoWork and MedalInfoLogWork (ov187/medal_info_beacon.c) */
#define RW_PARAM   0x04
#define RW_ENTRIES 0x0C
#define RW_COUNT   0x10
#define RW_MODE    0x18             /* 1 X goes back to the field, 2 all of the Tag Log */
#define RW_VIEWER  0x20
/* MedalInfoViewer */
#define RV_STATE   0x3C             /* u16: 2 it takes keys, 3 to 5 it closes */
#define RV_INDEX   0x78
/* MedalInfoEntry, 16 bytes */
#define ENTRY      16u
#define EN_MEDAL   0x00
#define EN_NAME    0x04
#define EN_COUNT   0x08
#define EN_RANK    0x0A
#define EN_YEAR    0x0B
#define EN_LOG     0x0E
#define NO_MEDAL   0xFFu
/* GameBeaconInfo, 0x60 bytes: the sex is the top bit of byte 3 */
#define RECORD     0x60

extern int   GAME_BEACON_ACCESSOR_TableRingGet(const void *table, void *info, u16 *time, int offset) WEAK;
extern void *GAME_DATA_GetItemUseWork(void *gameData) WEAK;
extern u8   *BEACON_STATUS_GetLog(void *status) WEAK;

static UiRallyPage g_r;
static u32 g_opened, g_seen_at, g_came, g_closed;
static int g_index;

static u8 *rally_work(void)
{
    void *card;

    if (!bw_overlay_is_loaded(OV_RALLY)) {
        return NULL;
    }
    card = ui_game_app(OV_CARD);
    if (card != NULL) {
        return (u8 *)ui_proc_work(ui_procsys_top(rdp(card, CARD_CHILD)), OV_RALLY);
    }
    return (u8 *)ui_game_app(OV_RALLY);
}

static int rally_match(void)
{
    return UI_THEME_PAGE(rally) && rally_work() != NULL;
}

static void rally_reset(void)
{
    memset(&g_r, 0, sizeof g_r);
    g_index = -1;
    g_closed = 0;
}

static const char *line(int bank, u32 index)
{
    const char *t = ui_game_line(2, OWN_BANK(bank), index);

    return t != NULL ? t : "";
}

static const UiImage *picture_of(u32 medal)
{
    static u32 of = NO_MEDAL;
    static int no;
    int tone;

    if (medal != of) {
        u32 size = 0;
        u8 *p = ui_path_member(MEDAL_FILE, medal, &size);

        of = medal;
        no = p != NULL && size > PICTURE_AT ? p[PICTURE_AT] : -1;
        free(p);
    }
    return medal_picture(no, &tone);
}

/* A passer-by's sex, from the Tag Log; -1 where the player is not one of those. */
static int sex_of(const u8 *w, const u8 *e)
{
    u8 info[RECORD];
    u16 time = 0;
    void *data;

    if (rd32(w, RW_MODE) != 2u || GAME_BEACON_ACCESSOR_TableRingGet == NULL || GAME_DATA_GetItemUseWork == NULL || BEACON_STATUS_GetLog == NULL) {
        return -1;
    }
    data = rdp(rdp(w, RW_PARAM), 0x04);
    if (data == NULL) {
        return -1;
    }
    memset(info, 0, sizeof info);
    (void)GAME_BEACON_ACCESSOR_TableRingGet(BEACON_STATUS_GetLog(GAME_DATA_GetItemUseWork(data)), info, &time, rd16(e, EN_LOG));
    return info[3] >> 7;
}

static void rally_fill(const u8 *w, const u8 *e, int index)
{
    static char whose[96], count[8], date[32], right[16];
    static char label[3][64], name[64], text[512];
    UiRallyPage *m = &g_r;
    const int listed = rd32(w, RW_MODE) == 2u, total = (int)rd32(w, RW_COUNT);
    const u32 medal = rd16(e, EN_MEDAL);
    char who[48];
    const char *slot[3] = { who, NULL, NULL };
    int sex;

    (void)ui_strbuf_utf8(rdp(e, EN_NAME), who, (int)sizeof who, 0);
    ui_game_text_fill(2, OWN_BANK(BANK_RALLY), 0, slot, 1, whose, (int)sizeof whose);
    m->title = whose;
    sex = sex_of(w, e);
    m->girl = sex == 1;
    m->player = sex >= 0 ? ui_trainer_front((u16)sex) : NULL;
    snprintf(label[0], sizeof label[0], "%s", line(BANK_RALLY, 1));
    snprintf(label[1], sizeof label[1], "%s", line(BANK_RALLY, 2));
    snprintf(label[2], sizeof label[2], "%s", line(BANK_RALLY, 4));
    snprintf(count, sizeof count, "%u", rd16(e, EN_COUNT));
    m->count_label = label[0];
    m->count = count;
    m->favorite_label = label[1];
    m->rank = listed ? UI_NO_VALUE : (int)rd8(e, EN_RANK);
    m->icon = NULL;
    m->date = m->date_label = "";
    if (medal >= NO_MEDAL) {
        snprintf(name, sizeof name, "%s", line(BANK_RALLY, 7));
        text[0] = '\0';
    } else {
        m->icon = picture_of(medal);
        snprintf(name, sizeof name, "%s", line(BANK_NAMES, medal));
        snprintf(text, sizeof text, "%s", line(BANK_DOES, medal));
        if (!listed) {
            char part[3][8];
            const char *day[3] = { part[0], part[1], part[2] };

            snprintf(part[0], sizeof part[0], "%02u", rd8(e, EN_YEAR));
            snprintf(part[1], sizeof part[1], "%u", rd8(e, EN_YEAR + 1));
            snprintf(part[2], sizeof part[2], "%u", rd8(e, EN_YEAR + 2));
            ui_game_text_fill(2, OWN_BANK(BANK_RALLY), 5, day, 3, date, (int)sizeof date);
            m->date = date;
            m->date_label = label[2];
        }
    }
    m->name = name;
    m->text = text;
    m->prev = listed && index > 0;
    m->next = listed && index + 1 < total;
    right[0] = '\0';
    if (listed) {
        snprintf(right, sizeof right, "%d/%d", index + 1, total);
    }
    m->top.right = right;
}

static void rally_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8];
    UiRallyPage *m = &g_r;
    const u8 *w = rally_work(), *v, *entries;
    const char *right;
    int state, index, hint, turned;
    u32 k;

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    eidos_ui_no_hold();
    if (in->frame - g_seen_at > 2u) {
        rally_reset();
        g_opened = in->frame;
    }
    g_seen_at = in->frame;
    v = w != NULL ? (const u8 *)rdp(w, RW_VIEWER) : NULL;
    entries = w != NULL ? (const u8 *)rdp(w, RW_ENTRIES) : NULL;
    if (v == NULL || entries == NULL) {
        return;
    }
    state = rd16(v, RV_STATE);
    index = (int)rd32(v, RV_INDEX);
    if (index != g_index) {
        g_index = index;
        g_came = in->frame;
    }
    if (state >= 3 && state <= 5) {
        g_closed += g_closed == 0 ? in->frame : 0u;
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = g_closed != 0u ? in->frame - g_closed : UI_NEVER;
    rally_fill(w, entries + (u32)index * ENTRY, index);
    m->page_age = in->frame - g_came;
    k = eidos_ui_keys_pressed();
    eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
    turned = eidos_ui_wheel(ui_rect(0, 0, m->in.w, m->in.h));
    if (state == 2) {
        if ((k & BW_KEY_LEFT) || (ui_spot_hit(&m->prev_spot) & EIDOS_UI_CLICK) || turned < 0) {
            ui_game_key(BW_KEY_UP);
        } else if ((k & BW_KEY_RIGHT) || (ui_spot_hit(&m->next_spot) & EIDOS_UI_CLICK) || turned > 0) {
            ui_game_key(BW_KEY_DOWN);
        } else if (eidos_ui_right_click()) {
            ui_game_key(BW_KEY_B);
        }
    }
    m->hints.n = 0;
    m->hints.right = "";
    m->hints.right_button = 0;
    if (rd32(w, RW_MODE) == 2u && rd32(w, RW_COUNT) > 1u) {
        ui_page_hint(&m->hints, "Arrows", ui_tr("Person"));
    }
    ui_page_hint(&m->hints, "B", ui_tr("Back"));
    if (rd32(w, RW_MODE) == 1u) {
        ui_page_hint(&m->hints, "X", ui_tr("Close"));
    }
    right = m->top.right;
    ui_page_top(&m->top, ui_tr("MEDAL RALLY"), right, clock, (int)sizeof clock);
    m->prev_spot.r.w = m->next_spot.r.w = 0;
    ui_theme_pages()->rally(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if (hint >= 0 && state == 2 && strcmp(m->hints.hint[hint].key, "Arrows") != 0) {
        ui_game_key(m->hints.hint[hint].key[0] == 'X' ? BW_KEY_X : BW_KEY_B);
    }
}

const EidosUiRecipe rally_recipe = { "rally", rally_match, rally_page, rally_reset, 0 };

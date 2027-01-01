/*
 * games/bw2/ui/sets/menus/medals.c -- the Medal Box (ov145 medalbox.c), which
 * only this game has, as a theme's page (engine/ui/pages/medals.h).  A theme
 * without that page leaves it to the DS's screens.
 *
 * The page has its own cursor, scrolling and display menu: the game's show
 * five Medals at a time.  What a choice does is the game's own work: its
 * sorting, its other view, the Favorite Medal and what is said about it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "port.h"
#include "input.h"
#include "key_move.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../../own_text.h"
#include "medals.h"

#define WEAK __attribute__((weak))

#define OV_MEDALS 145

/* text: a/0/0/2 */
#define BANK_WORDS 78
#define BANK_DOES  80
#define BANK_HINTS 81
#define BANK_RALLY 82               /* 2 Favorite Medal                */
#define BANK_NAMES 83
#define NAME_HINT  255
#define ITEM_MEDAL_BOX 627              /* its name is the page's title    */

/* MedalBoxWork (ov145/medalbox.c) */
#define MB_PARAM    0x004
#define MB_STREAM   0x6C8
#define MB_SUB      0x178               /* u8                              */
#define MB_VIEW     0x17C               /* 0 with names, 1 columns         */
#define MB_STATE    0x180
#define MB_DATA     0x184               /* MedalBoxData: the order in use  */
#define MB_ORDER    0x188               /* u16 [510], 0xFF after the last  */
#define MB_FAVORITE 0x584               /* u16, 0xFF: none                 */
#define MB_ENTRIES  0x588
#define MB_COUNT    0x58D
#define MB_NEXT     0x592               /* u16: the column after a change of the view */
#define MB_COVER_X  0x694
#define MB_BACK_X   0x69C
#define MB_TOLD     0x6A4               /* 0 set, 1 removed, 2 a hint cannot be */
#define MB_SHINING  0x6D8
#define MB_BOX      0x6F0               /* the Medals in the save          */
enum { ST_START, ST_MAIN, ST_SCROLL, ST_SLIDER, ST_MENU, ST_SORT, ST_VIEW, ST_RETURN, ST_EXIT, ST_FAVORITE, ST_MANUAL };

/* MedalBoxEntry (ov145/medalbox_data_sys.h), 16 bytes */
#define ENTRY      16u
#define EN_ID      0                    /* u16                             */
#define EN_STATUS  2                    /* 4: a Medal, else a hint         */
#define EN_YEAR    3
#define EN_PICTURE 6
#define OBTAINED   4

#define NONE       0xFFu
#define MEDALS     255
#define PICTURES   28                   /* the last one is the hint's      */
#define RANK_LAST  4u

#define SE_CURSOR 0x82D
#define SE_OPEN   0x54C
#define SE_MOVE   0x548
#define SE_BACK   0x551

extern u32  MEDAL_BOX_GetObtainedCount(void *box, int all) WEAK;
extern u32  MEDAL_BOX_GetNextRankCount(void *box) WEAK;
extern u8   MEDAL_BOX_GetRank(void *box) WEAK;
extern int  MEDAL_BOX_IsMedalNew(void *box, u16 medal) WEAK;
extern void MEDAL_BOX_ClearMedalNew(void *box, u16 medal) WEAK;
extern void GAME_DATA_SetMedalBoxCursor(void *gameData, u8 medal) WEAK;
extern u8   GAME_DATA_GetMedalBoxCursor(void *gameData) WEAK;
extern void UI_SetInputMode(int mode) WEAK;
extern void PRINTSYS_PrintStreamDelete(void *stream) WEAK;
extern void ov145_MEDALBOX_SetState(void *work, int state) WEAK;
extern void ov145_MEDALBOX_SetFavorite(void *work, u16 medal, int result) WEAK;
extern void ov145_MEDALBOX_DATA_Sort(void *data, int sort) WEAK;

static UiMedalsPage g_m;
static u32 g_opened, g_seen_at, g_cur_at, g_closed, g_shone, g_menu_at;
static int g_cur, g_row, g_menu, g_list_n;
static u16 g_list[MEDALS];              /* the entries in the order shown  */

static const char *words(u32 index)
{
    const char *t = ui_game_line(2, OWN_BANK(BANK_WORDS), index);

    return t != NULL ? t : "";
}

static const char *medal_line(int bank, u32 index)
{
    const char *t = ui_game_line(2, OWN_BANK(bank), index);

    return t != NULL ? t : "";
}

/* ---- the Medals' pictures: a/2/3/8, one of 32 x 32 a sequence ---- */

static struct {
    UiImage im;
    int tone, asked;
} g_picture[PICTURES];

const UiImage *medal_picture(int no, int *tone)
{
    static const UiSheet inks = { "a/2/3/8", 1, -1, 2, 3 }, sheet = { "a/2/3/8", 1, 0, 2, 3 };
    const UiImage *p;
    int ox = 0, oy = 0, x, y;

    if (no < 0 || no >= PICTURES) {
        return NULL;
    }
    if (!g_picture[no].asked) {
        g_picture[no].asked = 1;
        p = ui_cell_picture(&inks, no, 0, 4096, &ox, &oy);
        for (x = 0; p != NULL && x < p->w * p->h; x++) {
            if (p->rgba[x * 4 + 3] != 0u) {
                g_picture[no].tone = p->rgba[x * 4] >> 4;
                break;
            }
        }
        p = ui_cell_picture(&sheet, no, 0, 4096, &ox, &oy);
        if (p != NULL) {
            u8 *to = (u8 *)calloc(32u * 32u, 4u);

            /* (a cell's middle is at 16, 16) */
            for (y = 0; to != NULL && y < p->h; y++) {
                for (x = 0; x < p->w; x++) {
                    const int u = x + ox + 16, v = y + oy + 16;

                    if (u >= 0 && u < 32 && v >= 0 && v < 32) {
                        memcpy(to + (v * 32 + u) * 4, p->rgba + (y * p->w + x) * 4, 4u);
                    }
                }
            }
            g_picture[no].im.w = g_picture[no].im.h = 32;
            g_picture[no].im.rgba = to;
        }
    }
    *tone = no == PICTURES - 1 ? 5 : g_picture[no].tone;
    return g_picture[no].im.rgba != NULL ? &g_picture[no].im : NULL;
}

/* ---- what the game does, on its own thread ---- */

enum { DO_LOOK, DO_FAVORITE, DO_SORT, DO_VIEW, DO_LEAVE, DO_HURRY, DO_READ };
#define DO_ARG(what, v) ((void *)(uintptr_t)((u32)(what) << 24 | (u32)(v)))

static u8 *medals_work(void)
{
    return (u8 *)ui_game_app(OV_MEDALS);
}

static void medals_run(void *arg)
{
    const u32 what = (u32)(uintptr_t)arg >> 24, v = (u32)(uintptr_t)arg & 0xFFFFFFu;
    u8 *w = medals_work();
    const u8 *entry;
    u32 state;

    if (w == NULL || rdp(w, MB_PARAM) == NULL || rdp(w, MB_ENTRIES) == NULL) {
        return;
    }
    state = rd32(w, MB_STATE);
    entry = (const u8 *)rdp(w, MB_ENTRIES) + (v < rd8(w, MB_COUNT) ? v : 0u) * ENTRY;
    if (what == DO_READ) {
        if (state == ST_MANUAL && rdp(w, MB_STREAM) != NULL) {      /* as MEDALBOX_UpdatePrint at the text's end */
            PRINTSYS_PrintStreamDelete(rdp(w, MB_STREAM));
            *(void **)(void *)(w + MB_STREAM) = NULL;
        }
        return;
    }
    if (what == DO_HURRY) {
        /* the lid that slides over the lower screen's Medals while they change: nobody sees it */
        if (state == ST_SORT || state == ST_VIEW) {
            const int open = rd8(w, MB_SUB) >= 2u;

            *(s32 *)(void *)(w + MB_COVER_X) = open ? -0xD0 * 0x1000 : 0;
            *(s32 *)(void *)(w + MB_BACK_X) = open ? -0xB8 * 0x1000 : 0;
        }
        return;
    }
    if (state != ST_MAIN) {
        return;
    }
    switch (what) {
    case DO_LOOK:               /* MEDALBOX_DrawInfo, MEDALBOX_SetCursorMode */
        MEDAL_BOX_ClearMedalNew(rdp(w, MB_BOX), rd16(entry, EN_ID));
        GAME_DATA_SetMedalBoxCursor(rdp(rdp(w, MB_PARAM), 0), (u8)rd16(entry, EN_ID));
        break;
    case DO_FAVORITE:           /* MEDALBOX_HandleKeys, the A Button */
        ov145_MEDALBOX_SetFavorite(w, rd8(entry, EN_STATUS) == OBTAINED ? rd16(entry, EN_ID) : 0,
                                   rd8(entry, EN_STATUS) != OBTAINED ? 2 : rd16(entry, EN_ID) == rd16(w, MB_FAVORITE) ? 1 : 0);
        ov145_MEDALBOX_SetState(w, ST_FAVORITE);
        break;
    case DO_SORT:
        UI_SetInputMode(0);
        ov145_MEDALBOX_DATA_Sort(w + MB_DATA, (int)v);
        ov145_MEDALBOX_SetState(w, ST_SORT);
        break;
    case DO_VIEW:
        UI_SetInputMode(0);
        *(u16 *)(void *)(w + MB_NEXT) = (u16)(v / 5u);
        ov145_MEDALBOX_SetState(w, ST_VIEW);
        break;
    case DO_LEAVE:
        UI_SetInputMode(0);
        ov145_MEDALBOX_SetState(w, (int)v);
        break;
    }
}

/* ---- the display menu ---- */

/* The game's words, by the order in use (sMenuMessages); the first is the other view (9, 10), the last closes it. */
static const u8 k_menu[6][7] = {
    { 10, 11, 12, 13, 14, 15, 17 }, { 10, 11, 12, 13, 14, 16, 17 }, { 10, 12, 13, 14, 15, 16, 17 },
    { 10, 11, 13, 14, 15, 16, 17 }, { 10, 11, 12, 13, 15, 16, 17 }, { 10, 11, 12, 14, 15, 16, 17 },
};
static const u8 k_sort[6] = { 2, 3, 5, 4, 1, 0 };       /* words 11 to 16 */

static void menu_fill(const u8 *w, const EidosUiFrame *in)
{
    static char label[7][64], question[96];
    UiAnswers *a = &g_m.show;
    const u32 sort = rd32(w, MB_DATA) % 6u;
    int i;

    a->n = a->total = g_menu ? 7 : 0;
    a->first = 0;
    a->longest = "";
    a->cur_age = in->frame - g_menu_at;
    a->press_age = UI_NEVER;
    for (i = 0; i < a->n; i++) {
        snprintf(label[i], sizeof label[i], "%s", words(i == 0 && rd32(w, MB_VIEW) == 0u ? 9u : k_menu[sort][i]));
        a->label[i] = label[i];
        a->icon[i] = NULL;
        if (strlen(label[i]) > strlen(a->longest)) {
            a->longest = label[i];
        }
    }
    snprintf(question, sizeof question, "%s", words(8));
    g_m.question = question;
    g_m.show_now = -1;          /* the menu leaves out the order in use */
}

static void menu_open(int open, const EidosUiFrame *in)
{
    g_menu = open;
    g_menu_at = in->frame;
    g_m.show.cur = 0;
    eidos_ui_sound(open ? SE_OPEN : SE_BACK);
}

static void menu_choose(const u8 *w, int at)
{
    const u32 sort = rd32(w, MB_DATA) % 6u;

    g_menu = 0;
    if (at == 0) {
        (void)eidos_ui_game_call(medals_run, DO_ARG(DO_VIEW, g_cur));
    } else if (at < 6) {
        (void)eidos_ui_game_call(medals_run, DO_ARG(DO_SORT, k_sort[k_menu[sort][at] - 11]));
        g_cur = g_row = 0;
    } else {
        eidos_ui_sound(SE_BACK);
    }
}

static void menu_input(const u8 *w, const EidosUiFrame *in, u32 k)
{
    UiAnswers *a = &g_m.show;
    int i, dx, dy;

    if (ui_key_arrow(k, &dx, &dy) && dy != 0) {
        a->cur = (a->cur + dy + 7) % 7;
        g_menu_at = in->frame;
        eidos_ui_sound(SE_MOVE);
    }
    for (i = 0; i < a->n; i++) {
        const int st = ui_spot_hit(&a->spot[i]);

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() && i != a->cur) {
            a->cur = i;
            g_menu_at = in->frame;
        }
        if (st & EIDOS_UI_CLICK) {
            menu_choose(w, i);
            return;
        }
    }
    if (k & BW_KEY_A) {
        menu_choose(w, a->cur);
    } else if ((k & (BW_KEY_B | BW_KEY_START)) || eidos_ui_right_click()) {
        menu_open(0, in);
    }
}

/* ---- the Medals ---- */

static const u8 *entry_at(const u8 *w, int at)
{
    return at >= 0 && at < g_list_n ? (const u8 *)rdp(w, MB_ENTRIES) + g_list[at] * ENTRY : NULL;
}

static void list_read(const u8 *w)
{
    int i;

    g_list_n = 0;
    for (i = 0; i < MEDALS && rd16(w, MB_ORDER + 2u * (u32)i) != NONE; i++) {
        if (rd16(w, MB_ORDER + 2u * (u32)i) < rd8(w, MB_COUNT)) {
            g_list[g_list_n++] = rd16(w, MB_ORDER + 2u * (u32)i);
        }
    }
}

static void look(int to, const EidosUiFrame *in, int sound)
{
    g_cur = to;
    g_cur_at = in->frame;
    if (to >= 0 && to < g_list_n) {
        (void)eidos_ui_game_call(medals_run, DO_ARG(DO_LOOK, g_list[to]));
        if (sound) {
            eidos_ui_sound(SE_CURSOR);
        }
    }
}

/* The cursor's line on the page: a row, or a column when they fill those. */
static int per_line(void)
{
    return ui_max(1, g_m.across || g_m.view == UI_MEDALS_NAMES ? g_m.cols : g_m.rows);
}

static int lines_seen(void)
{
    return ui_max(1, g_m.across || g_m.view == UI_MEDALS_NAMES ? g_m.rows : g_m.cols);
}

static void list_keys(const EidosUiFrame *in, u32 k)
{
    const int line = per_line(), page = line * lines_seen(), n = g_list_n;
    const int by_row = g_m.across || g_m.view == UI_MEDALS_NAMES;
    int dx, dy, to = g_cur;

    if (n == 0) {
        return;
    }
    if (k & (BW_KEY_L | BW_KEY_R)) {
        to = ui_clamp(to + (k & BW_KEY_R ? page : -page), 0, n - 1);
    } else if (ui_key_arrow(k, &dx, &dy)) {
        const int on = by_row ? dx : dy, over = by_row ? dy : dx;

        if (line == 1) {        /* a list of names: across is a page */
            to = dy != 0 ? (to + dy + n) % n : ui_clamp(to + dx * page, 0, n - 1);
        } else if (on != 0) {
            to = (to + on + n) % n;
        } else if (over > 0) {
            to = to + line < n ? to + line : to / line < (n - 1) / line ? n - 1 : to % line;
        } else {
            to = to >= line ? to - line : ui_min(n - 1, (n - 1) / line * line + to);
        }
    }
    if (to != g_cur) {
        look(to, in, 1);
    }
}

static void fill_medals(const u8 *w)
{
    static char date[32];
    static const char *names[UI_MEDALS_VIEW];
    UiMedalsPage *m = &g_m;
    void *box = rdp(w, MB_BOX);
    const int line = per_line(), seen = lines_seen(), lines = (g_list_n + line - 1) / line;
    const u8 *e;
    int i;

    m->total = g_list_n;
    g_row = ui_clamp(g_row, 0, ui_max(0, lines - seen));
    m->first = g_row * line;
    m->n = ui_clamp(g_list_n - m->first, 0, ui_min(line * seen, UI_MEDALS_VIEW));
    for (i = 0; i < m->n; i++) {
        UiMedal *q = &m->medal[i];

        e = entry_at(w, m->first + i);
        q->id = rd16(e, EN_ID);
        q->hint = rd8(e, EN_STATUS) != OBTAINED;
        q->is_new = MEDAL_BOX_IsMedalNew(box, (u16)q->id) != 0;
        q->icon = medal_picture(q->hint ? PICTURES - 1 : rd8(e, EN_PICTURE), &q->tone);
        names[i] = medal_line(BANK_NAMES, q->hint ? NAME_HINT : (u32)q->id);
        q->name = names[i];
    }
    m->cur = !g_menu && g_cur < g_list_n ? g_cur : -1;
    m->favorite = rd16(w, MB_FAVORITE) != NONE ? (int)rd16(w, MB_FAVORITE) : UI_NO_VALUE;
    m->date_label = m->date = m->text = "";
    if ((e = entry_at(w, g_cur)) != NULL && !g_menu) {
        const int hint = rd8(e, EN_STATUS) != OBTAINED;
        char part[3][8];
        const char *slot[3] = { part[0], part[1], part[2] };

        snprintf(part[0], sizeof part[0], "%02u", rd8(e, EN_YEAR));
        snprintf(part[1], sizeof part[1], "%u", rd8(e, EN_YEAR + 1));
        snprintf(part[2], sizeof part[2], "%u", rd8(e, EN_YEAR + 2));
        ui_game_text_fill(2, OWN_BANK(BANK_WORDS), 20, slot, 3, date, (int)sizeof date);
        m->date = date;
        m->date_label = words(hint ? 19u : 18u);
        m->text = medal_line(hint ? BANK_HINTS : BANK_DOES, rd16(e, EN_ID));
    }
}

/* The right end of the top bar, as the DS's upper screen has it. */
static const char *counted(const u8 *w)
{
    static char t[96];
    void *box = rdp(w, MB_BOX);
    const u8 *e = g_menu ? NULL : entry_at(w, g_cur);
    const u32 all = MEDAL_BOX_GetObtainedCount(box, 1), got = MEDAL_BOX_GetObtainedCount(box, 0);

    t[0] = '\0';
    if (e != NULL) {
        const int hint = rd8(e, EN_STATUS) != OBTAINED;

        snprintf(t, sizeof t, "%s %u/%u", words(hint ? 2u : 1u), hint ? all - got : got, all);
    } else if (MEDAL_BOX_GetRank(box) != RANK_LAST) {
        snprintf(t, sizeof t, "%s %u", words(0), (MEDAL_BOX_GetNextRankCount(box) + 1u) & 255u);
    }
    return t;
}

static void list_pointer(const EidosUiFrame *in)
{
    UiMedalsPage *m = &g_m;
    const int turned = eidos_ui_wheel(ui_spot_box(&m->list));
    int i;

    g_row += turned;
    if (ui_spot_hit(&m->up) & EIDOS_UI_CLICK) {
        g_row--;
    } else if (ui_spot_hit(&m->down) & EIDOS_UI_CLICK) {
        g_row++;
    }
    for (i = 0; i < m->n; i++) {
        const int at = m->first + i;

        if (at >= g_list_n) {
            break;
        }
        if (ui_spot_hit(&m->medal[i].box) & EIDOS_UI_CLICK) {
            if (at != g_cur) {
                look(at, in, 0);
            }
            (void)eidos_ui_game_call(medals_run, DO_ARG(DO_FAVORITE, g_list[at]));
            return;
        }
        if (ui_spot_hit(&m->medal[i].spot) & EIDOS_UI_CLICK) {
            if (at != g_cur) {
                look(at, in, 1);
            } else {
                (void)eidos_ui_game_call(medals_run, DO_ARG(DO_FAVORITE, g_list[at]));
            }
            return;
        }
    }
    }

/* ---- what is said, the manual ---- */

static void fill_manual(void)
{
    static char text[1024], note[256], title[64];
    static const UiTextTags pause = { NULL, 0, NULL, NULL, NULL, "\x01" };
    UiMedalsPage *m = &g_m;
    char *end, *s;

    /* the game's first two pages; the rest says where to touch the lower screen, ours says the same without that */
    (void)ui_bank_text(2, OWN_BANK(BANK_WORDS), 21, text, (int)sizeof text, 0, &pause);
    end = strchr(text, '\x01');
    if (end != NULL) {
        *end++ = '\0';
        end += *end == ' ';
        s = strchr(end, '\x01');
        if (s != NULL) {
            *s = '\0';
        }
    }
    snprintf(note, sizeof note, "%s", text);
    snprintf(title, sizeof title, "%s", end != NULL ? end : "");
    m->manual_note = note;
    m->manual_title = title;
    m->n_manual = 2;
    m->manual[0].key = "A";
    m->manual[0].text = ui_tr("Press this on a Medal to register it as your Favorite Medal. It can be shown to other players.");
    m->manual[1].key = "START";
    m->manual[1].text = ui_tr("Changes how the Medals are shown.");
}

static void fill_say(const u8 *w, u32 state)
{
    static char t[192];
    UiSay *s = &g_m.say;
    const char *line_;

    memset(s, 0, sizeof *s);
    s->ask.cur = -1;
    t[0] = '\0';
    if (state == ST_FAVORITE && rd8(w, MB_SUB) >= 2u && (line_ = ui_game_text(2, OWN_BANK(BANK_WORDS), 5u + ui_min((int)rd32(w, MB_TOLD), 2))) != NULL) {
        snprintf(t, sizeof t, "%s", line_);
        s->said.more = rdp(w, MB_STREAM) != NULL;
    }
    s->words = t;
}

/* ---- the page ---- */

/* In capitals, as the pages' titles are: the letters of the game's languages lie in Latin-1. */
static void capitals(const char *t, char *out, int n)
{
    int i = 0, latin = 0;

    for (; t != NULL && t[i] != '\0' && i < n - 1; i++) {
        const u8 b = (u8)t[i];

        out[i] = (b >= 'a' && b <= 'z') || (latin && b >= 0xA0u && b <= 0xBEu && b != 0xB7u) ? (char)(b - 32u) : t[i];
        latin = b == 0xC3u;
    }
    out[i] = '\0';
}

static void medals_reset(void)
{
    UiMedalsPage *m = &g_m;

    memset(m, 0, sizeof *m);
    m->manual_title = m->manual_note = m->favorite_label = m->empty = m->question = "";
    m->date_label = m->date = m->text = m->say.words = "";
    m->cols = m->rows = 1;
    m->cur = -1;
    m->turning = UI_NO_VALUE;
    g_cur = -1;
    g_row = g_menu = g_list_n = 0;
    g_closed = g_shone = 0;
}

static int medals_match(void)
{
    const u8 *w = medals_work();

    return w != NULL && UI_THEME_PAGE(medals) && MEDAL_BOX_GetObtainedCount != NULL && MEDAL_BOX_GetNextRankCount != NULL
        && MEDAL_BOX_GetRank != NULL && MEDAL_BOX_IsMedalNew != NULL && MEDAL_BOX_ClearMedalNew != NULL && GAME_DATA_SetMedalBoxCursor != NULL
        && GAME_DATA_GetMedalBoxCursor != NULL && UI_SetInputMode != NULL && PRINTSYS_PrintStreamDelete != NULL
        && ov145_MEDALBOX_SetState != NULL && ov145_MEDALBOX_SetFavorite != NULL && ov145_MEDALBOX_DATA_Sort != NULL;
}

const UiMedalsPage *medals_page_now(void)
{
    return medals_match() && g_opened != 0u && rdp(medals_work(), MB_ENTRIES) != NULL ? &g_m : NULL;
}

/* Where the game would put its cursor: on the Medal of the last visit (MEDALBOX_RestoreCursor). */
static void first_look(const u8 *w, const EidosUiFrame *in)
{
    const u32 last = GAME_DATA_GetMedalBoxCursor(rdp(rdp(w, MB_PARAM), 0));
    int i, to = 0;

    for (i = 0; i < g_list_n; i++) {
        if (rd16(entry_at(w, i), EN_ID) == last) {
            to = i;
        }
    }
    look(to, in, 0);
}

static void medals_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], title[40], favorite[40];
    UiMedalsPage *m = &g_m;
    const u8 *w = medals_work();
    const int there = w != NULL && rdp(w, MB_PARAM) != NULL && rdp(w, MB_ENTRIES) != NULL && rdp(w, MB_BOX) != NULL;
    u32 state = there ? rd32(w, MB_STATE) : ST_START, k;
    const char *right = "";
    int live = 0, line, hint;

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    eidos_ui_no_hold();
    if (in->frame - g_seen_at > 2u) {
        medals_reset();
        g_opened = g_cur_at = in->frame;
    }
    g_seen_at = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    if (state == ST_RETURN || state == ST_EXIT) {
        g_closed += g_closed == 0 ? in->frame : 0u;
    }
    m->in.closing = g_closed != 0u ? in->frame - g_closed : UI_NEVER;
    m->hints.n = 0;
    m->n_manual = 0;
    if (there) {
        m->view = rd32(w, MB_VIEW) == 0u ? UI_MEDALS_NAMES : UI_MEDALS_COLUMNS;
        list_read(w);
        live = state == ST_MAIN;
        if (live && g_cur < 0) {
            first_look(w, in);
        }
        if (state == ST_SORT || state == ST_VIEW) {
            (void)eidos_ui_game_call(medals_run, DO_ARG(DO_HURRY, 0));
        }
        k = 0;
        if (state == ST_MAIN || state == ST_SORT || state == ST_VIEW || state == ST_MANUAL) {
            eidos_ui_take_keys(BW_KEY_GAME);
            k = eidos_ui_keys_pressed();
        }
        if (state == ST_MANUAL && rdp(w, MB_STREAM) != NULL
            && ((k & (BW_KEY_A | BW_KEY_B)) || (eidos_ui_hit(ui_rect(0, 0, m->in.w, m->in.h)) & EIDOS_UI_CLICK))) {
            eidos_ui_sound(0x547);
            (void)eidos_ui_game_call(medals_run, DO_ARG(DO_READ, 0));
        }
        if (state == ST_FAVORITE && (eidos_ui_hit(ui_rect(0, 0, m->in.w, m->in.h)) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_A);
        }
        if (live && g_menu) {
            menu_input(w, in, k);
        } else if (live) {
            const int was = g_cur;

            list_keys(in, k);
            list_pointer(in);
            line = per_line();
            if (g_cur != was) {         /* (the wheel may leave it behind) */
                g_row = ui_clamp(g_row, g_cur / line - lines_seen() + 1, g_cur / line);
            }
            if ((k & BW_KEY_A) && g_cur < g_list_n) {
                (void)eidos_ui_game_call(medals_run, DO_ARG(DO_FAVORITE, g_list[g_cur]));
            } else if (k & BW_KEY_START) {
                menu_open(1, in);
            } else if ((k & BW_KEY_B) || eidos_ui_right_click()) {
                (void)eidos_ui_game_call(medals_run, DO_ARG(DO_LEAVE, ST_RETURN));
            } else if (k & BW_KEY_X) {
                (void)eidos_ui_game_call(medals_run, DO_ARG(DO_LEAVE, ST_EXIT));
            }
        }
        if (g_cur >= g_list_n && g_list_n > 0) {
            g_cur = g_list_n - 1;
        }
        menu_fill(w, in);
        fill_medals(w);
        fill_say(w, state);
        right = counted(w);
        if (rd32(w, MB_SHINING) == 1u) {
            g_shone += g_shone == 0 ? in->frame : 0u;
        } else {
            g_shone = 0;
        }
        m->turning = g_shone != 0 && m->cur >= 0 ? (int)(in->frame - g_shone) : UI_NO_VALUE;
        if (state == ST_MANUAL) {
            fill_manual();
        }
    }
    m->cur_age = in->frame - g_cur_at;
    m->empty = ui_tr("There are no Medals of this kind yet.");
    snprintf(favorite, sizeof favorite, "%s", medal_line(BANK_RALLY, 2));
    m->favorite_label = favorite;
    if (state == ST_MANUAL || state == ST_FAVORITE) {
        ui_page_hint(&m->hints, "A", ui_tr("Next"));
    } else if (g_menu) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "Up Down", ui_tr("Move"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else {
        if (g_list_n > 0) {
            ui_page_hint(&m->hints, "A", ui_tr("Favorite"));
        }
        ui_page_hint(&m->hints, "START", ui_tr("Display"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, "X", ui_tr("Close"));
    }
    m->hints.right = "";
    m->hints.right_button = 0;
    capitals(ui_item_name(ITEM_MEDAL_BOX), title, (int)sizeof title);
    ui_page_top(&m->top, title, right, clock, (int)sizeof clock);
    ui_theme_pages()->medals(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if (hint < 0) {
        return;
    }
    if (state == ST_FAVORITE || state == ST_MANUAL) {
        return;                 /* any touch goes on */
    }
    if (live && g_menu) {
        if (hint == 0) {
            menu_choose(w, m->show.cur);
        } else if (hint == 2) {
            menu_open(0, in);
        }
    } else if (live) {
        hint += g_list_n == 0;
        if (hint == 0) {
            (void)eidos_ui_game_call(medals_run, DO_ARG(DO_FAVORITE, g_list[g_cur]));
        } else if (hint == 1) {
            menu_open(1, in);
        } else {
            (void)eidos_ui_game_call(medals_run, DO_ARG(DO_LEAVE, hint == 2 ? ST_RETURN : ST_EXIT));
        }
    }
}

const EidosUiRecipe medals_recipe = { "medals", medals_match, medals_page, medals_reset, 0 };

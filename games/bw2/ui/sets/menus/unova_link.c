/*
 * games/bw2/ui/sets/menus/unova_link.c -- Unova Link (ov332 "KEY_SYSTEM"),
 * which the title menu opens: the Key System, the Memory Link and the
 * Nintendo 3DS Link, as a theme's page.
 *
 * The program puts its scenes together from a few parts, and one page shows
 * them all: a list with the words about the chosen row, a window that says
 * something, a question, the names of the Keys, the list of the Memories.
 * What has just gone stays behind the words that follow it.  The scenes that
 * are pictures (a Key opens its lock, the legendary Pokemon arrive) stay the
 * game's own picture.
 *
 * The page after the Hall of Fame, the same program, is ending_own.c.
 */

#include "menus/menus.h"
#include "theme_pages.h"
#include "../../own_text.h"

#define OV_LINK 332
#define BANK_TITLE 371              /* the title menu's words */
#define TITLE_LINK 8u               /* "UNOVA LINK" */
#define BANK_LINK 67                /* KEY_SYSTEM_Setup: MSGDATA_CreateFromArchive(0, 2, 0x43) */

/* KeySystemWork (ov332/key_system.h) */
#define W_PARAM      0x0Cu
#define W_MESSAGE    0x10u          /* KeySystemMessageWindow */
#define W_INFO       0x14u
#define W_TITLE      0x18u
#define W_LIST       0x1Cu
#define W_MENU       0x20u
#define W_GROUP      0x24u
#define W_SCROLL     0x28u
#define W_ACTORS     0x4Cu          /* KeySystemCellActor.actors */
#define W_ANIM_ON    0x1E4u         /* KeySystemKeyAnim.active */
#define W_CYGNUS     0x260u
#define W_NO_CANCEL  0x280u
#define MODE_TITLE   1u             /* UNOVA_LINK_MODE_START_MENU */
/* the actors */
#define ACTOR_LOCK   4u
#define ACTOR_LOCKS  3
#define ACTOR_NOW    7u
/* KeySystemMessageWindow */
#define MW_WINDOW    0x14u
#define MW_TEXT      0x18u
/* KeySystemList: its setup first */
#define L_COUNT      0x18u
#define L_ITEMS      0x20u          /* messageId, u8 x, y, width, height */
#define L_STATE      0x58u          /* 0: it takes keys */
#define L_CURSOR     0x64u
#define LIST_MAX     4
/* KeySystemMenu */
#define M_LIST       0x10u
/* KeySystemScrollList */
#define S_LIST       0x00u
#define S_IDS        0x14u
#define S_ICONS      0x74u
#define S_COUNT      0xA4u
#define SCROLL_MAX   12

#define SAID_LINES   3              /* a window of more lines is no line that is said: it is the page's words */

struct ClactVec2 { s16 x, y; };

extern u32  CLACT_GetActorDrawEnable(void *actor) MN_WEAK;
extern void CLACT_GetActorSurfacePos(void *actor, struct ClactVec2 *out, u16 space) MN_WEAK;
extern s16  FRAME_LIST_GetCursor(void *list) MN_WEAK;
extern int  FRAME_LIST_GetScrollPos(void *list) MN_WEAK;

int  unova_picture(EidosUiCtx *c, EidosUiView *view);       /* ending_own.c */
const UiUnovaPage *unova_page_now(void);                    /* for the spoken words */

static UiUnovaPage g_m;
static u32 g_seen, g_opened, g_cur_at;
static int g_all_cur;               /* the chosen row of the whole list */

static u8 *link_work(void)
{
    const void *cur = ui_procsys_top(ui_root_procsys());
    u8 *w = cur != NULL ? (u8 *)ui_proc_work(cur, OV_LINK) : NULL;
    const void *param = w != NULL ? rdp(w, W_PARAM) : NULL;

    return param != NULL && rd32(param, 0) == MODE_TITLE ? w : NULL;
}

static int link_match(void)
{
    return MN_GAME && UI_THEME_PAGE(unova) && link_work() != NULL;
}

const UiUnovaPage *unova_page_now(void)
{
    return link_work() != NULL && g_seen != 0u ? &g_m : NULL;
}

/* A window's words, kept in `room`; 0 and what was there when it has none now. */
static int words_of(const void *mw, char *room, int cap)
{
    char t[700];

    if (mw == NULL || rdp(mw, MW_TEXT) == NULL || ui_strbuf_utf8(rdp(mw, MW_TEXT), t, (int)sizeof t, UI_TEXT_LINES) <= 0) {
        return 0;
    }
    snprintf(room, (size_t)cap, "%s", t);
    return 1;
}

/* The game breaks its lines for the DS: only an empty line stays one. */
static void paragraphs(char *t)
{
    for (; *t != '\0'; t++) {
        if (t[0] == '\n' && t[1] == '\n') {
            t++;
        } else if (t[0] == '\n') {
            t[0] = ' ';
        }
    }
}

static const char *line(u32 id)
{
    const char *t = ui_game_line(2, OWN_BANK(BANK_LINK), id);

    return t != NULL ? t : "";
}

static void row_marks(const u8 *w, const u8 *list, int n)
{
    struct ClactVec2 at;
    void *actor;
    int i;

    for (i = 0; i < ACTOR_LOCKS && i < n; i++) {
        actor = rdp(w, W_ACTORS + 4u * (ACTOR_LOCK + (u32)i));
        g_m.row[i].locked = actor != NULL && CLACT_GetActorDrawEnable(actor) != 0u;
    }
    actor = rdp(w, W_ACTORS + 4u * ACTOR_NOW);
    if (actor == NULL || CLACT_GetActorDrawEnable(actor) == 0u) {
        return;
    }
    CLACT_GetActorSurfacePos(actor, &at, 0);        /* it stands beside its row (KEY_SYSTEM_KEY_SELECT_MoveCursor) */
    for (i = 0; i < n; i++) {
        g_m.row[i].current = at.y == (int)(rd8(list, L_ITEMS + 8u * (u32)i + 5u) + 1u) * 8;
    }
}

/* The rows of the game's list, or of the Memories; 1: there are some, and `*takes`: they take keys. */
static int rows_read(const u8 *w, int *takes)
{
    const u8 *list = (const u8 *)rdp(w, W_LIST), *scroll = (const u8 *)rdp(w, W_SCROLL);
    int i, n, cur, first = 0;

    *takes = 0;
    if (list != NULL) {
        n = ui_clamp((int)rd32(list, L_COUNT), 0, LIST_MAX);
        memset(g_m.row, 0, sizeof g_m.row);
        for (i = 0; i < n; i++) {
            g_m.row[i].label = line(rd32(list, L_ITEMS + 8u * (u32)i));
        }
        row_marks(w, list, n);
        g_m.n = g_m.total = n;
        cur = (int)rd32(list, L_CURSOR);
        *takes = rd32(list, L_STATE) == 0u;
    } else if (scroll != NULL && rdp(scroll, S_LIST) != NULL) {
        const int all = ui_clamp((int)rd32(scroll, S_COUNT), 0, SCROLL_MAX);

        cur = (int)(FRAME_LIST_GetCursor(rdp(scroll, S_LIST)) + FRAME_LIST_GetScrollPos(rdp(scroll, S_LIST)));
        first = ui_clamp(ui_clamp(g_m.first, cur - UI_UNOVA_ROWS + 1, cur), 0, ui_max(0, all - UI_UNOVA_ROWS));
        memset(g_m.row, 0, sizeof g_m.row);
        for (n = 0; n < UI_UNOVA_ROWS && first + n < all; n++) {
            g_m.row[n].label = line(rd32(scroll, S_IDS + 4u * (u32)(first + n)));
            g_m.row[n].fresh = first + n < all - 1 && rdp(scroll, S_ICONS + 4u * (u32)(first + n)) == NULL;
        }
        g_m.n = n;
        g_m.total = all;
        *takes = 1;
    } else {
        return 0;
    }
    g_m.first = first;
    if (cur != g_all_cur) {
        g_all_cur = cur;
        g_cur_at = g_seen;
    }
    g_m.cur = cur - first;
    return 1;
}

/* The names of the Keys the game lists: its first window is their heading. */
static void keys_read(const u8 *w)
{
    static char text[UI_UNOVA_KEYS + 1][64];
    const u8 *group = (const u8 *)rdp(w, W_GROUP);
    int i, n;

    g_m.n_key = 0;
    g_m.key_label = "";
    if (group == NULL) {
        return;
    }
    n = ui_clamp((int)rd32(group, 0), 0, UI_UNOVA_KEYS + 1);
    for (i = 0; i < n; i++) {
        (void)words_of(rdp(group, 4u + 4u * (u32)i), text[i], (int)sizeof text[i]);
    }
    g_m.key_label = n > 0 ? text[0] : "";
    for (i = 1; i < n; i++) {
        g_m.key[i - 1] = text[i];
    }
    g_m.n_key = n > 0 ? n - 1 : 0;
}

/* The pointer: a row under it is chosen, a click takes it. */
static void rows_input(u8 *w, int takes)
{
    u8 *list = (u8 *)rdp(w, W_LIST);
    static int over = -1;
    int i, under = -1, click = 0;
    u32 to;

    for (i = 0; i < g_m.n; i++) {
        const int st = ui_spot_hit(&g_m.row[i].spot);

        if (st & EIDOS_UI_HOVER) {
            under = i;
            click = (st & EIDOS_UI_CLICK) != 0;
        }
    }
    if (!takes || under < 0) {
        over = under;
        return;
    }
    if (list == NULL) {
        /* the Memories: the list goes there by its own keys */
        if (under != g_m.cur && (click || (under != over && !eidos_ui_keys_lit()))) {
            eidos_ui_press(under < g_m.cur ? BW_KEY_UP : BW_KEY_DOWN, 1);
        } else if (click) {
            eidos_ui_press(BW_KEY_A, 2);
            over = under;
        }
        return;
    }
    if (click) {
        to = (u32)under;
        memcpy(list + L_CURSOR, &to, sizeof to);
        eidos_ui_press(BW_KEY_A, 2);
    } else if (under != over && under != g_m.cur && !eidos_ui_keys_lit()) {
        /* one row before it: the game's own key makes the step, with its sound and its words */
        to = (u32)((under + g_m.n - 1) % g_m.n);
        memcpy(list + L_CURSOR, &to, sizeof to);
        eidos_ui_press(BW_KEY_DOWN, 1);
    }
    over = under;
}

/* Which part of the program its title names. */
static int part_of(const char *title)
{
    static const u8 k_title[3][2] = { { 84, UI_UNOVA_MAIN }, { 1, UI_UNOVA_KEY }, { 76, UI_UNOVA_MEMORY } };
    int i;

    for (i = 0; i < 3; i++) {
        if (strcmp(title, line(k_title[i][0])) == 0) {
            return k_title[i][1];
        }
    }
    return strcmp(title, line(139)) == 0 ? UI_UNOVA_MEMORY : UI_UNOVA_3DS;
}

static void page_open(const EidosUiFrame *in)
{
    if (g_seen == 0u || in->frame - g_seen > 2u) {
        memset(&g_m, 0, sizeof g_m);
        g_m.cur = g_all_cur = -1;
        g_m.head = g_m.info = g_m.key_label = "";
        g_opened = g_cur_at = in->frame;
    }
    g_seen = in->frame;
}

static void link_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], title[64], info[700];
    u8 *w = link_work();
    UiUnovaPage *m = &g_m;
    const void *said, *menu, *list;
    int takes, rows, waits, hint, tall = 0;

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->hide_2d = 1;
    view->ds_only = 1;
    if (w == NULL) {
        return;
    }
    if ((rd32(w, W_ANIM_ON) != 0u || rdp(w, W_CYGNUS) != NULL) && unova_picture(c, view)) {
        return;
    }
    page_open(in);
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    (void)words_of(rdp(w, W_TITLE), title, (int)sizeof title);
    m->part = part_of(title);
    ui_page_top(&m->top, ui_game_line(2, OWN_BANK(BANK_TITLE), TITLE_LINK), title, clock, (int)sizeof clock);

    rows = rows_read(w, &takes);
    keys_read(w);
    said = rdp(w, W_MESSAGE);
    if (said == NULL || rdp(said, MW_WINDOW) == NULL || !ui_textbox_said(rdp(said, MW_WINDOW), UI_TEXTBOX_SYSTEM, &m->say.said)) {
        memset(&m->say.said, 0, sizeof m->say.said);
    }
    m->say.words = "";
    if (m->say.said.text != NULL && m->say.said.lines > SAID_LINES) {
        /* the Memory Link's page of words */
        tall = 1;
        memset(&m->say.said, 0, sizeof m->say.said);
        if (words_of(said, info, (int)sizeof info)) {
            paragraphs(info);
        }
    } else if (rdp(w, W_INFO) != NULL) {
        if (words_of(rdp(w, W_INFO), info, (int)sizeof info)) {
            paragraphs(info);
        }
    }
    if (tall || m->key_label[0] != '\0') {
        m->n = m->total = m->first = 0;
        m->cur = -1;
    }
    m->still = !rows;
    m->cur_age = in->frame - g_cur_at;
    m->head = !tall && m->cur >= 0 && m->cur < m->n ? m->row[m->cur].label : title;
    m->info = m->key_label[0] != '\0' ? "" : info;
    menu = rdp(w, W_MENU);
    list = menu != NULL ? rdp(menu, M_LIST) : NULL;
    if (list == NULL || !ui_answers_read(list, in, &m->say.ask)) {
        m->say.ask.n = 0;
        ui_choice_list_idle();
        list = NULL;
    }
    waits = m->say.said.text != NULL && m->say.said.more && list == NULL;
    m->busy = m->say.said.text != NULL && !waits && list == NULL && !rows;

    m->hints.n = 0;
    m->hints.right = "";
    if (waits) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    } else if (list != NULL || (rows && takes)) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, ui_page_list_arrows(), ui_tr("Move"));
    } else if (tall || (m->busy && rd32(w, W_NO_CANCEL) == 0u)) {
        if (tall) {
            ui_page_hint(&m->hints, "A", ui_tr("Continue"));
        }
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    }
    ui_theme_pages()->unova(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (list != NULL) {
        ui_answers_input(list, in, &m->say.ask);
    } else if (rows) {
        rows_input(w, takes && m->say.said.text == NULL);
    }
    if (hint < 0 && eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    } else if (waits && hint < 0) {
        const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
}

const EidosUiRecipe unova_recipe = { "unova-link", link_match, link_run, NULL, 0 };

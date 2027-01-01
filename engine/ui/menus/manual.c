/*
 * engine/ui/menus/manual.c -- the Help program of the Pokemon Center's PC.
 * Only a theme with a page for it has one; without it the game's own
 * screens show.
 *
 * The game's program (overlay 225, src/game/ov225/manual_*.c) goes from two
 * ways in (VIEW CATEGORIES, SHOW ALL) over the categories to their topics
 * and a topic's pages: a picture on the upper screen, its words on the lower
 * one.  Its lists show six lines, the page as many as it has room for, and
 * the next list or the topic's first page beside them.  The game keeps its
 * cursor: a click walks it there and presses A.
 */

#include "menus.h"
#include "../theme_pages.h"

#define MANUAL_OVERLAY 225

extern int ov225_MANUAL_COMMON_CheckUnlocked(void *unused, int kind, void *save) MN_WEAK;
extern int ov225_MANUAL_COMMON_GetSaveValue(void *unused, int id, void *save) MN_WEAK;

/* the program's work */
#define W_DATA      0x08u
#define W_STEP      0x10u       /* 0 the ways in, 1 categories, 2 topics, 3 a topic's pages */
#define W_START_CUR 0x14u       /* a byte: the way in */
#define W_LIST      0x2Cu
#define W_ALL       0x30u       /* the topics are all of them, not a category's */
#define W_CATEGORY  0x34u
#define W_TOPIC_CUR 0x38u       /* the topic, once its list has closed */
#define W_TOPICS    0x44u
#define W_READER    0x74u
/* its data */
#define MD_SAVE     0x00u
#define MD_TABLE    0x2Cu
/* a list, the reader */
#define ML_SELECTED 0x16u
#define MR_PAGE     0x08u       /* a byte */
/* the tables: the topics' records and where each starts, then the categories' */
#define MT_TOPICS   0x00u
#define MT_TOPICS_AT 0x04u
#define MT_CATS     0x08u
#define MT_CATS_AT  0x0Cu

/* a topic's record: title, what unlocks it, its "read" bit, pages, then words and picture of each */
#define TOPIC_TITLE  6u
#define TOPIC_LOCK   8u
#define TOPIC_READ   10u
#define TOPIC_PAGES  12u
#define TOPIC_WORDS(page)   (14u + 4u * (u32)(page))
#define TOPIC_PICTURE(page) (16u + 4u * (u32)(page))
/* a category's: title, how many topics, the topics */
#define CAT_TITLE    2u
#define CAT_TOPICS   4u
#define CAT_TOPIC(i) (6u + 2u * (u32)(i))

#define MANUAL_PICTURES "a/2/3/1"   /* 256 x 192 colours each */
#define PICTURE_NONE 72u            /* the plain one the game shows for a page without */
#define PIC_BYTES    (256u * 192u * 2u)

enum { STEP_START, STEP_CATEGORIES, STEP_TOPICS, STEP_READ };
enum { WORD_BY_CATEGORY, WORD_ALL, WORD_WHICH_CATEGORY, WORD_WHICH_TOPIC };

#define BANK_OWN    61              /* a/0/0/2: the program's own words */
#define BANK_TOPICS 62              /* categories, topics and pages */

#define LIST_MAX 96

static int g_to = -1;               /* the line the cursor walks to, then A */
static u32 g_to_at;
static int g_first, g_first_of = -1;
static u8 *g_pic;
static int g_pic_id = -1;

static const u8 *record(const u8 *table, u32 records, u32 starts, u32 i)
{
    const u8 *base = (const u8 *)rdp(table, records), *at = (const u8 *)rdp(table, starts);

    return base != NULL && at != NULL && i < le16(at) ? base + le16(at + 2u + 2u * i) : NULL;
}

static const u8 *topic(const u8 *table, u32 i)
{
    return record(table, MT_TOPICS, MT_TOPICS_AT, i);
}

static const u8 *category(const u8 *table, u32 i)
{
    return record(table, MT_CATS, MT_CATS_AT, i);
}

static int open_topic(const u8 *t, void *save)
{
    return t != NULL && ov225_MANUAL_COMMON_CheckUnlocked != NULL && ov225_MANUAL_COMMON_CheckUnlocked(NULL, (int)le16(t + TOPIC_LOCK), save) != 0;
}

/* The topics of a category, or all (cat -1), as the game lists them: those the player has got to. */
static int topics_of(const u8 *table, void *save, int cat, u16 *out)
{
    const u8 *g = cat >= 0 ? category(table, (u32)cat) : NULL, *starts = (const u8 *)rdp(table, MT_TOPICS_AT);
    const int all = g != NULL ? (int)le16(g + CAT_TOPICS) : cat < 0 && starts != NULL ? (int)le16(starts) : 0;
    int i, n = 0;

    for (i = 0; i < all && n < LIST_MAX; i++) {
        const u32 id = g != NULL ? le16(g + CAT_TOPIC(i)) : (u32)i;

        if (open_topic(topic(table, id), save)) {
            out[n++] = (u16)id;
        }
    }
    return n;
}

static int categories(const u8 *table, void *save, u16 *out)
{
    const u8 *starts = (const u8 *)rdp(table, MT_CATS_AT);
    const int all = starts != NULL ? (int)le16(starts) : 0;
    u16 some[LIST_MAX];
    int i, n = 0;

    for (i = 0; i < all && n < LIST_MAX; i++) {
        if (topics_of(table, save, i, some) > 0) {
            out[n++] = (u16)i;
        }
    }
    return n;
}

static const UiImage *picture(u32 id)
{
    static UiImage im = { 256, 192, NULL };
    u32 size = 0;
    int i;

    if (id == PICTURE_NONE || id == 0xFFFFu) {
        return NULL;
    }
    if (g_pic_id != (int)id) {
        u8 *b = ui_path_member(MANUAL_PICTURES, id, &size);

        g_pic_id = (int)id;
        if (b == NULL || size < PIC_BYTES || (g_pic == NULL && (g_pic = (u8 *)malloc(256u * 192u * 4u)) == NULL)) {
            free(b);
            free(g_pic);
            g_pic = NULL;
        } else {
            for (i = 0; i < 256 * 192; i++) {
                const u32 v = le16(b + 2 * i);

                g_pic[4 * i] = (u8)((v & 31u) * 255u / 31u);
                g_pic[4 * i + 1] = (u8)((v >> 5 & 31u) * 255u / 31u);
                g_pic[4 * i + 2] = (u8)((v >> 10 & 31u) * 255u / 31u);
                g_pic[4 * i + 3] = 255;
            }
            free(b);
        }
    }
    im.rgba = g_pic;
    return g_pic != NULL ? &im : NULL;
}

/* The lines of a paragraph after each other: they end where the DS's narrow window made them.  A line that begins
 * with a mark ("-GET VIA WIRELESS", "*Note") or a space stays a line of its own. */
static void paragraphs(const char *s, char *out, size_t cap)
{
    static const char mark[] = "\xE2\x96\xA0";       /* the square before a heading, which keeps its line */
    size_t n = 0;
    int heading = strncmp(s, mark, 3) == 0;

    for (; *s != '\0' && n + 1 < cap; s++) {
        const int next = *s == '\n' && strncmp(s + 1, mark, 3) == 0, ends = *s == '\n' && heading;

        heading = *s == '\n' ? next : heading;
        if (*s != '\n' || next || ends || s[1] == '\n' || s[1] == '-' || s[1] == '*' || s[1] == ' ' || n == 0 || out[n - 1] == '\n') {
            out[n++] = *s;
        } else if (out[n - 1] != ' ') {
            out[n++] = ' ';
        }
    }
    out[n] = '\0';
}

static int manual_match(void)
{
    const void *cur = ui_game_proc();

    /* (in its end step the lists and tables are gone) */
    return cur != NULL && rd32(cur, PROC_SEQ) == PROC_SEQ_MAIN && ui_proc_work(cur, MANUAL_OVERLAY) != NULL && UI_THEME_PAGE(manual);
}

/* The page of a topic: its words and its picture. */
static void read_page(UiManualPage *m, const u8 *t, int page)
{
    static char title[64], words[700], flat[700];

    title[0] = words[0] = flat[0] = '\0';
    m->picture = NULL;
    m->pages = 0;
    if (t != NULL) {
        m->pages = (int)le16(t + TOPIC_PAGES);
        page = ui_clamp(page, 0, ui_max(0, m->pages - 1));
        (void)ui_bank_text(2, BANK_TOPICS, le16(t + TOPIC_TITLE), title, (int)sizeof title, 0, NULL);
        (void)ui_bank_text(2, BANK_TOPICS, le16(t + TOPIC_WORDS(page)), words, (int)sizeof words, UI_TEXT_LINES, NULL);
        paragraphs(words, flat, sizeof flat);
        m->picture = picture(le16(t + TOPIC_PICTURE(page)));
    }
    m->page = page;
    m->title = title;
    m->words = words;
    m->flat = flat;
}

static void manual_input(UiManualPage *m, const EidosUiFrame *in, int hint)
{
    const int cur = m->first + m->cur, back = m->step == UI_MANUAL_READ ? 3 : 1;
    int i;

    for (i = 0; i < m->n; i++) {
        if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
            g_to = m->first + i;
            g_to_at = in->frame;
        }
    }
    i = eidos_ui_wheel(ui_spot_box(&m->list));
    if (i != 0 && g_to < 0 && m->step != UI_MANUAL_READ && cur - i >= 0 && cur - i < m->total) {
        eidos_ui_press(i > 0 ? BW_KEY_UP : BW_KEY_DOWN, 1);
    }
    if (m->step == UI_MANUAL_READ) {
        if ((ui_spot_hit(&m->prev) & EIDOS_UI_CLICK) || (hint == 0 && m->page > 0)) {
            eidos_ui_press(BW_KEY_LEFT, 2);
        } else if ((ui_spot_hit(&m->next) & EIDOS_UI_CLICK) || (hint == 1 && m->page < m->pages - 1)) {
            eidos_ui_press(BW_KEY_RIGHT, 2);
        }
    } else if (hint == 0) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    if (hint == back || (ui_spot_hit(&m->back_spot) & EIDOS_UI_CLICK) || eidos_ui_right_click()) {
        g_to = -1;
        eidos_ui_press(BW_KEY_B, 2);
    }
    if (g_to < 0) {
        return;
    }
    if (g_to >= m->total || in->frame - g_to_at > 400u) {
        g_to = -1;
    } else if (((in->frame - g_to_at) & 1u) == 0u) {
        if (m->step == UI_MANUAL_READ) {
            if (g_to == cur) {
                g_to = -1;                      /* it is open already */
            } else if (((in->frame - g_to_at) & 15u) == 0u) {
                eidos_ui_press(BW_KEY_B, 2);    /* close it first */
            }
        } else if (g_to == cur) {
            eidos_ui_press(BW_KEY_A, 2);
            g_to = -1;
        } else {
            eidos_ui_press(g_to > cur ? BW_KEY_DOWN : BW_KEY_UP, 1);
        }
    }
}

static void manual_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiManualPage m;
    static char clock[8], where[64], say[96], label[UI_MANUAL_ROWS][64], opens[UI_MANUAL_ROWS][64], open_title[64];
    static u32 seen, opened, step_at, cur_at;
    static int cur_was;
    const u8 *w = (const u8 *)app_work(MANUAL_OVERLAY), *data = w != NULL ? (const u8 *)rdp(w, W_DATA) : NULL;
    const u8 *table = data != NULL ? (const u8 *)rdp(data, MD_TABLE) : NULL, *list, *t;
    void *save;
    u16 id[LIST_MAX], sub[LIST_MAX];
    int i, all = 0, cur = 0, step, cat = -1, page = 0, of, hint;

    g_menu_frame = in->frame;
    view->blur = 1;
    view->sharp = 1;
    if (table == NULL) {
        return;
    }
    save = rdp(data, MD_SAVE);
    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = step_at = cur_at = in->frame;
        m.step = -1;
        m.seen = 6;
        g_to = g_first_of = cur_was = -1;
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;

    step = ui_clamp((int)rd32(w, W_STEP), STEP_START, STEP_READ);
    where[0] = say[0] = open_title[0] = '\0';
    m.n_open = m.open_total = 0;
    m.title = m.words = m.flat = "";
    m.picture = NULL;
    m.page = m.pages = 0;
    if (step == STEP_START) {
        id[0] = WORD_BY_CATEGORY;
        id[1] = WORD_ALL;
        all = 2;
        cur = (int)rd8(w, W_START_CUR);
        (void)ui_bank_text(2, BANK_OWN, id[cur & 1], open_title, (int)sizeof open_title, 0, NULL);
        m.open_total = cur == 0 ? categories(table, save, sub) : topics_of(table, save, -1, sub);
        for (i = 0; i < m.open_total && i < UI_MANUAL_ROWS; i++) {
            t = cur == 0 ? category(table, sub[i]) : topic(table, sub[i]);
            (void)ui_bank_text(2, BANK_TOPICS, le16(t + (cur == 0 ? CAT_TITLE : TOPIC_TITLE)), opens[i], (int)sizeof opens[i], 0, NULL);
        }
    } else if (step == STEP_CATEGORIES) {
        list = (const u8 *)rdp(w, W_LIST);
        all = categories(table, save, id);
        cur = list != NULL ? (int)rd16(list, ML_SELECTED) : 0;
        (void)ui_bank_text(2, BANK_OWN, WORD_BY_CATEGORY, where, (int)sizeof where, 0, NULL);
        (void)ui_bank_text(2, BANK_OWN, WORD_WHICH_CATEGORY, say, (int)sizeof say, 0, NULL);
        if (cur < all) {
            (void)ui_bank_text(2, BANK_TOPICS, le16(category(table, id[cur]) + CAT_TITLE), open_title, (int)sizeof open_title, 0, NULL);
            m.open_total = topics_of(table, save, id[cur], sub);
        }
        for (i = 0; i < m.open_total && i < UI_MANUAL_ROWS; i++) {
            (void)ui_bank_text(2, BANK_TOPICS, le16(topic(table, sub[i]) + TOPIC_TITLE), opens[i], (int)sizeof opens[i], 0, NULL);
        }
    } else {
        cat = rd32(w, W_ALL) == 0u ? (int)rd16(w, W_CATEGORY) : -1;
        all = topics_of(table, save, cat, id);
        list = (const u8 *)rdp(w, step == STEP_READ ? W_READER : W_TOPICS);
        if (step == STEP_READ) {
            cur = (int)rd16(w, W_TOPIC_CUR);
            page = list != NULL ? (int)rd8(list, MR_PAGE) : 0;
        } else {
            cur = list != NULL ? (int)rd16(list, ML_SELECTED) : 0;
            (void)ui_bank_text(2, BANK_OWN, WORD_WHICH_TOPIC, say, (int)sizeof say, 0, NULL);
        }
        if (cat < 0) {
            (void)ui_bank_text(2, BANK_OWN, WORD_ALL, where, (int)sizeof where, 0, NULL);
        } else if ((t = category(table, (u32)cat)) != NULL) {
            (void)ui_bank_text(2, BANK_TOPICS, le16(t + CAT_TITLE), where, (int)sizeof where, 0, NULL);
        }
        cur = ui_clamp(cur, 0, ui_max(0, all - 1));
        read_page(&m, all > 0 ? topic(table, id[cur]) : NULL, page);
    }
    cur = ui_clamp(cur, 0, ui_max(0, all - 1));
    m.n_open = ui_min(m.open_total, UI_MANUAL_ROWS);
    for (i = 0; i < m.n_open; i++) {
        m.open[i] = opens[i];
    }
    m.open_title = open_title;

    if (step != m.step) {
        m.step = step;
        step_at = cur_at = in->frame;
    }
    of = (step == STEP_READ ? STEP_TOPICS : step) * 256 + cat;
    if (of != g_first_of) {
        g_first_of = of;
        g_first = 0;
    }
    if (cur != cur_was) {
        cur_was = cur;
        cur_at = in->frame;
    }
    m.step_age = in->frame - step_at;
    m.cur_age = in->frame - cur_at;
    m.seen = ui_clamp(m.seen, 1, UI_MANUAL_ROWS);
    g_first = ui_clamp(ui_clamp(g_first, cur - m.seen + 1, cur), 0, ui_max(0, all - m.seen));
    m.first = g_first;
    m.total = all;
    m.n = ui_min(m.seen, all - m.first);
    m.cur = cur - m.first;
    for (i = 0; i < m.n; i++) {
        const u32 k = id[m.first + i];

        m.row[i].unread = 0;
        if (step == STEP_START) {
            (void)ui_bank_text(2, BANK_OWN, k, label[i], (int)sizeof label[i], 0, NULL);
        } else {
            t = step == STEP_CATEGORIES ? category(table, k) : topic(table, k);
            (void)ui_bank_text(2, BANK_TOPICS, le16(t + (step == STEP_CATEGORIES ? CAT_TITLE : TOPIC_TITLE)), label[i], (int)sizeof label[i], 0, NULL);
            m.row[i].unread = step != STEP_CATEGORIES && ov225_MANUAL_COMMON_GetSaveValue != NULL
                              && ov225_MANUAL_COMMON_GetSaveValue(NULL, (int)le16(t + TOPIC_READ), save) == 0;
        }
        m.row[i].label = label[i];
    }
    ui_page_top(&m.top, ui_tr("HELP"), where, clock, (int)sizeof clock);
    m.say = say;
    m.back = ui_tr("BACK");
    m.back_down = 0;
    m.hints.n = 0;
    m.hints.right = "";
    if (step == STEP_READ && m.pages > 1) {
        ui_page_hint(&m.hints, "LEFT", ui_tr("Previous"));
        m.hints.hint[0].off = m.page == 0;
        ui_page_hint(&m.hints, "RIGHT", ui_tr("Next"));
        m.hints.hint[1].off = m.page >= m.pages - 1;
    } else if (step != STEP_READ) {
        ui_page_hint(&m.hints, "A", ui_tr("Choose"));
    }
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    ui_theme_pages()->manual(c, &m);
    hint = ui_page_hints_tapped(&m.hints);
    manual_input(&m, in, hint == m.hints.n - 1 ? (step == STEP_READ ? 3 : 1) : hint);
}

static void manual_reset(void)
{
    free(g_pic);
    g_pic = NULL;
    g_pic_id = -1;
    g_to = -1;
}

const EidosUiRecipe menu_recipe_manual = {
    "manual", manual_match, manual_run, manual_reset, 0
};

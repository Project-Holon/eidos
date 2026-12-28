/*
 * engine/ui/menus/cgear_help.c -- the C-Gear's help.
 */

#include "menus.h"
#include "../theme_pages.h"

/* ------------------------------------------------------------------ */
/* The C-Gear's help                                                   */
/* ------------------------------------------------------------------ */

/*
 * cghelp: the C-Gear's help (overlay 124, the game's CG_HELP,
 * src/game/ov124/cg_help.c).  The game shows it on the lower screen alone,
 * one page at a time of twelve: a mark, a title, some lines, and the touch
 * buttons PREVIOUS, NEXT and QUIT.  Here it is one card over the blurred
 * field, as the C-Gear's other apps are (the game stops the field under
 * it): the page's mark, title and lines in the game's own words
 * (a/0/0/2 member 21, 22 in Japanese: the title is message `page`, the
 * lines message `page` + 12, with the game's own line breaks), the page's
 * number, and the keys: LEFT or L turns back, RIGHT or R turns on, B
 * leaves.  Each taps the game's button (gCgHelpTouchRects: rows 168 to 192,
 * columns 0 to 88, 88 to 176 and 176 to 256), so the game turns its own
 * page and the card shows the page the game is on.
 *
 * The mark is the game's own picture of the page, from its lower screen's
 * title box (columns 14 to 50 of rows 31 to 66).  The game changes its
 * screen once a turned page's text is printed (textDirty): the card keeps
 * the page before until then, so its words and its mark change together.
 *
 * CgHelpWork: phase 0x10 (4: it takes a touch), pageIndex 0x18 (a byte),
 * textDirty 0x1C (a page is being printed).
 */
#define HELP_OVERLAY 124
#define HELP_BANK    21
#define HELP_PAGES   12
#define HELP_TOPICS  0             /* 1: several pages have one title, and a title names its topic in quotes */

static int g_help_shown = -1;      /* the page the card shows: the one the game's screen shows */
static int g_help_mark;            /* its mark has been taken from the game's screen */
static int g_help_want = -1;       /* the page a topic's jump goes to, until the game is there */
static u32 g_help_asked;

/* To any page: the game turns one on or back with its button, from the page beside it. */
static void cghelp_go(void *w, int to)
{
    if (to < 0 || to >= HELP_PAGES || to == (int)rd8(w, 0x18)) {
        return;
    }
    ((u8 *)w)[0x18] = (u8)(to > 0 ? to - 1 : 1);
    g_help_want = to;
    g_help_asked = g_menu_frame;
    tap(to > 0 ? 132 : 44, 180);
}

static int cghelp_match(void)
{
    return app_work(HELP_OVERLAY) != NULL;
}

/* The keys and the hint that was tapped (-1: none): each is the game's own touch button, taken when the game reads them. */
static void cghelp_keys(int ready, int page, int hit)
{
    const u32 edge = eidos_ui_keys_pressed();

    eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_L | BW_KEY_R | BW_KEY_A | BW_KEY_B);
    if (!ready) {
        return;
    }
    if (((edge & (BW_KEY_LEFT | BW_KEY_L)) || hit == 0) && page > 0) {
        tap(44, 180);
    } else if (((edge & (BW_KEY_RIGHT | BW_KEY_R | BW_KEY_A)) || hit == 1) && page < HELP_PAGES - 1) {
        tap(132, 180);
    } else if ((edge & BW_KEY_B) || hit == 2 || eidos_ui_right_click()) {
        tap(216, 180);
    }
}

/* The picture without the black of the game's title box round it. */
static const UiImage *mark_alone(const UiImage *im)
{
    static u8 px[36 * 35 * 4];
    static UiImage out = { 36, 35, px };
    static u16 todo[36 * 35];
    int n = 0, i;

    memcpy(px, im->rgba, sizeof px);
    for (i = 0; i < 36 * 35; i++) {
        const int x = i % 36, y = i / 36;

        if (x == 0 || y == 0 || x == 35 || y == 34) {
            todo[n++] = (u16)i;
            px[i * 4 + 3] = px[i * 4] + px[i * 4 + 1] + px[i * 4 + 2] < 60 ? 0 : 255;
        }
    }
    while (n > 0) {
        const int at = todo[--n], x = at % 36, y = at / 36;
        const int near[4] = { x > 0 ? at - 1 : -1, x < 35 ? at + 1 : -1, y > 0 ? at - 36 : -1, y < 34 ? at + 36 : -1 };

        if (px[at * 4 + 3] != 0) {
            continue;
        }
        for (i = 0; i < 4; i++) {
            u8 *p = px + near[i] * 4;

            if (near[i] >= 0 && p[3] != 0 && p[0] + p[1] + p[2] < 60) {
                p[3] = 0;
                todo[n++] = (u16)near[i];
            }
        }
    }
    return &out;
}

/* A title's topic: what it has in quotes, else the whole title. */
static void topic_name(const char *title, char *out, size_t size)
{
    static const char *const k_open[] = { "\xE2\x80\x9C", "\xE2\x80\x9E", "\xC2\xAB", "\"" };
    static const char *const k_close[] = { "\xE2\x80\x9D", "\xE2\x80\x9C", "\xC2\xBB", "\"" };
    size_t i;

    for (i = 0; i < 4; i++) {
        const char *a = strstr(title, k_open[i]), *b;

        a = a != NULL ? a + strlen(k_open[i]) : NULL;
        while (a != NULL && *a == ' ') {
            a++;
        }
        b = a != NULL ? strstr(a, k_close[i]) : NULL;
        if (b == NULL) {
            b = a != NULL ? strstr(a, "\"") : NULL;     /* (the game may close with a plain one) */
        }
        if (b != NULL && b > a) {
            while (b > a && b[-1] == ' ') {
                b--;
            }
            snprintf(out, size, "%.*s", (int)(b - a), a);
            return;
        }
    }
    snprintf(out, size, "%s", title);
}

/* The topics, where the pages have them: one title after the other the same is one.  Returns the first page of `page`'s. */
static int cghelp_topics(UiHelpPage *m, int page)
{
    static char name[UI_HELP_TOPICS][48], title[96], before[96];
    int i, first = 0;

    m->n = 0;
    before[0] = '\0';
    for (i = 0; HELP_TOPICS && i < HELP_PAGES; i++) {
        (void)ui_bank_text(2, HELP_BANK, (u32)i, title, (int)sizeof title, UI_TEXT_LINES, NULL);
        if (m->n == 0 || (strcmp(title, before) != 0 && m->n < UI_HELP_TOPICS)) {
            topic_name(title, name[m->n], sizeof name[0]);
            m->topic[m->n].label = name[m->n];
            m->topic[m->n].pages = 0;
            m->n++;
            snprintf(before, sizeof before, "%s", title);
            first = i <= page ? i : first;
        }
        m->topic[m->n - 1].pages++;
    }
    return first;
}

/* The same with topics: UP and DOWN go to the next one, a row that was pressed opens it, A turns on. */
static void cghelp_topic_keys(void *w, const UiHelpPage *m, int page, int hit)
{
    const u32 edge = eidos_ui_keys_pressed();
    int i, at = 0, to = -1;

    eidos_ui_take_keys(BW_KEY_GAME);
    if (rd32(w, 0x10) != 4 || rd32(w, 0x1C) != 0 || g_help_want >= 0) {
        return;
    }
    if ((edge & BW_KEY_B) || hit == 1 || eidos_ui_right_click()) {
        tap(216, 180);
        return;
    }
    for (i = 0; i < m->n; at += m->topic[i++].pages) {
        if ((ui_spot_hit(&m->topic[i].spot) & EIDOS_UI_CLICK) || ((edge & BW_KEY_DOWN) && i == (m->cur + 1) % m->n)
            || ((edge & BW_KEY_UP) && i == (m->cur + m->n - 1) % m->n)) {
            to = at;
        }
    }
    if ((edge & (BW_KEY_A | BW_KEY_RIGHT | BW_KEY_R)) || hit == 0 || (ui_spot_hit(&m->next) & EIDOS_UI_CLICK)) {
        to = page + 1;
    } else if ((edge & (BW_KEY_LEFT | BW_KEY_L)) || (ui_spot_hit(&m->prev) & EIDOS_UI_CLICK)) {
        to = page - 1;
    }
    if (to != page) {
        cghelp_go(w, to);
    }
}

/* The theme's page.  Returns the hint that was tapped, or -1. */
static int cghelp_page(EidosUiCtx *c, const EidosUiFrame *in, UiHelpPage *page_out, int page, const char *title, const char *body, const UiImage *mark)
{
#define m (*page_out)
    static char clock[8], lines[600], text[600];
    static u32 seen, opened;
    char *s, *e;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    ui_page_top(&m.top, ui_tr("HELP"), HELP_TOPICS ? ui_tr("C-Gear") : "", clock, (int)sizeof clock);
    if (HELP_TOPICS) {
        const int first = cghelp_topics(&m, page), was = m.cur;
        int i, at = 0;

        for (i = 0; i < m.n && at < first; i++) {
            at += m.topic[i].pages;
        }
        m.cur = i;
        m.cur_age = was != m.cur ? 0 : m.cur_age + 1u;
        m.page = page - first;
        m.n_page = m.topic[m.cur].pages;
    } else {
        m.page = page;
        m.n_page = HELP_PAGES;
    }
    m.title = title;
    snprintf(lines, sizeof lines, "%s", body);
    snprintf(text, sizeof text, "%s", body);
    for (s = text; *s != '\0'; s++) {
        *s = *s == '\n' ? ' ' : *s;
    }
    m.words = text;
    m.n_line = 0;
    for (s = lines; s != NULL && *s != '\0' && m.n_line < UI_HELP_LINES; s = e) {
        if ((e = strchr(s, '\n')) != NULL) {
            *e++ = '\0';
        }
        m.line[m.n_line++] = s;
    }
    m.mark = mark != NULL ? mark_alone(mark) : NULL;
    m.hints.n = 0;
    m.hints.right = "";
    if (HELP_TOPICS) {
        ui_page_hint(&m.hints, "A", ui_tr("Next"));
        m.hints.hint[0].off = page == HELP_PAGES - 1;
        ui_page_hint(&m.hints, "B", ui_tr("Back"));
        ui_page_hint(&m.hints, "Arrows", ui_tr("Move"));
    } else {
        ui_page_hint(&m.hints, "L", ui_tr("Previous"));
        m.hints.hint[0].off = page == 0;
        ui_page_hint(&m.hints, "R", ui_tr("Next"));
        m.hints.hint[1].off = page == HELP_PAGES - 1;
        ui_page_hint(&m.hints, "B", ui_tr("Close"));
    }
    ui_theme_pages()->help(c, &m);
    return ui_page_hints_tapped(&m.hints);
#undef m
}

static void cghelp_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "L", "Previous", "R", "Next", "B", "Close" };
    static u8 mark[36 * 35 * 4];
    static UiImage mark_im = { 36, 35, mark };
    static UiHelpPage m;
    void *w = app_work(HELP_OVERLAY);
    int cw = c->canvas->w, ch = c->canvas->h, page, show, ready, lines = 0, widest = 0, x, y, cardw, cardh, i;
    char title[96], body[600], num[24];
    const char *p;

    g_menu_frame = in->frame;
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;       /* an app: the field is not running */
    view->lower_only = 1;
    if (w == NULL) {
        return;
    }
    page = (int)rd8(w, 0x18);
    ready = rd32(w, 0x10) == 4 && rd32(w, 0x1C) == 0;
    if (g_help_want >= 0 && (page == g_help_want || g_menu_frame - g_help_asked > 60u)) {
        g_help_want = -1;
    }
    ready = ready && g_help_want < 0;
    if (ready || g_help_shown < 0) {
        g_help_shown = page;
    }
    show = g_help_shown;
    (void)ui_bank_text(2, HELP_BANK, (u32)show, title, (int)sizeof title, UI_TEXT_LINES, NULL);
    (void)ui_bank_text(2, HELP_BANK, (u32)show + HELP_PAGES, body, (int)sizeof body, UI_TEXT_LINES, NULL);
    if (ready && in->screen_rgba[1] != NULL) {
        /* the page's mark, as the game shows it now (some of them move) */
        for (i = 0; i < 35; i++) {
            memcpy(mark + (size_t)i * 36 * 4, eidos_ui_screen(in, 1) + ((size_t)(31 + i) * 256 + 14) * 4, 36 * 4);
        }
        g_help_mark = 1;
    }
    if (UI_THEME_PAGE(help)) {
        view->sharp = 1;
        i = cghelp_page(c, in, &m, show, title, body, g_help_mark ? &mark_im : NULL);
        if (HELP_TOPICS) {
            cghelp_topic_keys(w, &m, page, i);
        } else {
            cghelp_keys(ready, page, i);
        }
        return;
    }
    /* the card as wide as the game's widest line, as tall as its lines */
    for (p = body; *p != '\0';) {
        char line[160];
        int n = 0, lw;

        while (*p != '\0' && *p != '\n' && n < (int)sizeof line - 1) {
            line[n++] = *p++;
        }
        line[n] = '\0';
        if (*p == '\n') {
            p++;
        }
        lw = ui_text_w(line, UI_FONT_LARGE);
        widest = lw > widest ? lw : widest;
        lines++;
    }
    cardw = ui_clamp(widest + 22, 236, cw - c->safe_l - c->safe_r - 8);
    cardh = 44 + (lines < 5 ? 5 : lines) * 15 + 8;
    x = c->safe_l + (cw - c->safe_l - c->safe_r - cardw) / 2;
    y = c->safe_t + (ch - ui_bar_h(c) - c->safe_t - cardh) / 2;
    (void)ui_window(c, "cghelp", &x, &y, &cardw, &cardh, NULL);
    /* the page's mark on the black of the game's title box */
    ui_fill(c, x + 8, y + 5, 38, 37, UI_RAW(0x000000u), 255);
    if (g_help_mark) {
        ui_image(c, x + 9, y + 6, &mark_im, 1);
    }
    ui_text(c, x + 52, y + 7, ui_tr("HELP"), UI_CYAN, UI_INK, UI_FONT_SMALL, 1);
    ui_text(c, x + 52, y + 19, title, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
    snprintf(num, sizeof num, "%d / %d", show + 1, HELP_PAGES);
    ui_text(c, x + cardw - 10 - ui_text_w(num, UI_FONT_SMALL), y + 7, num, UI_CYAN, UI_INK, UI_FONT_SMALL, 1);
    ui_fill(c, x + 8, y + 44, cardw - 16, 1, UI_CYAN, 255);
    for (p = body, i = 0; *p != '\0'; i++) {
        char line[160];
        int n = 0;

        while (*p != '\0' && *p != '\n' && n < (int)sizeof line - 1) {
            line[n++] = *p++;
        }
        line[n] = '\0';
        if (*p == '\n') {
            p++;
        }
        ui_text(c, x + 11, y + 49 + i * 15, line, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
    }

    cghelp_keys(ready, page, menu_hint_bar(c, in, hints, 3));
}

static void cghelp_reset(void)
{
    g_help_shown = g_help_want = -1;
    g_help_mark = 0;
}

const EidosUiRecipe menu_recipe_cghelp = {
    "cghelp", cghelp_match, cghelp_run, cghelp_reset, 0
};

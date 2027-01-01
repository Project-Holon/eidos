/*
 * engine/ui/menus/mail.c -- the PC's mailbox (overlay 136, mb_seq.c).  Only
 * a theme with a page for it has one; without it the game's own screens
 * show.  The page keeps the chosen letter in sight: it is put together here
 * from the game's paper, its sentences and its picture words.
 */

#include "menus.h"
#include "../theme_pages.h"
#include "game_addr.h"

extern u32   PRINTSYS_CountControlTag(void *text) MN_WEAK;
extern u32   PRINTSYS_SearchIndex(void *text, u8 marker) MN_WEAK;
extern u32   PRINTSYS_MeasureText(void *text, u8 marker, void *font, u32 spacing) MN_WEAK;
extern void *PMSI_PARAM_GetSourceString(const void *sentence, u32 heapId) MN_WEAK;
extern void *PMSI_PARAM_ToStringWords(const void *sentence, u32 heapId, int wordCount) MN_WEAK;
extern u32   PMSI_PARAM_Validate(void *sentence, u32 allowEmpty, u32 heapId) MN_WEAK;
extern u32   PMSI_PARAM_IsDecoWord(u32 word) MN_WEAK;
extern void  STRBUF_Delete(void *buf) MN_WEAK;

#define MAIL_OVERLAY 136
/* MailBoxProc */
#define MBP_VIEW        0x08u
#define MBP_FONT        0x18u
#define MBP_PAGE        0x1Cu       /* u16 */
#define MBP_MAIL        0x1Fu       /* u8: of the letter that was opened */
#define MBP_NEXT        0x28u
/* MailBoxView */
#define MBV_PRINTER     0x1C8u
#define MBV_WORDS       0x1D8u
#define MBV_WAITS       0x1DDu      /* u8 */
#define MBV_SELECT      0x294u
#define MBV_MAILS       0x298u
#define MBV_LIST        0x2E8u      /* u8[20], 0xFF: empty */
#define MBV_COUNT       0x2FCu      /* u16 */
#define MBV_LAST_PAGE   0x2FEu      /* u16 */
#define MBV_MENU        0x310u
#define MB_SLOTS        20
#define MB_HEAP         0x66u       /* the view's, there as long as it is */
#define CURSOR_CUR      0x0Du       /* Cursor (arm9/cursor_move.c) */
/* TaskMenuWork (arm9/app_taskmenu.c) */
#define TASKMENU_CUR    0x00u
#define TASKMENU_ITEMS  0x1Cu
/* Mail (arm9/poke_tool_types.h) */
#define ML_GENDER       0x04u
#define ML_DESIGN       0x07u
#define ML_NAME         0x08u
#define ML_CLOSING      0x1Eu
#define ML_SENTENCES    0x20u
#define ML_SIZE         0x38u
#define ML_LINES        4           /* three sentences and the closing word */

/* MB_SEQ_Update's states (d_021C7DA8) */
enum { MBS_MESSAGE = 3, MBS_CONFIRM = 4, MBS_FLASH = 5, MBS_LIST = 9, MBS_OPEN = 12, MBS_OPEN_MENU = 13, MBS_MENU = 14,
       MBS_READ = 15, MBS_READ_DONE = 16, MBS_BACK = 0x18, MBS_SHUT = 0x19 };

/* the DS's own places on its lower screen */
#define MB_PREV_X   20
#define MB_NEXT_X   44
#define MB_BACK_X   244
#define MB_BUTTON_Y 180

/* The papers and the box's picture (archive 155): colours, characters and screen of the twelve designs, and the box. */
#define MAIL_CHARS   12u
#define MAIL_ITEM    137u       /* Greet Mail, the first design's item */
#define MAIL_SCREENS 24u
#define COVER_SCREEN 41u
#define COVER_CHARS  42u
#define COVER_COLORS 43u
#define COVER_X 94
#define COVER_Y 76
#define COVER_W 68
#define COVER_H 48

static void *mailbox_proc(void)
{
    void *cur = app_work(MAIL_OVERLAY) != NULL ? ui_game_proc() : NULL;

    return cur != NULL && rd32(cur, PROC_DATA) == GA_OV136_PROC_MAILBOX ? cur : NULL;
}

static int mail_match(void)
{
    if (mailbox_proc() == NULL) {
        return 0;
    }
    ui_page_want_large(UI_LARGE_MAIL);
    return UI_THEME_PAGE(mail);
}

/* ---- the letter ---- */

typedef struct LetterLine {
    UiTextPiece piece[8];
    int pieces;
    int deco[2], x[2], line[2]; /* a picture word: its number (0: none), where it stands */
} LetterLine;

static struct {
    u8 mail[ML_SIZE];           /* the letter it is made of */
    LetterLine line[ML_LINES];
    volatile int busy;          /* the game puts its words together */
    int ok, drawn;
    u8 *paper;                  /* the letter with its words, before the pictures among them */
    u32 since;                  /* the pictures started moving */
    int frame[ML_LINES][2];     /* the ones that are drawn */
    UiImage im;
} g_letter;

/* On the game's thread: the sentences in words, as PMS_DRAW_PrintElem (arm9/pms_draw.c) makes them. */
static void letter_words(void *arg)
{
    void *proc = mailbox_proc(), *p = proc != NULL ? rdp(proc, PROC_WORK) : NULL;
    int i, k;

    (void)arg;
    memset(g_letter.line, 0, sizeof g_letter.line);
    if (p != NULL && rdp(p, MBP_VIEW) != NULL && rdp(p, MBP_FONT) != NULL && PMSI_PARAM_ToStringWords != NULL) {
        for (i = 0; i < ML_LINES; i++) {
            LetterLine *l = &g_letter.line[i];
            u16 pms[4];
            void *plain, *words;
            int tags;

            if (i < 3) {
                memcpy(pms, g_letter.mail + ML_SENTENCES + 8 * i, sizeof pms);
                if (pms[0] == 0xFFFFu) {
                    continue;
                }
            } else {
                pms[0] = 6;             /* one word alone (MB_SEQ_DrawMailDetail) */
                pms[1] = 0;
                memcpy(&pms[2], g_letter.mail + ML_CLOSING, 2);
                pms[3] = 0;
                if (pms[2] == 0) {
                    continue;
                }
            }
            (void)PMSI_PARAM_Validate(pms, 1, MB_HEAP);
            plain = PMSI_PARAM_GetSourceString(pms, MB_HEAP);
            tags = plain != NULL ? (int)PRINTSYS_CountControlTag(plain) : 0;
            tags = tags > 2 ? 2 : tags;
            words = PMSI_PARAM_ToStringWords(pms, MB_HEAP, tags);
            for (k = 0; k < tags && words != NULL; k++) {
                if (PMSI_PARAM_IsDecoWord(pms[2 + k])) {
                    l->deco[k] = pms[2 + k] & 0x7FF;
                    l->x[k] = (int)PRINTSYS_MeasureText(words, (u8)k, rdp(p, MBP_FONT), 0);
                    l->line[k] = (int)PRINTSYS_SearchIndex(words, (u8)k);
                }
            }
            if (words != NULL) {
                l->pieces = ui_strbuf_pieces(words, l->piece, 8);
                STRBUF_Delete(words);
            }
            if (plain != NULL) {
                STRBUF_Delete(plain);
            }
        }
    }
    g_letter.ok = 1;
    g_letter.busy = 0;
}

/* The DS's windows on the paper (g_7A20, rows 27 to 31). */
static const s16 k_letter_at[ML_LINES + 1][2] = { { 24, 24 }, { 24, 64 }, { 24, 104 }, { 64, 152 }, { 168, 154 } };

static const UiSheet k_deco = { "a/0/4/3", 44, 1, 32, 38 };

static void letter_canvas(EidosUiCtx *c, EidosUiCanvas *cv)
{
    memset(cv, 0, sizeof *cv);
    cv->w = UI_LETTER_W;
    cv->h = UI_LETTER_H;
    cv->k = 1;
    cv->sub = 1;
    cv->rgba = (u8 *)g_letter.im.rgba;
    memset(c, 0, sizeof *c);
    c->canvas = cv;
    c->clip.w = cv->w;
    c->clip.h = cv->h;
    c->bar_top = -1;
}

/* The pictures among the words, which move: drawn again when one of them shows its next frame. */
static void letter_pictures(void)
{
    const u32 age = g_menu_frame - g_letter.since;
    EidosUiCanvas cv;
    EidosUiCtx c;
    int i, k, ox, oy, moved = 0;

    if (g_letter.im.rgba == NULL || g_letter.paper == NULL) {
        return;
    }
    for (i = 0; i < ML_LINES; i++) {
        for (k = 0; k < 2; k++) {
            const int deco = g_letter.line[i].deco[k], f = deco != 0 ? ui_cell_frame(&k_deco, deco - 1, age) : -1;

            moved |= f != g_letter.frame[i][k];
            g_letter.frame[i][k] = f;
        }
    }
    if (!moved) {
        return;
    }
    memcpy((void *)g_letter.im.rgba, g_letter.paper, (size_t)UI_LETTER_W * UI_LETTER_H * 4u);
    letter_canvas(&c, &cv);
    for (i = 0; i < ML_LINES; i++) {
        const LetterLine *l = &g_letter.line[i];

        for (k = 0; k < 2; k++) {
            const UiImage *im = l->deco[k] != 0 ? ui_cell_picture(&k_deco, l->deco[k] - 1, g_letter.frame[i][k], 4096, &ox, &oy) : NULL;

            if (im != NULL) {
                ui_image(&c, k_letter_at[i][0] + l->x[k] + ox, k_letter_at[i][1] + 16 * l->line[k] + oy, im, 1);
            }
        }
    }
}

static void letter_draw(void)
{
    const u32 design = g_letter.mail[ML_DESIGN];
    EidosUiCanvas cv;
    EidosUiCtx c;
    char name[40];
    u8 *pal;
    u32 ps = 0, ink = 0x404040u, shade = 0xC0C0C0u;
    int i, k;

    free((void *)g_letter.im.rgba);
    g_letter.im = ui_arc_screen(UI_ARC_MAIL, MAIL_CHARS + design, MAIL_SCREENS + design, design, UI_LETTER_W, UI_LETTER_H);
    g_letter.drawn = 1;
    if (g_letter.im.rgba == NULL) {
        return;
    }
    /* the letters' colours: 1 and 2 of the palette's second row */
    pal = ui_arc_member_unpacked(UI_ARC_MAIL, design, &ps);
    if (pal != NULL && ps >= 0x28u + 0x20u + 6u) {
        const u16 a = rd16(pal, 0x28u + 0x22u), b = rd16(pal, 0x28u + 0x24u);

        ink = (u32)(a & 31) * 255 / 31 << 16 | (u32)(a >> 5 & 31) * 255 / 31 << 8 | (u32)(a >> 10 & 31) * 255 / 31;
        shade = (u32)(b & 31) * 255 / 31 << 16 | (u32)(b >> 5 & 31) * 255 / 31 << 8 | (u32)(b >> 10 & 31) * 255 / 31;
    }
    free(pal);
    letter_canvas(&c, &cv);
    for (i = 0; i < ML_LINES; i++) {
        const LetterLine *l = &g_letter.line[i];
        int x = k_letter_at[i][0];

        for (k = 0; k < l->pieces; k++) {
            const UiTextPiece *p = &l->piece[k];

            if (k > 0 && p->line != l->piece[k - 1].line) {
                x = k_letter_at[i][0];
            }
            x += p->gap;
            ui_text(&c, x, k_letter_at[i][1] + 16 * p->line, p->s, UI_RAW(ink), UI_RAW(shade), UI_FONT_LARGE, 1);
            x += ui_text_w(p->s, UI_FONT_LARGE);
        }
    }
    (void)ui_utf8((const u16 *)(const void *)(g_letter.mail + ML_NAME), 8, name, (int)sizeof name, 0);
    ui_text(&c, k_letter_at[ML_LINES][0], k_letter_at[ML_LINES][1], name, UI_RAW(ink), UI_RAW(shade), UI_FONT_LARGE, 1);
    g_letter.since = g_menu_frame;
    memset(g_letter.frame, 0xFF, sizeof g_letter.frame);
    if (g_letter.paper != NULL || (g_letter.paper = (u8 *)malloc((size_t)UI_LETTER_W * UI_LETTER_H * 4u)) != NULL) {
        memcpy(g_letter.paper, g_letter.im.rgba, (size_t)UI_LETTER_W * UI_LETTER_H * 4u);
    }
}

/* The letter's picture; the one before stays in sight until its words are there. */
static const UiImage *letter_picture(const u8 *mail)
{
    if (!g_letter.busy && memcmp(g_letter.mail, mail, ML_SIZE) != 0) {
        memcpy(g_letter.mail, mail, ML_SIZE);
        g_letter.ok = g_letter.drawn = 0;
        g_letter.busy = 1;
        if (!eidos_ui_game_call(letter_words, NULL)) {
            g_letter.busy = 0;
            g_letter.mail[ML_DESIGN] = 0xFF;        /* asked again */
        }
    }
    if (!g_letter.busy && g_letter.ok && !g_letter.drawn) {
        letter_draw();
    }
    if (!g_letter.busy && g_letter.drawn) {
        letter_pictures();
    }
    return g_letter.im.rgba != NULL ? &g_letter.im : NULL;
}

/* A design's empty paper, kept. */
static const UiImage *mail_paper(u32 design)
{
    static UiImage im[MAIL_CHARS];
    static u8 tried[MAIL_CHARS];

    if (design >= MAIL_CHARS) {
        return NULL;
    }
    if (!tried[design]) {
        tried[design] = 1;
        im[design] = ui_arc_screen(UI_ARC_MAIL, MAIL_CHARS + design, MAIL_SCREENS + design, design, UI_LETTER_W, UI_LETTER_H);
    }
    return im[design].rgba != NULL ? &im[design] : NULL;
}

static const UiImage *mail_cover(void)
{
    static UiImage im;
    static int tried;

    if (!tried) {
        UiImage whole = ui_arc_screen(UI_ARC_MAIL, COVER_CHARS, COVER_SCREEN, COVER_COLORS, UI_LETTER_W, UI_LETTER_H);
        u8 *px = whole.rgba != NULL ? malloc((size_t)COVER_W * COVER_H * 4u) : NULL;
        int y;

        tried = 1;
        for (y = 0; px != NULL && y < COVER_H; y++) {
            memcpy(px + (size_t)y * COVER_W * 4u, whole.rgba + ((size_t)(y + COVER_Y) * UI_LETTER_W + COVER_X) * 4u, COVER_W * 4u);
        }
        free((void *)whole.rgba);
        im.w = COVER_W;
        im.h = COVER_H;
        im.rgba = px;
    }
    return im.rgba != NULL ? &im : NULL;
}

/* ---- the page ---- */

/* The game's cursor walks two columns; where the page has one, a step down
 * is one to the right, or one down and one to the left. */
static struct { u32 key[8]; int n, wait; } g_mail_walk;

static void mail_walk_to(int from, int to)
{
    int k;

    g_mail_walk.n = 0;
    while (from != to && g_mail_walk.n < 7) {
        if (from / 2 != to / 2) {
            k = to > from ? 2 : -2;
        } else {
            k = to > from ? 1 : -1;
        }
        g_mail_walk.key[g_mail_walk.n++] = k == 2 ? BW_KEY_DOWN : k == -2 ? BW_KEY_UP : k == 1 ? BW_KEY_RIGHT : BW_KEY_LEFT;
        from += k;
    }
    g_mail_walk.wait = 0;
}

static void mail_walk(void)
{
    if (g_mail_walk.n > 0 && --g_mail_walk.wait <= 0) {
        eidos_ui_press(g_mail_walk.key[0], 1);
        memmove(g_mail_walk.key, g_mail_walk.key + 1, sizeof g_mail_walk.key - sizeof g_mail_walk.key[0]);
        g_mail_walk.n--;
        g_mail_walk.wait = 3;
    }
}

static int mail_step(int state, const u8 *p, int step)
{
    const int next = (int)rd32(p, MBP_NEXT);

    switch (state) {
    case MBS_LIST:
        return UI_MAIL_LIST;
    case MBS_BACK:
        return next == MBS_READ_DONE ? UI_MAIL_READ : UI_MAIL_LIST;
    case MBS_OPEN:
    case MBS_OPEN_MENU:
    case MBS_MENU:
        return UI_MAIL_MENU;
    case MBS_MESSAGE:
        return next == MBS_OPEN_MENU ? UI_MAIL_MENU : UI_MAIL_SAY;
    case MBS_CONFIRM:
        return UI_MAIL_ASK;
    case MBS_READ:
        return UI_MAIL_READ;
    default:
        return step;            /* a flash, a fade: as it was */
    }
}

/* The menu of the game's own, its rows and its cursor. */
static void mail_answers(UiAnswers *a, const u8 *menu)
{
    static char text[UI_ANSWERS_MAX][48];
    const u8 *items = menu != NULL ? rdp(menu, TASKMENU_ITEMS) : NULL;
    int i, n = items != NULL ? ui_taskmenu_count(menu) : 0;

    if (n != a->n) {
        memset(a->spot, 0, sizeof a->spot);
    }
    a->n = a->total = n;
    a->first = 0;
    a->cur = n > 0 ? (int)rd8(menu, TASKMENU_CUR) : -1;
    a->longest = "";
    for (i = 0; i < n; i++) {
        const void *sb = rdp(items, 0x0Cu * (u32)i);

        text[i][0] = '\0';
        (void)ui_strbuf_utf8(sb, text[i], (int)sizeof text[i], 0);
        a->label[i] = text[i];
        a->icon[i] = NULL;
        if (ui_spot_hit(&a->spot[i]) & EIDOS_UI_HOVER) {
            a->cur = i;
        }
    }
}

static void mail_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiMailPage m;
    static char clock[8], right[16], names[UI_MAIL_ROWS][40], from[64], title[64], said[300];
    static u32 seen, opened, last, since;
    static int was;
    const u32 edge = eidos_ui_keys_seen(&last);
    void *proc = mailbox_proc();
    const u8 *p = proc != NULL ? rdp(proc, PROC_WORK) : NULL, *v = p != NULL ? rdp(p, MBP_VIEW) : NULL;
    const u8 *menu = NULL, *mail;
    int i, state, index, hint, to;
    u32 taken;

    view->blur = 1;
    view->sharp = 1;
    if (v == NULL) {
        eidos_ui_hold_canvas();         /* it is being set up, or taken down */
        return;
    }
    if (in->frame - seen > 2u) {
        const int column = m.column, across = m.across;

        memset(&m, 0, sizeof m);
        m.column = column;
        m.across = across;
        opened = since = in->frame;
        was = -1;
        g_mail_walk.n = 0;
    }
    seen = g_menu_frame = in->frame;
    state = (int)rd32(proc, PROC_SUBSEQ);
    m.step = mail_step(state, p, m.step);
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    m.count = rd16(v, MBV_COUNT);
    m.page = rd16(p, MBP_PAGE);
    m.pages = rd16(v, MBV_LAST_PAGE) + 1;
    snprintf(right, sizeof right, "%d/%d", m.count, MB_SLOTS);
    ui_page_top(&m.top, ui_game_text(2, 59, 0), right, clock, (int)sizeof clock);
    m.cur = rdp(v, MBV_SELECT) != NULL ? rd8(rdp(v, MBV_SELECT), CURSOR_CUR) : 0;
    if (m.cur >= UI_MAIL_ROWS) {
        m.cur = 0;
    }
    if (m.cur + UI_MAIL_ROWS * m.page != was) {
        was = m.cur + UI_MAIL_ROWS * m.page;
        since = in->frame;
    }
    m.cur_age = in->frame - since;
    for (i = 0; i < UI_MAIL_ROWS; i++) {
        const int at = m.page * UI_MAIL_ROWS + i;

        index = at < MB_SLOTS ? (int)rd8(v, MBV_LIST + (u32)at) : 0xFF;
        mail = index < MB_SLOTS ? rdp(v, MBV_MAILS + 4u * (u32)index) : NULL;
        names[i][0] = '\0';
        if (mail != NULL) {
            (void)ui_utf8((const u16 *)(const void *)(mail + ML_NAME), 8, names[i], (int)sizeof names[i], 0);
        }
        m.row[i].there = mail != NULL;
        m.row[i].girl = mail != NULL && rd8(mail, ML_GENDER) != 0;
        m.row[i].name = names[i];
        m.row[i].paper = mail != NULL ? mail_paper(rd8(mail, ML_DESIGN)) : NULL;
        m.row[i].hover = m.step == UI_MAIL_LIST && (ui_spot_hit(&m.row[i].spot) & EIDOS_UI_HOVER) != 0;
    }
    /* the letter: the opened one, else the one the cursor is on */
    index = m.step == UI_MAIL_LIST ? rd8(v, MBV_LIST + (u32)(m.page * UI_MAIL_ROWS + m.cur)) : rd8(p, MBP_MAIL);
    mail = index < MB_SLOTS ? rdp(v, MBV_MAILS + 4u * (u32)index) : NULL;
    if (mail != NULL && rd8(mail, ML_DESIGN) >= MAIL_CHARS) {
        mail = NULL;            /* it was erased just now */
    }
    m.letter = mail != NULL ? letter_picture(mail) : NULL;
    m.cover = mail_cover();
    m.who = "";
    from[0] = title[0] = '\0';
    if (mail != NULL) {
        static char who[40];

        (void)ui_utf8((const u16 *)(const void *)(mail + ML_NAME), 8, who, (int)sizeof who, 0);
        m.who = who;
        snprintf(from, sizeof from, ui_trf("From %s"), who);
        snprintf(title, sizeof title, ui_trf("%s's Mail"), who);
    }
    m.design = mail != NULL ? ui_item_name(MAIL_ITEM + rd8(mail, ML_DESIGN)) : "";
    m.from = from;
    m.title = title;
    said[0] = '\0';
    m.more = 0;
    if (m.step == UI_MAIL_MENU || m.step == UI_MAIL_SAY || m.step == UI_MAIL_ASK) {
        (void)ui_strbuf_page(rdp(v, MBV_WORDS), state == MBS_MESSAGE ? rdp(v, MBV_PRINTER) : NULL, said, (int)sizeof said, 0);
        m.more = m.step == UI_MAIL_SAY && rd8(v, MBV_WAITS) != 0;
    }
    m.said = said;
    if (state == MBS_MENU || state == MBS_CONFIRM) {
        menu = rdp(v, MBV_MENU);
    }
    if (menu != NULL || m.step != UI_MAIL_MENU) {
        mail_answers(&m.ask, menu);     /* (while the menu flashes and closes it stays as it was) */
    }
    m.hints.n = 0;
    m.hints.right = "";
    if (m.step == UI_MAIL_READ) {
        ui_page_hint(&m.hints, "B", ui_tr("Close"));
    } else if (m.step == UI_MAIL_SAY) {
        if (m.more) {
            ui_page_hint(&m.hints, "A", ui_tr("Next"));
        }
    } else {
        ui_page_hint(&m.hints, "A", ui_tr("Choose"));
        ui_page_hint(&m.hints, "B", ui_tr("Back"));
    }
    ui_theme_pages()->mail(c, &m);

    /* ---- the keys and the pointer ---- */
    hint = ui_page_hints_input(&m.hints);
    taken = 0;
    if (m.column && m.step == UI_MAIL_LIST) {
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | (m.column == 2 ? BW_KEY_L | BW_KEY_R : 0u));
        taken = eidos_ui_keys_pressed();
    }
    if (hint >= 0) {
        return;
    }
    if (state == MBS_LIST) {
        const u32 before = m.column == 2 ? BW_KEY_L : BW_KEY_LEFT, after = m.column == 2 ? BW_KEY_R : BW_KEY_RIGHT;

        to = m.cur;
        if (g_mail_walk.n == 0) {
            if (m.column == 2) {
                to += (taken & BW_KEY_RIGHT) ? 1 : (taken & BW_KEY_LEFT) ? -1 : 0;
                to += (taken & BW_KEY_DOWN) && to < 5 ? 5 : (taken & BW_KEY_UP) && to >= 5 ? -5 : 0;
            } else {
                to += (taken & BW_KEY_DOWN) ? 1 : (taken & BW_KEY_UP) ? -1 : 0;
            }
            to -= m.column ? eidos_ui_wheel(ui_spot_box(&m.list)) : 0;
            to = ui_clamp(to, 0, UI_MAIL_ROWS - 1);
            if (to != m.cur) {
                mail_walk_to(m.cur, to);
            }
        }
        mail_walk();
        if (((taken & before) || (ui_spot_hit(&m.prev) & EIDOS_UI_CLICK)) && m.page > 0) {
            tap(MB_PREV_X, MB_BUTTON_Y);
        } else if (((taken & after) || (ui_spot_hit(&m.next) & EIDOS_UI_CLICK)) && m.page + 1 < m.pages) {
            tap(MB_NEXT_X, MB_BUTTON_Y);
        }
        for (i = 0; i < UI_MAIL_ROWS; i++) {
            if (m.row[i].there && (ui_spot_hit(&m.row[i].spot) & EIDOS_UI_CLICK)) {
                tap(i & 1 ? 190 : 64, 16 + 32 * (i / 2));
            }
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    if (menu != NULL) {
        for (i = 0; i < m.ask.n; i++) {
            if (ui_spot_hit(&m.ask.spot[i]) & EIDOS_UI_CLICK) {
                ui_taskmenu_tap(menu, i);
                return;
            }
        }
        if (m.across && (edge & (BW_KEY_LEFT | BW_KEY_RIGHT))) {
            eidos_ui_press((edge & BW_KEY_LEFT) ? BW_KEY_UP : BW_KEY_DOWN, 2);
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    if ((m.step == UI_MAIL_READ || m.more) && (in->mouse.pressed || eidos_ui_right_click())) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

const EidosUiRecipe menu_recipe_mail = {
    "mail", mail_match, mail_run, NULL, 0
};

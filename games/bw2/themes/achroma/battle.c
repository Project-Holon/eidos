/*
 * games/bw2/themes/achroma/battle.c -- a battle: one black bar at the foot
 * says things, always in the same place; what can be done stands on a sheet
 * in the corner, which only changes its size from one choice to the next and
 * sinks behind the bar when there is nothing to choose.
 *
 * The foot part is written for rows that end at 360: `low` is the row of
 * the canvas that its row 0 stands on (the key hints' bar comes after 360).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "battle.h"
#include "ui_lang.h"

#define FOOT 360
#define BAR_X 168.0f            /* the bar's left end on the foot, beside your own plate */
#define BAR_Y 320.0f
#define SLIM_Y 334.0f           /* two or three a side: as low as it goes, so that those in front keep their feet */
#define SAY_X 194.0f
#define GONE_Y 324.0f           /* the sheet's top when it is behind the bar */
#define ROW_STEP 22
#define SLIDE 8.0f              /* frames from one size to the next */
#define LETTERS_RIGHT 632.0f    /* of 640: no word goes further */

/* The sheet's paper in a battle: Black 2's is blue-black here. */
static const AcPaper k_paper_dark = {
    { 0x303840u, 0x283038u, 0x202830u }, { 0x283038u, 0x202830u, 0x182028u }, 0x687078u, 0xF8F8F8u, 0x101010u,
    { 0xA0A0A0u, 0x101010u, 0x808080u, 0x303030u, 0x202020u, 0x404040u, 0x202020u, 0x404040u },
};

typedef struct Page {
    EidosUiCtx *c;
    UiBattle *m;
    const AcPaper *paper;
    int light;                  /* the black side is light */
    int low;                    /* the canvas row of the foot part's row 0 */
    float dx;                   /* what hangs on the right edge stands this much further right */
    float bar_y;                /* the bar's top: the sheet goes behind it */
    AcSheet sheet;              /* as it stands now */
    u32 rgb;                    /* the sheet's colour, the chosen row's */
} Page;

/* ---- the sheet's way from one size to the next ---- */

typedef struct Size {
    float x, y, foot;
} Size;

static struct {
    Size now, from;
    int state;
    u32 since, frame;
} g_sheet = { { 0, GONE_Y, BAR_Y }, { 0, GONE_Y, BAR_Y }, -1, 0, 0 };

static float mix(float a, float b, float t)
{
    return a + (b - a) * t;
}

/* The sheet on its way to `to`; the state that comes from none grows up at its own place. */
static Size sheet_size(const UiBattle *m, Size to, int none)
{
    float t;

    if (m->in.frame - g_sheet.frame > 30u) {
        g_sheet.now.y = GONE_Y;
        g_sheet.state = -1;
    }
    g_sheet.frame = m->in.frame;
    if (g_sheet.state != m->state) {
        if (g_sheet.now.y >= GONE_Y - 1.0f) {
            g_sheet.now.x = to.x;
            g_sheet.now.foot = to.foot;
        }
        g_sheet.from = g_sheet.now;
        g_sheet.state = m->state;
        g_sheet.since = m->in.frame;
    }
    if (none) {
        to.x = g_sheet.from.x;
        to.y = GONE_Y;
        to.foot = BAR_Y;
    }
    t = 1.0f - fminf((float)(m->in.frame - g_sheet.since + 1u) / SLIDE, 1.0f);
    t = 1.0f - t * t * t;
    g_sheet.now.x = mix(g_sheet.from.x, to.x, t);
    g_sheet.now.y = mix(g_sheet.from.y, to.y, t);
    g_sheet.now.foot = mix(g_sheet.from.foot, to.foot, t);
    return g_sheet.now;
}

/* ---- text ---- */

#define LINES 4
typedef struct Lines {
    int n;
    char text[LINES][200];
} Lines;

/* Whole words in lines of `room` dots; 0: it needs more than `most` lines (the rest is left away). */
static int wrap(const EidosUiCtx *c, const char *s, float room, int thirds, int most, Lines *out)
{
    out->n = 1;
    out->text[0][0] = '\0';
    while (*s != '\0') {
        char *line = out->text[out->n - 1], tried[200];
        const size_t n = strcspn(s, " \n"), had = strlen(line);

        if (n > 0) {
            snprintf(tried, sizeof tried, "%s%s%.*s", line, had > 0 ? " " : "", (int)n, s);
            if (had > 0 && fx_text_w(c, tried, UI_FONT_LARGE, thirds) > room) {
                if (out->n == most) {
                    return 0;
                }
                line = out->text[out->n++];
                snprintf(line, sizeof out->text[0], "%.*s", (int)n, s);
            } else {
                snprintf(line, sizeof out->text[0], "%s", tried);
            }
        }
        s += n;
        s += *s != '\0';
    }
    return 1;
}

/* A line of the bar at the size of the choices. */
static void bar_line(const Page *p, float x, float y, const char *s, u32 rgb)
{
    ac_text(p->c, x, y, s, rgb, p->light, UI_FONT_LARGE, 4);
}

/* What is told of a thing, broken for its room, in the middle of the bar's height: three lines at most. */
static void bar_about(const Page *p, float x, float right, const char *s)
{
    Lines l;
    int i;

    (void)wrap(p->c, s, right - x, 3, 3, &l);
    for (i = 0; i < l.n; i++) {
        const float y = l.n == 1 ? 334.0f : l.n == 2 ? 327.0f + 14.0f * (float)i : 323.0f + 11.0f * (float)i;

        ac_text(p->c, x, y, l.text[i], AC_WHITE, p->light, UI_FONT_LARGE, 3);
    }
}

/* The interface's own words: one line in the middle, or two; smaller where that is not enough. */
static void bar_words(const Page *p, const char *s)
{
    Lines l;

    if (!wrap(p->c, s, LETTERS_RIGHT + p->dx - SAY_X, 4, 2, &l)) {
        bar_about(p, SAY_X, LETTERS_RIGHT + p->dx, s);
        return;
    }
    bar_line(p, SAY_X, l.n == 1 ? 331.0f : 323.0f, l.text[0], AC_WHITE);
    if (l.n == 2) {
        bar_line(p, SAY_X, 340.0f, l.text[1], AC_WHITE);
    }
}

/* ---- the bar ---- */

/* The colour of a message that tells how a hit did (UiBattleSay.matchup). */
static u32 matchup_rgb(int matchup, int light)
{
    static const u32 on_dark[6] = { 0xE8DCC0u, 0xD9485Au, 0xFFB3C1u, 0, 0x7FD98Cu, 0x7DB3FFu };
    static const u32 on_light[6] = { 0xBD973Du, 0x861523u, 0xFF0D4Fu, 0, 0x2CAE3Fu, 0x0061E9u };

    return matchup < 0 || matchup > 5 || matchup == 3 ? 0 : (light ? on_light : on_dark)[matchup];
}

/* A type's colour as the ink of a move's name: strong enough for the paper it is on. */
static u32 move_ink(u32 type, int light)
{
    float part = light ? 0.1f : 0.2f;
    u32 ink = type;

    for (; part <= 0.6f; part += 0.1f) {
        u32 grey;

        ink = ac_mix(type, light ? 0u : 0xFFFFFFu, part);
        grey = (ink >> 16 & 0xFFu) * 3u + (ink >> 8 & 0xFFu) * 6u + (ink & 0xFFu);
        if (light ? grey < 1300u : grey > 1100u) {
            break;
        }
    }
    return ink;
}

/* The game's own words, as it prints them. */
static void bar_letters(const Page *p)
{
    static const float line_y[2] = { 323.0f, 340.0f };
    const UiBattleSay *say = &p->m->say;
    const u32 told = matchup_rgb(say->matchup, p->light);
    const u32 ink = told != 0 ? told : p->light ? AC_INK : AC_WHITE, shadow = p->light ? 0xB8B8B0u : AC_BLACK;
    int i;

    for (i = 0; i < say->lines && i < 2; i++) {
        fx_letters(p->c, say->letters, i, SAY_X, line_y[i], ink, shadow, 4, NULL, NULL);
        if (say->move_type >= 0 && say->move_line == i && say->move_w > 0) {
            /* the move it names, in its type's colour */
            const float dot = fx_dot(p->c, 4), x = SAY_X + (float)say->move_x * dot;
            const u32 type = btl_type_rgb(say->move_type);
            EidosUiRect clip;

            ui_push(p->c, 0, 0, &clip);
            ui_clip(p->c, (int)x, (int)line_y[i] - 2, (int)((float)say->move_w * dot) + 2, 24);
            fx_letters(p->c, say->letters, i, SAY_X, line_y[i], move_ink(type, p->light), shadow, 4, NULL, NULL);
            ui_pop(p->c, 0, 0, &clip);
        }
    }
    if (say->wait) {
        const FxPoint arrow[3] = { { 622.0f + p->dx, 347.0f }, { 634.0f + p->dx, 347.0f }, { 628.0f + p->dx, 354.0f } };

        ac_shape(p->c, arrow, 3, p->light ? AC_INK : AC_WHITE, p->light ? AC_INK : AC_WHITE, 255, 0);
    }
}

/* Everything about a move at once. */
static void bar_move(const Page *p)
{
    static const char *const kind[3] = { "kind-physical", "kind-special", "kind-status" };
    const UiBattleInfo *i = &p->m->info;
    const char *accuracy = ui_tr("Accuracy");
    char t[16];

    if (i->name[0] == '\0') {
        bar_words(p, p->m->say.words);
        return;
    }
    if (fx_text_w(p->c, accuracy, UI_FONT_LARGE, 3) + fx_text_w(p->c, "100", UI_FONT_LARGE, 3) > 302.0f - 232.0f - 4.0f) {
        accuracy = ui_tr("ACC.");       /* "Genauigkeit" leaves no room for its number */
    }
    snprintf(t, sizeof t, "type-%d", i->type);
    btl_picture(p->c, t, 192, 324);
    btl_picture(p->c, kind[i->category >= 0 && i->category < 3 ? i->category : 2], 192, 341);
    ac_text(p->c, 232.0f, 325.0f, ui_tr("Power"), 0xB8C0C8u, p->light, UI_FONT_LARGE, 3);
    ac_text(p->c, 232.0f, 342.0f, accuracy, 0xB8C0C8u, p->light, UI_FONT_LARGE, 3);
    snprintf(t, sizeof t, i->power >= 0 ? "%d" : "---", i->power);
    ac_text(p->c, 302.0f - fx_text_w(p->c, t, UI_FONT_LARGE, 3), 325.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    snprintf(t, sizeof t, i->accuracy >= 0 ? "%d" : "---", i->accuracy);
    ac_text(p->c, 302.0f - fx_text_w(p->c, t, UI_FONT_LARGE, 3), 342.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    bar_about(p, 314.0f, LETTERS_RIGHT + p->dx, i->about);
}

static void picture_mid(EidosUiCtx *c, const UiImage *im, float x, float mid)
{
    if (im != NULL) {
        fx_image(c, x, (float)(int)(mid - (float)im->h / 2.0f), im, 3, 255, 0, 0);
    }
}

static void bar_item(const Page *p)
{
    const UiBattleInfo *i = &p->m->info;

    if (i->name[0] == '\0') {
        bar_words(p, p->m->say.words);
        return;
    }
    picture_mid(p->c, i->icon, SAY_X - 2.0f, 341.0f);
    if (i->about[0] != '\0') {
        bar_about(p, SAY_X + 34.0f, LETTERS_RIGHT + p->dx, i->about);
    } else {
        bar_line(p, SAY_X + 34.0f, 331.0f, i->name, AC_WHITE);
    }
}

/* The Pokemon the menu is for. */
static void bar_mon(const Page *p)
{
    const UiPageMon *w = p->m->chosen >= 0 && p->m->chosen < 6 ? &p->m->mon[p->m->chosen] : NULL;
    char t[24];
    float x;

    if (w == NULL || w->species == 0) {
        return;
    }
    if (w->icon != NULL) {
        fx_image(p->c, SAY_X - 4.0f, 325.0f, w->icon, 3, 255, 0, 0);
    }
    x = ac_text(p->c, SAY_X + 32.0f, 325.0f, w->name, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    if (w->egg) {
        return;
    }
    if (w->gender < 2) {
        btl_picture(p->c, w->gender == 0 ? "sex-male" : "sex-female", (int)x + 5, 323);
        x += 9.0f;
    }
    snprintf(t, sizeof t, ui_tr("Lv.%d"), w->level);
    ac_text(p->c, fmaxf(x + 8.0f, SAY_X + 84.0f), 326.0f, t, AC_WHITE, p->light, UI_FONT_MEDIUM, 3);
    btl_hp_bar(p->c, (int)SAY_X + 32, 345, 44, w->hp, w->maxhp, p->m->in.look);
    snprintf(t, sizeof t, "%d/%d", w->hp, w->maxhp);
    ac_text(p->c, SAY_X + 84.0f, 341.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
}

/* The same in a narrow window: the figures on one line, what the Ability does on two. */
static void bar_facts_narrow(const Page *p, const UiPageMon *w)
{
    const UiBattle *m = p->m;
    const float left = SAY_X + 28.0f;
    float x;
    char t[40];
    Lines l;
    int i;

    if (w->icon != NULL) {
        fx_image(p->c, SAY_X - 6.0f, 325.0f, w->icon, 3, 255, 0, 0);
    }
    snprintf(t, sizeof t, ui_tr("Lv.%d"), w->level);
    x = ac_text(p->c, left, 324.0f, t, AC_WHITE, p->light, UI_FONT_MEDIUM, 3);
    snprintf(t, sizeof t, "%d/%d", w->hp, w->maxhp);
    x = ac_text(p->c, x + 5.0f, 323.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3) + 5.0f;
    for (i = 0; i < 2; i++) {
        if (m->type[i] != UI_NO_VALUE) {
            ac_type(p->c, x, 323.0f, m->type[i]);
            x += 35.0f;
        }
    }
    ac_text(p->c, x + 2.0f, 323.0f, m->mon_ability, 0xF8D030u, p->light, UI_FONT_LARGE, 3);
    (void)wrap(p->c, m->mon_ability_text, LETTERS_RIGHT + p->dx - left, 3, 2, &l);
    for (i = 0; i < l.n; i++) {
        ac_text(p->c, left, 335.0f + 11.0f * (float)i, l.text[i], AC_WHITE, p->light, UI_FONT_LARGE, 3);
    }
}

/* One of the party's own page: its types, its Ability and what it holds stand beside it. */
static void bar_facts(const Page *p)
{
    const UiBattle *m = p->m;
    const float right = LETTERS_RIGHT + p->dx;
    float x = SAY_X + 150.0f;
    int i;

    if (p->m->refusal[0] != '\0') {
        bar_words(p, p->m->refusal);
    } else if (p->m->info.name[0] != '\0') {
        bar_move(p);
    } else if (m->mon_ability[0] != '\0' && m->chosen >= 0 && m->chosen < 6
               && SAY_X + 150.0f + fx_text_w(p->c, m->mon_ability_text, UI_FONT_LARGE, 3) > right) {
        bar_facts_narrow(p, &m->mon[m->chosen]);
    } else {
        bar_mon(p);
        for (i = 0; i < 2; i++) {
            if (m->type[i] != UI_NO_VALUE) {
                ac_type(p->c, x, 325.0f, m->type[i]);
                x += 36.0f;
            }
        }
        if (m->mon_ability[0] != '\0') {
            x = ac_text(p->c, x + 4.0f, 325.0f, m->mon_ability, 0xF8D030u, p->light, UI_FONT_LARGE, 3);
            ac_text(p->c, SAY_X + 150.0f, 341.0f, m->mon_ability_text, AC_WHITE, p->light, UI_FONT_LARGE, 3);
        }
        if (m->held[0] != '\0' && right - fx_text_w(p->c, m->held, UI_FONT_LARGE, 3) > x + 8.0f) {
            ac_text(p->c, right - fx_text_w(p->c, m->held, UI_FONT_LARGE, 3), 325.0f, m->held, AC_WHITE, p->light, UI_FONT_LARGE, 3);
        }
    }
}

/* The party stands before the bar: its words have the corner that is left. */
static void bar_party(const Page *p)
{
    Lines l;
    int i;

    (void)wrap(p->c, p->m->say.words, p->sheet.x - SAY_X - 2.0f, 3, 3, &l);
    for (i = 0; i < l.n; i++) {
        ac_text(p->c, SAY_X - 4.0f, (l.n == 1 ? 334.0f : l.n == 2 ? 327.0f : 323.0f) + (l.n == 3 ? 11.0f : 14.0f) * (float)i, l.text[i],
                AC_WHITE, p->light, UI_FONT_LARGE, 3);
    }
}

static int is_slim(const UiBattle *m)
{
    return m->form != UI_BTL_SINGLE && m->form != UI_BTL_ROTATION && (m->state == UI_BTL_COMMAND || (m->state == UI_BTL_TARGET && m->n_row == 0));
}

static void draw_bar(const Page *p)
{
    AcSheet s = { 0 };

    s.x = p->bar_y == SLIM_Y ? -90.0f : BAR_X;
    s.y = p->bar_y;
    s.foot = FOOT;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(p->c, &s, &ac_paper);
    if (p->bar_y == SLIM_Y) {
        bar_line(p, 16.0f, SLIM_Y + 6.0f, p->m->say.words, AC_WHITE);
        return;
    }
    switch (p->m->state) {
    case UI_BTL_MOVES:
        bar_move(p);
        break;
    case UI_BTL_POCKETS:
    case UI_BTL_ITEMS:
    case UI_BTL_ITEM:
        bar_item(p);
        break;
    case UI_BTL_PARTY:
        bar_party(p);
        break;
    case UI_BTL_PARTY_MENU:
        bar_mon(p);
        break;
    case UI_BTL_SUMMARY:
    case UI_BTL_MON_MOVES:
    case UI_BTL_FORGET:
        bar_facts(p);
        break;
    default:
        if (p->m->say.letters != NULL) {
            bar_letters(p);
        } else {
            bar_words(p, p->m->say.words);
        }
        break;
    }
}

/* ---- a row of the sheet ---- */

/* At rest a black tooth in the paper's edge; chosen, the black runs through the paper to its end, whole in the third
 * frame.  y: its top.  Returns where its black ends. */
static float row_back(const Page *p, float y, float h, float run, u32 rgb, float hot)
{
    const float edge = ac_edge(&p->sheet, y), x = edge - 7.0f * run, end = mix(edge + 12.0f, 690.0f + p->dx, run);
    const u32 line = ac_mix(0x808080u, AC_WHITE, run);
    const u32 top = ac_mix(0x303030u, rgb, hot), low = ac_mix(0x202020u, ac_mix(rgb, 0u, 0.3f), hot);
#define P(px, d) { (px) - (d) * AC_LEAN, y + (d) }
    const FxPoint shadow[4] = { P(x + 3.0f, 3.0f), P(end + 3.0f, 3.0f), P(end + 3.0f, h + 3.0f), P(x + 3.0f, h + 3.0f) };
    const FxPoint rim[4] = { P(x, 0.0f), P(end, 0.0f), P(end, h), P(x, h) };
    const FxPoint in1[4] = { P(x + 1.5f, 1.0f), P(end - 1.5f, 1.0f), P(end - 1.5f, h - 1.0f), P(x + 1.5f, h - 1.0f) };
    const FxPoint in2[4] = { P(x + 1.5f, 2.0f), P(end - 3.0f, 2.0f), P(end - 3.0f, h - 2.0f), P(x + 1.5f, h - 2.0f) };
    const FxPoint face[4] = { P(x + 1.5f, 3.0f), P(end - 4.5f, 3.0f), P(end - 4.5f, h - 3.0f), P(x + 1.5f, h - 3.0f) };
    const FxPoint cap[4] = { P(x + 1.5f, 1.0f), P(edge + 6.0f, 1.0f), P(edge + 6.0f, h - 1.0f), P(x + 1.5f, h - 1.0f) };
#undef P

    if (run > 0.0f) {
        ac_shape(p->c, shadow, 4, 0x101018u, 0x101018u, 89, 0);
    }
    ac_shape(p->c, rim, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(p->c, in1, 4, line, line, 255, 0);
    ac_shape(p->c, in2, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(p->c, face, 4, top, low, 255, hot < 0.5f);
    ac_shape(p->c, cap, 4, AC_CAP_TOP(rgb), AC_CAP_LOW(rgb), 255, 0);
    return end - h * AC_LEAN / 2.0f;
}

typedef struct Row {
    const UiBattleRow *r;
    const char *words;          /* instead of the row's own, or NULL */
    float mid;                  /* its middle row */
    int on;
    int wide;                   /* the command's wide letters */
    int small;                  /* the next size: a line of the list has no room at the larger one */
    int tall;                   /* the last item's: 25 rows, with its picture */
    u32 rgb;
} Row;

static float row_x(const Page *p, const Row *w)
{
    return ac_edge(&p->sheet, w->mid) + 21.0f + (w->tall && w->r->icon != NULL ? 24.0f : 0.0f);
}

/* The attack command's words have the large letters, a film's too. */
static int row_attacks(const char *words)
{
    const size_t n = strlen(words);

    return n > 0 && words[n - 1] == '!' && ac_attack_known(words);
}

/* The words of a row on the black (dark 1) or on the paper. */
static void row_words(const Page *p, const Row *w, int dark, float hot)
{
    const char *s = w->words != NULL ? w->words : w->r->words;
    const float x = ac_floor(p->c, row_x(p, w)), right = LETTERS_RIGHT + 1.0f + p->dx;
    const AcPaper *paper = p->paper;
    const int off = w->r->off, thirds = w->small ? 3 : 4;
    const float y = w->mid - (w->small ? 7.0f : 7.5f * fx_dot(p->c, 4));

    if (w->wide) {
        const u32 full = dark ? ac_mix(w->rgb, 0xFFFFFFu, hot) : off ? ac_mix(paper->ink, paper->cell[0], 0.55f) : paper->ink;
        const u32 half = dark ? ac_mix(w->rgb, 0u, 0.4f) : p->light ? 0xB0B0A8u : 0x404040u;

        ac_word(p->c, x, w->mid, s, full, half, row_attacks(s), 4);
    } else if (dark) {
        ac_text(p->c, x, y, s, off ? 0x909090u : AC_WHITE, 0, UI_FONT_LARGE, thirds);
    } else {
        fx_text(p->c, x, y, s, off ? ac_mix(paper->ink, paper->cell[0], 0.55f) : paper->ink, (s32)paper->ink_shadow, UI_FONT_LARGE, thirds);
    }
    if (w->r->right[0] != '\0') {
        const float rx = right - fx_text_w(p->c, w->r->right, UI_FONT_LARGE, 3);

        if (dark) {
            ac_text(p->c, rx, w->mid - 7.0f, w->r->right, off ? 0x909090u : AC_WHITE, 0, UI_FONT_LARGE, 3);
        } else {
            fx_text(p->c, rx, w->mid - 7.0f, w->r->right, off ? ac_mix(paper->ink, paper->cell[0], 0.55f) : paper->ink,
                    (s32)paper->ink_shadow, UI_FONT_LARGE, 3);
        }
    }
}

static void draw_row(const Page *p, const Row *w)
{
    const u32 age = p->m->cur_age;
    const float run = !w->on ? 0.0f : age < 1u ? 0.55f : age < 2u ? 0.85f : 1.0f;
    const float hot = w->on && p->m->press_age < 4u ? 1.0f : 0.0f, h = w->tall ? 25.0f : w->on ? 23.0f : 21.0f;
    const float black = row_back(p, w->mid - h / 2.0f, h, run, w->rgb, hot);
    EidosUiRect clip;

    if (run >= 1.0f || run <= 0.0f) {
        row_words(p, w, w->on, hot);
    } else {
        /* the letters turn white where the black has run */
        ui_push(p->c, 0, 0, &clip);
        ui_clip(p->c, 0, 0, (int)black, FOOT);
        row_words(p, w, 1, hot);
        ui_pop(p->c, 0, 0, &clip);
        ui_push(p->c, 0, 0, &clip);
        ui_clip(p->c, (int)black, 0, p->m->in.w, FOOT);
        row_words(p, w, 0, hot);
        ui_pop(p->c, 0, 0, &clip);
    }
    if (w->tall && w->r->icon != NULL) {
        picture_mid(p->c, w->r->icon, (float)(int)(row_x(p, w) - 28.0f), w->mid);
    }
}

/* A row's spot: all of its step, from the sheet's edge to the window's. */
static void row_spot(const Page *p, UiSpot *s, float mid, float h)
{
    const float top = mid - h / 2.0f;

    s->r.x = (int)ac_edge(&p->sheet, top) - 7;
    s->r.y = p->low + (int)top;
    s->r.w = p->m->in.w - s->r.x;
    s->r.h = (int)h;
    s->lean_l = AC_LEAN;
    s->lean_r = 0.0f;
}

/* The strip under the sheet's tab: the list's name, and where in it this page is.  room: how far the name may go,
   0: no arrow stands there; with one the name begins nearer to the edge and a wide nickname takes the small letters. */
static void head_strip(const Page *p, float y, const char *title, const char *right, float room)
{
    const float a = y + 5.0f, b = y + 22.0f, end = 640.0f + p->dx, l = ac_edge(&p->sheet, a) + 6.0f, k = ac_edge(&p->sheet, b) + 6.0f;
    const FxPoint face[4] = { { l, a }, { end, a }, { end, b }, { k, b } };
    const FxPoint line[4] = { { k, b - 1.0f }, { end, b - 1.0f }, { end, b }, { k, b } };

    ac_shape(p->c, face, 4, p->light ? 0xC8C8C0u : 0x383838u, p->light ? 0xB8B8B0u : 0x282828u, 255, 1);
    ac_shape(p->c, line, 4, AC_BLACK, AC_BLACK, 255, 0);
    if (room > 0.0f && fx_text_w(p->c, title, UI_FONT_LARGE, 3) > room - k - 7.0f) {
        ac_text(p->c, ac_floor(p->c, k + 7.0f), y + 10.0f, title, p->rgb, p->light, UI_FONT_SMALL, 3);
    } else {
        ac_text(p->c, ac_floor(p->c, k + (room > 0.0f ? 7.0f : 13.0f)), y + 7.0f, title, p->rgb, p->light, UI_FONT_LARGE, 3);
    }
    if (right[0] != '\0') {
        ac_text(p->c, LETTERS_RIGHT + 1.0f + p->dx - fx_text_w(p->c, right, UI_FONT_LARGE, 3), y + 7.0f, right, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    }
}

/* ---- the sheet's lists ---- */

static const u32 k_command[4] = { 0xF03028u, BTL_YELLOW, BTL_GREEN, 0x28A0F8u };

/* What each state's sheet is: where, how high, where its rows end. */
typedef struct Shape {
    float x, y;                 /* the edge on the foot row, the top */
    float tab;
    float last;                 /* its last row's middle */
    int   n;                    /* rows */
} Shape;

static Shape shape_of(const UiBattle *m)
{
    Shape s = { 485.6f, 0.0f, 58.0f, 302.0f, m->n_row };

    switch (m->state) {
    case UI_BTL_COMMAND:
        s.x = 491.6f;
        s.y = 221.0f;
        s.last = 307.0f;
        if (is_slim(m) || m->form == UI_BTL_ROTATION) {
            s.y = 233.0f;
            s.last = 320.0f;
        }
        break;
    case UI_BTL_MOVES:
        s.x = m->form == UI_BTL_ROTATION ? 390.0f : 433.6f;
        s.last = 307.0f;
        s.y = m->form == UI_BTL_ROTATION ? 186.0f : 287.0f - (float)(ROW_STEP * (m->n_row - 1));
        break;
    case UI_BTL_POCKETS:
        s.x = 459.6f;
        s.y = 182.0f;
        s.last = 283.0f;
        break;
    case UI_BTL_ITEMS:
        s.x = 433.6f;
        s.last = 307.0f;
        s.y = 160.0f;
        break;
    case UI_BTL_ITEM:
    case UI_BTL_PARTY_MENU:
        s.last = 307.0f;
        s.y = 270.0f - (float)(ROW_STEP * (m->n_row - 1));
        break;
    case UI_BTL_SUMMARY:
        s.x = 459.6f;
        s.last = 307.0f;
        s.y = m->to_next == UI_NO_VALUE ? 175.0f : 147.0f;
        break;
    case UI_BTL_MON_MOVES:
    case UI_BTL_FORGET:
        s.x = 433.6f;
        s.last = 307.0f;
        s.y = 270.0f - (float)(ROW_STEP * (m->n_row - 1));
        break;
    case UI_BTL_PARTY:
        s.x = 294.0f;
        s.y = 213.0f;
        s.tab = 92.0f;
        s.n = 0;
        break;
    default:
        s.y = 302.0f - (float)(ROW_STEP * m->n_row);
        break;
    }
    return s;
}

static float row_mid(const Shape *s, int i)
{
    return s->last - (float)(ROW_STEP * (s->n - 1 - i));
}

/* What a row says: the attack command is written "FIGHT!". */
static const char *row_says(const UiBattle *m, int i)
{
    return m->state == UI_BTL_COMMAND && strcmp(m->row[i].words, "FIGHT") == 0 ? "FIGHT!" : m->row[i].words;
}

/* A command's colour: the game's where this battle gives it another one. */
static u32 command_rgb(const UiBattle *m, int i)
{
    return m->row[i & 3].rgb != 0u ? m->row[i & 3].rgb : k_command[i & 3];
}

/* Which rows are drawn: their colour and letters. */
static Row row_of(const Page *p, const Shape *s, int i)
{
    const UiBattle *m = p->m;
    Row w = { 0 };

    w.r = &m->row[i];
    w.mid = row_mid(s, i);
    w.on = i == m->cur;
    w.rgb = m->state == UI_BTL_COMMAND ? command_rgb(m, i) : w.r->rgb != 0u ? w.r->rgb : w.r->type >= 0 ? btl_type_rgb(w.r->type) : m->state == UI_BTL_MOVES ? 0x707070u : p->rgb;
    if (m->state == UI_BTL_COMMAND) {
        w.words = row_says(m, i);
        w.wide = ac_word_known(w.r->words);
    }
    return w;
}

/* How far the sheet's edge has to stand to the left of its place for the longest line at this size; 0: not at all. */
static float short_by(const Page *p, const Shape *s, int thirds)
{
    float most = 0.0f;
    int i;

    for (i = 0; i < s->n; i++) {
        const UiBattleRow *r = &p->m->row[i];
        const char *says = row_says(p->m, i);
        const float right = LETTERS_RIGHT + p->dx - (r->right[0] != '\0' ? fx_text_w(p->c, r->right, UI_FONT_LARGE, 3) + 6.0f : 0.0f);
        const float begin = s->x + p->dx + ((float)FOOT - row_mid(s, i)) * AC_LEAN + 21.0f;
        const float w = p->m->state == UI_BTL_COMMAND && ac_word_known(r->words) ? ac_word_w(p->c, says, row_attacks(says), 4)
                                                                               : fx_text_w(p->c, says, UI_FONT_LARGE, thirds);

        most = fmaxf(most, begin + w - right);
    }
    return most;
}

/* The sheet's edge moves left for the longest line.  Where that is too far, the whole list takes the next size first.
 * A rotation battle's edge moves left for the longer name too. */
static float room_for(const Page *p, const Shape *s, int *small)
{
    const float large = short_by(p, s, 4);
    float x;
    int i;

    *small = large > (p->m->state == UI_BTL_POCKETS ? 0.0f : p->m->state == UI_BTL_CHOICE ? 150.0f : 60.0f);
    x = s->x + p->dx - (*small ? short_by(p, s, 3) : large);
    if (p->m->state == UI_BTL_MOVES && p->m->form == UI_BTL_ROTATION) {
        /* the names on the two rotation_cards, each beside its icon and its arrow */
        const float slant = ((float)FOOT - (s->y + 32.0f)) * AC_LEAN + 9.0f;
        float name = 0.0f, need;

        for (i = 0; i < p->m->n_mine; i++) {
            const float w = p->m->mine[i].turn != 0 ? fx_text_w(p->c, p->m->mine[i].name, UI_FONT_LARGE, 3) : 0.0f;

            name = w > name ? w : name;
        }
        need = 630.0f + p->dx - 2.0f * (name + 57.0f) - slant;
        if (need < x) {
            x = need;
        }
    }
    return x;
}

/* The pocket's or the party's place in the strip, and the arrows of a pocket with more pages. */
static void strip_of(const Page *p, float y)
{
    UiBattle *m = p->m;
    char t[24] = "";
    int i, n = 0;

    if (m->state == UI_BTL_ITEMS && m->pages > 1) {
        const float w = fx_text_w(p->c, "9/9", UI_FONT_LARGE, 3), end = LETTERS_RIGHT + p->dx;
        const u32 rgb = p->light ? AC_INK : AC_WHITE;

        snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
        head_strip(p, y, m->title, "", 0.0f);
        ac_text(p->c, end - 14.0f - w, y + 7.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
        btl_tri(p->c, end - 4.0f, y + 14.0f, 3, 4.0f, rgb);
        btl_tri(p->c, end - 24.0f - w, y + 14.0f, 2, 4.0f, rgb);
        m->next.r = (EidosUiRect){ (int)end - 14, p->low + (int)y, p->m->in.w - (int)end + 14, 26 };
        m->prev.r = (EidosUiRect){ (int)(end - w) - 38, p->low + (int)y, 26, 26 };
        return;
    }
    if (m->turns) {
        /* the Pokemon before it and after it */
        const float end = LETTERS_RIGHT + p->dx;
        const u32 rgb = p->light ? AC_INK : AC_WHITE;

        head_strip(p, y, m->title, "", end - 27.0f);
        btl_tri(p->c, end - 22.0f, y + 14.0f, 2, m->turn_cur == 0 ? 6.0f : 4.0f, m->turn_cur == 0 ? p->rgb : rgb);
        btl_tri(p->c, end - 6.0f, y + 14.0f, 3, m->turn_cur == 1 ? 6.0f : 4.0f, m->turn_cur == 1 ? p->rgb : rgb);
        m->prev.r = (EidosUiRect){ (int)end - 38, p->low + (int)y, 24, 26 };
        m->next.r = (EidosUiRect){ (int)end - 14, p->low + (int)y, p->m->in.w - (int)end + 14, 26 };
        return;
    }
    if (m->state == UI_BTL_PARTY) {
        for (i = 0; i < m->n_mon; i++) {
            n += m->mon[i].species != 0;
        }
        snprintf(t, sizeof t, "%d/6", n);
    }
    head_strip(p, y, m->state == UI_BTL_ITEM ? m->info.name : m->title, t, 0.0f);
}

static void party_cards(const Page *p, float slid)
{
    UiBattle *m = p->m;
    int i;

    for (i = 0; i < 6; i++) {
        const float y = 237.0f + (float)(i / 2 * 40), h = 37.0f, end = 630.0f + p->dx + slid;
        const float e = ac_edge(&p->sheet, y + h / 2.0f) + 11.0f, half = (end - e - 4.0f) / 2.0f;
        const float x0 = i % 2 != 0 ? e + half + 4.0f : e, x1 = i % 2 != 0 ? end : e + half;
        UiPageMon w = m->mon[i];

        w.hover = i == m->cur;
        {
            const AcMonCard k = { x0, x1, y, h, 0, p->light,
                                  w.species != 0 && !w.egg && w.hp == 0 ? AC_FAINTED : w.hover ? AC_CHOSEN : AC_REST, 3, 0 };

            ac_mon_card(p->c, w.species != 0 ? &w : NULL, &k);
        }
        if (m->mon_mark[i] != 0) {
            /* 1 it stands in the battle, 2 its place can be taken, 3 it is being moved */
            btl_tri(p->c, x0 + 2.0f, y + h / 2.0f, 3, 5.0f, m->mon_mark[i] == 1 ? 0x40B8F8u : m->mon_mark[i] == 2 ? 0xF83848u : BTL_YELLOW);
        }
        if (w.species != 0) {
            UiSpot *s = &m->mon[i].spot;

            s->r = (EidosUiRect){ (int)(x0 + h / 2.0f * AC_LEAN), p->low + (int)y, (int)(x1 - x0), (int)h };
            s->lean_l = s->lean_r = AC_LEAN;
        }
    }
}

/* A Pokemon's figures on the paper, over the sheet's one row. */
static void figure_lines(const Page *p, float y)
{
    int i;

    for (i = 0; i < 5; i++) {
        const float row = y + 30.0f + 17.0f * (float)i, end = LETTERS_RIGHT + 1.0f + p->dx;
        char t[12];

        snprintf(t, sizeof t, "%d", p->m->figure[i]);
        fx_text(p->c, ac_floor(p->c, ac_edge(&p->sheet, row + 7.0f) + 19.0f), row, p->m->figure_name[i], p->paper->ink, (s32)p->paper->ink_shadow,
                UI_FONT_LARGE, 3);
        fx_text(p->c, end - fx_text_w(p->c, t, UI_FONT_LARGE, 3), row, t, p->paper->ink, (s32)p->paper->ink_shadow, UI_FONT_LARGE, 3);
    }
    if (p->m->to_next != UI_NO_VALUE) {
        const float row = y + 30.0f + 17.0f * 5.0f, end = LETTERS_RIGHT + 1.0f + p->dx, x = ac_floor(p->c, ac_edge(&p->sheet, row + 7.0f) + 19.0f);
        const int x0 = (int)x, n = (int)end - x0 - 2;
        char t[16];

        snprintf(t, sizeof t, "%d", p->m->to_next);
        fx_text(p->c, x, row, ui_tr("NEXT LV"), p->paper->ink, (s32)p->paper->ink_shadow, UI_FONT_LARGE, 3);
        fx_text(p->c, end - fx_text_w(p->c, t, UI_FONT_LARGE, 3), row, t, p->paper->ink, (s32)p->paper->ink_shadow, UI_FONT_LARGE, 3);
        btl_exp_bar(p->c, x0, (int)row + 16, n, n * p->m->to_next_part / 1000, p->m->in.look);
    }
}

/* The Pokemon that wait behind the front one of a rotation battle, as two buttons over the moves. */
static void rotation_cards(const Page *p, float top)
{
    UiBattle *m = p->m;
    const float y = top + 18.0f, h = 28.0f, e = ac_edge(&p->sheet, y + h / 2.0f) + 9.0f, end = 634.0f + p->dx, half = (end - e - 4.0f) / 2.0f;
    int i;

    for (i = 0; i < m->n_mine; i++) {
        UiBattleMon *w = &m->mine[i];
        const int right = w->turn == 1;
        AcCard k = { 0 };
        float x, room;
        char fit[40];
        int small;

        if (w->turn == 0) {
            continue;
        }
        k.x0 = right ? e + half + 4.0f : e;
        k.x1 = right ? end : e + half;
        k.y = y;
        k.h = h;
        k.cap = 7.0f;
        k.cap_rgb = 0x28A0F8u;
        k.paint = w->hover ? AC_CHOSEN : AC_REST;
        k.upright1 = right;
        k.light = p->light;
        ac_card(p->c, &k, p->paper);
        x = k.x0 + (right ? 6.0f : 14.0f);
        if (w->icon != NULL) {
            fx_image(p->c, x, y - 7.0f, w->icon, 3, 255, 0, 0);
        }
        x += 33.0f;                     /* the widest icons fill their 32 dots */
        room = (right ? end - 14.0f : k.x1 - h * AC_LEAN + 2.0f) - x;
        small = fx_text_w(p->c, w->name, UI_FONT_LARGE, 3) > room;
        if (small) {
            x += 2.0f;
            room -= 2.0f;
        }
        ac_text(p->c, x, y + (small ? 9.0f : 7.0f), small ? ui_text_fit(fit, sizeof fit, w->name, (int)room, UI_FONT_SMALL) : w->name, AC_WHITE, p->light && !w->hover, small ? UI_FONT_SMALL : UI_FONT_LARGE, 3);
        btl_tri(p->c, right ? end - 9.0f : k.x0 + 12.0f, y + h / 2.0f, right ? 3 : 2, 4.0f, p->light && !w->hover ? 0x303030u : AC_WHITE);
        w->spot.r = (EidosUiRect){ (int)(k.x0 + h / 2.0f * AC_LEAN), p->low + (int)y, (int)(k.x1 - k.x0), (int)h };
        w->spot.lean_l = AC_LEAN;
        w->spot.lean_r = right ? 0.0f : AC_LEAN;
    }
}

/* The one button for a Mega Evolution, a Z-Move, ..., left of the moves. */
static void gimmick_button(const Page *p)
{
    UiBattleGimmick *g = &p->m->gimmick;
    const float y = 287.0f, h = 31.0f, x1 = ac_edge(&p->sheet, y + h / 2.0f) - 5.0f;
    const float x0 = x1 - (fx_text_w(p->c, g->name, UI_FONT_LARGE, 4) + 84.0f);
    AcCard k = { 0 };

    k.x0 = x0;
    k.x1 = x1;
    k.y = y;
    k.h = h;
    k.cap = 7.0f;
    k.cap_rgb = g->accent;
    k.paint = g->on ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    k.flash = g->hover && !g->on ? 40 : 0;
    ac_card(p->c, &k, p->paper);
    if (g->icon != NULL) {
        fx_image(p->c, (float)(int)(x0 + 34.0f - (float)g->icon->w / 2.0f), (float)(int)(y + h / 2.0f - (float)g->icon->h / 2.0f), g->icon, 3, 255, 0, 0);
    }
    ac_text(p->c, ac_floor(p->c, x0 + 54.0f), y + 7.0f, g->name, AC_WHITE, p->light && !g->on, UI_FONT_LARGE, 4);
    ac_key(p->c, (int)x1 - 26, (int)y + 9, "R", p->light && !g->on, 0);
    g->spot.r = (EidosUiRect){ (int)(x0 + h / 2.0f * AC_LEAN), p->low + (int)y, (int)(x1 - x0), (int)h };
    g->spot.lean_l = g->spot.lean_r = AC_LEAN;
}

/* The sheet itself and the rows on it. */
static void draw_sheet(Page *p, const Shape *s, int none)
{
    EidosUiCtx *c = p->c;
    UiBattle *m = p->m;
    const int over = m->state == UI_BTL_PARTY;
    int small = 0, i;
    Size to = { room_for(p, s, &small), s->y, over ? (float)FOOT : p->bar_y }, at;
    EidosUiRect clip;

    at = sheet_size(m, to, none);
    if (at.y >= GONE_Y - 0.5f) {
        return;
    }
    p->sheet = (AcSheet){ .x = at.x, .y = at.y, .tab = s->tab, .foot = FOOT, .paper = 1, .light = p->light, .edge = p->rgb };
    ui_push(c, 0, 0, &clip);
    ui_clip(c, 0, 0, m->in.w, (int)at.foot);
    ac_sheet(c, &p->sheet, p->paper);
    if (none) {
        ui_pop(c, 0, 0, &clip);
        return;
    }
    if (m->state == UI_BTL_POCKETS || m->state == UI_BTL_ITEMS || m->state == UI_BTL_ITEM || m->state == UI_BTL_SUMMARY
        || m->state == UI_BTL_MON_MOVES || m->state == UI_BTL_FORGET || over) {
        strip_of(p, at.y);
    }
    ui_clip(c, 0, (int)at.y + 6, m->in.w, FOOT);     /* (a row that the sheet has not reached yet stays under its edge) */
    for (i = 0; i < s->n; i++) {
        Row w = row_of(p, s, i);

        w.small = small;
        if (!w.on && !w.r->empty) {
            draw_row(p, &w);
        }
        if (!w.r->empty) {
            row_spot(p, &m->row[i].spot, w.mid, (float)ROW_STEP);
        }
    }
    if (m->last_there) {
        Row w = { &m->last, NULL, 307.0f, m->cur == m->n_row, 0, 0, 1, m->last.empty ? 0x909088u : p->rgb };

        if (m->last.empty) {
            fx_text(c, ac_edge(&p->sheet, 307.0f) + 19.0f, 301.0f, ui_tr("LAST USED ITEM"), ac_mix(p->paper->ink, p->paper->cell[0], 0.55f),
                    (s32)p->paper->ink_shadow, UI_FONT_LARGE, 3);
        } else {
            draw_row(p, &w);
            row_spot(p, &m->last.spot, 307.0f, 25.0f);
        }
    }
    if (m->cur >= 0 && m->cur < s->n && !m->row[m->cur].empty) {
        Row w = row_of(p, s, m->cur);           /* the chosen one last: it is taller than its step */

        w.small = small;
        draw_row(p, &w);
    }
    if (over) {
        party_cards(p, at.x - to.x);
    }
    if (m->state == UI_BTL_SUMMARY) {
        figure_lines(p, at.y);
    }
    if (m->state == UI_BTL_MOVES && m->form == UI_BTL_ROTATION) {
        rotation_cards(p, at.y);
    }
    ui_pop(c, 0, 0, &clip);
    if (m->state == UI_BTL_MOVES && m->gimmick.kind != 0) {
        gimmick_button(p);
    }
}

/* ---- a target, a level ---- */

static void back_button(const Page *p)
{
    AcCard k = { 0 };

    k.x0 = 538.0f + p->dx + ((float)FOOT - SLIM_Y - 10.0f) * AC_LEAN;
    k.x1 = 640.0f + p->dx;
    k.y = SLIM_Y + 5.0f;
    k.h = 18.0f;
    k.cap = 6.0f;
    k.cap_rgb = BTL_GREEN;
    k.paint = p->m->back_hover ? AC_CHOSEN : AC_REST;
    k.upright1 = 1;
    k.light = p->light;
    ac_card(p->c, &k, p->paper);
    ac_text(p->c, k.x0 + 22.0f, SLIM_Y + 7.0f, ui_tr("BACK"), AC_WHITE, p->light && !p->m->back_hover, UI_FONT_LARGE, 3);
    p->m->back.r = (EidosUiRect){ (int)k.x0, p->low + (int)SLIM_Y, p->m->in.w - (int)k.x0, FOOT - (int)SLIM_Y };
    p->m->back.lean_l = AC_LEAN;
}

/* The figures of a level gained: a box from the left edge, over the plate of the one that has them, or at the top with
 * its name when it does not stand here. */
static void level_box(const Page *p)
{
    const UiBattleLevel *l = &p->m->level;
    const int here = l->here && p->m->form == UI_BTL_SINGLE, look = p->light;
    const float y = here ? (float)p->low + 182.0f : p->m->form == UI_BTL_SINGLE ? 8.0f : 56.0f, h = here ? 130.0f : 158.0f;
    const float x1 = here ? 164.0f : 184.0f, first = y + (here ? 7.0f : 33.0f);
    const float away = l->age < 7u ? 1.0f - (float)(l->age + 1u) / 8.0f : 0.0f, slid = away * away * away * -190.0f;
    AcCard k = { 0 };
    char t[16];
    int i;

    k.x0 = -10.0f + slid;
    k.x1 = x1 + slid;
    k.y = y;
    k.h = h;
    k.upright0 = 1;
    k.light = look;
    ac_card(p->c, &k, &ac_paper_menu[look]);
#define RIGHT(row) (x1 + slid - ((row) + 9.0f - y - h / 2.0f) * AC_LEAN - 22.0f)
    if (!here) {
        float end;

        if (l->mon.icon != NULL) {
            fx_image(p->c, 8.0f + slid, y + 2.0f, l->mon.icon, 3, 255, 0, 0);
        }
        end = ac_text(p->c, 46.0f + slid, y + 8.0f, l->mon.name, AC_WHITE, look, UI_FONT_LARGE, 4);
        if (l->mon.gender < 2) {
            btl_picture(p->c, l->mon.gender == 0 ? "sex-male" : "sex-female", (int)end + 5, (int)y + 8);
        }
        snprintf(t, sizeof t, ui_tr("Lv.%d"), l->level);
        ac_text(p->c, RIGHT(y + 8.0f) - fx_text_w(p->c, t, UI_FONT_LARGE, 4), y + 8.0f, t, AC_WHITE, look, UI_FONT_LARGE, 4);
    }
    for (i = 0; i < 6; i++) {
        const float row = first + 20.0f * (float)i;

        ac_text(p->c, 14.0f + slid, row, l->stat[i], AC_WHITE, look, UI_FONT_LARGE, 4);
        snprintf(t, sizeof t, l->up == 1 ? "+%d" : "%d", l->value[i]);
        ac_text(p->c, RIGHT(row) - fx_text_w(p->c, t, UI_FONT_LARGE, 4), row, t, l->up == 1 ? 0x68E040u : AC_WHITE, look, UI_FONT_LARGE, 4);
    }
#undef RIGHT
}

/* ---- the page ---- */

static u32 sheet_rgb(const UiBattle *m)
{
    switch (m->state) {
    case UI_BTL_COMMAND:
        return command_rgb(m, m->cur >= 0 ? m->cur : 0);
    case UI_BTL_MOVES:
        return m->cur >= 0 && m->cur < m->n_row && m->row[m->cur].type >= 0 ? btl_type_rgb(m->row[m->cur].type) : 0x808080u;
    case UI_BTL_POCKETS:
    case UI_BTL_ITEMS:
    case UI_BTL_ITEM:
        return BTL_YELLOW;
    case UI_BTL_SAY:
        return 0x808080u;
    case UI_BTL_CHOICE:
        return m->row[0].rgb != 0u ? m->row[0].rgb : BTL_GREEN;
    default:
        return BTL_GREEN;
    }
}

/* The key hints' colour: the Bag's and the party's; white where it is the battle itself. */
static u32 hint_rgb(const UiBattle *m)
{
    return m->state == UI_BTL_SAY || m->state == UI_BTL_COMMAND || m->state == UI_BTL_MOVES ? 0 : sheet_rgb(m);
}

void ac_battle(EidosUiCtx *c, UiBattle *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, foot_h = AC_FOOT_H(m->in.large_bars);
    const int none = m->state == UI_BTL_SAY || (m->state == UI_BTL_TARGET && m->n_row == 0);
    const int over = m->state == UI_BTL_PARTY;
    const Shape shape = shape_of(m);
    EidosUiRect clip;
    Page p = { 0 };
    int i;

    if (m->state == UI_BTL_STORY) {
        ac_story(c, m);
        return;
    }
    p.c = c;
    p.m = m;
    p.paper = light ? &ac_paper_menu[AC_LOOK_WHITE2] : &k_paper_dark;
    p.light = light;
    p.low = m->in.h - foot_h - FOOT;
    p.dx = (float)(m->in.w - 640);
    p.bar_y = is_slim(m) || (m->form == UI_BTL_ROTATION && m->state == UI_BTL_COMMAND) ? SLIM_Y : BAR_Y;
    p.rgb = sheet_rgb(m);
    m->foot_h = foot_h;

    for (i = 0; m->state == UI_BTL_TARGET && i < m->n_foe; i++) {
        if (m->foe[i].aimed == 2 && m->foe[i].at.w > 0) {
            btl_corners(c, &m->foe[i].at);
        }
    }
    for (i = 0; m->state == UI_BTL_TARGET && i < m->n_mine; i++) {
        if (m->mine[i].aimed == 2 && m->mine[i].at.w > 0) {
            btl_corners(c, &m->mine[i].at);
        }
    }
    btl_plates(c, m, p.low);
    btl_balls(c, m, p.low);
    btl_abilities(c, m, p.low);
    if (m->level.up) {
        level_box(&p);
    }
    p.sheet.x = shape.x + p.dx;
    p.sheet.foot = FOOT;
    ui_push(c, 0, p.low, &clip);
    if (over) {
        draw_bar(&p);
        draw_sheet(&p, &shape, none);
    } else {
        draw_sheet(&p, &shape, none);
        draw_bar(&p);
    }
    if (m->state == UI_BTL_TARGET && none && m->can_back) {
        back_button(&p);
    }
    ui_pop(c, 0, p.low, &clip);
    ac_hints(c, &m->in, &m->hints, hint_rgb(m), light);
}

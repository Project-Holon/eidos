/*
 * engine/ui/theme.c -- the theme in use and the kit's dispatch: each ui_*
 * piece calls the active theme's function, or the default (theme.h).
 */
#include <stdio.h>
#include <string.h>

#include "theme.h"
#include "textbox.h"
#include "ui_lang.h"

/* engine/ui/core/'s (touch scrolling); the tests that link the styles without the interface have none */
#pragma weak eidos_ui_note_scrollbar

#define UI_THEME_MAX 32

static const UiThemeOps k_default = { .id = "kosmos", .name = "Kosmos" };   /* every piece the default */

static const UiThemeOps *g_list[UI_THEME_MAX] = { &k_default };
static int g_count = 1;
static const UiThemeOps *g_active = &k_default;

int ui_theme_count(void)
{
    return g_count;
}

const UiThemeOps *ui_theme_at(int i)
{
    return i >= 0 && i < g_count ? g_list[i] : NULL;
}

int ui_theme_add(const UiThemeOps *t)
{
    int i;

    if (t == NULL || t->id == NULL || g_count >= UI_THEME_MAX) {
        return -1;
    }
    for (i = 0; i < g_count; i++) {
        if (strcmp(g_list[i]->id, t->id) == 0) {
            return -1;              /* one theme per id: the first stays */
        }
    }
    g_list[g_count++] = t;
    return 0;
}

u32 ui_theme_color(u32 rgb)
{
    if (rgb == UI_NONE) {
        return rgb;
    }
    if ((rgb & 0xFF000000u) != 0u) {
        return rgb & 0x00FFFFFFu;   /* UI_RAW: the theme's own colour */
    }
    return g_active->color != NULL ? g_active->color(rgb) : rgb;
}

void ui_theme_text(u32 *rgb, s32 *shadow, u32 behind)
{
    if ((*rgb & 0xFF000000u) != 0u || g_active->text == NULL) {
        *rgb = ui_theme_color(*rgb);
        if (*shadow >= 0) {
            *shadow = (s32)ui_theme_color((u32)*shadow);
        }
        return;
    }
    g_active->text(rgb, shadow, behind);
}

const UiThemeOps *ui_theme_active(void)
{
    return g_active;
}

void ui_theme_select(const char *id)
{
    int i;

    g_active = &k_default;
    for (i = 0; id != NULL && i < g_count; i++) {
        if (strcmp(g_list[i]->id, id) == 0) {
            g_active = g_list[i];
            return;
        }
    }
    if (id != NULL && id[0] != '\0') {
        fprintf(stderr, "eidos: interface style \"%s\" is not there: %s is used\n", id, g_active->name);
    }
}

/* The dispatch, one per piece. */
void ui_panel(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner, u32 fill, u32 edge, int a)
{
    (g_active->panel != NULL ? g_active->panel : ui_def_panel)(c, x, y, w, h, cut, corner, fill, edge, a);
}

void ui_header(EidosUiCtx *c, int x, int y, int w, const char *title, const char *sub, const char *right, u32 accent)
{
    (g_active->header != NULL ? g_active->header : ui_def_header)(c, x, y, w, title, sub, right, accent);
}

/* Where the hint bar's top was, in canvas pixels: this frame's (once
 * drawn) and the last frame's; -1 none (ui_hints_top). */
static int g_hints_now = -1, g_hints_last = -1;

void ui_hints_frame(void)
{
    g_hints_last = g_hints_now;
    g_hints_now = -1;
}

int ui_hints_top(void)
{
    return g_hints_now >= 0 ? g_hints_now : g_hints_last;
}

int ui_hints(EidosUiCtx *c, int y, int w, const char *const *pairs, int n, const u32 *keys)
{
    /* a hint's action is always the interface's word: the bar asks for it
     * in the game's language (the key names: ui_key_label) */
    const char *words[2 * 16];
    int i;

    if (n > 16) {
        n = 16;
    }
    for (i = 0; i < n; i++) {
        words[2 * i] = pairs[2 * i];
        words[2 * i + 1] = ui_tr(pairs[2 * i + 1]);
    }
    g_hints_now = c->oy + y;
    {
        /* the phone's controller button at the bar's right end, over
         * whatever the style drew (engine/ui/touchpad.c) */
        int bh, top = ui_bottom_bar(c, y, 17, &bh);
        int h;

        ACC_HOOK(acc_drawn_quiet, 1);
        h = (g_active->hints != NULL ? g_active->hints : ui_def_hints)(c, y, w, words, n, keys);
        ACC_HOOK(acc_drawn_quiet, 0);

        (void)ui_touchpad_hint_button(c, w - (c->ox + w >= c->canvas->w ? c->safe_r : 0) - 4, top, bh);
        return h;
    }
}

void ui_bar(EidosUiCtx *c, int x, int y, int w, int h, int num, int den)
{
    (g_active->bar != NULL ? g_active->bar : ui_def_bar)(c, x, y, w, h, num, den);
}

void ui_type_tag(EidosUiCtx *c, int x, int y, int w, int type)
{
    (g_active->type_tag != NULL ? g_active->type_tag : ui_def_type_tag)(c, x, y, w, type);
}

void ui_status_badge(EidosUiCtx *c, int x, int y, int status)
{
    (g_active->status_badge != NULL ? g_active->status_badge : ui_def_status_badge)(c, x, y, status);
}

void ui_tag(EidosUiCtx *c, int x, int y, int w, int h, int corner, u32 col)
{
    if (g_active->tag != NULL) {
        g_active->tag(c, x, y, w, h, corner, col);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, corner, col, col, 255);
    }
}

void ui_scrollbar(EidosUiCtx *c, int x, int y, int h, int first, int shown, int total, u32 accent)
{
    (g_active->scrollbar != NULL ? g_active->scrollbar : ui_def_scrollbar)(c, x, y, h, first, shown, total, accent);
    if (eidos_ui_note_scrollbar != NULL) {
        eidos_ui_note_scrollbar(x, y, 5, h, first, shown, total);     /* (a finger may take it: engine/ui/core/) */
    }
}

void ui_row(EidosUiCtx *c, int x, int y, int w, int h, int selected, int hover, const UiTheme *t)
{
    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, h, selected);
    (g_active->row != NULL ? g_active->row : ui_def_row)(c, x, y, w, h, selected, hover, t);
}

int ui_row_label(EidosUiCtx *c, int x, int y, const char *label, int lit, int enabled, int font)
{
    return (g_active->row_label != NULL ? g_active->row_label : ui_def_row_label)(c, x, y, label, lit, enabled, font);
}

void ui_message(EidosUiCtx *c, int x, int y, int w, const char *utf8)
{
    (g_active->message != NULL ? g_active->message : ui_def_message)(c, x, y, w, utf8);
}

void ui_toast(EidosUiCtx *c, int x, int y, const char *utf8, const UiImage *icon)
{
    (g_active->toast != NULL ? g_active->toast : ui_def_toast)(c, x, y, utf8, icon);
}

void ui_popup(EidosUiCtx *c, int x, int y, int w, const char *title, const char *text)
{
    (g_active->popup != NULL ? g_active->popup : ui_def_popup)(c, x, y, w, title, text);
}

int ui_popup_w(const char *title, const char *text)
{
    return (g_active->popup_w != NULL ? g_active->popup_w : ui_def_popup_w)(title, text);
}

void ui_cursor_corners(EidosUiCtx *c, int x, int y, int w, int h, u32 color)
{
    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, h, 1);
    (g_active->cursor_corners != NULL ? g_active->cursor_corners : ui_def_cursor_corners)(c, x, y, w, h, color);
}

void ui_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor)
{
    ACC_HOOK(acc_drawn_quiet, 1);
    (g_active->speed_badge != NULL ? g_active->speed_badge : ui_def_speed_badge)(c, x, y, centred, factor);
    ACC_HOOK(acc_drawn_quiet, 0);
}

int ui_keycap(EidosUiCtx *c, int x, int y, const char *label)
{
    return (g_active->keycap != NULL ? g_active->keycap : ui_def_keycap)(c, x, y, label);
}

int ui_tab(EidosUiCtx *c, int x, int y, const char *label, int selected, u32 accent, u32 accent2)
{
    return (g_active->tab != NULL ? g_active->tab : ui_def_tab)(c, x, y, label, selected, accent, accent2);
}

void ui_pocket_tab(EidosUiCtx *c, int x, int y, int w, const char *label, int selected)
{
    (g_active->pocket_tab != NULL ? g_active->pocket_tab : ui_def_pocket_tab)(c, x, y, w, label, selected);
}

void ui_toggle(EidosUiCtx *c, int x, int y, int on, u32 accent)
{
    (g_active->toggle != NULL ? g_active->toggle : ui_def_toggle)(c, x, y, on, accent);
}

void ui_slider(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent)
{
    (g_active->slider != NULL ? g_active->slider : ui_def_slider)(c, x, y, w, num, den, accent);
}

void ui_stepper(EidosUiCtx *c, int x, int y, int w, const char *value, u32 accent)
{
    (g_active->stepper != NULL ? g_active->stepper : ui_def_stepper)(c, x, y, w, value, accent);
}

void ui_field(EidosUiCtx *c, int x, int y, int w, const char *text, int room, u32 accent)
{
    (g_active->field != NULL ? g_active->field : ui_def_field)(c, x, y, w, text, room, accent);
}

void ui_key(EidosUiCtx *c, int x, int y, int w, const char *label, int selected, u32 accent)
{
    (g_active->key != NULL ? g_active->key : ui_def_key)(c, x, y, w, label, selected, accent);
}

static EidosUiRect g_dialog_box[UI_DIALOG_CHOICES];

EidosUiRect ui_dialog_button(int i)
{
    static const EidosUiRect none;

    return i >= 0 && i < UI_DIALOG_CHOICES ? g_dialog_box[i] : none;
}

void ui_dialog_box(int i, int x, int y, int w, int h)
{
    if (i >= 0 && i < UI_DIALOG_CHOICES) {
        g_dialog_box[i].x = x;
        g_dialog_box[i].y = y;
        g_dialog_box[i].w = w;
        g_dialog_box[i].h = h;
    }
}

int ui_dialog_choice_w(const char *const *choices, int n, int w)
{
    int i;

    for (i = 0; i < n; i++) {
        const int word = ui_text_w(choices[i], UI_FONT_LARGE);

        if (word > w - 14) {
            w = word + 14;              /* (7 dots of air on each side) */
        }
    }
    return w;
}

int ui_dialog(EidosUiCtx *c, int x, int y, int w, const char *msg, const char *const *choices, int n, int cur, u32 accent)
{
    ACC_HOOK(acc_drawn_dialog, msg, choices, n, cur);
    return (g_active->dialog != NULL ? g_active->dialog : ui_def_dialog)(c, x, y, w, msg, choices, n, cur, accent);
}

void ui_progress(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent)
{
    (g_active->progress != NULL ? g_active->progress : ui_def_progress)(c, x, y, w, num, den, accent);
}

void ui_spinner(EidosUiCtx *c, int x, int y, int frame, u32 accent)
{
    (g_active->spinner != NULL ? g_active->spinner : ui_def_spinner)(c, x, y, frame, accent);
}

void ui_page_dots(EidosUiCtx *c, int x, int y, int n, int cur, u32 accent)
{
    (g_active->page_dots != NULL ? g_active->page_dots : ui_def_page_dots)(c, x, y, n, cur, accent);
}

void ui_target_chevron(EidosUiCtx *c, int x, int y, u32 color)
{
    (g_active->target_chevron != NULL ? g_active->target_chevron : ui_def_target_chevron)(c, x, y, color);
}

void ui_party_balls(EidosUiCtx *c, int x, int y, const u8 *states, int n)
{
    (g_active->party_balls != NULL ? g_active->party_balls : ui_def_party_balls)(c, x, y, states, n);
}

int ui_name_tag(EidosUiCtx *c, int x, int y, const char *name, u32 accent)
{
    return (g_active->name_tag != NULL ? g_active->name_tag : ui_def_name_tag)(c, x, y, name, accent);
}

void ui_category_icon(EidosUiCtx *c, int x, int y, int kind)
{
    (g_active->category_icon != NULL ? g_active->category_icon : ui_def_category_icon)(c, x, y, kind);
}

void ui_stat_row(EidosUiCtx *c, int x, int y, int w, const char *name, int value, int num, int den, u32 accent)
{
    (g_active->stat_row != NULL ? g_active->stat_row : ui_def_stat_row)(c, x, y, w, name, value, num, den, accent);
}

void ui_icon_well(EidosUiCtx *c, int x, int y, int size, const UiImage *icon, int selected)
{
    (g_active->icon_well != NULL ? g_active->icon_well : ui_def_icon_well)(c, x, y, size, icon, selected);
}

void ui_gender(EidosUiCtx *c, int x, int y, int gender, int font)
{
    (g_active->gender != NULL ? g_active->gender : ui_def_gender)(c, x, y, gender, font);
}

void ui_menu_row(EidosUiCtx *c, int x, int y, int w, const char *label, const UiImage *icon, int selected, int hover)
{
    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, 26, selected);
    (g_active->menu_row != NULL ? g_active->menu_row : ui_def_menu_row)(c, x, y, w, label, icon, selected, hover);
}

static int g_row_held;       /* what the next row's Pokemon holds (ui_party_row_held) */
static int g_row_h;          /* ui_party_row_height */

void ui_party_row_height(int h)
{
    g_row_h = h;
}

int ui_party_row_height_now(void)
{
    return g_row_h > 0 ? g_row_h : 30;
}

void ui_party_row_held(int kind)
{
    g_row_held = kind;
}

int ui_party_row_take_held(void)
{
    int k = g_row_held;

    g_row_held = 0;
    return k;
}

void ui_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name, int gender, int level, int hp, int maxhp, const UiImage *icon, int selected)
{
    (g_active->party_row != NULL ? g_active->party_row : ui_def_party_row)(c, x, y, w, slot, name, gender, level, hp, maxhp, icon, selected);
    g_row_held = 0;             /* (a row that draws no mark does not pass it on) */
}

void ui_plate(EidosUiCtx *c, int x, int y, int w, const char *name, int gender, int level, int hp, int maxhp, int exp_num, int exp_den)
{
    (g_active->plate != NULL ? g_active->plate : ui_def_plate)(c, x, y, w, name, gender, level, hp, maxhp, exp_num, exp_den);
}

void ui_plate_status(EidosUiCtx *c, int x, int y, int w, int level, int badge)
{
    (g_active->plate_status != NULL ? g_active->plate_status : ui_def_plate_status)(c, x, y, w, level, badge);
}

void ui_cmd_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 color, int selected)
{
    (g_active->cmd_button != NULL ? g_active->cmd_button : ui_def_cmd_button)(c, x, y, w, h, label, color, selected);
}

void ui_move_row(EidosUiCtx *c, int x, int y, int w, int type, const char *name, int pp, int maxpp, int selected)
{
    (g_active->move_row != NULL ? g_active->move_row : ui_def_move_row)(c, x, y, w, type, name, pp, maxpp, selected);
}

int ui_item_row(EidosUiCtx *c, int x, int y, int w, const UiImage *icon, const char *name, int count, int selected)
{
    return (g_active->item_row != NULL ? g_active->item_row : ui_def_item_row)(c, x, y, w, icon, name, count, selected);
}

void ui_dex_row(EidosUiCtx *c, int x, int y, int w, int number, const char *name, int state, int selected)
{
    (g_active->dex_row != NULL ? g_active->dex_row : ui_def_dex_row)(c, x, y, w, number, name, state, selected);
}

void ui_info_row(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value)
{
    (g_active->info_row != NULL ? g_active->info_row : ui_def_info_row)(c, x, y, w, label, value);
}

int ui_hint_ground(EidosUiCtx *c, int x, int y, int w, int h)
{
    const UiThemeOps *t = ui_theme_active();
    EidosUiRect saved;

    if (t == NULL || t->strip == NULL) {
        return 0;
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, x, y, w, h);
    t->strip(c, y, x + w, h, 1, 0);
    ui_pop(c, 0, 0, &saved);
    return 1;
}

/* ------------------------------------------------------------------ */
/* The Tag Log's page: pieces its drawings share (theme.h)             */
/* ------------------------------------------------------------------ */

typedef struct TagLogWrap { EidosUiCtx *c; int x, y, n; u32 col; s32 shadow; } TagLogWrap;

static void taglog_news_line(void *user, const char *start, int len)
{
    TagLogWrap *u = (TagLogWrap *)user;
    char buf[160];

    if (u->n < 2 && len < (int)sizeof buf) {
        memcpy(buf, start, (size_t)len);
        buf[len] = '\0';
        ui_text(u->c, u->x, u->y + u->n * 10, buf, u->col, u->shadow, UI_FONT_SMALL, 1);
    }
    u->n++;
}

/* The game's message in a strip of w x 22 at (x, y): one line of the large font, else two of the small one
 * (theme.h). */
void ui_taglog_news(EidosUiCtx *c, int x, int y, int w, const char *news, u32 col, s32 shadow)
{
    if (news[0] == '\0') {
        return;
    }
    if (ui_text_w(news, UI_FONT_LARGE) <= w) {
        ui_text(c, x, y + 4, news, col, shadow, UI_FONT_LARGE, 1);
    } else {
        TagLogWrap u = { c, x, y + 1, 0, col, shadow };

        (void)ui_wrap(news, w, UI_FONT_SMALL, taglog_news_line, &u);
    }
}

/* The lines of a text (the game's own breaks) one under the other, each `dx` further along than the one above;
 * returns how many there were (theme.h). */
int ui_taglog_lines(EidosUiCtx *c, int x, int y, const char *s, u32 col, s32 shadow, int font, int line_h, int dx)
{
    int n = 0;

    while (*s != '\0') {
        char line[160];
        int k = 0;

        while (*s != '\0' && *s != '\n' && k < (int)sizeof line - 1) {
            line[k++] = *s++;
        }
        line[k] = '\0';
        if (*s == '\n') {
            s++;
        }
        ui_text(c, x + n * dx, y + n * line_h, line, col, shadow, font, 1);
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* The ONLINE page: pieces its drawings share (theme.h)                */
/* ------------------------------------------------------------------ */

typedef struct OnlineWrap { EidosUiCtx *c; int x, y, w, lh, n, centre; u32 col; s32 shadow; } OnlineWrap;

static void online_line(void *user, const char *start, int len)
{
    OnlineWrap *u = (OnlineWrap *)user;
    char buf[160];

    if (u->c != NULL && len < (int)sizeof buf) {
        memcpy(buf, start, (size_t)len);
        buf[len] = '\0';
        ui_text(u->c, u->x + (u->centre ? (u->w - ui_text_w(buf, UI_FONT_SMALL)) / 2 : 0), u->y + u->n * u->lh, buf, u->col,
                u->shadow, UI_FONT_SMALL, 1);
    }
    u->n++;
}

int ui_online_line(EidosUiCtx *c, int x, int y, int w, const char *s, u32 col, s32 shadow, int lh, int centre)
{
    OnlineWrap u = { c, x, y, w, lh, 0, centre, col, shadow };
    const char *a = s, *e;
    char flat[256];
    int k, fits = 1;

    for (; *a != '\0' && fits; a = *e != '\0' ? e + 1 : e) {
        char line[160];

        for (e = a; *e != '\0' && *e != '\n'; e++) {
        }
        k = (int)(e - a) < (int)sizeof line - 1 ? (int)(e - a) : (int)sizeof line - 1;
        memcpy(line, a, (size_t)k);
        line[k] = '\0';
        fits = ui_text_w(line, UI_FONT_SMALL) <= w;
    }
    if (fits) {
        for (a = s; *a != '\0'; a = *e != '\0' ? e + 1 : e) {
            for (e = a; *e != '\0' && *e != '\n'; e++) {
            }
            online_line(&u, a, (int)(e - a));
        }
        return u.n;
    }
    for (k = 0; s[k] != '\0' && k < (int)sizeof flat - 1; k++) {
        flat[k] = s[k] == '\n' ? ' ' : s[k];
    }
    flat[k] = '\0';
    (void)ui_wrap(flat, w, UI_FONT_SMALL, online_line, &u);
    return u.n;
}

void ui_online_letter(EidosUiCtx *c, const UiOnline *m, int x, int y, u32 ink, u32 shadow, int *w, int *h)
{
    const char *s = m->text;
    int n = 0, wide = 0;

    if (m->text == NULL) {
        (void)ui_letters(c, m->msg, x, y, ink, shadow, w, h);
        return;
    }
    while (*s != '\0') {
        char line[160];
        int k = 0, tw;

        while (*s != '\0' && *s != '\n' && k < (int)sizeof line - 1) {
            line[k++] = *s++;
        }
        line[k] = '\0';
        if (*s == '\n') {
            s++;
        }
        if (c != NULL) {
            ui_text(c, x, y + n * 16, line, ink, (s32)shadow, UI_FONT_LARGE, 1);
        }
        tw = ui_text_w(line, UI_FONT_LARGE);
        wide = tw > wide ? tw : wide;
        n++;
    }
    if (w != NULL) *w = wide;
    if (h != NULL) *h = n * 16;
}

void ui_online_stand(EidosUiCtx *c, const UiImage *im, int cx, int foot, int k)
{
    int x, y, x0 = im->w, x1 = -1, y1 = -1;

    /* its own pixels: an icon has room round its figure */
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4u + 3u] != 0) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y1 = y;
            }
        }
    }
    if (x1 >= x0) {
        ui_image(c, cx - (x0 + x1 + 1) * k / 2, foot - (y1 + 1) * k, im, k);
    }
}

/* A fact's value, its right end at `right`, in a row 15 tall at y with `room` pixels for it: in the large font,
 * or in the small one where the large has no room (a long label of another language beside it) (theme.h). */
void ui_taglog_value(EidosUiCtx *c, int right, int y, int room, const char *value, u32 col, s32 shadow)
{
    if (ui_text_w(value, UI_FONT_LARGE) <= room) {
        ui_text(c, right - ui_text_w(value, UI_FONT_LARGE), y, value, col, shadow, UI_FONT_LARGE, 1);
    } else {
        EidosUiRect saved;
        int w = ui_text_w(value, UI_FONT_SMALL);

        ui_push(c, 0, 0, &saved);
        ui_clip(c, right - room, y, room, 15);
        ui_text(c, w <= room ? right - w : right - room, y + 3, value, col, shadow, UI_FONT_SMALL, 1);
        ui_pop(c, 0, 0, &saved);
    }
}

int ui_part(EidosUiCtx *c, const char *name, UiPart *p)
{
    const UiThemeOps *t = ui_theme_active();

    p->light = 0;
    p->lean = 0;
    return t != NULL && t->app_frame != NULL && t->app_frame(c, name, p);
}

int ui_part_at(EidosUiCtx *c, const char *name, int x, int y, int w, int h)
{
    UiPart p = { { x, y, w, h }, 0, 0, 0, 0 };

    return ui_part(c, name, &p);
}

/* Kosmos's windows and boxes (kit.h). */
static const UiWindowLook k_dex_inner = { UI_CUT_DEF, 8, 0x0C0C0Eu, UI_DEX3, 255, NULL };

const UiWindowLook ui_look_window =       { UI_CUT_DEF, 10, 0x060E1Au, 0x103C5Au, 245, NULL };
const UiWindowLook ui_look_entry =        { UI_CUT_DEF, 6, UI_BODY, UI_EDGE2, 244, NULL };
const UiWindowLook ui_look_party =        { UI_CUT_DEF, 9, UI_BODY, UI_NAVY2, 240, NULL };
const UiWindowLook ui_look_shop =         { UI_CUT_DEF, 10, 0x081A33u, 0x0A4F82u, 245, NULL };
const UiWindowLook ui_look_catch =        { UI_CUT_DEF, 9, 0x060E1Au, 0x103C5Au, 240, NULL };
const UiWindowLook ui_look_card =         { UI_CUT_DEF, 12, 0x06281Fu, UI_CARD, 248, NULL };
const UiWindowLook ui_look_dex =          { UI_CUT_DEF, 9, 0x0C0C0Eu, UI_DEX2, 246, &k_dex_inner };
const UiWindowLook ui_look_unfold =       { UI_CUT_BL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 240, NULL };
const UiWindowLook ui_look_trade_head =   { UI_CUT_DEF, 9, 0x060E1Au, 0x103C5Au, 235, NULL };
const UiWindowLook ui_look_card_row =     { UI_CUT_DEF, 4, 0x04201Au, 0x0A4636u, 235, NULL };
const UiWindowLook ui_look_card_case =    { UI_CUT_DEF, 5, 0x03140Fu, 0x0A4636u, 255, NULL };
const UiWindowLook ui_look_summary_card = { UI_CUT_DEF, 6, UI_BODY2, UI_EDGE, 255, NULL };
const UiWindowLook ui_look_dex_panel =    { UI_CUT_DEF, 6, 0x08080Au, UI_DEX2, 255, NULL };
const UiWindowLook ui_look_pc_detail =    { UI_CUT_DEF, 6, UI_BODY, UI_EDGE, 225, NULL };
const UiWindowLook ui_look_pc_box =       { UI_CUT_DEF, 6, UI_BODY, UI_SKY, 225, NULL };
const UiWindowLook ui_look_press_start =  { UI_CUT_DEF, 5, UI_BODY, UI_EDGE2, 215, NULL };

void ui_look_draw(EidosUiCtx *c, int x, int y, int w, int h, const UiWindowLook *look)
{
    for (look = look != NULL ? look : &ui_look_window; look != NULL; look = look->inner) {
        ui_panel(c, x, y, w, h, look->cut, look->corner, look->fill, look->edge, look->a);
        x += 2;
        y += 2;
        w -= 4;
        h -= 4;
    }
}

int ui_window(EidosUiCtx *c, const char *app, int *x, int *y, int *w, int *h, const UiWindowLook *look)
{
    UiPart p = { { *x, *y, *w, *h }, 0, 0, 0, 0 };

    if (!ui_part(c, app, &p)) {
        ui_look_draw(c, *x, *y, *w, *h, look);
        return 0;
    }
    *x = p.r.x;
    *y = p.r.y;
    *w = p.r.w;
    *h = p.r.h;
    return 1;
}

int ui_box(EidosUiCtx *c, const char *name, int x, int y, int w, int h, const UiWindowLook *look)
{
    return ui_window(c, name, &x, &y, &w, &h, look);
}

int ui_app_frame_rows(const UiAppFrameRow *rows, unsigned n, EidosUiCtx *c, const char *app, UiPart *p, int *drawn)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        const UiAppFrameRow *r = &rows[i];

        if (r->prefix ? strncmp(app, r->app, strlen(r->app)) == 0 : strcmp(app, r->app) == 0) {
            if (r->draw_named != NULL) {
                *drawn = r->draw_named(c, app, p);
            } else {
                *drawn = r->draw != NULL && r->draw(c, p);
            }
            return 1;
        }
    }
    return 0;
}

int ui_card_stage(const char *app)
{
    return strncmp(app, "card", 4) == 0 && app[4] >= '0' && app[4] <= '5' && app[5] == '\0' ? app[4] - '0' : -1;
}

int ui_theme_active_has_frame(void)
{
    return ui_theme_active() != NULL && ui_theme_active()->app_frame != NULL;
}

/*
 * engine/ui/theme_pages.c -- what the recipes of the pages a theme draws
 * whole share (theme_pages.h).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "core/core.h"
#include "input.h"
#include "padglyph.h"
#include "plat_thread.h"
#include "settings.h"
#include "theme.h"
#include "theme_pages.h"

#ifdef EIDOS_FPS_COUNTER
int eidos_shown_fps(void);     /* engine/platform/plat_sdlgpu.c */
#endif

/* The version of the game that runs, for a game that has two looks
 * (games/bw2): 0 or 1. */
extern int eidos_ui_game_look(void) __attribute__((weak));

int ui_theme_look(void)
{
    const char *e = ui_getenv("EIDOS_UI_THEME_LOOK");       /* for checks: 1 the first look, 2 the second */

    if (e != NULL && (e[0] == '1' || e[0] == '2')) {
        return e[0] - '1';
    }
    return eidos_ui_game_look != NULL && eidos_ui_game_look() != 0;
}

/* The frame whose page has asked for the large canvas. */
static u32 g_large_frame = UI_NEVER;

static int g_own_w, g_own_h;

void ui_theme_pages_canvas(int w, int h)
{
    g_own_w = w;
    g_own_h = h;
}

const UiThemePages *ui_theme_pages(void)
{
    const UiThemeOps *t = ui_theme_active();
    const EidosUiFrame *in = eidos_ui_frame_in();
    const int large = in != NULL && in->frame == g_large_frame;
    const int w = g_own_w > 0 ? g_own_w : g_ui_canvas.w, h = g_own_w > 0 ? g_own_h : g_ui_canvas.h;

    if (t == NULL || t->pages == NULL || w < (large ? 480 : 640) || h < (large ? 270 : 360)) {
        return NULL;
    }
    if (!t->fine) {
        const char *e = ui_getenv("EIDOS_UI_PAGES");    /* for comparisons: 0 the plain arrangement */

        return e != NULL && e[0] == '0' ? NULL : t->pages;
    }
    return t->pages;
}

void ui_page_want_large(unsigned page)
{
    const UiThemePages *p = ui_theme_pages();

    if (p != NULL && (p->large & page) != 0u && eidos_ui_frame_in() != NULL) {
        eidos_ui_want_ds_scale_size(270, 480);
        g_large_frame = eidos_ui_frame_in()->frame;
    }
}

void ui_page_want_narrow(unsigned page)
{
    const UiThemeOps *t = ui_theme_active();

    if (t != NULL && t->pages != NULL && (t->pages->large & page) != 0u && eidos_ui_frame_in() != NULL) {
        g_large_frame = eidos_ui_frame_in()->frame;
    }
}

const char *ui_page_list_arrows(void)
{
    const UiThemePages *p = ui_theme_pages();

    return p != NULL && p->exact_arrows ? "Up Down" : "Arrows";
}

int ui_theme_page_missing(const char *name)
{
    /* (the theme and the page's word by address: both are constants) */
    static struct { const void *theme, *name; } said[64];
    static int n;
    int i;

    for (i = 0; i < n; i++) {
        if (said[i].theme == (const void *)ui_theme_active() && said[i].name == (const void *)name) {
            return 0;
        }
    }
    if (n < (int)(sizeof said / sizeof said[0])) {
        said[n].theme = ui_theme_active();
        said[n].name = name;
        n++;
        fprintf(stderr, "eidos: theme %s: page %s not drawn yet, plain arrangement\n", ui_theme_active()->id, name);
    }
    return 0;
}

/* How far a spot's sides have gone to the left on the row dy below its top. */
static float spot_shift(const UiSpot *s, float lean, float dy)
{
    if (s->turn > 0 && dy > (float)s->turn) {
        dy = 2.0f * (float)s->turn - dy;
    }
    return lean * dy;
}

EidosUiRect ui_spot_box(const UiSpot *s)
{
    const float h = (float)s->r.h, t = s->turn > 0 && s->turn < s->r.h ? (float)s->turn : h;
    const float l0 = 0.0f, l1 = -spot_shift(s, s->lean_l, t), l2 = -spot_shift(s, s->lean_l, h);
    const float r1 = -spot_shift(s, s->lean_r, t), r2 = -spot_shift(s, s->lean_r, h);
    const float l = fminf(l0, fminf(l1, l2)), r = fmaxf(0.0f, fmaxf(r1, r2));
    EidosUiRect b = s->r;

    b.x += (int)floorf(l);
    b.w = (int)ceilf((float)s->r.w + r - floorf(l));
    return b;
}

int ui_spot_hit(const UiSpot *s)
{
    int x, y, st;

    if (s->r.w <= 0 || s->r.h <= 0) {
        return 0;
    }
    st = eidos_ui_hit(ui_spot_box(s));
    if (st != 0 && (s->lean_l != 0.0f || s->lean_r != 0.0f) && eidos_ui_mouse_pos(&x, &y)) {
        const float dy = (float)(y - s->r.y) + 0.5f, mx = (float)x + 0.5f;

        if (mx < (float)s->r.x - spot_shift(s, s->lean_l, dy) || mx >= (float)(s->r.x + s->r.w) - spot_shift(s, s->lean_r, dy)) {
            return 0;
        }
    }
    return st;
}

void ui_page_in(const EidosUiCtx *c, const struct EidosUiFrame *f, UiPageIn *in)
{
    const char *a = ui_key_label("A");

    in->w = c->canvas->w;
    in->h = c->canvas->h;
    in->safe_l = c->safe_l;
    in->safe_t = c->safe_t;
    in->safe_r = c->safe_r;
    in->safe_b = c->safe_b;
    in->look = ui_theme_look();
    in->device = a[0] == UI_PAD_TOKEN ? UI_DEV_PAD : eidos_ui_touchpad_available() ? UI_DEV_TOUCH : UI_DEV_KEYS;
    in->pad_family = ui_pad_family();
    in->large_bars = eidos_settings_get(EIDOS_OPT_TOUCH_BARS) != 0;
    in->pad_button = eidos_ui_touchpad_available() ? 1 + eidos_ui_touchpad_on() : 0;
#ifdef EIDOS_FPS_COUNTER
    in->fps = eidos_settings_get(EIDOS_OPT_FPS) != 0 ? eidos_shown_fps() : UI_NO_VALUE;
#else
    in->fps = UI_NO_VALUE;
#endif
    in->frame = f->frame;
}

extern void GF_STANDARD_GetCachedTime(u32 *time) __attribute__((weak));     /* hour, minute, second */
extern void GF_STANDARD_GetCachedDate(u32 *date) __attribute__((weak));     /* year of the century, month, day, weekday */

int ui_page_clock(struct tm *t)
{
    u32 d[4] = { 0, 0, 0, 0 }, h[3] = { 24, 0, 0 };

    if (GF_STANDARD_GetCachedTime != NULL && GF_STANDARD_GetCachedDate != NULL) {
        GF_STANDARD_GetCachedTime(h);
        GF_STANDARD_GetCachedDate(d);
    }
    if (h[0] < 24u && h[1] < 60u && d[0] < 100u && d[1] >= 1u && d[1] <= 12u && d[2] >= 1u && d[2] <= 31u) {
        memset(t, 0, sizeof *t);
        t->tm_year = 100 + (int)d[0];
        t->tm_mon = (int)d[1] - 1;
        t->tm_mday = (int)d[2];
        t->tm_wday = (int)d[3];
        t->tm_hour = (int)h[0];
        t->tm_min = (int)h[1];
        t->tm_sec = (int)h[2];
        return 1;
    }
    return bw_localtime((long long)time(NULL), t) == 0;
}

void ui_page_top(UiPageTop *t, const char *title, const char *right, char *clock, int n)
{
    struct tm tm;

    t->title = title;
    t->right = right;
    t->clock = clock;
    clock[0] = '\0';
    if (ui_page_clock(&tm)) {
        snprintf(clock, (size_t)n, "%02d:%02d", tm.tm_hour, tm.tm_min);
        t->colon = (tm.tm_sec & 1) == 0;
    }
}

int ui_page_beside(const UiPageIn *in, const UiSpot *panel, const UiPageHints *h)
{
    const EidosUiRect whole = { 0, 0, in->w, in->h };
    int i;

    if (panel->r.w <= 0 || (eidos_ui_hit(whole) & EIDOS_UI_CLICK) == 0 || ui_spot_hit(panel) != 0
        || ui_spot_hit(&h->pad_spot) != 0 || ui_spot_hit(&h->right_spot) != 0) {
        return 0;
    }
    for (i = 0; i < h->n; i++) {
        if (ui_spot_hit(&h->hint[i].spot) != 0) {
            return 0;
        }
    }
    return 1;
}

int ui_page_hints_tapped(const UiPageHints *h)
{
    int i;

    if ((ui_spot_hit(&h->pad_spot) & EIDOS_UI_CLICK) != 0) {
        eidos_ui_touchpad_set(!eidos_ui_touchpad_on());
    }
    if (h->right_button && (ui_spot_hit(&h->right_spot) & EIDOS_UI_CLICK) != 0) {
        return UI_HINT_RIGHT;
    }
    for (i = 0; i < h->n; i++) {
        if (!h->hint[i].off && (ui_spot_hit(&h->hint[i].spot) & EIDOS_UI_CLICK) != 0) {
            return i;
        }
    }
    return -1;
}

void ui_page_hint(UiPageHints *h, const char *key, const char *what)
{
    if (h->n < UI_PAGE_HINTS) {
        h->hint[h->n].key = key;
        h->hint[h->n].what = what;
        h->hint[h->n++].off = 0;
    }
}

int ui_page_hint_side(const UiPageHint *h)
{
    const EidosUiRect b = ui_spot_box(&h->spot);
    int x, y;

    return eidos_ui_mouse_pos(&x, &y) && x < b.x + b.w / 2 ? -1 : 1;
}

int ui_page_hints_input(const UiPageHints *h)
{
    static const struct { const char *name; u32 key; } keys[] = {
        { "A", BW_KEY_A }, { "B", BW_KEY_B }, { "X", BW_KEY_X }, { "Y", BW_KEY_Y }, { "START", BW_KEY_START },
        { "SELECT", BW_KEY_SELECT }, { "L", BW_KEY_L }, { "R", BW_KEY_R },
    };
    const int i = ui_page_hints_tapped(h);
    size_t k;

    for (k = 0; i >= 0 && k < sizeof keys / sizeof keys[0]; k++) {
        if (strcmp(h->hint[i].key, keys[k].name) == 0) {
            eidos_ui_hint_press(keys[k].key);
        }
    }
    if (i >= 0 && strcmp(h->hint[i].key, "L R") == 0) {
        eidos_ui_hint_press(ui_page_hint_side(&h->hint[i]) < 0 ? BW_KEY_L : BW_KEY_R);
    }
    return i;
}

void ui_page_own_motion(void)
{
    g_ui_fade_left = 0;
}

void ui_page_world_foot(int row)
{
    g_ui_world_foot = row;
}

void ui_page_world_right(float y0, float x0, float y1, float x1)
{
    g_ui_world_right[0] = (int)y0;
    g_ui_world_right[1] = (int)x0;
    g_ui_world_right[2] = (int)y1;
    g_ui_world_right[3] = (int)x1;
}

static int g_title_at[2];
static u32 g_title_said;                /* the frame, + 1; 0: never */

void ui_page_title_scene(float dx, float dy)
{
    g_title_at[0] = (int)floorf(dx + 0.5f);
    g_title_at[1] = (int)floorf(dy + 0.5f);
    g_title_said = bw_input_frame_number() + 1u;
}

int ui_page_title_scene_at(int *dx, int *dy)
{
    if (g_title_said == 0u || bw_input_frame_number() + 1u - g_title_said > 4u) {
        return 0;
    }
    *dx = g_title_at[0];
    *dy = g_title_at[1];
    return 1;
}

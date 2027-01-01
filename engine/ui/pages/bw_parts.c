/*
 * engine/ui/pages/bw_parts.c -- the small pieces the whole pages of
 * Harmonia and Plasma share (bw_parts.h).
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../textbox.h"
#include "../ui_lang.h"

#pragma weak eidos_ui_note_scrollbar

static s32 raw_shadow(s32 shadow)
{
    return shadow < 0 ? -1 : (s32)R((u32)shadow);
}

static int put(EidosUiCtx *c, int x, int y, const char *s, u32 rgb, s32 shadow, int font)
{
    return ui_text(c, x, y, s, R(rgb), raw_shadow(shadow), font, 1);
}

int bw_text(EidosUiCtx *c, int x, int y, const char *s, u32 rgb, s32 shadow)
{
    return put(c, x, y, s, rgb, shadow, UI_FONT_LARGE);
}

void bw_text_right(EidosUiCtx *c, int right, int y, const char *s, u32 rgb, s32 shadow)
{
    put(c, right - ui_text_w(s, UI_FONT_LARGE), y, s, rgb, shadow, UI_FONT_LARGE);
}

void bw_text_in(EidosUiCtx *c, int x, int y, int w, const char *s, u32 rgb, s32 shadow, int middle)
{
    char cut[200];
    int font = UI_FONT_LARGE;

    if (ui_text_w(s, font) > w) {
        font = UI_FONT_SMALL;
        y++;
        s = ui_text_fit(cut, sizeof cut, s, w, font);
    }
    put(c, middle ? x + (w - ui_text_w(s, font)) / 2 : x, y, s, rgb, shadow, font);
}

/* The words in two lines about as long, broken at a space or after a hyphen: 0 when they do not fit. */
static int two_lines(const char *s, int w, int font, char *a, char *b, size_t n)
{
    int i, best = w + 1;

    for (i = 1; s[i] != '\0'; i++) {
        const int hyphen = s[i] == '-' && s[i + 1] != '\0' && s[i + 1] != ' ';
        char p[128], q[128];
        int wide, other;

        if (s[i] != ' ' && !hyphen) {
            continue;
        }
        snprintf(p, sizeof p, "%.*s", i + hyphen, s);
        snprintf(q, sizeof q, "%s", s + i + 1);
        wide = ui_text_w(p, font);
        other = ui_text_w(q, font);
        if (other > wide) {
            wide = other;
        }
        if (wide < best) {
            best = wide;
            snprintf(a, n, "%s", p);
            snprintf(b, n, "%s", q);
        }
    }
    return best <= w;
}

void bw_label(EidosUiCtx *c, int x, int y, int w, int h, const char *s, u32 rgb, s32 shadow, int middle, int lean)
{
    char a[128], b[128];
    int font;

    for (font = UI_FONT_LARGE;; font = UI_FONT_SMALL) {
        const int large = font == UI_FONT_LARGE, top = y + ui_text_y(h, font), step = !large ? 5 : h < 32 ? 6 : 7;

        if (ui_text_w(s, font) <= w) {
            put(c, middle ? x + (w - ui_text_w(s, font)) / 2 : x, top, s, rgb, shadow, font);
            return;
        }
        if (h >= (large ? 28 : 20) && two_lines(s, w, font, a, b, sizeof a)) {
            put(c, (middle ? x + (w - ui_text_w(a, font)) / 2 : x) + lean, top - step, a, rgb, shadow, font);
            put(c, (middle ? x + (w - ui_text_w(b, font)) / 2 : x) - lean, top + step, b, rgb, shadow, font);
            return;
        }
        if (!large) {
            s = ui_text_fit(a, sizeof a, s, w, font);
            put(c, middle ? x + (w - ui_text_w(s, font)) / 2 : x, top, s, rgb, shadow, font);
            return;
        }
    }
}

void bw_box(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a)
{
    ui_fill(c, x, y, w, h, R(rgb), a);
}

void bw_shape(EidosUiCtx *c, int x, int y, const UiImage *im, u32 rgb, int a)
{
    int i, j;

    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (im->rgba[((size_t)j * (size_t)im->w + (size_t)i) * 4 + 3] != 0) {
                ui_fill(c, x + i, y + j, 1, 1, R(rgb), a);
            }
        }
    }
}

/* The large type, each dot two wide; no shadow. */
void bw_text_twice(EidosUiCtx *c, int x, int y, const char *s, u32 rgb)
{
    (void)ui_text(c, x, y, s, R(rgb), -1, UI_FONT_LARGE, 2);
}

/* The smaller type in a place w wide; cut with dots when it is still too long. */
void bw_text_small(EidosUiCtx *c, int x, int y, int w, const char *s, u32 rgb, s32 shadow, int middle)
{
    char t[96];

    s = ui_text_fit(t, sizeof t, s, w, UI_FONT_SMALL);
    put(c, middle ? x + (w - ui_text_w(s, UI_FONT_SMALL)) / 2 : x, y, s, rgb, shadow, UI_FONT_SMALL);
}

void bw_picture_row(EidosUiCtx *c, int x, int y, int n, const UiImage *im, int sx, int sy, int num, int den, u32 rgb, int a)
{
    int i;

    if (im == NULL || sy >= im->h) {
        bw_box(c, x, y, n, 1, rgb, a);
        return;
    }
    for (i = 0; i < n; i++) {
        const u8 *p = im->rgba + ((size_t)sy * (size_t)im->w + (size_t)ui_min(sx + i * num / den, im->w - 1)) * 4;

        ui_pixel(c, x + i, y, R(((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2]), a);
    }
}

void bw_picture_or_grey(EidosUiCtx *c, int x, int y, const UiImage *im, int k, int missed)
{
    int i, j;

    if (!missed) {
        ui_image(c, x, y, im, k);
        return;
    }
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            const u8 *p = im->rgba + ((size_t)j * (size_t)im->w + (size_t)i) * 4;

            if (p[3] != 0) {
                const u32 grey = (p[0] * 30u + p[1] * 59u + p[2] * 11u) / 100u * 72u / 100u;

                bw_box(c, x + i * k, y + j * k, k, k,
                       rx_mix(((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2], grey * 0x10101u, 74, 100), 255);
            }
        }
    }
}

void bw_shape_k(EidosUiCtx *c, int x, int y, const UiImage *im, int k, u32 rgb, int a)
{
    int i, j;

    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (im->rgba[((size_t)j * (size_t)im->w + (size_t)i) * 4 + 3] != 0) {
                ui_fill(c, x + i * k, y + j * k, k, k, R(rgb), a);
            }
        }
    }
}

void bw_ring(EidosUiCtx *c, int x, int y, int r, u32 rgb)
{
    int i, j;

    for (j = -r; j <= r; j++) {
        for (i = -r; i <= r; i++) {
            const int d = i * i + j * j;

            if (d <= r * r && d >= (r - 3) * (r - 3)) {
                ui_fill(c, x + i, y + j, 1, 1, R(rgb), 255);
            }
        }
    }
}

void bw_arrow(EidosUiCtx *c, int x, int y, int dir, u32 rgb)
{
    int k;

    for (k = 0; k < 9; k++) {
        const int d = k < 5 ? k : 8 - k;

        ui_fill(c, dir > 0 ? x : x + 4 - d, y + k, d + 1, 1, R(rgb), 255);
    }
}

typedef struct Words {
    EidosUiCtx *c;
    int x, y, step, lean, left, font;
    u32 rgb;
    s32 shadow;
} Words;

static void words_line(void *user, const char *start, int len)
{
    Words *w = (Words *)user;
    char line[256];

    if (w->left-- > 0) {
        snprintf(line, sizeof line, "%.*s", len, start);
        put(w->c, w->x, w->y, line, w->rgb, w->shadow, w->font);
        w->x -= w->lean;
        w->y += w->step;
    }
}

void bw_words(EidosUiCtx *c, int x, int y, int w, int step, int lean, int max, const char *s, u32 rgb, s32 shadow)
{
    Words v = { c, x, y, step, lean, max, UI_FONT_LARGE, rgb, shadow };

    if (ui_wrap(s, w, UI_FONT_LARGE, NULL, NULL) > max) {
        v.font = UI_FONT_SMALL;
        v.step = step * 3 / 4;
        v.lean = lean * 3 / 4;
        v.left = max * 4 / 3;
    }
    (void)ui_wrap(s, w, v.font, words_line, &v);
}

void bw_note_bar(int x, int y, int w, int h, int first, int shown, int total)
{
    if (eidos_ui_note_scrollbar != NULL) {
        eidos_ui_note_scrollbar(x, y, w, h, first, shown, total);
    }
}

void bw_number(char *t, size_t n, int v)
{
    if (v == UI_NO_VALUE) {
        snprintf(t, n, "---");
    } else {
        snprintf(t, n, "%d", v);
    }
}

void bw_price(const UiShopPage *m, char *t, size_t n, int v)
{
    if (m->pay == UI_PAY_MONEY) {
        snprintf(t, n, "$%d", v);          /* (the money sign of the game's font) */
    } else if (m->pay == UI_PAY_POINTS) {
        snprintf(t, n, ui_trf("%u BP"), (unsigned)v);
    } else {
        snprintf(t, n, "\xC3\x97%d", v);
    }
}

void bw_purse(const UiShopPage *m, char *t, size_t n)
{
    if (m->pay == UI_PAY_POINTS) {
        snprintf(t, n, "%d", m->purse);
    } else {
        bw_price(m, t, n, m->purse);
    }
}

const char *bw_pay_name(const UiShopPage *m)
{
    return m->pay == UI_PAY_MONEY ? ui_tr("Money") : m->pay == UI_PAY_POINTS ? ui_tr("BP") : m->with.name;
}

UiSpot bw_spot(int x, int y, int w, int h)
{
    UiSpot s = { { x, y, w, h }, 0.0f, 0.0f, 0 };

    return s;
}

int bw_foot(const EidosUiCtx *c, const UiPageIn *in)
{
    return in->h - ui_bar_h(c);
}

void bw_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent)
{
    const char *pairs[2 * UI_PAGE_HINTS];
    int i, bar, x = 6 + ui_safe_left(c), top, gap;

    (void)accent;
    for (i = 0; i < h->n; i++) {
        pairs[2 * i] = h->hint[i].key;
        pairs[2 * i + 1] = h->hint[i].what;
    }
    ui_hints(c, bw_foot(c, in), in->w, pairs, h->n, NULL);
    top = ui_bottom_bar(c, bw_foot(c, in), 17, &bar);
    /* (the places the bar gives its keys: rx_hints) */
    gap = ui_hints_gap(pairs, h->n, in->w - x - 2);
    for (i = 0; i < h->n; i++) {
        const int key = ui_keycap_w(h->hint[i].key), kw = key < 13 ? 13 : key;
        const int aw = ui_text_w(h->hint[i].what, UI_FONT_SMALL);

        h->hint[i].spot = bw_spot(x - 2, top, kw + 4 + aw + 4, bar);
        x += kw + 4 + aw + gap;
    }
    if (h->right != NULL && h->right[0] != '\0') {
        const int w = ui_text_w(h->right, UI_FONT_SMALL), rx = in->w - in->safe_r - 8 - w;

        put(c, rx, top + (bar - 17) / 2 + 3 + ui_text_y(13, UI_FONT_SMALL), h->right, 0xD8D8D8u, 0x0C0C0C, UI_FONT_SMALL);
        h->right_spot = bw_spot(rx - 4, top, w + 8, bar);
    }
}

static u16 front_species(const UiPageMon *p)
{
    return (u16)(!p->egg ? p->species : p->species == 490 ? 651 : 650);     /* (Manaphy's Egg has its own picture) */
}

/* The standing picture's lowest drawn row and its middle, in its own frame: a Pokemon that hovers keeps its height. */
static void feet_of(const UiImage *im, int *mid, int *low)
{
    int x, y, l = (int)im->w, r = -1;

    *low = 0;
    for (y = 0; y < (int)im->h; y++) {
        for (x = 0; x < (int)im->w; x++) {
            if (im->rgba[(y * (int)im->w + x) * 4 + 3] != 0) {
                l = x < l ? x : l;
                r = x > r ? x : r;
                *low = y + 1;
            }
        }
    }
    *mid = r >= l ? (l + r + 1) / 2 : (int)im->w / 2;
}

const UiImage *bw_front(const UiPageMon *p, u32 age, int x, int foot, int *px, int *py)
{
    const u8 form = p->egg ? 0 : (u8)p->form;
    const UiImage *still = ui_mon_front(front_species(p), form, p->gender, p->shiny), *now;
    int mid, low, dx, dy, w, h;

    if (still == NULL) {
        return NULL;
    }
    feet_of(still, &mid, &low);
    x += 2 * mid - (int)still->w;
    foot -= 2 * ((int)still->h - low);
    now = ui_mon_front_form_stand(front_species(p), form, p->gender, p->shiny, age, &dx, &dy, &w, &h);
    if (now == NULL) {
        return NULL;
    }
    *px = x + 2 * dx;
    *py = foot + 2 * dy;
    return now;
}

void bw_one_line(char *o, size_t cap, const char *s)
{
    size_t n = 0;

    for (; *s != '\0' && n + 1 < cap; s++) {
        if (*s != '\n') {
            o[n++] = *s;
        } else if (n == 0 || o[n - 1] != ' ') {
            o[n++] = ' ';                       /* (some lines end in a space already) */
        }
    }
    o[n] = '\0';
}

void bw_type_word(int type, char *out, int cap)
{
    unsigned char *q = (unsigned char *)out;

    if (ui_type_game_name(type, out, cap) == 0) {
        snprintf(out, (size_t)cap, "%s", ui_type_name(type));
    }
    for (; *q != 0; q++) {
        if (*q >= 'a' && *q <= 'z') {
            *q = (unsigned char)(*q - 32);
        } else if (*q == 0xC3u && q[1] >= 0xA0u && q[1] <= 0xBEu && q[1] != 0xB7u) {
            *++q -= 32;                 /* the accented letters of Latin-1 */
        }
    }
}

int bw_say(EidosUiCtx *c, const UiSay *q, int x, int y, int w, int h, u32 ink, u32 accent, s32 shade)
{
    char t[256];
    int i;

    if (q->said.text != NULL && h < 34) {
        /* a place one line high: the game's lines one after the other */
        for (i = 0; i < q->said.lines; i++) {
            int wide = 0;

            (void)ui_letters_said(c, q->said.text, i, x, y + ui_max(0, h - 17) / 2, UI_RAW(ink), UI_RAW(accent), UI_RAW((u32)shade), &wide);
            x += wide > 0 ? wide + ui_text_w(" ", UI_FONT_LARGE) : 0;
        }
        return 1;
    }
    if (q->said.text != NULL) {
        for (i = 0; i < q->said.lines; i++) {
            (void)ui_letters_said(c, q->said.text, i, x, y + ui_max(0, h - 34) / 2 + 17 * i, UI_RAW(ink), UI_RAW(accent), UI_RAW((u32)shade), NULL);
        }
        return 1;
    }
    if (q->words != NULL && q->words[0] != '\0') {
        /* a wide place: the DS's own line ends are not needed */
        snprintf(t, sizeof t, "%s", q->words);
        for (i = 0; w > 606 && t[i] != '\0'; i++) {
            t[i] = t[i] == '\n' ? ' ' : t[i];
        }
        const int lines = ui_clamp(ui_wrap(t, w, UI_FONT_LARGE, NULL, NULL), 1, 2);

        bw_words(c, x, y + ui_max(0, h - 17 * lines) / 2, w, 17, 0, 2, t, ink, shade);
        return 1;
    }
    return 0;
}

/*
 * games/bw2/themes/achroma/pieces.c -- Achroma's sheets, cards and shapes.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "achroma.h"

#define SHADOW 0x101018u

/* EIDOS_DEBUG_ACHROMA_FINE=1: the leaning edges of cards and shapes on window
 * pixels, as the sheets have them; without it they climb dot by dot. */
int ac_fine(const EidosUiCtx *c)
{
    static int on = -1;

    if (on < 0) {
        const char *s = getenv("EIDOS_DEBUG_ACHROMA_FINE");

        on = s != NULL && s[0] == '1';
    }
    return on && fx_sub(c) > 1;
}

/* n whole dots of one row. */
static void dots(EidosUiCtx *c, int x, int y, int n, u32 rgb, int a)
{
    const int sub = fx_sub(c);
    int i;

    for (i = 0; i < sub; i++) {
        fx_run_px(c, x * sub, (x + n) * sub, y * sub + i, rgb, a);
    }
}

void ac_box(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb)
{
    const int sub = fx_sub(c);
    int i;

    for (i = 0; i < h * sub; i++) {
        fx_run_px(c, x * sub, (x + w) * sub, y * sub + i, rgb, 255);
    }
}

float ac_floor(const EidosUiCtx *c, float v)
{
    const float sub = (float)fx_sub(c);

    return floorf(v * sub + 0.01f) / sub;
}

u32 ac_mix(u32 a, u32 b, float t)
{
    u32 out = 0;
    int i;

    for (i = 0; i < 24; i += 8) {
        const float x = (float)(a >> i & 255u);
        const float y = (float)(b >> i & 255u);

        out |= (u32)(int)(x + (y - x) * t) << i;
    }
    return out;
}

/* ---- sheets ---- */

float ac_edge(const AcSheet *s, float row)
{
    return s->x + s->down * AC_LEAN + ((float)s->foot - row) * AC_LEAN;
}

/* The lines along a sheet's edge, `in` dots inside it: hard steps, as the DS draws its frames. */
static u32 edge_line(const AcSheet *s, const AcPaper *p, float in)
{
    if (s->paper) {
        if (in < 1.0f) {
            return 0x101010u;
        }
        if (in < 4.5f) {
            return s->edge;
        }
        if (in < 5.5f) {
            return 0x101010u;
        }
        return in < 6.5f ? p->rim : p->cell[0] == 0xF0F0E8u ? 0xFFFFFFu : p->cell[0];
    }
    if (in < 1.0f) {
        return 0x101010u;
    }
    if (in < 3.5f) {
        return s->light ? 0xF8F8F8u : s->edge;
    }
    if (in < 4.5f) {
        return 0x101010u;
    }
    if (in < 5.5f) {
        return s->light ? 0xA0A0A0u : s->inner != 0 ? s->inner : 0x808080u;
    }
    return s->light ? 0xE8E8E0u : 0x181818u;
}

/* The ground's three bands (they darken away from the edge): the cell's colour and its lines'. */
static void ground_colours(const AcSheet *s, const AcPaper *p, int band, u32 *cell, u32 *line)
{
    static const u32 dark[3][2] = { { 0x282828u, 0x383838u }, { 0x202020u, 0x2C2C2Cu }, { 0x181818u, 0x222222u } };
    static const u32 light[3][2] = { { 0xF0F0E8u, 0xE0E0D8u }, { 0xE4E4DCu, 0xD8D8D0u }, { 0xDCDCD4u, 0xD0D0C8u } };

    if (s->paper) {
        *cell = p->cell[band];
        *line = p->line[band];
    } else {
        *cell = (s->light ? light : dark)[band][0];
        *line = (s->light ? light : dark)[band][1];
    }
}

static int ground_band(const AcSheet *s, float in)
{
    if (s->paper) {
        return in < 74.0f ? 0 : in < 150.0f ? 1 : 2;
    }
    return in < 56.0f ? 0 : in < 130.0f ? 1 : 2;
}

static int mod(int v, int n)
{
    const int r = v % n;

    return r < 0 ? r + n : r;
}

/* The dot a pixel belongs to. */
static int dot_of(int v, int sub)
{
    return v >= 0 ? v / sub : -((sub - 1 - v) / sub);
}

typedef struct SheetRow {
    const AcSheet *s;
    const AcPaper *p;
    int   sub;                  /* window pixels a dot */
    int   y;                    /* the window row */
    float edge;                 /* where the sheet begins on it, dots */
    float under;                /* how far it is below the sheet's top */
    float wide;                 /* the sheet's width across its edge, 0: to the window's side */
    float tab_end;
    int   ox, oy;               /* the ground's own corner */
} SheetRow;

/* How far a window column is inside the leaning edge. */
static float across(const SheetRow *r, int x)
{
    return AC_ACROSS * (((float)x + 0.5f) / (float)r->sub - r->edge);
}

static u32 ground_at(const SheetRow *r, int x, float in)
{
    const int n = r->s->paper ? 8 : 3;
    u32 cell, line;

    ground_colours(r->s, r->p, ground_band(r->s, in), &cell, &line);
    if (mod(dot_of(x, r->sub) - r->ox, n) == 0 || mod(dot_of(r->y, r->sub) - r->oy, n) == 0) {
        return line;
    }
    return cell;
}

/* One window pixel of a sheet, near an edge. */
static void sheet_pixel(EidosUiCtx *c, const SheetRow *r, int x)
{
    const float l = across(r, x);
    float k, cover;
    u32 col;

    if (l < -4.0f || (r->wide > 0.0f && l > r->wide + 4.0f)) {
        return;
    }
    k = fminf(l, r->under);
    if (r->wide > 0.0f) {
        k = fminf(k, r->wide - l);
    }
    if (r->s->tab > 0.0f) {
        const float at = ((float)x + 0.5f) / (float)r->sub;
        const float slant = (r->tab_end - at + r->under) * 0.7071f;
        const float u = fminf(l, fminf(r->under + 7.0f, slant));

        if (u > k) {
            k = r->wide > 0.0f ? fminf(u, fmaxf(k, r->wide - l)) : u;
        }
    }
    if (k < -3.0f) {
        return;
    }
    if (k < -0.17f) {
        fx_run_px(c, x, x + 1, r->y, SHADOW, 77);          /* a hard shadow on what lies under it */
        return;
    }
    cover = k * 3.0f + 0.5f;
    cover = cover > 1.0f ? 1.0f : cover < 0.0f ? 0.0f : cover;
    if (k > 6.7f) {
        col = ground_at(r, x, k > 7.0f ? l : k);
    } else {
        col = ac_mix(edge_line(r->s, r->p, k - 0.11f), edge_line(r->s, r->p, k + 0.11f), 0.5f);
    }
    fx_run_px(c, x, x + 1, r->y, col, (int)(cover * 255.0f + 0.5f));
}

/* The ground from column x0 to x1, in runs. */
static void ground_run(EidosUiCtx *c, const SheetRow *r, int x0, int x1)
{
    const float end[2] = { r->s->paper ? 74.0f : 56.0f, r->s->paper ? 150.0f : 130.0f };
    const int n = r->s->paper ? 8 : 3;
    int band;

    for (band = 0; band < 3 && x0 < x1; band++) {
        int stop = x1, dot;
        u32 cell, line;

        if (band < 2) {
            stop = (int)ceilf((end[band] / AC_ACROSS + r->edge) * (float)r->sub - 0.5f);
            while (stop > x0 && across(r, stop - 1) >= end[band]) {
                stop--;
            }
            while (stop < x1 && across(r, stop) < end[band]) {
                stop++;
            }
            stop = stop > x1 ? x1 : stop;
        }
        if (stop <= x0) {
            continue;
        }
        ground_colours(r->s, r->p, band, &cell, &line);
        if (mod(dot_of(r->y, r->sub) - r->oy, n) == 0) {
            fx_run_px(c, x0, stop, r->y, line, 255);
            x0 = stop;
            continue;
        }
        fx_run_px(c, x0, stop, r->y, cell, 255);
        dot = dot_of(x0, r->sub);
        dot += mod(r->ox - dot, n);
        for (; dot * r->sub < stop; dot += n) {
            const int a = dot * r->sub, b = a + r->sub;

            fx_run_px(c, a < x0 ? x0 : a, b > stop ? stop : b, r->y, line, 255);
        }
        x0 = stop;
    }
}

/* A row's middle, between the lines at its two ends: one colour, or the ground. */
static void sheet_middle(EidosUiCtx *c, const SheetRow *r, const AcPaper *paper, int x0, int x1)
{
    int x;

    if (r->under > 7.0f) {
        ground_run(c, r, x0, x1);
    } else if (r->under > 6.7f) {
        for (x = x0; x < x1; x++) {
            sheet_pixel(c, r, x);
        }
    } else if (r->under >= -0.17f) {
        const float cover = r->under * 3.0f + 0.5f;
        const u32 col = ac_mix(edge_line(r->s, paper, r->under - 0.11f), edge_line(r->s, paper, r->under + 0.11f), 0.5f);

        fx_run_px(c, x0, x1, r->y, col, cover >= 1.0f ? 255 : cover <= 0.0f ? 0 : (int)(cover * 255.0f + 0.5f));
    } else if (r->under >= -3.0f) {
        fx_run_px(c, x0, x1, r->y, SHADOW, 77);
    }
}

void ac_sheet(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper)
{
    const int sub = fx_sub(c);
    const float top = s->y + s->down;
    SheetRow r;
    int y = (int)((top - 12.0f) * (float)sub), left, up, w, h;

    if (!fx_bounds_px(c, &left, &up, &w, &h)) {
        return;
    }
    memset(&r, 0, sizeof r);
    r.s = s;
    r.p = paper;
    r.sub = sub;
    r.wide = s->wide * AC_ACROSS;
    r.ox = (int)s->x;
    r.oy = (int)s->down + s->foot - 360;
    r.tab_end = ac_edge(s, top) + s->tab;
    for (y = y < up ? up : y; y < h; y++) {
        const float row = ((float)y + 0.5f) / (float)sub;
        int x0, x1 = w, mid0, mid1, x;

        r.y = y;
        r.edge = ac_edge(s, row);
        r.under = row - top;
        x0 = (int)((r.edge - 6.0f) * (float)sub);
        mid0 = (int)((r.edge + 11.0f) * (float)sub);
        if (s->tab > 0.0f && r.under < 8.0f) {
            mid0 = (int)((r.tab_end + r.under + 12.0f) * (float)sub);
        }
        if (r.wide > 0.0f) {
            x1 = (int)((r.edge + s->wide + 6.0f) * (float)sub);
        }
        x0 = x0 < left ? left : x0;
        x1 = x1 > w ? w : x1;
        mid1 = r.wide > 0.0f ? (int)((r.edge + s->wide - 11.0f) * (float)sub) : x1;
        mid0 = mid0 < x0 ? x0 : mid0;
        mid1 = mid1 > x1 ? x1 : mid1;
        if (mid1 < mid0) {
            mid0 = mid1 = x1;
        }
        for (x = x0; x < mid0; x++) {
            sheet_pixel(c, &r, x);
        }
        if (mid1 > mid0) {
            sheet_middle(c, &r, paper, mid0, mid1);
        }
        for (x = mid1; x < x1; x++) {
            sheet_pixel(c, &r, x);
        }
    }
}

void ac_mesh_row(EidosUiCtx *c, int x0, int x1, int y, int rule, const int turn[2], const u32 col[3][2])
{
    const int sub = fx_sub(c);
    int band;

    for (band = 0; band < 3 && x0 < x1; band++) {
        const int stop = band < 2 && turn[band] < x1 ? turn[band] : x1;
        int dot;

        if (stop <= x0) {
            continue;
        }
        fx_run_px(c, x0, stop, y, col[band][rule], 255);
        dot = dot_of(x0, sub);
        dot += mod(-dot, 3);
        for (; !rule && dot * sub < stop; dot += 3) {
            const int a = dot * sub, b = a + sub;

            fx_run_px(c, a < x0 ? x0 : a, b > stop ? stop : b, y, col[band][1], 255);
        }
        x0 = stop;
    }
}

void ac_black_side(EidosUiCtx *c, float x, int foot, int light)
{
    const int sub = fx_sub(c);
    const AcSheet s = { .light = light, .edge = 0xF8F8F8u };
    u32 cell, line, col[3][2];
    int x0, y0, x1, y1, px, y, band;

    if (!fx_bounds_px(c, &x0, &y0, &x1, &y1)) {
        return;
    }
    for (band = 0; band < 3; band++) {
        ground_colours(&s, NULL, 2 - band, &cell, &line);
        col[band][0] = cell;
        col[band][1] = line;
    }
    for (y = y0; y < y1; y++) {
        const float edge = (x + ((float)foot - ((float)y + 0.5f) / (float)sub) * AC_LEAN) * (float)sub;
        const float across1 = AC_ACROSS / (float)sub;
        const int near = (int)(edge - 11.0f * (float)sub), end = (int)(edge + 6.0f * (float)sub);
        /* the bands, from the far one on: a pixel belongs to the one its middle is in */
        const int turn[2] = { (int)floorf(edge - 130.0f / across1 - 0.5f) + 1, (int)floorf(edge - 56.0f / across1 - 0.5f) + 1 };

        ac_mesh_row(c, x0, near < x1 ? near : x1, y, mod(dot_of(y, sub), 3) == 0, turn, (const u32 (*)[2])col);
        for (px = near < x0 ? x0 : near; px < end && px < x1; px++) {
            const float in = (edge - (float)px - 0.5f) * across1;
            const float cover = in * 3.0f + 0.5f;

            if (in < -0.17f) {
                const float a = (in + 4.0f) * 3.0f;

                fx_run_px(c, px, px + 1, y, SHADOW, a <= 0.0f ? 0 : a >= 1.0f ? 97 : (int)(97.0f * a));
                continue;
            }
            if (in > 6.7f) {
                fx_run_px(c, px, px + 1, y, col[2][mod(dot_of(px, sub), 3) == 0 || mod(dot_of(y, sub), 3) == 0], 255);
            } else {
                fx_run_px(c, px, px + 1, y, ac_mix(edge_line(&s, NULL, in - 0.11f), edge_line(&s, NULL, in + 0.11f), 0.5f),
                          cover >= 1.0f ? 255 : (int)(cover * 255.0f + 0.5f));
            }
        }
    }
}

/* ---- folder tabs ---- */

#define TABS 9
#define TABS_END 2              /* the last one ends this far from the canvas's right end */

typedef struct TabRow {
    float edge0;                /* the sheet's edge on the row under the tabs */
    float at[TABS + 1];         /* where each begins, from the edge */
    float gap;                  /* between two of them */
    float middle;               /* a name's middle from its face's */
    int n;
} TabRow;

/* How far a place is inside tab i: its left side leans, its right one falls back. */
static float in_tab(const TabRow *t, int i, float l, float x, float under)
{
    return fminf(fminf(l - t->at[i] * AC_ACROSS, under + (float)AC_TAB_RISE), (t->edge0 + t->at[i + 1] - t->gap - x + under) * 0.7071f);
}

static void tab_pixel(EidosUiCtx *c, const SheetRow *r, const TabRow *t, int x, int cur, int open)
{
    const float l = across(r, x), at = ((float)x + 0.5f) / (float)r->sub;
    const int light = r->s->light;
    float k = open ? fminf(l, r->under) : -99.0f, cover;
    u32 col;
    int i;

    if (l < -4.0f) {
        return;
    }
    for (i = 0; i < t->n; i++) {
        if ((i == cur) == open) {
            k = fmaxf(k, in_tab(t, i, l, at, r->under));
        }
    }
    if (k < -3.0f) {
        return;
    }
    if (k < -0.17f) {
        fx_run_px(c, x, x + 1, r->y, SHADOW, 77);
        return;
    }
    cover = k * 3.0f + 0.5f;
    if (open) {
        col = k > 6.7f ? ground_at(r, x, k > 7.0f ? l : k)
                       : ac_mix(edge_line(r->s, r->p, k - 0.11f), edge_line(r->s, r->p, k + 0.11f), 0.5f);
    } else if (k < 3.0f) {
        col = k < 1.0f ? AC_BLACK : k < 2.0f ? (light ? 0xF0F0E8u : 0x909090u) : light ? 0xA0A098u : AC_BLACK;
    } else {
        const int mesh = mod(dot_of(x, r->sub), 3) == 0 || mod(dot_of(r->y, r->sub), 3) == 0;

        col = light ? (mesh ? 0xB8B8B0u : 0xC4C4BCu) : mesh ? 0x404040u : 0x303030u;
    }
    fx_run_px(c, x, x + 1, r->y, col, cover >= 1.0f ? 255 : (int)(cover * 255.0f + 0.5f));
}

/* The closed tabs' line of names: the middle of what the letters take goes to the middle of the face. */
static int tab_names_y(int n, const char *const *name)
{
    int i, top = 2, end = 13;
    const u8 *p;

    for (i = 0; i < n; i++) {
        for (p = (const u8 *)name[i]; *p != 0; p++) {
            if (*p == 0xC3u && p[1] >= 0x80u && p[1] <= 0x9Du && p[1] != 0x87u) {
                top = 0;
            }
            if (strchr("gjpqyQ,;", *p) != NULL || (*p == 0xC3u && (p[1] == 0x87u || p[1] == 0xA7u))) {
                end = 15;
            }
        }
    }
    return (int)floorf(11.0f - (float)(top + end) / 2.0f);
}

static void tab_places(const AcSheet *s, const UiPageIn *in, float first, int n, const char *const *name, TabRow *t)
{
    float sum = 0.0f;
    int i;

    memset(t, 0, sizeof *t);
    t->n = n > TABS ? TABS : n;
    t->edge0 = ac_edge(s, s->y);
    if (first > 0.0f) {
        /* a width for all, wider only for a longer word */
        float wide = 92.0f;

        for (i = 0; i < t->n; i++) {
            wide = fmaxf(wide, (float)ui_text_w(name[i], UI_FONT_LARGE) + 34.0f);
        }
        /* long words in a narrow window: closer together, none runs out of the canvas */
        wide = fminf(wide, ((float)(in->w - in->safe_r - 4) - t->edge0 - first) / (float)(t->n > 0 ? t->n : 1));
        for (i = 0; i <= t->n; i++) {
            t->at[i] = first + (float)i * wide;
        }
        t->gap = 8.0f;
        t->middle = -3.2f;
        return;
    }
    t->gap = 2.0f;
    t->middle = -5.6f;
    for (i = 0; i < t->n; i++) {
        sum += (float)ui_text_w(name[i], UI_FONT_LARGE);
    }
    /* every tab as wide as its word, all of them together to the canvas's right end */
    for (i = 0; i < t->n; i++) {
        t->at[i + 1] = t->at[i] + (float)ui_text_w(name[i], UI_FONT_LARGE) + ((float)(in->w - TABS_END) - t->edge0 - sum) / (float)t->n;
    }
}

void ac_tab_spots(const AcSheet *s, const UiPageIn *in, float first, int n, const char *const *name, UiSpot *spot)
{
    TabRow t;
    int i;

    tab_places(s, in, first, n, name, &t);
    for (i = 0; i < t.n; i++) {
        spot[i].r.x = (int)(t.edge0 + t.at[i] + (float)AC_TAB_RISE * AC_LEAN);
        spot[i].r.y = (int)s->y - AC_TAB_RISE;
        spot[i].r.w = (int)(t.at[i + 1] - t.at[i] - (float)AC_TAB_RISE - (float)AC_TAB_RISE * AC_LEAN);
        spot[i].r.h = AC_TAB_RISE;
        spot[i].lean_l = AC_LEAN;
        spot[i].lean_r = -1.0f;
        spot[i].turn = 0;
    }
}

void ac_tabs(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper, const UiPageIn *in, float first, int n, const char *const *name, int cur)
{
    const int sub = fx_sub(c), top = (int)s->y - AC_TAB_RISE;
    AcSheet body = *s;
    EidosUiRect saved;
    TabRow t;
    SheetRow r;
    int left, up, w, h, x, y, i, open;

    if (!fx_bounds_px(c, &left, &up, &w, &h)) {
        return;
    }
    tab_places(s, in, first, n, name, &t);
    memset(&r, 0, sizeof r);
    r.s = s;
    r.p = paper;
    r.sub = sub;
    r.ox = (int)s->x;
    r.oy = s->foot - 360;
    for (open = 0; open < 2; open++) {
        const int from = (top - 3) * sub, end = ((int)s->y + (open ? 8 : 4)) * sub;

        for (y = from < up ? up : from; y < end && y < h; y++) {
            const float row = ((float)y + 0.5f) / (float)sub;

            r.y = y;
            r.edge = ac_edge(s, row);
            r.under = row - s->y;
            x = (int)((r.edge - 6.0f) * (float)sub);
            for (x = x < left ? left : x; x < w; x++) {
                tab_pixel(c, &r, &t, x, cur, open);
            }
        }
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, (int)s->y + 8, in->w, in->h);
    body.tab = 0.0f;
    ac_sheet(c, &body, paper);
    ui_pop(c, 0, 0, &saved);
    for (i = 0; i < t.n; i++) {
        const float mid = t.edge0 + (t.at[i] + t.at[i + 1] + 10.0f * AC_LEAN) / 2.0f + t.middle - (i != cur ? 1.8f : 0.0f);
        const float w = (float)ui_text_w(name[i], UI_FONT_LARGE), room = t.at[i + 1] - t.at[i] - w;
        /* its right side slopes more than its left: a word that nearly fills it stands further left */
        const float a = mid - w / 2.0f - (first > 0.0f && room < 42.0f ? fminf((42.0f - room) * 0.45f, 3.0f) : 0.0f);

        if (i == cur) {
            ac_ink(c, paper, a, (float)(top + 6 - s->name_up), name[i], UI_FONT_LARGE, 3);
        } else {
            ac_text(c, a, (float)(top + tab_names_y(n, name)), name[i], s->light ? 0xF0F0F0u : 0xB0B0B0u, s->light, UI_FONT_LARGE, 3);
        }
    }
}

/* ---- shapes ---- */

static int inside(const FxPoint *p, int n, float x, float y)
{
    int i;

    for (i = 0; i < n; i++) {
        const FxPoint a = p[i], b = p[(i + 1) % n];

        if ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) < 0.0f) {
            return 0;
        }
    }
    return 1;
}

/* A shape's ends on one window row, in window pixels.  Level and upright
 * edges stay on whole dots.  soft: the pixels an end takes to fade. */
static int shape_ends(const FxPoint *p, int n, float row, float fine, float sub, float end[2], float soft[2])
{
    int i;

    end[0] = -1e9f;
    end[1] = 1e9f;
    soft[0] = soft[1] = 0.0f;
    for (i = 0; i < n; i++) {
        const FxPoint a = p[i], b = p[(i + 1) % n];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const int right = dy > 0.0f;
        float x;

        if (dy == 0.0f) {
            if (dx * (row - a.y) < 0.0f) {
                return 0;
            }
            continue;
        }
        x = dx == 0.0f ? (right ? floorf(a.x + 0.5f) : ceilf(a.x - 0.5f)) * sub : (a.x + (fine - a.y) * dx / dy) * sub;
        if (right ? x < end[1] : x > end[0]) {
            end[right] = x;
            soft[right] = dx == 0.0f ? 0.0f : fmaxf(1.0f, fabsf(dx / dy));
        }
    }
    return end[0] < end[1];
}

/* How much of a pixel lies inside an end, `in` pixels from its middle. */
static float part_of(float in, float soft)
{
    const float v = soft > 0.0f ? in / soft + 0.5f : in > 0.0f ? 1.0f : 0.0f;

    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static void shape_fine(EidosUiCtx *c, const FxPoint *p, int n, float y0, float y1, u32 top, u32 low, int alpha, int carbon)
{
    const int sub = fx_sub(c);
    int left, up, w, h, y;

    if (!fx_bounds_px(c, &left, &up, &w, &h)) {
        return;
    }
    y = (int)floorf(y0 - 1.0f) * sub;
    h = (int)(y1 + 1.0f) * sub < h ? (int)(y1 + 1.0f) * sub : h;
    for (y = y < up ? up : y; y < h; y++) {
        const int dot = dot_of(y, sub);
        const float row = (float)dot + 0.5f;
        const u32 col = (row - y0) * 2.0f < y1 - y0 ? top : low;
        const u32 mesh = ac_mix(col, 0xFFFFFFu, 0.07f);
        const int ruled = carbon && mod(dot, 3) == 0;
        float end[2], soft[2];
        int x0, x1, m0, m1, x;

        if (!shape_ends(p, n, row, ((float)y + 0.5f) / (float)sub, (float)sub, end, soft)) {
            continue;
        }
        x0 = (int)floorf(fmaxf(end[0] - soft[0], (float)left));
        x1 = (int)ceilf(fminf(end[1] + soft[1], (float)w));
        m0 = (int)ceilf(fmaxf(end[0] + soft[0], (float)left));
        m1 = (int)floorf(fminf(end[1] - soft[1], (float)w));
        if (m1 <= m0) {
            m0 = m1 = x1;
        }
        for (x = x0; x < x1; x++) {
            const float at = (float)x + 0.5f;
            const float in = part_of(at - end[0], soft[0]) + part_of(end[1] - at, soft[1]) - 1.0f;

            if (x == m0) {
                x = m1;
                if (x >= x1) {
                    break;
                }
                x--;
                continue;
            }
            if (in > 0.0f) {
                fx_run_px(c, x, x + 1, y, ruled || (carbon && mod(dot_of(x, sub), 3) == 0) ? mesh : col, (int)((float)alpha * in + 0.5f));
            }
        }
        if (m1 <= m0) {
            continue;
        }
        if (!carbon || ruled) {
            fx_run_px(c, m0, m1, y, ruled ? mesh : col, alpha);
            continue;
        }
        for (x = m0; x < m1;) {
            const int lined = mod(dot_of(x, sub), 3) == 0;
            int stop = (dot_of(x, sub) + (lined ? 1 : 3 - mod(dot_of(x, sub), 3))) * sub;

            stop = stop > m1 ? m1 : stop;
            fx_run_px(c, x, stop, y, lined ? mesh : col, alpha);
            x = stop;
        }
    }
}

void ac_shape(EidosUiCtx *c, const FxPoint *p, int n, u32 top, u32 low, int alpha, int carbon)
{
    float x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
    int i, x, y;

    for (i = 1; i < n; i++) {
        x0 = fminf(x0, p[i].x);
        x1 = fmaxf(x1, p[i].x);
        y0 = fminf(y0, p[i].y);
        y1 = fmaxf(y1, p[i].y);
    }
    if (ac_fine(c)) {
        shape_fine(c, p, n, y0, y1, top, low, alpha, carbon);
        return;
    }
    for (y = (int)floorf(y0 - 1.0f); y < (int)(y1 + 1.0f); y++) {
        const float row = (float)y + 0.5f;
        const u32 col = (row - y0) * 2.0f < y1 - y0 ? top : low;
        const u32 mesh = ac_mix(col, 0xFFFFFFu, 0.07f);
        int a = (int)floorf(x0 - 1.0f), b = (int)(x1 + 1.0f);

        while (a < b && !inside(p, n, (float)a + 0.5f, row)) {
            a++;
        }
        while (b > a && !inside(p, n, (float)b - 0.5f, row)) {
            b--;
        }
        if (a >= b) {
            continue;
        }
        if (!carbon || mod(y, 3) == 0) {
            dots(c, a, y, b - a, carbon ? mesh : col, alpha);
            continue;
        }
        for (x = a; x < b; x++) {
            dots(c, x, y, 1, mod(x, 3) == 0 ? mesh : col, alpha);
        }
    }
}

/* ---- cards ---- */

static const u32 *card_colours(const AcCard *k, const AcPaper *paper)
{
    static const u32 dark[6][8] = {
        { 0 },
        { 0x60A0F8u, 0x68B8D8u, 0x60A0F8u, 0x205878u, 0x205878u, 0x103850u, 0x205878u, 0x103850u },
        { 0xF898A8u, 0x101010u, 0xE04868u, 0x501020u, 0x601828u, 0x881830u, 0x601828u, 0x881830u },
        { 0x505050u, 0x181818u, 0x181818u, 0x181818u, 0x202020u, 0x202020u, 0x202020u, 0x202020u },
        { 0x686090u, 0xF8F8F8u, 0x686090u, 0x303060u, 0x384068u, 0x384068u, 0x201840u, 0x201840u },
        { 0xF8F8F8u, 0x101010u, 0xF8F8F8u, 0x101010u, 0x707070u, 0x505050u, 0x707070u, 0x505050u },
    };
    static const u32 light[2][8] = {
        { 0x303030u, 0xF8F8F8u, 0x989890u, 0xF8F8F8u, 0xE4E4DCu, 0xF0F0E8u, 0xE4E4DCu, 0xF0F0E8u },
        { 0xE02020u, 0x101010u, 0xE02020u, 0x101010u, 0x282828u, 0x404040u, 0x282828u, 0x404040u },
    };

    if (k->light && k->paint != AC_FAINTED && k->paint != AC_EMPTY) {
        return light[k->paint == AC_CHOSEN || k->paint == AC_PARTY_CHOSEN];
    }
    return k->paint == AC_REST ? paper->card : dark[k->paint];
}

/* A dot of a card's face, inside its four lines; (fx, fy) is the place its leaning borders are asked for. */
static u32 card_face(const AcCard *k, const u32 *q, int x, int y, float fx, float fy, float lean)
{
    const float py = (float)y + 0.5f;
    const int right = fx - k->x0 - k->tab - 4.0f > fy - k->y - 6.0f;
    u32 v = q[(k->paint == AC_PARTY ? (py > k->y + k->h * 0.62f) * 2 : right) + 4];

    if (k->tab <= 0.0f && k->paint < AC_EMPTY && k->cap_rgb == 0) {
        const float lit = 40.0f + (k->upright0 ? k->h * AC_LEAN / 2.0f : 0.0f);

        v = q[5];
        if (fx - k->x0 - lean < lit) {
            const int rest = k->paint == AC_REST;

            v = ac_mix(v, k->light && rest ? 0xFFFFFFu : 0xB8C0C8u, k->light && !rest ? 0.15f : 0.42f);
        }
    } else if (k->paint == AC_REST && !right && (x % 3 == 0 || y % 3 == 0)) {
        v = k->light ? 0xD8D8D0u : 0x2C2C2Cu;
    }
    if (k->paint == AC_PARTY && !k->light && y % 2 == 0) {
        v = ac_mix(v, 0xFFFFFFu, 0.035f);
    }
    return v;
}

/* A place (fx, fy) of a card in the dot (x, y): its colour, and how much of it shows (0: none).
 * Level and upright lines go by the dot's middle, leaning ones by the place. */
static int card_at(const AcCard *k, const u32 *q, int fine, int x, int y, float fx, float fy, u32 *rgb)
{
    const float px = (float)x + 0.5f, py = (float)y + 0.5f;
    const float middle = k->y + k->h / 2.0f, lean = (middle - fy) * AC_LEAN;
    const float top = k->tab > 0.0f ? k->y + 6.0f : k->y, foot = k->y + k->h - py;
    const float l = k->upright0 ? px - k->x0 : (fx - k->x0 - lean) * AC_ACROSS;
    const float r = k->upright1 ? k->x1 - px : (k->x1 + lean - fx) * AC_ACROSS;
    float in = fminf(fminf(l, r), fminf(foot, py - top));
    u32 v;

    if (k->tab > 0.0f) {
        const float slant = (k->x0 + k->tab - top + fy - fx) * 0.7071f + 4.0f;
        const float u = fminf(fminf(l, foot), fminf(py - k->y, slant));

        in = u > in ? u : in;
    }
    if (in <= 0.0f) {
        *rgb = SHADOW;          /* two dots to the right and down */
        return k->paint != AC_EMPTY && l > 2.0f && r > -2.0f && foot > -2.0f && py > top + 2.0f && in > -2.5f ? 89 : 0;
    }
    if (in < 4.0f) {
        if (k->paint == AC_EMPTY && in >= 1.0f) {
            return 0;
        }
        v = q[(int)in];
    } else if (k->paint == AC_EMPTY) {
        if (fine ? fmodf(fx + fy + 0.5f, 4.0f) >= 1.0f : (x + y) % 4 != 0) {
            return 0;
        }
        v = k->light ? 0xA0A098u : 0x303030u;
    } else {
        v = card_face(k, q, x, y, fx, fy, lean);
    }
    if (k->cap_rgb != 0 && in >= 1.0f && l < k->cap + 1.0f) {
        v = l > k->cap ? 0x101010u : ac_mix(k->cap_rgb, py < middle ? 0xFFFFFFu : 0u, py < middle ? 0.15f : 0.28f);
    }
    if (k->flash > 0) {
        v = ac_mix(v, 0xFFFFFFu, (float)k->flash / 255.0f * 0.55f);
    }
    *rgb = v;
    return 255;
}

static int card_dot(const AcCard *k, const u32 *q, int x, int y, u32 *rgb)
{
    return card_at(k, q, 0, x, y, (float)x + 0.5f, (float)y + 0.5f, rgb);
}

/* A window pixel where a leaning edge crosses its dot: the mean of three places in it. */
static int card_pixel(const AcCard *k, const u32 *q, int x, int y, float fx, float fy, float px, u32 *rgb)
{
    int sum[3] = { 0, 0, 0 }, all = 0, i, j;

    for (i = -1; i < 2; i++) {
        u32 v = 0;
        const int a = card_at(k, q, 1, x, y, fx + (float)i * px / 3.0f, fy, &v);

        all += a;
        for (j = 0; j < 3; j++) {
            sum[j] += a * (int)(v >> (8 * j) & 255u);
        }
    }
    *rgb = 0;
    for (j = 0; all > 0 && j < 3; j++) {
        *rgb |= (u32)((sum[j] + all / 2) / all) << (8 * j);
    }
    return (all + 1) / 3;
}

typedef struct CardRun {
    int from, a;
    u32 rgb;
} CardRun;

static void card_run(EidosUiCtx *c, CardRun *run, int x, int y, u32 rgb, int a)
{
    if (a == run->a && (a == 0 || rgb == run->rgb)) {
        return;
    }
    if (run->a > 0) {
        fx_run_px(c, run->from, x, y, run->rgb, run->a);
    }
    run->from = x;
    run->a = a;
    run->rgb = rgb;
}

/* The dots of a row that a leaning line may cross, as spans in dots. */
static int card_lines(const AcCard *k, float py, float at[4][2])
{
    const float lean = (k->y + k->h / 2.0f - py) * AC_LEAN, l = k->x0 + (k->upright0 ? 0.0f : lean), r = k->x1 + (k->upright1 ? 0.0f : lean);
    const float line[4][2] = {
        { l - 4.0f, l + fmaxf(4.0f, k->cap_rgb != 0 ? k->cap + 1.0f : 0.0f) / AC_ACROSS + 1.0f },
        { r - 4.0f / AC_ACROSS - 1.0f, r + 4.0f },
        { k->x0 + k->tab + py - k->y - 14.0f, k->x0 + k->tab + py - k->y + 7.0f },          /* a tab's end, and the shine behind it */
        { l + 38.0f, l + 42.0f + k->h * AC_LEAN },
    };

    memcpy(at, line, sizeof line);
    return 4;
}

static int card_near(float at[4][2], int n, int x)
{
    int i;

    for (i = 0; i < n; i++) {
        if ((float)(x + 1) > at[i][0] && (float)x < at[i][1]) {
            return 1;
        }
    }
    return 0;
}

/* The dots x0 to x1 - 1 of one row, all of them near a leaning line, on window pixels: one whose two
 * ends look alike is laid down whole. */
static void card_fine(EidosUiCtx *c, const AcCard *k, const u32 *q, int x0, int x1, int row)
{
    const int sub = fx_sub(c);
    const float px = 1.0f / (float)sub;
    int x, y, i;

    for (y = row * sub; y < (row + 1) * sub; y++) {
        const float fy = ((float)y + 0.5f) * px;
        CardRun run = { 0, 0, 0 };

        for (x = x0; x < x1; x++) {
            u32 v = 0, v1 = 0;
            const int a = card_at(k, q, 1, x, row, (float)x + px / 6.0f, fy, &v);
            const int a1 = card_at(k, q, 1, x, row, (float)(x + 1) - px / 6.0f, fy, &v1);

            if (a == a1 && (a == 0 || v == v1)) {
                card_run(c, &run, x * sub, y, v, a);
                continue;
            }
            for (i = 0; i < sub; i++) {
                const int one = card_pixel(k, q, x, row, (float)x + ((float)i + 0.5f) * px, fy, px, &v);

                card_run(c, &run, x * sub + i, y, v, one);
            }
        }
        card_run(c, &run, x1 * sub, y, 0, 0);
    }
}

void ac_card(EidosUiCtx *c, const AcCard *k, const AcPaper *paper)
{
    const u32 *q = card_colours(k, paper);
    const int x0 = (int)(fminf(k->x0, k->x1) - k->h), x1 = (int)(k->x1 + k->h);
    const int fine = ac_fine(c);
    float line[4][2];
    int x, y, n = 0;

    for (y = (int)k->y; y < (int)(k->y + k->h) + 2; y++) {
        u32 run_rgb = 0;
        int from = x0, run_a = 0;
        int near_from = x0 - 1;

        if (fine) {
            n = card_lines(k, (float)y + 0.5f, line);
        }

        for (x = x0; x <= x1; x++) {
            u32 v = 0;
            const int near = fine && x < x1 && (k->paint == AC_EMPTY || card_near(line, n, x));
            const int a = near ? 0 : x < x1 ? card_dot(k, q, x, y, &v) : -1;

            if (near && near_from < x0) {
                near_from = x;
            } else if (!near && near_from >= x0) {
                card_fine(c, k, q, near_from, x, y);
                near_from = x0 - 1;
            }

            if (a == run_a && (a == 0 || v == run_rgb)) {
                continue;
            }
            if (run_a > 0) {
                dots(c, from, y, x - from, run_rgb, run_a);
            }
            from = x;
            run_a = a;
            run_rgb = v;
        }
    }
}

/* ---- strips ---- */

void ac_strip(EidosUiCtx *c, float x0, float x1, float y, float h, float in, u32 top, u32 low)
{
    const FxPoint p[4] = {
        { x0 + in + (h - in) * AC_LEAN, y + in },
        { x1 - in + (h - in) * AC_LEAN, y + in },
        { x1 - in + in * AC_LEAN, y + h - in },
        { x0 + in + in * AC_LEAN, y + h - in },
    };

    ac_shape(c, p, 4, top, low, 255, 0);
}

void ac_small_card(EidosUiCtx *c, float x, float w, float y, float h, u32 rgb, u32 face)
{
    ac_strip(c, x, x + w, y, h, 0.0f, 0xA0A0A0u, 0xA0A0A0u);
    ac_strip(c, x, x + w, y, h, 1.0f, AC_BLACK, AC_BLACK);
    ac_strip(c, x, x + w, y, h, 2.0f, face, face);
    if (rgb != 0) {
        const FxPoint p[4] = {
            { x + 1.0f + (h - 1.0f) * AC_LEAN, y + 1.0f },
            { x + 5.0f + (h - 1.0f) * AC_LEAN, y + 1.0f },
            { x + 5.0f + AC_LEAN, y + h - 1.0f },
            { x + 1.0f + AC_LEAN, y + h - 1.0f },
        };

        ac_shape(c, p, 4, AC_CAP_TOP(rgb), AC_CAP_LOW(rgb), 255, 0);
    }
}

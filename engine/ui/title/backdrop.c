/*
 * engine/ui/title/backdrop.c -- the ground behind the title menu and its parts.
 */

#include "title.h"
#include "fine.h"

/* ---- the backdrop: the title's checkered floor, seen in perspective ---- */

static int ifloor(float f)
{
    int i = (int)f;

    return (float)i > f ? i - 1 : i;
}

static u32 rgb3(int r, int g, int b)
{
    r = ui_clamp(r, 0, 255);
    g = ui_clamp(g, 0, 255);
    b = ui_clamp(b, 0, 255);
    return ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

/* A dark floor of two greys that drifts toward the viewer, a cool light
 * behind the middle and a dark rim (the title's own colours).  Pokemon
 * White's title has the same floor in its own colours: a white sky and two
 * light greys (C3 and 96 at the near edge on its DS screen) that fade to
 * white at the horizon, a little darker toward the corners. */
/* The colour of the cell at (x, y) of the W x H floor, its tile light (chk 1) or dark. */
static u32 backdrop_color(int white, int x, int y, int W, int H, int hy, float t, int chk)
{
    float dx = ((float)x - (float)W * 0.5f) / ((float)W * 0.5f);
    float dy = ((float)y - (float)H * 0.46f) / ((float)H * 0.5f);
    float rr = dx * dx * 0.7f + dy * dy;
    float fade = t < 0.45f ? t / 0.45f : 1.0f;
    int r, g, b, v;

    if (white) {
        float rim = 1.0f - 0.22f * (rr > 1.0f ? 1.0f : rr);

        v = 255;
        if (y >= hy) {
            v = 255 - (int)((chk ? 60.0f : 105.0f) * fade);
        }
        v = (int)((float)v * rim);
        return rgb3(v, v, v);
    } else {
        float rim = 1.0f - 0.62f * (rr > 1.0f ? 1.0f : rr);
        float glow = 1.0f - rr * 1.6f;

        if (y < hy) {
            v = 5 + (int)(8.0f * (float)y / (float)hy);
        } else {
            v = (int)((chk ? 52.0f : 15.0f) * fade);
        }
        r = v;
        g = v + 1;
        b = v + 3;
        if (glow > 0.0f) {
            int gl = (int)(34.0f * glow * glow);

            r += gl / 4;
            g += gl / 2;
            b += gl;
        }
        return rgb3((int)((float)r * rim), (int)((float)g * rim), (int)((float)b * rim));
    }
}

/* The floor of one size and game: each cell's dark and light colour, and whether its column is an odd one (u's
 * parity).  What a frame changes is only where the rows' tiles are (w's parity). */
static struct {
    int W, H, white;
    u32 *col;                       /* two a cell: dark, light */
    u8 *odd;
} g_floor;

static int floor_ready(int W, int H, int white)
{
    const int nx = (W + 1) / 2, ny = (H + 1) / 2, hy = H * 30 / 100;
    int x, y;

    if (g_floor.col != NULL && g_floor.W == W && g_floor.H == H && g_floor.white == white) {
        return 1;
    }
    free(g_floor.col);
    free(g_floor.odd);
    g_floor.col = (u32 *)malloc((size_t)nx * (size_t)ny * 2u * sizeof *g_floor.col);
    g_floor.odd = (u8 *)malloc((size_t)nx * (size_t)ny);
    if (g_floor.col == NULL || g_floor.odd == NULL) {
        free(g_floor.col);
        free(g_floor.odd);
        g_floor.col = NULL;
        g_floor.odd = NULL;
        return 0;
    }
    for (y = 0; y < H; y += 2) {
        float t = y < hy ? 0.0f : (float)(y - hy + 1) / (float)(H - hy);
        float z = 1.0f / (t + 0.07f);

        for (x = 0; x < W; x += 2) {
            const size_t k = (size_t)(y / 2) * (size_t)nx + (size_t)(x / 2);
            float dx = ((float)x - (float)W * 0.5f) / ((float)W * 0.5f);

            g_floor.odd[k] = (u8)(y >= hy ? ifloor(dx * (float)W * 0.5f * z / 52.0f) & 1 : 0);
            g_floor.col[k * 2u] = backdrop_color(white, x, y, W, H, hy, t, 0);
            g_floor.col[k * 2u + 1u] = backdrop_color(white, x, y, W, H, hy, t, 1);
        }
    }
    g_floor.W = W;
    g_floor.H = H;
    g_floor.white = white;
    return 1;
}

static int g_floor_frame;           /* the frame the floor was last drawn for */

/* The rows' tiles at y of a floor H high: 0 or 1 (w's parity). */
static int floor_row(int y, int H, float scroll)
{
    const int hy = H * 30 / 100;
    const float t = y < hy ? 0.0f : (float)(y - hy + 1) / (float)(H - hy);

    return y >= hy ? ifloor(1.0f / (t + 0.07f) * 1.15f + scroll) & 1 : 0;
}

/*
 * The same floor for the style cards, a third the size: one picture of w x h pixels a frame, under all the cards.  Two
 * pictures are kept, every row of tiles even and every row odd, and a frame takes each line from one of them (from both
 * where two rows of tiles meet).
 */
static struct {
    int w, h, W, H, white, frame;
    u8 *row[2], *now;
} g_small;

void title_backdrop_small_drop(void)
{
    free(g_small.row[0]);
    free(g_small.row[1]);
    free(g_small.now);
    memset(&g_small, 0, sizeof g_small);
}

static int small_ready(int w, int h, int W, int H, int white)
{
    const int nx = (W + 1) / 2;
    int x, y, i, r;

    if (g_small.now != NULL && g_small.w == w && g_small.h == h && g_small.W == W && g_small.H == H
        && g_small.white == white) {
        return 1;
    }
    title_backdrop_small_drop();
    if (!floor_ready(W, H, white)) {
        return 0;
    }
    g_small.row[0] = (u8 *)malloc((size_t)w * (size_t)h * 4u);
    g_small.row[1] = (u8 *)malloc((size_t)w * (size_t)h * 4u);
    g_small.now = (u8 *)malloc((size_t)w * (size_t)h * 4u);
    if (g_small.row[0] == NULL || g_small.row[1] == NULL || g_small.now == NULL) {
        title_backdrop_small_drop();
        return 0;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            for (r = 0; r < 2; r++) {
                u32 sum[3] = { 0, 0, 0 };

                /* the mean of four places in the pixel */
                for (i = 0; i < 4; i++) {
                    const int cx = (4 * x + 1 + 2 * (i & 1)) * W / (4 * w) / 2, cy = (4 * y + 1 + (i & 2)) * H / (4 * h) / 2;
                    const size_t k = (size_t)cy * (size_t)nx + (size_t)cx;
                    const u32 col = g_floor.col[k * 2u + (size_t)(g_floor.odd[k] ^ r)];

                    sum[0] += col >> 16 & 255u;
                    sum[1] += col >> 8 & 255u;
                    sum[2] += col & 255u;
                }
                for (i = 0; i < 3; i++) {
                    g_small.row[r][((size_t)y * (size_t)w + (size_t)x) * 4u + (size_t)i] = (u8)(sum[i] / 4u);
                }
                g_small.row[r][((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] = 255;
            }
        }
    }
    g_small.w = w;
    g_small.h = h;
    g_small.W = W;
    g_small.H = H;
    g_small.white = white;
    g_small.frame = g_floor_frame - 1;
    return 1;
}

void title_backdrop_small(EidosUiCtx *c, int x, int y, int w, int h)
{
    const int H = c->canvas->h;
    const float scroll = (float)g_floor_frame * 0.010f;
    UiImage im = { w, h, NULL };
    int i, j;

    if (title_has_scene() || !small_ready(w, h, c->canvas->w, H, tt_white())) {
        return;
    }
    if (g_small.frame != g_floor_frame) {
        const size_t line = (size_t)w * 4u;

        for (i = 0; i < h; i++) {
            const int a = floor_row((4 * i + 1) * H / (4 * h) / 2 * 2, H, scroll);
            const int b = floor_row((4 * i + 3) * H / (4 * h) / 2 * 2, H, scroll);
            const u8 *p = g_small.row[a] + (size_t)i * line, *q = g_small.row[b] + (size_t)i * line;
            u8 *out = g_small.now + (size_t)i * line;

            if (a == b) {
                memcpy(out, p, line);
            } else {
                for (j = 0; j < (int)line; j++) {
                    out[j] = (u8)((p[j] + q[j]) >> 1);
                }
            }
        }
        g_small.frame = g_floor_frame;
    }
    im.rgba = g_small.now;
    fx_image(c, (float)x, (float)y, &im, 1, 255, 0, 0);
}

/* The floor over the whole canvas from the kept colours: a line of pixels for each line of cells, and its copies. */
static void floor_lay(EidosUiCanvas *cv, float scroll, int dim)
{
    const int W = cv->w, H = cv->h, s = ui_canvas_sub(cv), nx = (W + 1) / 2;
    const size_t line = (size_t)W * (size_t)s * 4u;
    u8 dark[256];
    int x, y, i;

    ui_paint_touch(cv);
    for (i = 0; i < 256; i++) {
        const int v = i * (255 - dim) + 127;

        dark[i] = (u8)((v + 1 + (v >> 8)) >> 8);        /* ui_fill's own sum over an opaque pixel */
    }
    for (y = 0; y < H; y += 2) {
        const int row = floor_row(y, H, scroll), lines = ui_min(2, H - y) * s;
        const u32 *col = g_floor.col + (size_t)(y / 2) * (size_t)nx * 2u;
        const u8 *odd = g_floor.odd + (size_t)(y / 2) * (size_t)nx;
        u8 *first = cv->rgba + (size_t)(y * s) * line, *d = first;
        u32 cur = ~0u, out = 0;

        for (x = 0; x < nx; x++) {
            const u32 is = col[2 * x + (odd[x] ^ row)];

            if (is != cur) {
                const u32 rgb = ui_theme_color(is);

                cur = is;
                out = (u32)dark[rgb >> 16 & 255u] | (u32)dark[rgb >> 8 & 255u] << 8 | (u32)dark[rgb & 255u] << 16
                      | 0xFF000000u;
            }
            for (i = ui_min(2, W - 2 * x) * s; i > 0; i--, d += 4) {
                memcpy(d, &out, 4);
            }
        }
        for (i = 1; i < lines; i++) {
            memcpy(first + (size_t)i * line, first, line);
        }
    }
}

/*
 * The floor where the interface is kept as a list (kit.c): two whole pictures, the rows' tiles one way and the other, so
 * that a frame changes only the rows that moved.  They hold the active theme's colours: `raw` lists every colour of the
 * floor once and `as` what the theme made of it, and a theme that makes something else of one makes the pictures anew.
 */
static struct {
    int W, H, white;
    u32 *pic;                       /* 2 of pw x ph */
    int pw, ph;
    u32 *raw, *as, n;
    u32 serial;
} g_keep;

static int by_value(const void *a, const void *b)
{
    const u32 x = *(const u32 *)a, y = *(const u32 *)b;

    return x < y ? -1 : x > y;
}

static void keep_free(void)
{
    free(g_keep.pic);
    free(g_keep.raw);
    free(g_keep.as);
    g_keep.pic = g_keep.raw = g_keep.as = NULL;
    g_keep.W = 0;
}

static int keep_ready(EidosUiCtx *c, int W, int H, int white)
{
    const int nx = (W + 1) / 2, ny = (H + 1) / 2;
    const size_t cells = (size_t)nx * (size_t)ny;
    u32 i, n;
    int x, y, which;

    if (g_keep.pic != NULL && g_keep.W == W && g_keep.H == H && g_keep.white == white) {
        for (i = 0; i < g_keep.n && ui_theme_color(g_keep.raw[i]) == g_keep.as[i]; i++) {
        }
        if (i == g_keep.n) {
            return 1;
        }
    }
    ui_paint_touch(c->canvas);      /* (nothing noted goes by the old one) */
    keep_free();
    g_keep.serial++;
    g_keep.pw = nx * 2;
    g_keep.ph = ny * 2;
    g_keep.pic = (u32 *)malloc(cells * 8u * sizeof *g_keep.pic);
    g_keep.raw = (u32 *)malloc(cells * 2u * sizeof *g_keep.raw);
    if (g_keep.pic == NULL || g_keep.raw == NULL) {
        keep_free();
        return 0;
    }
    memcpy(g_keep.raw, g_floor.col, cells * 2u * sizeof *g_keep.raw);
    qsort(g_keep.raw, cells * 2u, sizeof *g_keep.raw, by_value);
    for (i = 0, n = 0; i < cells * 2u; i++) {
        if (n == 0u || g_keep.raw[i] != g_keep.raw[n - 1u]) {
            g_keep.raw[n++] = g_keep.raw[i];
        }
    }
    g_keep.n = n;
    g_keep.as = (u32 *)malloc(n * sizeof *g_keep.as);
    if (g_keep.as == NULL) {
        keep_free();
        return 0;
    }
    for (i = 0; i < n; i++) {
        g_keep.as[i] = ui_theme_color(g_keep.raw[i]);
    }
    for (which = 0; which < 2; which++) {
        for (y = 0; y < ny; y++) {
            u32 *to = g_keep.pic + ((size_t)which * (size_t)g_keep.ph + (size_t)y * 2u) * (size_t)g_keep.pw;

            for (x = 0; x < nx; x++) {
                const size_t k = (size_t)y * (size_t)nx + (size_t)x;
                const u32 v = ui_theme_color(g_floor.col[k * 2u + (size_t)(g_floor.odd[k] ^ which)]);

                to[2 * x] = to[2 * x + 1] = (v >> 16 & 255u) | (v & 0xFF00u) | (v & 255u) << 16 | 0xFF000000u;
            }
            memcpy(to + g_keep.pw, to, (size_t)g_keep.pw * sizeof *to);
        }
    }
    g_keep.W = W;
    g_keep.H = H;
    g_keep.white = white;
    return 1;
}

static void keep_lay(EidosUiCtx *c, int H, float scroll)
{
    int y;

    /* the rows of one parity that follow one another, at once */
    for (y = 0; y < H;) {
        const int row = floor_row(y, H, scroll);
        UiImage im;
        int to = y + 2;

        while (to < H && floor_row(to, H, scroll) == row) {
            to += 2;
        }
        memset(&im, 0, sizeof im);
        im.w = g_keep.pw;
        im.h = to - y;
        im.rgba = (const u8 *)(g_keep.pic + ((size_t)row * (size_t)g_keep.ph + (size_t)y) * (size_t)g_keep.pw);
        ui_image_kept(c, 0, y, &im, g_keep.serial);
        y = to;
    }
}

void title_backdrop(EidosUiCtx *c, int W, int H, int frame)
{
    title_backdrop_dim(c, W, H, frame, 0);
}

void title_backdrop_dim(EidosUiCtx *c, int W, int H, int frame, int dim)
{
    const int hy = H * 30 / 100, nx = (W + 1) / 2, white = tt_white();
    const float scroll = (float)frame * 0.010f;
    const int ready = !title_has_scene() && floor_ready(W, H, white);
    int x, y;

    if (title_has_scene()) {
        return;
    }
    g_floor_frame = frame;
    if (ready && c->ox == 0 && c->oy == 0 && c->canvas->w == W && c->canvas->h == H && c->clip.x <= 0 && c->clip.y <= 0
        && c->clip.x + c->clip.w >= W && c->clip.y + c->clip.h >= H) {
        if (dim == 0 && ui_listed(c) && keep_ready(c, W, H, white)) {
            keep_lay(c, H, scroll);
            return;
        }
        floor_lay(c->canvas, scroll, dim);
        return;
    }
    for (y = 0; y < H; y += 2) {
        float t = y < hy ? 0.0f : (float)(y - hy + 1) / (float)(H - hy);
        float z = 1.0f / (t + 0.07f);
        const int row = floor_row(y, H, scroll);
        int from = 0;
        u32 cur = 0;

        for (x = 0; x < W; x += 2) {
            const size_t k = (size_t)(y / 2) * (size_t)nx + (size_t)(x / 2);
            u32 col;

            if (ready) {
                col = g_floor.col[k * 2u + (size_t)(g_floor.odd[k] ^ row)];
            } else {
                float dx = ((float)x - (float)W * 0.5f) / ((float)W * 0.5f);
                const int odd = y >= hy ? ifloor(dx * (float)W * 0.5f * z / 52.0f) & 1 : 0;

                col = backdrop_color(white, x, y, W, H, hy, t, odd ^ row);
            }
            if (x == 0) {
                cur = col;
            } else if (col != cur) {
                ui_fill(c, from, y, x - from, 2, cur, 255);
                from = x;
                cur = col;
            }
        }
        if (W > 0) {
            ui_fill(c, from, y, ((W + 1) / 2) * 2 - from, 2, cur, 255);
        }
    }
    ui_fill(c, 0, 0, W, H, UI_RAW(0x000000u), dim);
}

/* ---- pieces ---- */

static void tri_up(EidosUiCtx *c, int x, int y, int w, u32 col)
{
    int i;

    for (i = 0; i < w / 2 + 1; i++) {
        ui_fill(c, x + w / 2 - i, y + i, 2 * i + 1, 1, col, 255);
    }
}

static void tri_down(EidosUiCtx *c, int x, int y, int w, u32 col)
{
    int i;

    for (i = 0; i < w / 2 + 1; i++) {
        ui_fill(c, x + i, y + i, w - 2 * i, 1, col, 255);
    }
}

/* A label that fits in w: the large font, else the medium, else the small. */
static int fit_font(const char *s, int w)
{
    if (ui_text_w(s, UI_FONT_LARGE) <= w) {
        return UI_FONT_LARGE;
    }
    if (ui_text_w(s, UI_FONT_MEDIUM) <= w) {
        return UI_FONT_MEDIUM;
    }
    return UI_FONT_SMALL;
}

/* One plain row; the cursor's row is cyan with a chevron, a hovered one is
 * the same cyan without the outline. */
void title_row_draw(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                     int selected, int hover)
{
    int sel = selected || hover, i, font = fit_font(label, w - 38);

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_CYAN2 : UI_BODY,
             selected ? UI_CYAN : sel ? UI_CYAN2 : UI_EDGE, 240);
    ui_fill(c, x + 6, y + 5, 3, h - 10, sel ? UI_WHITE : UI_EDGE2, 255);
    ui_text(c, x + 17, y + ui_text_y(h, font), label, UI_WHITE,
            sel ? 0x00506Au : UI_EDGE, font, 1);
    if (selected) {
        for (i = 0; i < 5; i++) {
            ui_fill(c, x + w - 15 + i, y + h / 2 - 5 + i, 1, 11 - 2 * i, UI_WHITE, 255);
        }
    }
}

int g_title_card_lr;           /* the card's saves change with left and right */

#define CARD_LIGHT  0x9CF4FFu
#define CARD_SHADE  0x00506Au

/* The CONTINUE card.  Returns ACT_LEFT or ACT_RIGHT when a slot arrow was
 * clicked, else -1. */
int title_card_draw(EidosUiCtx *c, int x, int y, int w, int h, const SaveInfo *info,
                     int sel, int hov, const char *label, int slots,
                     const EidosUiFrame *in)
{
    int on = sel || hov, act = -1, tb = 22, k, strip = 0;
    u32 body = on ? UI_CYAN2 : UI_NAVY, edge = sel ? UI_CYAN : on ? UI_CYAN2 : UI_NAVY2;
    int wide = h >= 112;
    int px, py, slot_w, fw = 0, fh = 0, fx = 0, fy = 0;
    const UiImage *fig = NULL;

    ui_panel(c, x, y, w, h, CUT_DEF, 8, body, edge, 245);
    /* the header strip keeps the card's cut corner (a plain fill squared
     * the top left off again) */
    ui_panel(c, x + 2, y + 2, w - 4, tb - 4, UI_CUT_TL, 7,
             on ? 0x00718Fu : 0x061E38u, on ? 0x00718Fu : 0x061E38u, 255);
    ui_fill(c, x + 2, y + tb - 2, w - 4, 1, on ? UI_CYAN : UI_NAVY2, 255);
    ui_text(c, x + 10, y + 2 + ui_text_y(tb - 4, UI_FONT_LARGE), ui_tr("CONTINUE"), UI_WHITE,
                 CARD_SHADE, UI_FONT_LARGE, 1);
    if (slots > 1 && label != NULL && label[0] != '\0') {
        /* The save slots: a strip on the card's right edge, an up arrow, the
         * slot number over the count, a down arrow.  The arrows are buttons
         * (the game switches slots on left / right; up / down are mapped to
         * them by the menu). */
        char cur[12] = "", cnt[12] = "";
        int i, n = 0, half = 0, sx, sw = 22, top = y + tb + 2, bot = y + h - 12;
        int mid = (top + bot) / 2;
        EidosUiRect ur, dr;

        for (i = 0; label[i] != '\0' && n < 10; i++) {
            char ch = label[i];

            if (ch == '/') {
                cur[n] = '\0';
                half = 1;
                n = 0;
            } else if (ch >= '0' && ch <= '9') {
                (half ? cnt : cur)[n++] = ch;
            }
        }
        (half ? cnt : cur)[n] = '\0';
        strip = sw + 4;
        sx = x + w - 6 - sw;
        ui_fill(c, sx, top, sw, bot - top, on ? 0x00627Cu : 0x0A2848u, 200);
        ur.x = sx;
        ur.y = top;
        ur.w = sw;
        ur.h = mid - 12 - top;
        dr = ur;
        dr.y = mid + 12;
        dr.h = bot - dr.y;
        if (g_title_card_lr) {
            /* the saves change with left and right here */
            ui_text(c, sx + (sw - ui_text_w("\xE2\x86\x90", UI_FONT_LARGE)) / 2, ur.y + (ur.h - 12) / 2,
                    "\xE2\x86\x90", eidos_ui_hit(ur) & EIDOS_UI_HOVER ? UI_WHITE : CARD_LIGHT, CARD_SHADE,
                    UI_FONT_LARGE, 1);
            ui_text(c, sx + (sw - ui_text_w("\xE2\x86\x92", UI_FONT_LARGE)) / 2, dr.y + (dr.h - 12) / 2,
                    "\xE2\x86\x92", eidos_ui_hit(dr) & EIDOS_UI_HOVER ? UI_WHITE : CARD_LIGHT, CARD_SHADE,
                    UI_FONT_LARGE, 1);
        } else {
            tri_up(c, sx + (sw - 11) / 2, ur.y + (ur.h - 6) / 2, 11,
                   eidos_ui_hit(ur) & EIDOS_UI_HOVER ? UI_WHITE : CARD_LIGHT);
            tri_down(c, sx + (sw - 11) / 2, dr.y + (dr.h - 6) / 2, 11,
                     eidos_ui_hit(dr) & EIDOS_UI_HOVER ? UI_WHITE : CARD_LIGHT);
        }
        ui_text(c, sx + (sw - ui_text_w(cur, UI_FONT_SMALL)) / 2, mid - 11, cur, UI_WHITE,
                CARD_SHADE, UI_FONT_SMALL, 1);
        ui_fill(c, sx + 6, mid, sw - 12, 1, CARD_LIGHT, 255);
        ui_text(c, sx + (sw - ui_text_w(cnt, UI_FONT_SMALL)) / 2, mid + 2, cnt, CARD_LIGHT,
                CARD_SHADE, UI_FONT_SMALL, 1);
        if (eidos_ui_hit(ur) & EIDOS_UI_CLICK) {
            act = ACT_LEFT;
        } else if (eidos_ui_hit(dr) & EIDOS_UI_CLICK) {
            act = ACT_RIGHT;
        }
    }
    if (info == NULL || !info->ok) {
        return act;
    }
    slot_w = (w - 20 - strip) / 6;
    py = y + h - 33;
    px = x + 10;

    /* the player's figure stands on the party row, right of the facts, and may
     * rise above the card's top edge */
    {
        /* a plain save's trainer: the game's own colours (the Multiplayer
         * screen's look is its games' only) */
        AvatarLook plain;

        memset(&plain, 0, sizeof plain);
        plain.body = (u8)(info->sex == 1);
        fig = ui_overworld_look(&plain, 0, hov ? ((int)(in->frame / 7) & 3) : -1);
    }
    if (fig != NULL) {
        int room = py - 3 - (y - 10);
        int fk = wide && fig->h * 3 <= room ? 3 : fig->h * 2 <= room ? 2 : 1;

        fw = fig->w * fk;
        fh = fig->h * fk;
        fx = x + w - 16 - fw - strip;
        fy = py - 3 - fh;
        ui_ellipse(c, fx - 8, py - 9, fw + 16, 10, on ? 0x006C86u : 0x07203Eu, UI_NONE, 255);
    }

    /* the facts */
    {
        static const char *const cap[4] = { "PLAYER", "TIME", "BADGES", "POKEDEX" };
        char v[4][40];
        int n = info->seen_on ? 4 : 3;
        int gx = x + 10, gy = y + tb + 5;
        int gw = w - 20 - strip - (fw > 0 ? fw + 10 : 0);

        snprintf(v[0], sizeof v[0], "%s", info->name);
        snprintf(v[1], sizeof v[1], "%d:%02d", info->hours, info->minutes);
        snprintf(v[2], sizeof v[2], "%d", info->badges);
        snprintf(v[3], sizeof v[3], "%d", info->seen);
        if (wide) {
            int cw = gw / 2, nw = ui_text_w(v[0], UI_FONT_LARGE) + 8;

            /* a long name (seven letters) pushes the second column right */
            if (nw > cw) {
                cw = nw;
            }
            for (k = 0; k < n; k++) {
                int cx = gx + (k & 1) * cw, cy = gy + (k >> 1) * 29;

                ui_text(c, cx, cy, ui_tr(cap[k]), CARD_LIGHT, CARD_SHADE, UI_FONT_SMALL, 1);
                ui_text(c, cx, cy + 10, v[k], UI_WHITE, CARD_SHADE, UI_FONT_LARGE, 1);
            }
        } else {
            int cw = gw / n;

            for (k = 0; k < n; k++) {
                ui_text(c, gx + k * cw, gy, ui_tr(cap[k]), CARD_LIGHT, CARD_SHADE, UI_FONT_SMALL, 1);
                ui_text(c, gx + k * cw, gy + 10, v[k], UI_WHITE, CARD_SHADE, UI_FONT_LARGE, 1);
            }
        }
    }

    /* the party: the icons, and a mark for each empty slot */
    for (k = 0; k < 6; k++) {
        int sx = px + k * slot_w;

        if (k < info->nmon && !info->mon[k].egg) {
            const UiImage *ic = ui_mon_icon(info->mon[k].species, info->mon[k].form, info->mon[k].gender,
                                            (int)(in->frame / 20) & 1);

            if (ic != NULL) {
                ui_image(c, sx + (slot_w - ic->w) / 2, py + (32 - ic->h) / 2, ic, 1);
            }
        } else if (k < info->nmon) {
            ui_ellipse(c, sx + slot_w / 2 - 5, py + 9, 10, 14, UI_WHITE, UI_GREY, 255);
        } else {
            ui_ellipse(c, sx + slot_w / 2 - 7, py + 9, 14, 14, UI_NONE,
                       on ? 0x0AC4E6u : 0x1A5E96u, 255);
        }
    }
    if (fig != NULL) {
        ui_image(c, fx, fy, fig, fw / fig->w);
    }
    return act;
}

/* ---- the menu ---- */

void title_request(int target, int act)
{
    g_title_target = target;
    g_title_act = act;
    g_title_age = 0;
}

/*
 * The title menu's yes/no (a BmpMenu, arm9/bmp_menu.c: header.items 0x00,
 * selected 0x2D) as a list in the system box's style, its right edge at
 * `right`, its foot at `foot`.  A click on the other row presses UP or
 * DOWN, on the chosen row A (the game's cursor moves by its own keys).
 */

void title_yes_no(EidosUiCtx *c, const EidosUiFrame *in, const u8 *menu, int right, int foot)
{
    const u8 *items = *(const u8 *const *)menu;
    int sel = menu[0x2D], i, w = 0, rh = 18, h, x, y;
    char label[2][24];

    (void)in;
    for (i = 0; i < 2; i++) {
        const u8 *sb = items != NULL ? *(const u8 *const *)(items + 8 * i) : NULL;

        label[i][0] = '\0';
        (void)ui_strbuf_utf8(sb, label[i], 24, 0);
        if (label[i][0] == '\0') {
            snprintf(label[i], sizeof label[i], "%s", ui_tr(i == 0 ? "YES" : "NO"));
        }
        if (ui_text_w(label[i], UI_FONT_LARGE) + 30 > w) {
            w = ui_text_w(label[i], UI_FONT_LARGE) + 30;
        }
    }
    h = 4 + 2 * rh + 4;
    x = right - w;
    y = foot - h;
    if (ui_theme_active()->textbox != NULL) {
        ui_textbox_frame(c, UI_TEXTBOX_SYSTEM, x, y, w, h);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x464850u, 240);
    }
    for (i = 0; i < 2; i++) {
        int ry = y + 4 + i * rh, lit = i == sel, st, rr;
        EidosUiRect r;

        r.x = x + 3; r.y = ry; r.w = w - 6; r.h = rh;
        st = eidos_ui_hit(r);
        if (ui_theme_active()->choice_row != NULL) {
            ui_theme_active()->choice_row(c, UI_CHOICE_SYSTEM, r.x, ry, r.w, rh, label[i], lit);
            if (st & EIDOS_UI_CLICK) {
                eidos_ui_press(lit ? BW_KEY_A : (i < sel ? BW_KEY_UP : BW_KEY_DOWN), 2);
            }
            continue;
        }
        if (lit) {
            ui_panel(c, r.x, ry - 1, r.w, rh, UI_CUT_TL | UI_CUT_BR, 5, 0x05343Eu, 0x008BACu, 250);
            for (rr = 3; rr < rh - 3; rr++) {
                int left = 3 + (rr < 7 ? 7 - rr : 0);

                if (left < 6) {
                    ui_fill(c, r.x + left, ry - 1 + rr, 6 - left, 1, 0x008BACu, 255);
                }
            }
        }
        ui_text(c, r.x + 10, ry - (lit ? 1 : 0) + ui_text_y(rh, UI_FONT_LARGE), label[i],
                lit ? UI_WHITE : UI_LIGHT, 0x464850u, UI_FONT_LARGE, 1);
        if (st & EIDOS_UI_CLICK) {
            eidos_ui_press(lit ? BW_KEY_A : (i < sel ? BW_KEY_UP : BW_KEY_DOWN), 2);
        }
    }
}

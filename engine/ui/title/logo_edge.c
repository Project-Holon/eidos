/*
 * engine/ui/title/logo_edge.c -- the game's logo for any ground.
 *
 * Some games draw their logo with whole dots whose outline is already mixed
 * with the ground of their own title.  A game that has such logos gives two
 * strings of numbers a picture (bw_logo_edge): how much of each outline dot
 * is logo and where its colour comes from.  Every colour is taken from the
 * player's own picture.  The result has 3 x 3 dots for each of the game's, so
 * that the outline is smooth on the screen, and the inside stays as it is.
 */
#include <math.h>

#include "title.h"

#define SUB UI_LOGO_SUB
#define PAD 6                   /* dots round the logo that the filters look at */

enum { K_CLEAR = 25, K_LINE = 26, K_PLATE = 27, K_FILL = 28 };             /* the outline's kinds, 0 to 24: the colour of a dot near by */
enum { T_NONE = 0, T_RIM = 1, T_NEXT = 2, T_OWN = 3, T_OWN_FAR = 4 };       /* the exact part's                                          */

typedef struct Dot {
    u8 own[3], there;           /* the game's dot                           */
    u8 part, kind;              /* of 255 how much is logo, and K_          */
    u8 way, deep;               /* T_, and how many dots from the outside   */
    u8 exact, have;
    float rgb[3];
} Dot;

typedef struct Edge {
    Dot *dot;
    int w, h;                   /* with PAD on every side                   */
    int ground;
} Edge;

static float within(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static Dot *at(const Edge *e, int x, int y)
{
    return e->dot + (size_t)y * (size_t)e->w + (size_t)x;
}

/* The numbers' 64 letters are those printable ones that are neither a small letter, a star, a quote, a question
 * mark nor a backslash.  -1: a small letter or a star, a run of dots without numbers. */
static int number(char c)
{
    static const char k_more[] = "!#$%&'()+,-./:;<=>@[]^_`{|}~";
    const char *p;

    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 10;
    }
    p = c == '\0' ? NULL : strchr(k_more, c);
    return p == NULL ? -1 : (int)(p - k_more) + 36;
}

static void read_numbers(const Edge *e, const char *s, int exact)
{
    const int w = e->w - 2 * PAD + 2 * UI_LOGO_EDGE, h = e->h - 2 * PAD + 2 * UI_LOGO_EDGE;
    int i = 0;

    while (*s != '\0' && i < w * h) {
        const int part = number(s[0]);
        Dot *d;

        if (part < 0) {
            i += *s == '*' ? 200 : *s - 'a' + 1;
            s++;
            continue;
        }
        if (s[1] == '\0') {
            return;
        }
        d = at(e, i % w + PAD - UI_LOGO_EDGE, i / w + PAD - UI_LOGO_EDGE);
        if (exact) {
            d->exact = (u8)((part * 255 + 31) / 63);
            d->way = (u8)number(s[1]);
        } else {
            d->part = (u8)((part * 255 + 31) / 63);
            d->kind = (u8)number(s[1]);
        }
        s += 2;
        i++;
    }
}

static int most(const Dot *d)
{
    return ui_max(ui_max(d->own[0], d->own[1]), d->own[2]);
}

static int dark(const Dot *d)
{
    return most(d) < 118;
}

/* The colour of an outline dot. */
static void outline_colour(const Edge *e, int x, int y)
{
    Dot *const d = at(e, x, y);
    int i, dx, dy, n = 0;
    float sum[3] = { 0.0f, 0.0f, 0.0f };

    if (d->kind < 25) {
        const Dot *from = at(e, x + d->kind % 5 - 2, y + d->kind / 5 - 2);

        for (i = 0; i < 3; i++) {
            d->rgb[i] = from->own[i];
        }
    } else if (d->kind == K_CLEAR) {        /* the ground taken out of it */
        const float a = (float)d->part / 255.0f;

        for (i = 0; i < 3; i++) {
            d->rgb[i] = d->part == 0 ? 0.0f : within(((float)d->own[i] - (1.0f - a) * (float)e->ground) / fmaxf(a, 0.05f), 0.0f, 255.0f);
        }
    } else if (d->kind == K_LINE && dark(d)) {      /* the line that closes the drawing gets one even colour */
        for (dy = -3; dy <= 3; dy++) {
            for (dx = -3; dx <= 3; dx++) {
                const Dot *q = at(e, x + dx, y + dy);

                if (q->there && q->deep == d->deep && dark(q)) {
                    for (i = 0; i < 3; i++) {
                        sum[i] += q->own[i];
                    }
                    n++;
                }
            }
        }
        for (i = 0; i < 3; i++) {
            d->rgb[i] = sum[i] / (float)n;
        }
    } else if (d->kind == K_PLATE) {
        d->rgb[0] = d->rgb[1] = d->rgb[2] = e->ground != 0 ? 60.0f : 235.0f;
    } else if (d->kind == K_FILL && most(d) >= 235) {       /* a small gap between two parts of the drawing */
        d->rgb[0] = 222.0f;
        d->rgb[1] = 205.0f;
        d->rgb[2] = 196.0f;
    }
}

/* The nearest full dot's colour goes under the outline, up to four dots far. */
static void spread(const Edge *e)
{
    static const int k_x[4] = { 0, 1, 0, -1 }, k_y[4] = { 1, 0, -1, 0 };
    int x, y, i, k, turn;

    for (turn = 1; turn <= 4; turn++) {
        for (y = PAD - UI_LOGO_EDGE; y < e->h - PAD + UI_LOGO_EDGE; y++) {
            for (x = PAD - UI_LOGO_EDGE; x < e->w - PAD + UI_LOGO_EDGE; x++) {
                Dot *const d = at(e, x, y);
                float sum[3] = { 0.0f, 0.0f, 0.0f };
                int n = 0;

                if (d->have != 0) {
                    continue;
                }
                for (k = 0; k < 4; k++) {
                    const Dot *q = at(e, x + k_x[k], y + k_y[k]);

                    if (q->have != 0 && q->have <= turn) {
                        for (i = 0; i < 3; i++) {
                            sum[i] += q->rgb[i];
                        }
                        n++;
                    }
                }
                if (n == 0) {
                    continue;
                }
                for (i = 0; i < 3; i++) {
                    d->rgb[i] = d->part > 76 ? 0.5f * d->rgb[i] + 0.5f * sum[i] / (float)n : sum[i] / (float)n;
                }
                d->have = (u8)(turn + 1);
            }
        }
    }
}

typedef struct Filter {
    float cubic[SUB][5], line[SUB][3], soft[SUB][7];        /* the weights of the dots round one, for each third of it */
} Filter;

static void filters(Filter *f)
{
    int i, j, k;

    for (i = 0; i < SUB; i++) {
        const float mid = ((float)i + 0.5f) / (float)SUB - 0.5f;
        float all = 0.0f;

        for (j = -2; j <= 2; j++) {
            const float t = fabsf((float)j - mid);

            f->cubic[i][j + 2] = t < 1.0f ? (1.5f * t - 2.5f) * t * t + 1.0f : t < 2.0f ? ((-0.5f * t + 2.5f) * t - 4.0f) * t + 2.0f : 0.0f;
        }
        for (j = -1; j <= 1; j++) {
            f->line[i][j + 1] = fmaxf(0.0f, 1.0f - fabsf((float)j - mid));
        }
        for (j = -3; j <= 3; j++) {
            f->soft[i][j + 3] = 0.0f;
            for (k = 0; k < SUB; k++) {
                const float t = (float)(j * SUB + k - i) / ((float)SUB * 0.75f);

                f->soft[i][j + 3] += expf(-0.5f * t * t);
            }
            all += f->soft[i][j + 3];
        }
        for (j = 0; j < 7; j++) {
            f->soft[i][j] /= all;
        }
    }
}

/* How much of the third (i, j) of dot (x, y) is logo, after `reach` dots on every side. */
static float strength(const Edge *e, const float *wx, const float *wy, int reach, int x, int y)
{
    float sum = 0.0f;
    int dx, dy;

    for (dy = -reach; dy <= reach; dy++) {
        float row = 0.0f;

        for (dx = -reach; dx <= reach; dx++) {
            row += wx[dx + reach] * (float)at(e, x + dx, y + dy)->part;
        }
        sum += wy[dy + reach] * within(row, 0.0f, 255.0f);
    }
    return sum / 255.0f;
}

/* The part both of the game's versions draw alike: strength and colour are known for every dot, and only the
 * change from one dot to the next is made even. */
static void exact_third(const Edge *e, const float *wx, const float *wy, int x, int y, u8 *q)
{
    float a = 0.0f, c = 0.0f, v;
    int dx, dy;

    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            const Dot *d = at(e, x + dx, y + dy);
            const float w = wx[dx + 1] * wy[dy + 1];
            const int plain = d->there && (d->way == T_NONE || d->way == T_OWN_FAR);

            a += w * (plain ? 255.0f : (float)d->exact);
            c += w * (plain ? 40.0f : fminf((float)(d->own[0] + d->own[1] + d->own[2]) / 3.0f, (float)d->exact));
        }
    }
    v = within(255.0f * c / fmaxf(a, 5.0f), 0.0f, 255.0f);
    q[0] = q[1] = q[2] = (u8)(v + 0.5f);
    q[3] = (u8)(within(a, 0.0f, 255.0f) + 0.5f);
}

static void dot_out(const Edge *e, const Filter *f, int x, int y, u8 *to, size_t line)
{
    const Dot *const d = at(e, x, y);
    int whole = 1, by_line = 0, i, j, k, dx, dy;

    for (dy = -2; dy <= 2; dy++) {
        for (dx = -2; dx <= 2; dx++) {
            const Dot *q = at(e, x + dx, y + dy);

            by_line |= q->kind == K_LINE;
            whole &= dx * dx > 1 || dy * dy > 1 || q->part >= 253;
        }
    }
    for (j = 0; j < SUB; j++) {
        for (i = 0; i < SUB; i++) {
            u8 *q = to + (size_t)j * line + (size_t)i * 4u;
            float s = 1.0f;

            if (d->kind == K_PLATE) {
                memset(q, (int)d->rgb[0], 3);
                q[3] = d->part;
                continue;
            }
            if (d->way == T_RIM) {
                exact_third(e, f->line[i], f->line[j], x, y, q);
                continue;
            }
            if (d->way >= T_OWN) {
                memcpy(q, d->own, 3);
                q[3] = 255;
                continue;
            }
            if (!whole && by_line) {
                s = (strength(e, f->soft[i], f->soft[j], 3, x, y) - 0.44f) * 3.2f + 0.5f;
            } else if (!whole) {
                s = (strength(e, f->cubic[i], f->cubic[j], 2, x, y) - 0.5f) * 1.9f + 0.5f;
            }
            for (k = 0; k < 3; k++) {
                q[k] = (u8)(d->rgb[k] + 0.5f);
            }
            q[3] = (u8)(within(s, 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }
}

static void prepare(const Edge *e)
{
    int x, y, i, turn;

    for (turn = 0; turn < 3; turn++) {
        for (y = 1; y < e->h - 1; y++) {
            for (x = 1; x < e->w - 1; x++) {
                Dot *const d = at(e, x, y);

                if (d->there && d->deep == 9
                    && ui_min(ui_min(at(e, x - 1, y)->deep, at(e, x + 1, y)->deep), ui_min(at(e, x, y - 1)->deep, at(e, x, y + 1)->deep)) == turn) {
                    d->deep = (u8)(turn + 1);
                }
            }
        }
    }
    for (y = PAD - UI_LOGO_EDGE; y < e->h - PAD + UI_LOGO_EDGE; y++) {
        for (x = PAD - UI_LOGO_EDGE; x < e->w - PAD + UI_LOGO_EDGE; x++) {
            Dot *const d = at(e, x, y);

            for (i = 0; i < 3; i++) {
                d->rgb[i] = d->own[i];
            }
            outline_colour(e, x, y);
            d->have = d->part >= 230;
        }
    }
    spread(e);
}

u8 *title_logo_edge(const u8 *px, const int box[4], const char *outline, const char *exact, int ground)
{
    const int w = box[2] - box[0], h = box[3] - box[1], out_w = (w + 2 * UI_LOGO_EDGE) * SUB, out_h = (h + 2 * UI_LOGO_EDGE) * SUB;
    Edge e = { NULL, w + 2 * PAD, h + 2 * PAD, ground };
    Filter f;
    u8 *out;
    int x, y;

    e.dot = (Dot *)calloc((size_t)e.w * (size_t)e.h, sizeof *e.dot);
    out = (u8 *)malloc((size_t)out_w * (size_t)out_h * 4u);
    if (e.dot == NULL || out == NULL) {
        free(e.dot);
        free(out);
        return NULL;
    }
    for (y = 0; y < e.h; y++) {
        for (x = 0; x < e.w; x++) {
            const int sx = box[0] + x - PAD, sy = box[1] + y - PAD;
            const u8 *q = px + ((size_t)sy * LOGO_W + (size_t)sx) * 4u;
            Dot *const d = at(&e, x, y);

            d->kind = 12;
            memset(d->own, ground, 3);
            if (sx >= box[0] && sx < box[2] && sy >= box[1] && sy < box[3] && q[3] != 0) {
                memcpy(d->own, q, 3);
                d->there = 1;
                d->part = 255;
                d->deep = 9;
            }
        }
    }
    read_numbers(&e, outline, 0);
    read_numbers(&e, exact, 1);
    prepare(&e);
    filters(&f);
    for (y = 0; y < h + 2 * UI_LOGO_EDGE; y++) {
        for (x = 0; x < w + 2 * UI_LOGO_EDGE; x++) {
            dot_out(&e, &f, x + PAD - UI_LOGO_EDGE, y + PAD - UI_LOGO_EDGE,
                    out + ((size_t)y * (size_t)out_w + (size_t)x) * SUB * 4u, (size_t)out_w * 4u);
        }
    }
    free(e.dot);
    return out;
}

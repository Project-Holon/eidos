/*
 * tests/ui_page_shot.c -- draws one page of a theme from sample values into
 * a PNG, without the game (engine/ui/theme_pages.h).
 *
 *     ui_page_shot THEME PAGE WxH LOOK STATE OUT.png [GROUND.ppm] [ROUNDS]
 *
 * THEME   a style's id ("achroma", "horos", "helix")
 * PAGE    a page's word from the table in tests/ui_page_samples.c
 * WxH     the window: 1920x1080, 1280x720, ...
 * LOOK    the version look, 0 or 1
 * STATE   the chosen thing, + 100 x what the player holds (0 keyboard, 1 pad,
 *         2 touch, 3 touch with the large bars), + 1000 x the page's own state
 * GROUND  what the page lies on (a P6 PPM of the window's size); "-" for grey
 * ROUNDS  how often it is drawn, for the time (the first is told apart)
 *
 * Beside the picture it writes the time a drawing took and every spot the
 * page gave back, and says when two spots lie on each other.
 *
 * The data root is BW_DATA_ROOT, else the compiled-in one.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "assets.h"
#include "fine.h"
#include "padglyph.h"
#include "port.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_page_samples.h"

#define LANE 100

extern void eidos_ui_game_themes(void);

/* ---- what the interface's layer gives the kit ---- */

EidosUiCanvas g_ui_canvas;
static int g_look;

int eidos_ui_hit(EidosUiRect r)
{
    (void)r;
    return 0;
}

void eidos_ui_press(u32 keys, u32 frames)
{
    (void)keys;
    (void)frames;
}

void eidos_ui_hint_press(u32 keys)
{
    (void)keys;
}

u32 eidos_ui_data_generation(void)
{
    return 0;
}

int ui_theme_look(void)
{
    return g_look;
}

u32 GAME_GetVersion(void);
u32 GAME_GetVersion(void)
{
    return g_look ? 22u : 23u;
}

/* ---- the picture ---- */

static u32 g_crc[256];

static u32 crc_of(u32 crc, const u8 *p, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) {
        crc = g_crc[(crc ^ p[i]) & 255] ^ (crc >> 8);
    }
    return crc;
}

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

static void chunk(FILE *f, const char *type, const u8 *data, u32 n)
{
    u8 b[4];
    u32 crc;

    put32(b, n);
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    fwrite(data, 1, n, f);
    crc = crc_of(crc_of(0xFFFFFFFFu, (const u8 *)type, 4), data, n) ^ 0xFFFFFFFFu;
    put32(b, crc);
    fwrite(b, 1, 4, f);
}

/* An RGB picture as a PNG whose data is stored, not packed. */
static int write_png(const char *path, const u8 *rgb, int w, int h)
{
    static const u8 sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    const size_t row = (size_t)w * 3u + 1u, all = row * (size_t)h;
    FILE *f = fopen(path, "wb");
    u8 head[13] = { 0 }, *z = (u8 *)malloc(all + all / 65535u * 5u + 32u), *raw = (u8 *)malloc(all);
    size_t at = 0, out = 2, i;
    u32 a = 1, b = 0;
    int y;

    if (f == NULL || z == NULL || raw == NULL) {
        return 0;
    }
    for (i = 0; i < 256; i++) {
        u32 v = (u32)i;
        int k;

        for (k = 0; k < 8; k++) {
            v = (v & 1u) != 0 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
        }
        g_crc[i] = v;
    }
    for (y = 0; y < h; y++) {
        raw[(size_t)y * row] = 0;
        memcpy(raw + (size_t)y * row + 1, rgb + (size_t)y * (size_t)w * 3u, (size_t)w * 3u);
    }
    for (i = 0; i < all; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    z[0] = 0x78;
    z[1] = 0x01;
    while (at < all) {
        const size_t n = all - at > 65535u ? 65535u : all - at;

        z[out++] = at + n == all;
        z[out++] = (u8)n;
        z[out++] = (u8)(n >> 8);
        z[out++] = (u8)~n;
        z[out++] = (u8)(~n >> 8);
        memcpy(z + out, raw + at, n);
        out += n;
        at += n;
    }
    put32(z + out, (b << 16) | a);
    out += 4;
    put32(head, (u32)w);
    put32(head + 4, (u32)h);
    head[8] = 8;
    head[9] = 2;
    fwrite(sig, 1, sizeof sig, f);
    chunk(f, "IHDR", head, 13);
    chunk(f, "IDAT", z, (u32)out);
    chunk(f, "IEND", head, 0);
    free(z);
    free(raw);
    return fclose(f) == 0;
}

/* The ground, or grey. */
static u8 *read_ground(const char *path, int w, int h)
{
    u8 *rgb = (u8 *)malloc((size_t)w * (size_t)h * 3u);
    FILE *f = path != NULL && strcmp(path, "-") != 0 ? fopen(path, "rb") : NULL;
    int fw = 0, fh = 0;

    if (rgb == NULL) {
        exit(1);
    }
    memset(rgb, 0x58, (size_t)w * (size_t)h * 3u);
    if (f != NULL) {
        if (fscanf(f, "P6 %d %d 255", &fw, &fh) != 2 || fw != w || fh != h || fgetc(f) == EOF
            || fread(rgb, 3, (size_t)w * (size_t)h, f) != (size_t)w * (size_t)h) {
            printf("the ground is not a P6 of %d x %d\n", w, h);
        }
        fclose(f);
    }
    return rgb;
}

/* The canvas over the ground, as the window shows it. */
static void lay_over(u8 *rgb, int w, int h, const EidosUiCanvas *cv)
{
    const int sub = ui_canvas_sub(cv), pw = ui_canvas_pw(cv);
    int x, y, i;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const u8 *p = cv->rgba + ((size_t)(y * sub / cv->k) * (size_t)pw + (size_t)(x * sub / cv->k)) * 4u;
            u8 *d = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3u;

            for (i = 0; i < 3; i++) {
                d[i] = (u8)((p[i] * p[3] + d[i] * (255 - p[3]) + 127) / 255);
            }
        }
    }
}

/* ---- the spots ---- */

static int inside(const UiSpot *s, float x, float y)
{
    const float down = y - (float)s->r.y;
    const float way = s->turn > 0 && down > (float)s->turn ? 2.0f * (float)s->turn - down : down;

    return s->r.w > 0 && down >= 0.0f && down < (float)s->r.h && x >= (float)s->r.x - way * s->lean_l
           && x < (float)(s->r.x + s->r.w) - way * s->lean_r;
}

static void tell_spots(const SampleSpot *spot, int n, int w, int h)
{
    int i, x, y, both = 0;

    for (i = 0; i < n; i++) {
        const UiSpot *s = spot[i].spot;

        if (s->r.w > 0) {
            printf("spot %-10s %4d %4d %4d x %3d lean %.2f %.2f turn %d\n", spot[i].name, s->r.x, s->r.y, s->r.w, s->r.h,
                   (double)s->lean_l, (double)s->lean_r, s->turn);
        }
    }
    for (y = 0; y < h; y += 2) {
        for (x = 0; x < w; x += 2) {
            int here = 0;

            for (i = 0; i < n; i++) {
                here += inside(spot[i].spot, (float)x + 0.5f, (float)y + 0.5f);
            }
            both += here > 1;
        }
    }
    printf("points in two spots: %d\n", both);
}

/* ---- the drawing ---- */

static double now_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

/* The scale and the buffer's pixels a dot, by the interface's own rule for a fine theme (core/frame.c). */
static int scale_of(int w, int h)
{
    const int k = h / 360 < w / 640 ? h / 360 : w / 640;

    return k < 1 ? 1 : k;
}

static int sub_of(int k)
{
    int s = 1, i;

    for (i = 1; i <= 5 && i <= k; i++) {
        s = k % i == 0 ? i : s;
    }
    return s;
}

int main(int argc, char **argv)
{
    int w = 0, h = 0, state, k, round, rounds, step, n_spot = 0;
    static SampleSpot spot[SAMPLE_SPOTS_MAX];
    double first = 0.0, rest = 0.0, moved = 0.0;
    const UiThemeOps *t;
    EidosUiCtx c;
    UiPageIn in;
    u8 *rgb;

    if (argc < 7 || sscanf(argv[3], "%dx%d", &w, &h) != 2 || w < 640 || h < 360) {
        printf("ui_page_shot THEME PAGE WxH LOOK STATE OUT.png [GROUND.ppm] [ROUNDS] [STEP]\npages: %s\n", sample_pages());
        return 2;
    }
    g_look = atoi(argv[4]) != 0;
    state = atoi(argv[5]);
    rounds = argc > 8 ? atoi(argv[8]) : 1;
    step = argc > 9 ? atoi(argv[9]) : 0;          /* a last frame with the state that much on: the choice moves; below 0: every frame is drawn anew */
    bw_set_data_root(getenv("BW_DATA_ROOT") != NULL ? getenv("BW_DATA_ROOT") : EIDOS_DEFAULT_DATA_ROOT);
    eidos_ui_game_themes();
    ui_theme_select(argv[1]);
    t = ui_theme_active();
    if (strcmp(t->id, argv[1]) != 0 || t->pages == NULL) {
        printf("no theme \"%s\" with pages of its own\n", argv[1]);
        return 2;
    }
    k = scale_of(w, h);
    memset(&in, 0, sizeof in);
    in.w = (w + k - 1) / k;
    in.h = (h + k - 1) / k;
    in.look = g_look;
    in.device = state / LANE % 10 == 1 ? UI_DEV_PAD : state / LANE % 10 >= 2 ? UI_DEV_TOUCH : UI_DEV_KEYS;
    in.large_bars = state / LANE % 10 == 3;
    in.pad_button = in.device == UI_DEV_TOUCH;
    in.fps = UI_NO_VALUE;
    in.age = 600;
    in.frame = 600;
    in.closing = UI_NEVER;
    sample_device(in.device);
    for (round = 0; round < (rounds < 1 ? 1 : rounds) + (step != 0); round++) {
        double t0;

        memset(&c, 0, sizeof c);
        c.bar_top = -1;
        ui_begin_fine(&c, &g_ui_canvas, in.w, in.h, k, sub_of(k));
        in.frame++;
        in.safe_l = step < 0 ? round % 97 : 0;     /* nothing that was kept fits */
        t0 = now_ms();
        n_spot = sample_draw(&c, t->pages, argv[2], &in, (state + (step > 0 && round == rounds ? step : 0)) % LANE, state / (LANE * 10), spot);
        t0 = now_ms() - t0;
        if (n_spot < 0) {
            printf("the theme does not draw \"%s\"\n", argv[2]);
            return 2;
        }
        if (round == 0) {
            first = t0;
        } else if (step != 0 && round == rounds) {
            moved = t0;
        } else {
            rest += t0;
        }
    }
    printf("%s %s %dx%d look %d state %d: first %.2f ms", argv[1], argv[2], w, h, g_look, state, first);
    if (rounds > 1) {
        printf(", then %.2f ms", rest / (rounds - 1));
    }
    if (step != 0) {
        printf(", a choice on %.2f ms", moved);
    }
    printf("\n");
    tell_spots(spot, n_spot, in.w, in.h);
    rgb = read_ground(argc > 7 ? argv[7] : NULL, w, h);
    lay_over(rgb, w, h, &g_ui_canvas);
    if (!write_png(argv[6], rgb, w, h)) {
        printf("cannot write %s\n", argv[6]);
        return 1;
    }
    free(rgb);
    return 0;
}

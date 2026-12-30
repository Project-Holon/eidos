/*
 * engine/ui/title/style.c -- the interface style: its flag on the menu, and its
 * chooser.
 */

#include "title.h"
#include "ui_styles.h"
#include "fine.h"
#include "style_cards.h"
#include "light_page.h"
#include "../../access/hooks.h"

/* ------------------------------------------------------------------ */
/* The interface style: its flag on the menu, and its chooser          */
/* ------------------------------------------------------------------ */

/*
 * The signs of the three styles every game has (13 x 13, the interface's own pixels): a spark
 * for Kosmos, a bolt for Plasma, two notes for Harmonia.  W white, L light,
 * B the sign's colour, D its shade.  The style in use glows (a ring of its
 * colour, one pixel) and stands on a white line; the others are grey.
 */
#define STYLES EIDOS_UI_STYLE_COUNT
static const char *const k_style_id[STYLES] = { EIDOS_UI_STYLES(EIDOS_UI_STYLE_ID) };
static const char *const k_style_name[STYLES] = { EIDOS_UI_STYLES(EIDOS_UI_STYLE_CAPS) };
static const char *const k_style_line[3] = { "Clean and dark", "Bold, angled", "Original DS" };
static const u32 k_sign_tone[3][3] = {       /* light, colour, shade */
    { 0xA0EEFAu, 0x00C8E8u, 0x0084A4u },
    { 0xFFEA96u, 0xF8BC28u, 0xC4840Cu },
    { 0xA8D0FAu, 0x489CECu, 0x2464B8u },
};
static const char *const k_sign[3][13] = {
    {
        "......D......",
        "......D...L..",
        "......B..LWL.",
        ".....BLB..L..",
        "....BLLLB....",
        "...BLLWLLB...",
        "DDBLLWWWLLBDD",
        "...BLLWLLB...",
        "....BLLLB....",
        ".....BLB.....",
        "......B......",
        "......D......",
        "......D......"
    },
    {
        ".......LLLLL.",
        "......LBBBD..",
        ".....LBBBD...",
        "....LBBBD....",
        "...LBBBBBBBD.",
        "..LBDDBBBBD..",
        "......LBBD...",
        ".....LBBD....",
        "....LBDD.....",
        "...LBD.......",
        "..LBD........",
        ".LD..........",
        "L............"
    },
    {
        ".............",
        "...LLLLLLLLLL",
        "...BBBBBBBBBB",
        "...BD......BD",
        "...BD......BD",
        "...BD......BD",
        "...BD......BD",
        "...BD......BD",
        "...BD......BD",
        ".LLBB....LLBB",
        "LBBBB...LBBBB",
        "DBBBD...DBBBD",
        ".DDD.....DDD."
    }
};

/* The game's own sign of a style, NULL: one of the three above. */
static const UiStyleSign *own_sign(int style)
{
    const UiStyleSign *own;
    int n = 0, i;

    if (style < EIDOS_UI_SHARED_STYLES || eidos_ui_game_style_signs == NULL) {
        return NULL;
    }
    own = eidos_ui_game_style_signs(&n);
    for (i = 0; i < n; i++) {
        if (own[i].style == style) {
            return &own[i];
        }
    }
    return NULL;
}

static char sign_dot(int which, int i, int j)
{
    const UiStyleSign *own = own_sign(which);

    return own != NULL ? own->row[j][i] : which < EIDOS_UI_SHARED_STYLES ? k_sign[which][j][i] : '.';
}

static u32 sign_tone(int which, int t)
{
    const UiStyleSign *own = own_sign(which);

    return own != NULL ? own->tone[t] : k_sign_tone[which < EIDOS_UI_SHARED_STYLES ? which : 0][t];
}

/* The chooser's order: the game's own styles, then the three above where it offers them. */
static int style_at(int place)
{
    int n = 0;
    const UiStyleSign *own = eidos_ui_game_style_signs != NULL ? eidos_ui_game_style_signs(&n) : NULL;

    place = (place % STYLES + STYLES) % STYLES;
    return place < n ? own[place].style : place - n;
}

static int style_place(int style)
{
    int i;

    for (i = 0; i < STYLES - 1 && style_at(i) != style; i++) {
    }
    return i;
}

static int sign_at(int which, int i, int j)
{
    return i >= 0 && j >= 0 && i < 13 && j < 13 && sign_dot(which, i, j) != '.';
}

/* 1: the game draws this sign itself, `size` dots wide. */
static int sign_drawn(EidosUiCtx *c, float x, float y, float size, int which, int lit)
{
    const UiStyleSign *own = own_sign(which);

    if (own == NULL || own->draw == NULL) {
        return 0;
    }
    own->draw(c, x, y, size, lit);
    return 1;
}

static void style_sign(EidosUiCtx *c, int x, int y, int which, int lit)
{
    int i, j;

    if (sign_drawn(c, (float)x - 0.5f, (float)y - 0.5f, 14.0f, which, lit)) {
        return;
    }
    for (j = -1; j <= 13; j++) {
        for (i = -1; i <= 13; i++) {
            u32 col;
            char t;

            if (!sign_at(which, i, j)) {
                if (lit && (sign_at(which, i - 1, j) || sign_at(which, i + 1, j) || sign_at(which, i, j - 1)
                            || sign_at(which, i, j + 1))) {
                    ui_fill(c, x + i, y + j, 1, 1, UI_RAW(sign_tone(which, 1)), 78);
                }
                continue;
            }
            t = sign_dot(which, i, j);
            col = t == 'W' ? 0xFFFFFFu : sign_tone(which, t == 'L' ? 0 : t == 'B' ? 1 : 2);
            if (!lit) {
                u32 v = (((col >> 16) & 255u) * 30u + ((col >> 8) & 255u) * 59u + (col & 255u) * 11u) / 100u;

                v = 70u + v * 90u / 255u;
                col = v << 16 | v << 8 | (v + 8u);
            }
            ui_fill(c, x + i, y + j, 1, 1, UI_RAW(col), 255);
        }
    }
}

/* The sign alone, each of its points `k` pixels across (a card that has no
 * picture yet shows it in the picture's place). */
static void style_sign_big(EidosUiCtx *c, int x, int y, int which, int lit, int k)
{
    int i, j;

    for (j = 0; j < 13; j++) {
        for (i = 0; i < 13; i++) {
            u32 col;
            char t;

            if (!sign_at(which, i, j)) {
                continue;
            }
            t = sign_dot(which, i, j);
            col = t == 'W' ? 0xFFFFFFu : sign_tone(which, t == 'L' ? 0 : t == 'B' ? 1 : 2);
            if (!lit) {
                u32 v = (((col >> 16) & 255u) * 30u + ((col >> 8) & 255u) * 59u + (col & 255u) * 11u) / 100u;

                v = 70u + v * 90u / 255u;
                col = v << 16 | v << 8 | (v + 8u);
            }
            ui_fill(c, x + i * k, y + j * k, k, k, UI_RAW(col), 255);
        }
    }
}

/* What stands on a card: the sign alone, in the middle of the picture's place. */
static void card_sign(EidosUiCtx *c, int x, int y, int cw, int chh, int which, int lit)
{
    const int k = chh >= 100 ? 4 : 3;
    const float size = (float)chh * 0.52f;

    if (!sign_drawn(c, (float)x + ((float)cw - size) / 2.0f, (float)y + ((float)chh - size) / 2.0f, size, which, lit)) {
        style_sign_big(c, x + (cw - 13 * k) / 2, y + (chh - 13 * k) / 2, which, lit, k);
    }
}

/* A style's name (what 0) and its line (1). */
const char *title_style_text(int style, int what)
{
    const UiStyleSign *own = own_sign(style);

    return what == 0 ? k_style_name[style] : ui_tr(own != NULL ? own->line : k_style_line[style < EIDOS_UI_SHARED_STYLES ? style : 0]);
}

/* The style in use, as the settings number them (ui_styles.h). */
int title_style_now(void)
{
    const char *id = ui_theme_active()->id;
    int i;

    for (i = 0; i < STYLES; i++) {
        if (id != NULL && strcmp(id, k_style_id[i]) == 0) {
            return i;
        }
    }
    return 0;
}

/* The flag at the menu's top right: the style's name over the three signs (of more: its own between its two
 * neighbours').
 * Drawn as the menu's own entries are:
 * through the same panel call (Kosmos's cut panel, Harmonia's black box in a
 * white line), or by the style itself (hook "style-flag": in x, y, w, h the
 * flag's box, h negative under the pointer; out x the contents' left at the
 * box's foot, w how far the box leans to the right at its top).  Returns
 * its box for the pointer. */
EidosUiRect title_style_flag(EidosUiCtx *c, int W, int hot)
{
    EidosUiRect r;
    UiPart flag;
    int cur = title_style_now(), lean = 0, left, i, cwid;
    const char *name = k_style_name[cur];

    r.w = STYLE_FLAG_W;
    r.h = STYLE_FLAG_H;
    r.x = W - r.w - 10 - c->safe_r;
    r.y = 0;
    flag = (UiPart){ r, hot, 0, 0, 0 };
    if (ui_part(c, "style-flag", &flag)) {
        left = flag.r.x;
        lean = flag.lean;
        cwid = r.w - 22;                /* (the plate's rule at its left, its slant at its right) */
    } else {
        ui_panel(c, r.x, r.y - 8, r.w, r.h + 8, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY, hot ? UI_CYAN : UI_EDGE, 240);
        left = r.x + 8;
        cwid = r.w - 16;
    }
#define FLAG_X(row) (left + lean * (r.h - (row)) / r.h)
    ui_text(c, FLAG_X(6) + (cwid - ui_text_w(name, UI_FONT_SMALL)) / 2, r.y + 3, name, UI_RAW(0xF8F8F8u),
            (s32)UI_RAW(0x101014u), UI_FONT_SMALL, 1);
    for (i = 0; i < 3; i++) {
        const int style = STYLES == 3 ? style_at(i) : style_at(style_place(cur) + i - 1);
        int sx = FLAG_X(19) + i * (cwid - 13) / 2;

        style_sign(c, sx, r.y + 12, style, style == cur);
        if (style == cur) {
            ui_fill(c, sx, r.y + 12 + 14, 13, 1, UI_RAW(0xFFFFFFu), 255);
        }
    }
#undef FLAG_X
    return r;
}

/* The chooser's sounds are the title menu's own: 0x548 a move, 0x54C a
 * choice, 0x551 a step back. */
/* The chooser is up (its cards). */
int g_title_style_open, g_title_style_first, g_title_style_before, g_title_style_cool, g_title_style_asked, g_title_style_demo, g_title_style_go;

extern int  bw_slots_try_begin(const char *path) TT_WEAK;
extern int  bw_slots_try_embedded(void) TT_WEAK;
extern void eidos_boot_restart_to(int what) TT_WEAK;

/* A test's own files for the chooser, in the folder EIDOS_DEMO_DIR names:
 * demo.sav (a save for the preview in the built-in one's place) and
 * kosmos.bmp, plasma.bmp, harmonia.bmp (card pictures).  1 when the file is
 * there.  Without the variable nothing is read: the preview's save is in
 * the program and the cards' pictures are the player's own. */
static int demo_file(const char *name, char *out, size_t n)
{
    const char *dir = getenv("EIDOS_DEMO_DIR");
    FILE *f;

    if (dir == NULL || dir[0] == '\0') {
        return 0;
    }
    snprintf(out, n, "%s/%s", dir, name);
    if ((f = fopen(out, "rb")) == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

/* A card's picture: the file as read (src), and at the card's size (px). */
static struct {
    u8 *src, *px;
    int sw, sh, w, h, tried;
} g_pic[STYLES];

extern const char *bw_save_dir(void) TT_WEAK;
extern int bw_plat_mkdirs(const char *path) TT_WEAK;

/*
 * A card whose style has no such picture yet, in a game whose styles draw the title menu as a page: that page itself,
 * drawn once in the style on a canvas of its own and brought down to the card.  Where the page leaves the title's
 * scene in sight the card is clear.  At the window's own pixels.
 */
#define MINI_W 640
#define MINI_H 360
static struct {
    u8 *px;                     /* RGBA, NULL: not drawn yet */
    int w, h, none;             /* none: this style has no such page */
} g_mini[STYLES];

static void mini_forget(void)
{
    int i;

    for (i = 0; i < STYLES; i++) {
        free(g_mini[i].px);
        memset(&g_mini[i], 0, sizeof g_mini[i]);
    }
}

/* `src` (sw x sh) at w x h, each pixel the mean of those it stands for, the clear ones by their share. */
static void mini_down(const u8 *src, int sw, int sh, u8 *px, int w, int h)
{
    int x, y, xx, yy;

    for (y = 0; y < h; y++) {
        const int y0 = y * sh / h, y1 = (y + 1) * sh / h;

        for (x = 0; x < w; x++, px += 4) {
            const int x0 = x * sw / w, x1 = (x + 1) * sw / w;
            u32 r = 0, g = 0, b = 0, a = 0, n = 0;

            for (yy = y0; yy < y1 || yy == y0; yy++) {
                const u8 *sp = src + ((size_t)yy * (size_t)sw + (size_t)x0) * 4u;

                for (xx = x0; xx < x1 || xx == x0; xx++, sp += 4) {
                    r += sp[0] * (u32)sp[3];
                    g += sp[1] * (u32)sp[3];
                    b += sp[2] * (u32)sp[3];
                    a += sp[3];
                    n++;
                }
            }
            px[0] = (u8)(a > 0u ? r / a : 0u);
            px[1] = (u8)(a > 0u ? g / a : 0u);
            px[2] = (u8)(a > 0u ? b / a : 0u);
            px[3] = (u8)(a / n);
        }
    }
}

/* One of the pages a frame is drawn, for cards of w x h pixels.  Not while the interface speaks: a page tells its words. */
static void mini_step(EidosUiCtx *c, int w, int h)
{
    static EidosUiCanvas canvas;
    const int now = title_style_now();
    int i, done;

    for (i = 0; i < STYLES && (g_mini[i].none || (g_mini[i].px != NULL && g_mini[i].w == w && g_mini[i].h == h)); i++) {
    }
    if (i == STYLES || w < 8 || h < 8 || ACC_ASK(acc_on)) {
        return;
    }
    {
        EidosUiCtx own = *c;

        ui_theme_select(k_style_id[i]);
        ui_begin_fine(&own, &canvas, MINI_W, MINI_H, c->canvas->k, 2);
        own.safe_l = own.safe_t = own.safe_r = own.safe_b = 0;
        done = own.clip.w > 0 ? title_menu_card(&own) : -1;
        ui_theme_select(k_style_id[now]);
        if (ui_theme_active()->frame_begin != NULL) {
            ui_theme_active()->frame_begin();
        }
    }
    if (done > 0) {
        u8 *px = (u8 *)realloc(g_mini[i].px, (size_t)w * (size_t)h * 4u);

        if (px != NULL) {
            mini_down(canvas.rgba, MINI_W * 2, MINI_H * 2, px, w, h);
            g_mini[i].px = px;
            g_mini[i].w = w;
            g_mini[i].h = h;
        } else {
            done = -1;
        }
    }
    if (done < 0) {
        g_mini[i].none = 1;
    }
    if (done != 0 && i == STYLES - 1) {
        free(canvas.rgba);
        memset(&canvas, 0, sizeof canvas);
    }
}

/* An uncompressed 24 or 32 bit BMP of at most `limit` bytes, as RGBA. */
static u8 *bmp_read(const char *path, long limit, int *w_out, int *h_out)
{
    FILE *f = fopen(path, "rb");
    long size;
    u8 *file, *px = NULL;

    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    file = size > 54 && size < limit ? (u8 *)malloc((size_t)size) : NULL;
    if (file != NULL && fread(file, 1, (size_t)size, f) == (size_t)size && file[0] == 'B' && file[1] == 'M') {
        u32 off = le32(file + 10);
        int w = (int)le32(file + 18), h = (int)le32(file + 22), bpp = file[28] | file[29] << 8, up = h > 0, x, y;
        int bytes = bpp / 8, stride = (w * bytes + 3) & ~3;

        h = h < 0 ? -h : h;
        if ((bpp == 24 || bpp == 32) && w > 0 && h > 0 && w <= 8192 && h <= 8192
            && (u32)size >= off + (u32)stride * (u32)h) {
            px = (u8 *)malloc((size_t)w * (size_t)h * 4u);
            for (y = 0; px != NULL && y < h; y++) {
                const u8 *row = file + off + (size_t)stride * (size_t)(up ? h - 1 - y : y);

                for (x = 0; x < w; x++) {
                    px[((size_t)y * (size_t)w + (size_t)x) * 4u + 0] = row[x * bytes + 2];
                    px[((size_t)y * (size_t)w + (size_t)x) * 4u + 1] = row[x * bytes + 1];
                    px[((size_t)y * (size_t)w + (size_t)x) * 4u + 2] = row[x * bytes + 0];
                    px[((size_t)y * (size_t)w + (size_t)x) * 4u + 3] = 255;
                }
            }
            *w_out = w;
            *h_out = h;
        }
    }
    free(file);
    fclose(f);
    return px;
}

/* RGBA as a 24 bit BMP.  0 when written. */
static int bmp_write(const char *path, const u8 *rgba, int w, int h)
{
    int stride = (w * 3 + 3) & ~3, x, y;
    u32 size = 54u + (u32)stride * (u32)h;
    u8 head[54], *row;
    FILE *f;

    row = (u8 *)calloc(1, (size_t)stride);
    f = row != NULL ? fopen(path, "wb") : NULL;
    if (f == NULL) {
        free(row);
        return -1;
    }
    memset(head, 0, sizeof head);
    head[0] = 'B';
    head[1] = 'M';
    head[2] = (u8)size;
    head[3] = (u8)(size >> 8);
    head[4] = (u8)(size >> 16);
    head[5] = (u8)(size >> 24);
    head[10] = 54;
    head[14] = 40;
    head[18] = (u8)w;
    head[19] = (u8)(w >> 8);
    head[22] = (u8)h;
    head[23] = (u8)(h >> 8);
    head[26] = 1;
    head[28] = 24;
    fwrite(head, 1, sizeof head, f);
    for (y = h - 1; y >= 0; y--) {
        for (x = 0; x < w; x++) {
            const u8 *sp = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;

            row[x * 3 + 0] = sp[2];
            row[x * 3 + 1] = sp[1];
            row[x * 3 + 2] = sp[0];
        }
        fwrite(row, 1, (size_t)stride, f);
    }
    free(row);
    return fclose(f) == 0 ? 0 : -1;
}

/* The player's own cards: <the save folder>/style-cards/<style>.bmp, the
 * pictures the game takes of its own battle screen while the chooser's
 * preview runs (eidos_ui_style_card_from).  A release carries no picture
 * of the game. */
static int cards_dir(char *out, size_t n)
{
    const char *sd = bw_save_dir != NULL ? bw_save_dir() : NULL;

    if (sd == NULL || sd[0] == '\0') {
        return 0;
    }
    snprintf(out, n, "%s/style-cards", sd);
    return 1;
}

/* A card's picture: the player's own, else the test builds' (the folder
 * "demo" beside the game). */
static void pic_load(int t)
{
    char path[700], dir[600], name[32];
    FILE *f = NULL;

    g_pic[t].tried = 1;
    if (cards_dir(dir, sizeof dir)) {
        snprintf(path, sizeof path, "%s/%s.bmp", dir, k_style_id[t]);
        f = fopen(path, "rb");
    }
    if (f != NULL) {
        fclose(f);
    } else {
        snprintf(name, sizeof name, "%s.bmp", k_style_id[t]);
        if (!demo_file(name, path, sizeof path)) {
            return;
        }
    }
    g_pic[t].src = bmp_read(path, 16L * 1024 * 1024, &g_pic[t].sw, &g_pic[t].sh);
}

int eidos_ui_style_card_there(int t)
{
    if (t < 0 || t >= STYLES || style_cards_there()) {     /* (or the game's cards are drawn: style_cards.h) */
        return 1;
    }
    if (!g_pic[t].tried) {
        pic_load(t);
    }
    return g_pic[t].src != NULL;
}

/* Where the game's picture of its window goes before it is made a card. */
int eidos_ui_style_card_tmp(char *out, int cap)
{
    char dir[600];

    if (style_cards_there() || !cards_dir(dir, sizeof dir)) {
        return 0;
    }
    if (bw_plat_mkdirs != NULL) {
        (void)bw_plat_mkdirs(dir);
    }
    snprintf(out, (size_t)cap, "%s/shot.bmp", dir);
    return 1;
}

/* The game's picture of the style's battle screen (engine/ui/core/, the preview) as
 * that style's card: brought down to 640 across (each pixel the mean of
 * those it stands for), the big file removed, the chooser's copy dropped. */
void eidos_ui_style_card_from(const char *bmp, int t)
{
    char path[700], dir[600];
    int W = 0, H = 0, cw, chh, x, y;
    u8 *src, *px;

    if (t < 0 || t >= STYLES || bmp == NULL || !cards_dir(dir, sizeof dir)) {
        return;
    }
    src = bmp_read(bmp, 96L * 1024 * 1024, &W, &H);
    (void)remove(bmp);
    if (src == NULL) {
        return;
    }
    cw = W > 640 ? 640 : W;
    chh = (int)((long)H * cw / W);
    px = chh > 0 ? (u8 *)malloc((size_t)cw * (size_t)chh * 4u) : NULL;
    for (y = 0; px != NULL && y < chh; y++) {
        int y0 = y * H / chh, y1 = (y + 1) * H / chh;

        for (x = 0; x < cw; x++) {
            int x0 = x * W / cw, x1 = (x + 1) * W / cw, xx, yy;
            u32 r = 0, g = 0, b = 0, n = 0;

            for (yy = y0; yy < y1 || yy == y0; yy++) {
                const u8 *sp = src + ((size_t)yy * (size_t)W + (size_t)x0) * 4u;

                for (xx = x0; xx < x1 || xx == x0; xx++, sp += 4) {
                    r += sp[0];
                    g += sp[1];
                    b += sp[2];
                    n++;
                }
            }
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 0] = (u8)(r / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 1] = (u8)(g / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 2] = (u8)(b / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 3] = 255;
        }
    }
    snprintf(path, sizeof path, "%s/%s.bmp", dir, k_style_id[t]);
    if (px != NULL && bmp_write(path, px, cw, chh) == 0) {
        /* the chooser reads it again when it next opens */
        free(g_pic[t].src);
        free(g_pic[t].px);
        memset(&g_pic[t], 0, sizeof(g_pic[t]));
    }
    free(px);
    free(src);
}

/* The picture at the card's size (each pixel the mean of those it stands for). */
static void pic_fit(int t, int cw, int chh)
{
    int x, y, W, H;
    u8 *px;

    if (!g_pic[t].tried) {
        pic_load(t);
    }
    if (g_pic[t].src == NULL || cw < 8 || chh < 8 || (g_pic[t].px != NULL && g_pic[t].w == cw && g_pic[t].h == chh)) {
        return;
    }
    px = (u8 *)realloc(g_pic[t].px, (size_t)cw * (size_t)chh * 4u);
    if (px == NULL) {
        return;
    }
    g_pic[t].px = px;
    g_pic[t].w = cw;
    g_pic[t].h = chh;
    W = g_pic[t].sw;
    H = g_pic[t].sh;
    for (y = 0; y < chh; y++) {
        int y0 = y * H / chh, y1 = (y + 1) * H / chh;

        for (x = 0; x < cw; x++) {
            int x0 = x * W / cw, x1 = (x + 1) * W / cw, xx, yy;
            u32 r = 0, g = 0, b = 0, n = 0;

            for (yy = y0; yy < y1 || yy == y0; yy++) {
                const u8 *sp = g_pic[t].src + ((size_t)yy * (size_t)W + (size_t)x0) * 4u;

                for (xx = x0; xx < x1 || xx == x0; xx++, sp += 4) {
                    r += sp[0];
                    g += sp[1];
                    b += sp[2];
                    n++;
                }
            }
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 0] = (u8)(r / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 1] = (u8)(g / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 2] = (u8)(b / n);
            px[((size_t)y * (size_t)cw + (size_t)x) * 4u + 3] = 255;
        }
    }
}

static void style_set(int which)
{
    if (which != title_style_now()) {
        (void)eidos_settings_set(EIDOS_OPT_UI_THEME, which);
        ui_theme_select(k_style_id[which]);         /* now: the rest of this frame is in it */
        if (ui_theme_active()->frame_begin != NULL) {
            ui_theme_active()->frame_begin();
        }
        eidos_ui_sound(0x548);
    }
}

static void style_close(int keep)
{
    if (keep) {
        (void)eidos_settings_set(EIDOS_OPT_UI_THEME, title_style_now());
        (void)eidos_settings_commit();
    } else {
        style_set(g_title_style_before);
    }
    g_title_style_open = 0;
    g_title_style_first = 0;
    g_title_style_cool = 15;
    style_cards_close();
    eidos_ui_crossfade();
}

/* A style is chosen: the first time the shadows are asked for next, where the program has them. */
static void style_chosen(void)
{
    if (g_title_style_first && light_page_begin()) {
        (void)eidos_settings_set(EIDOS_OPT_UI_THEME, title_style_now());
        (void)eidos_settings_commit();
        style_cards_close();
        eidos_ui_crossfade();
    } else {
        style_close(1);
    }
}

void title_style_show(void)
{
    char path[600];

    g_title_style_open = 1;
    mini_forget();
    style_cards_open();
    /* the preview: the save built into the program (or a test's own file) */
    g_title_style_demo = bw_slots_try_begin != NULL && eidos_boot_restart_to != NULL
                   && (demo_file("demo.sav", path, sizeof path)
                       || (bw_slots_try_embedded != NULL && bw_slots_try_embedded()));
}

/* The preview: the real game on the chooser's save, kept in memory.  On the
 * game's thread: it changes the save the game holds.  The game starts
 * again on that save at once: no Continue row, so none of its questions. */
static void style_try_start(void *arg)
{
    char path[600];

    (void)arg;
    if (bw_slots_try_begin(demo_file("demo.sav", path, sizeof path) ? path : NULL)) {
        eidos_boot_restart_to(1);
    } else {
        eidos_ui_try_clear();                   /* no save in the file: the chooser again */
        g_title_style_open = 1;
    }
}

/* The line round a card, `t` wide: a card can be clear, so nothing of it lies under the picture. */
static void card_line(EidosUiCtx *c, int x, int y, int w, int h, int t, u32 rgb)
{
    ui_fill(c, x - t, y - t, w + 2 * t, t, rgb, 255);
    ui_fill(c, x - t, y + h, w + 2 * t, t, rgb, 255);
    ui_fill(c, x - t, y, t, h, rgb, 255);
    ui_fill(c, x + w, y, t, h, rgb, 255);
}

/* Over the title's scene: the ground is dimmed around the cards, not in them. */
static void scene_ground(EidosUiCtx *c, int W, int H, int left, int cw, int gap, int top, int h)
{
    const int a = title_dim(0);
    int i, x = 0;

    ui_fill(c, 0, 0, W, top, UI_RAW(0x000000u), a);
    ui_fill(c, 0, top + h, W, H - top - h, UI_RAW(0x000000u), a);
    for (i = 0; i < 3; i++) {
        ui_fill(c, x, top, left + i * (cw + gap) - x, h, UI_RAW(0x000000u), a);
        x = left + i * (cw + gap) + cw;
    }
    ui_fill(c, x, top, W - x, h, UI_RAW(0x000000u), a);
}

/* ... and the heading's plate, as wide as the cards, on their upper edge. */
static void scene_heading(EidosUiCtx *c, int x, int foot, int w, const char *head, const char *sub)
{
    const int h = 32, y = foot - h;

    ui_fill(c, x, y, w, h, UI_RAW(0x0A0C10u), 255);
    ui_text(c, x + 10, y + 2 * ui_text_y(h / 2, UI_FONT_LARGE), head, UI_RAW(0xFFFFFFu), (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 2);
    if (ui_text_w(head, UI_FONT_LARGE) * 2 + ui_text_w(sub, UI_FONT_SMALL) + 32 <= w) {
        ui_text(c, x + w - 8 - ui_text_w(sub, UI_FONT_SMALL), y + ui_text_y(h, UI_FONT_SMALL), sub, UI_RAW(0xAAB0BEu), -1,
                UI_FONT_SMALL, 1);
    }
}

/* The chooser in the title menu's place.  1 while it is up: the menu is
 * not drawn and takes no key. */
int title_style_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready, int arriving)
{
    u32 k = ready ? eidos_ui_keys_pressed() : 0u;
    int bar = ui_bar_h(c), cur, i, at;

    if (eidos_ui_try_state() >= 2 && ready) {
        /* back from the preview's game */
        eidos_ui_try_clear();
        g_title_style_asked = 1;
        title_style_show();
        k = 0;
    }
    if (g_title_style_open && !arriving) {
        return 0;                       /* (a notice of the game's: the chooser after it) */
    }
    if (eidos_ui_try_state() != 0) {
        /* the preview is going in (or coming back): the menu, under the
         * preview's cover, takes no key; the game starts on the preview's
         * save once the key's sound has played */
        eidos_ui_take_keys(BW_KEY_GAME);
        if (g_title_style_go && --g_title_style_cool <= 0) {
            g_title_style_go = 0;
            g_title_style_cool = 0;
            (void)eidos_ui_game_call(style_try_start, NULL);
        }
        return 0;
    }
    if (!g_title_style_asked && arriving) {
        /* the menu's first frame: ask, when no style was ever chosen (not
         * while a test names the style).  (It waited for the menu to take
         * keys, and the menu showed for a moment before it.) */
        g_title_style_asked = 1;
        if (!eidos_settings_style_chosen() && getenv("EIDOS_UI_THEME") == NULL) {
            title_style_show();
            g_title_style_first = 1;
            g_title_style_before = title_style_now();
        }
    }
    eidos_ui_take_keys(BW_KEY_SELECT);
    if (g_title_style_cool > 0) {
        g_title_style_cool--;                 /* the key that closed it is not the menu's */
        eidos_ui_take_keys(BW_KEY_GAME);
    }
    if (!g_title_style_open) {
        if (ready && g_title_style_cool == 0 && (k & BW_KEY_SELECT)) {
            title_style_show();
            g_title_style_before = title_style_now();
            eidos_ui_sound(0x54C);
            eidos_ui_crossfade();
        } else {
            return 0;
        }
        k = 0;
    }
    eidos_ui_take_keys(BW_KEY_GAME);
    if (light_page_up()) {
        switch (light_page_screen(c, in, W, H, k, ready)) {
        case LIGHT_PAGE_BACK:
            style_cards_open();
            eidos_ui_crossfade();
            break;
        case LIGHT_PAGE_DONE:
            style_close(1);
            break;
        default:
            break;
        }
        return 1;
    }
    if (k & BW_KEY_LEFT) {
        style_set(style_at(style_place(title_style_now()) - 1));
    } else if (k & BW_KEY_RIGHT) {
        style_set(style_at(style_place(title_style_now()) + 1));
    } else if (STYLES > 3 && (k & (BW_KEY_UP | BW_KEY_DOWN))) {
        const int to = style_place(title_style_now()) + ((k & BW_KEY_UP) ? -3 : 3);

        if (to >= 0 && to < STYLES) {
            style_set(style_at(to));
        }
    }
    cur = title_style_now();
    {
        const char *hp[8];
        u32 hk[4];
        int hn = 0;
        const char *head = ui_tr("Choose a style");
        const char *sub = g_title_style_first ? ui_tr("You can change it later from this menu.")
                                        : ui_tr("Applies instantly.");
        int m = W >= 560 ? 14 : 8, gap = 8, cw = (W - 2 * m - 2 * gap) / 3, chh = cw * 9 / 16;
        const int cards = style_cards_there();
        const int rows = (STYLES + 2) / 3;
        int block, top, act = -1, x, left = m, fine;

        if (rows > 1 && chh > (H - bar - 56 - (rows - 1) * gap) / rows - 24) {
            /* more than one row: the cards are as high as there is room, the block in the middle */
            chh = (H - bar - 56 - (rows - 1) * gap) / rows - 24;
            cw = chh * 16 / 9;
            left = (W - 3 * cw - 2 * gap) / 2;
        }
        fine = fx_px(c, 1);
        if (cards) {
            int pw, ph;

            style_cards_page(W, H, &pw, &ph);
            chh = cw * ph / pw;         /* (a page as the window has it) */
        }
        if (title_has_scene()) {
            /* over the scene: the cards at the foot with the heading on a plate of theirs, the scene free above them */
            top = H - bar - (chh + 20) - 10;
            if (title_scene_behind()) {
                view->black_world = 0;      /* (the menu of an upright window has no page of a style and covers it) */
            }
            scene_ground(c, W, H, left, cw, gap, top, chh + 20);
            scene_heading(c, left, top - 5, 3 * cw + 2 * gap, head, sub);
        } else {
            block = 52 + rows * (chh + 22) + (rows - 1) * gap;
            top = (H - bar - block) / 2 + 52;

            if (top < 52) {
                top = 52;
            }
            /* on the title's own ground, dimmed (as the menu's questions are).  The
             * floor is drawn: the world behind it is no picture of its own (after a
             * preview it is still the preview's last one) */
            (void)view;
            title_backdrop(c, W, H, (int)in->frame);
            ui_fill(c, 0, 0, W, H, UI_RAW(0x000000u), title_dim(150));
            ui_text(c, (W - ui_text_w(head, UI_FONT_LARGE) * 2) / 2, top - 52, head, UI_RAW(0xFFFFFFu),
                    (s32)UI_RAW(0x101014u), UI_FONT_LARGE, 2);
            ui_text(c, (W - ui_text_w(sub, UI_FONT_SMALL)) / 2, top - 16, sub, UI_RAW(0xBEC4D0u), (s32)UI_RAW(0x101014u),
                    UI_FONT_SMALL, 1);
        }
        if (cards) {
            style_cards_step(c, cw * fx_sub(c) / fine, chh * fx_sub(c) / fine);
        } else {
            mini_step(c, cw * fx_sub(c) / fine, chh * fx_sub(c) / fine);
        }
        for (at = 0; at < STYLES; at++) {
            EidosUiRect r;
            UiImage im;
            int lit, st;
            const char *line;

            i = style_at(at);
            lit = i == cur;
            line = title_style_text(i, 1);
            x = left + at % 3 * (cw + gap);
            if (at > 0 && at % 3 == 0) {
                top += chh + 22 + gap;
            }
            r.x = x;
            r.y = top;
            r.w = cw;
            r.h = chh + 20;
            st = eidos_ui_hit(r);
            if ((st & EIDOS_UI_CLICK) && ready) {
                act = i;
            }
            if (lit) {
                card_line(c, x, top, cw, chh + 20, 2, UI_RAW(0xFFFFFFu));
            } else if (st & EIDOS_UI_HOVER) {
                card_line(c, x, top, cw, chh + 20, 1, UI_RAW(0x8A90A0u));
            }
            ui_fill(c, x, top + (title_has_scene() ? chh : 0), cw, title_has_scene() ? 20 : chh + 20, UI_RAW(0x0A0C10u), 255);
            if (!cards) {
                pic_fit(i, cw, chh);
            }
            im.w = g_pic[i].w;
            im.h = g_pic[i].h;
            im.rgba = g_pic[i].px;
            if (cards && style_cards_draw(c, i, x, top, lit ? 0 : 110)) {
                style_cards_scene(c, view, in, i, x, top, cw, chh);
                style_cards_dots(c, x, top + chh + 23, cw);
            } else if (im.rgba != NULL && im.w == cw) {
                ui_image(c, x, top, &im, 1);
                if (!lit) {
                    ui_fill(c, x, top, cw, chh, UI_RAW(0x000000u), 110);
                }
            } else if (g_mini[i].px != NULL) {
                const UiImage page = { g_mini[i].w, g_mini[i].h, g_mini[i].px };

                fx_image(c, (float)x, (float)top, &page, 1, 255, 0, 0);
                if (!lit) {
                    ui_fill(c, x, top, cw, chh, UI_RAW(0x000000u), 110);
                }
            } else {
                /* no picture of this style yet (the game takes its own while
                 * the preview runs): the style's sign in its place */
                ui_fill(c, x, top, cw, chh, UI_RAW(lit ? 0x161B24u : 0x10141Au), 255);
                if (!title_has_scene() || g_mini[i].none) {
                    card_sign(c, x, top, cw, chh, i, lit);
                }
            }
            style_sign(c, x + 5, top + chh + 4, i, lit);
            ui_text(c, x + 23, top + chh + ui_text_y(20, UI_FONT_LARGE), k_style_name[i],
                    UI_RAW(lit ? 0xFFFFFFu : 0x9AA0AEu), (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 1);
            if (ui_text_w(k_style_name[i], UI_FONT_LARGE) + ui_text_w(line, UI_FONT_SMALL) + 36 <= cw) {
                ui_text(c, x + cw - 5 - ui_text_w(line, UI_FONT_SMALL),
                        top + chh + ui_text_y(20, UI_FONT_SMALL), line, UI_RAW(lit ? 0xAAB0BEu : 0x6E7482u),
                        -1, UI_FONT_SMALL, 1);
            }
        }
        hp[2 * hn] = "A";
        hp[2 * hn + 1] = "Choose";
        hk[hn++] = BW_KEY_A;
        if (g_title_style_demo) {
            hp[2 * hn] = "Y";
            hp[2 * hn + 1] = "Preview";
            hk[hn++] = BW_KEY_Y;
        }
        hp[2 * hn] = "\xE2\x86\x90\xE2\x86\x92";
        hp[2 * hn + 1] = "Style";
        hk[hn++] = BW_KEY_RIGHT;
        if (!g_title_style_first) {
            hp[2 * hn] = "B";
            hp[2 * hn + 1] = "Back";
            hk[hn++] = BW_KEY_B;
        }
        ui_hints(c, H - bar, W, hp, hn, hk);
        if (act >= 0 && act != cur) {
            style_set(act);
        } else if (act == cur || (k & BW_KEY_A)) {
            eidos_ui_sound(0x54C);
            style_chosen();
        } else if ((k & BW_KEY_Y) && g_title_style_demo) {
            /* the real game, on the chooser's save: its X menu, party, Bag
             * and a battle (engine/ui/core/); back here from its START */
            eidos_ui_sound(0x54C);
            g_title_style_open = 0;
            style_cards_close();
            g_title_style_go = 1;
            g_title_style_cool = 10;
            eidos_ui_try_begin();
        } else if ((k & BW_KEY_B) || (ready && eidos_ui_right_click())) {
            eidos_ui_sound(g_title_style_first ? 0x54C : 0x551);
            if (g_title_style_first) {
                style_chosen();                   /* the first time there is no style to go back to */
            } else {
                style_close(0);
            }
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The battle models made ahead                                        */
/* ------------------------------------------------------------------ */

/*
 * Asked once, after the style chooser's first time, and drawn as it is (its
 * floor, its heading, the hints at the foot): the remade models of every
 * battle map are made now (sdk/battle_view.c, bw_battle_prepare_*), so the
 * first battle in a place starts as fast as a later one.  Left or right and
 * A choose, B skips.  While it works a bar fills, and B stops it: what is
 * made stays.
 */

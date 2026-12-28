/*
 * engine/ui/menus/card.c -- the trainer card and the badge case.
 */

#include "menus.h"
#include "spoken.h"

extern void  *GAME_DATA_GetMyStatus(void *gd) MN_WEAK;
extern u16    PLAYTIME_GetHours(const void *t) MN_WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) MN_WEAK;
/* engine/avatar/avatar.h: the trainer in the avatar's look */
extern int avatar_recolor_tile8(const u16 pal[16], const u8 px[64], u8 rgb[64 * 3]) __attribute__((weak));
extern u32 MYSTATUS_GetSex(const void *mystatus) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Trainer card                                                        */
/* ------------------------------------------------------------------ */

/* The card runs on a proc of its own (TRCARD_SYS, ov010 code, overlay 111
 * resident) whose work holds a private ProcSys; the screens (ov111, ov110)
 * run on that (docs/unified-view-recipes.md section 9).  Which screen is up
 * is read from the work of the child's top proc, which holds the card's
 * profile in a place of its own: the card (VIEWER_MAIN: front, or back
 * when decoVisible) at 0x28, the badge viewer (VIEWER_ACTOR) in the
 * arguments at 0x108.  A screen that holds it in neither place is the name
 * editor, and the game's own screens show.
 *
 * TrainerCardWork (ov010/trcard_sys.c): childProc 0x08, param 0x18.
 * TrainerCardParam: profile 0x00.  TrainerCardProfile (ov010/
 * field_event_types.h, the card's own data, built from the save when the
 * card opens): badgeMask 0x08 (u16), name 0x0A (u16 x 8), playTime 0x1C
 * (PlayTime *), money 0x20, pokedexCount 0x24, trainerId 0x28 (u16),
 * startYear/Month/Day 0x2F..0x31, clearYear/Month/Day 0x32..0x34, record
 * sums 0x38.. (the back's rows).  ViewerWork (ov111/viewer_types.h):
 * decoVisible 0x3034 (1 on the back), state 0x32C6. */
enum { CK_NONE = 0, CK_CARD, CK_BADGE, CK_BETWEEN };

typedef struct CardInfo {
    int   kind;
    void *work;             /* TrainerCardWork                              */
    void *prof;             /* TrainerCardProfile                           */
    void *vw;               /* ViewerWork (kind CK_CARD)                    */
    int   back;             /* the card shows its back                      */
    int   stable;           /* the card is not turning                      */
} CardInfo;

/* A pointer into the DS main memory (the game's heaps), the only kind the
 * card's structs hold. */
static int plausible(const void *p)
{
    return bw_ds_game_ptr(p) && ((uintptr_t)p & 3u) == 0u;
}

static int card_read(CardInfo *ci)
{
    void *gs, *cur, *work, *child, *ccur, *param, *vw;

    memset(ci, 0, sizeof *ci);
    if (!MN_GAME || !bw_overlay_is_loaded(111)) {
        return 0;
    }
    gs = ui_game_system();
    cur = gs != NULL ? ui_procsys_top(rdp(gs, GAMESYS_PROCSYS)) : NULL;
    if (cur == NULL || (int)rd32(cur, 0x04) != 111 || rd32(cur, 0x08) < 2u) {
        return 0;
    }
    work = rdp(cur, 0x14);
    if (!plausible(work)) {
        return 0;
    }
    param = rdp(work, 0x18);
    if (!plausible(param) || !plausible(rdp(param, 0x00))) {
        return 0;
    }
    ci->work = work;
    ci->prof = rdp(param, 0x00);
    child = rdp(work, 0x08);
    ccur = plausible(child) ? rdp(child, 0x08) : NULL;
    if (ccur == NULL) {
        ci->kind = CK_BETWEEN;
        return 1;
    }
    /* The screen on top is the one whose work holds the card's profile: the
     * card keeps it at 0x28 (ViewerWork.info), the badge viewer in the
     * arguments it was given (ViewerTextWork.parent, 0x108; ViewerArgs.info
     * first).  Anything else is the name editor or a screen between. */
    vw = rdp(ccur, 0x14);
    if (!plausible(vw)) {
        ci->kind = CK_BETWEEN;
        return 1;
    }
    if (rdp(vw, 0x28) == ci->prof) {
        ci->kind = CK_CARD;
        ci->vw = vw;
        ci->back = rd32(vw, 0x3034) != 0u;
        ci->stable = rd8(vw, 0x32C6) == 0u || rd8(vw, 0x32C6) == 5u;
        return 1;
    }
    if (plausible(rdp(vw, 0x108)) && rdp(rdp(vw, 0x108), 0x00) == ci->prof) {
        ci->kind = CK_BADGE;
        return 1;
    }
    return 0;                   /* the name editor: the game's own screens */
}

static int card_match(void)
{
    CardInfo ci;

    return card_read(&ci);
}

/* ---- the badge case: the eight silhouettes of the game's own art ---- */

/* The case is a 256 x 80 picture in the badge viewer's graphics: archive
 * a/0/4/0, character member 25 (4 bits per pixel, the picture's tiles
 * stored one after the other from tile 32), palette member 1.  Palette
 * index 2 is the plate, 1 the silhouettes' fill (and the frame's lines),
 * 4 5 6 7 14 15 their outlines.  The silhouettes are the pieces that do
 * not touch the picture's edge. */
#define CASE_W 256
#define CASE_H 80

typedef struct Silhouette {
    int x, y, w, h;         /* the piece's box in the case picture          */
    u8 *mask;               /* w * h: 0 none, 1 fill, 2 outline             */
} Silhouette;

static Silhouette g_sil[8];
static int g_sil_n = -1;    /* -1 not tried, else the count found          */

static const u8 *arc_member_alloc(const char *path, u32 member, u32 *size)
{
    BwArcFile f;
    long n;
    u8 *buf = NULL;

    if (bw_arc_open(&f, path) != 0) {
        return NULL;
    }
    n = bw_arc_member_size(&f, member);
    if (n > 0) {
        buf = (u8 *)malloc((size_t)n);
        if (buf != NULL && bw_arc_read_member(&f, member, buf, (u32)n) != n) {
            free(buf);
            buf = NULL;
        }
        if (buf != NULL && size != NULL) {
            *size = (u32)n;
        }
    }
    bw_arc_close(&f);
    return buf;
}

static int sil_cmp(const void *a, const void *b)
{
    return ((const Silhouette *)a)->x - ((const Silhouette *)b)->x;
}

/* A pixel of a piece: not the plate, and not the picture's frame (its
 * border bands and the line between the two plates). */
static int sil_ink(const u8 *px, int x, int y)
{
    u8 v = px[y * CASE_W + x];

    if (v == 2 || v == 0 || x <= 1 || x >= CASE_W - 1 || y <= 4 || y >= CASE_H - 5 ||
        x == 127 || x == 128) {
        return 0;
    }
    return 1;
}

static void sil_load(void)
{
    u32 size = 0;
    const u8 *chr, *i, *end;
    static u8 px[CASE_W * CASE_H];
    static int label[CASE_W * CASE_H];
    static int stack[CASE_W * CASE_H];
    int x, y, found = 0, ncomp = 0;

    g_sil_n = 0;
    chr = arc_member_alloc("a/0/4/0", 25, &size);
    if (debug_on()) {
        fprintf(stderr, "ui: case member %p size %u\n", (const void *)chr, size);
    }
    if (chr == NULL) {
        return;
    }
    end = chr + size;
    for (i = chr; i + 8 < end; i++) {
        if (i[0] == 'R' && i[1] == 'A' && i[2] == 'H' && i[3] == 'C') {
            break;
        }
    }
    if (i + 8 >= end || i + 0x20 + 352u * 32u > end) {
        free((void *)chr);
        return;
    }
    {
        const u8 *tiles = i + 0x20;

        for (y = 0; y < CASE_H; y++) {
            for (x = 0; x < CASE_W; x++) {
                u32 tn = 32u + (u32)(y >> 3) * 32u + (u32)(x >> 3);
                u8 b = tiles[tn * 32u + (u32)(((y & 7) * 4) + ((x & 7) >> 1))];

                px[y * CASE_W + x] = (x & 1) ? (u8)(b >> 4) : (u8)(b & 15);
            }
        }
    }
    free((void *)chr);
    memset(label, 0, sizeof label);
    for (y = 0; y < CASE_H; y++) {
        for (x = 0; x < CASE_W; x++) {
            int sp = 0, minx = x, maxx = x, miny = y, maxy = y, area = 0, edge = 0;

            if (label[y * CASE_W + x] != 0 || !sil_ink(px, x, y)) {
                continue;
            }
            ncomp++;
            stack[sp++] = y * CASE_W + x;
            label[y * CASE_W + x] = ncomp;
            while (sp > 0) {
                int p = stack[--sp], cx = p % CASE_W, cy = p / CASE_W, d;
                static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };

                area++;
                if (cx < minx) minx = cx;
                if (cx > maxx) maxx = cx;
                if (cy < miny) miny = cy;
                if (cy > maxy) maxy = cy;
                if (cx == 0 || cy == 0 || cx == CASE_W - 1 || cy == CASE_H - 1) {
                    edge = 1;
                }
                for (d = 0; d < 4; d++) {
                    int nx = cx + dx[d], ny = cy + dy[d], q;

                    if (nx < 0 || ny < 0 || nx >= CASE_W || ny >= CASE_H) {
                        continue;
                    }
                    q = ny * CASE_W + nx;
                    if (label[q] == 0 && sil_ink(px, nx, ny)) {
                        label[q] = ncomp;
                        stack[sp++] = q;
                    }
                }
            }
            (void)edge;
            if (area > 120 && found < 8) {
                Silhouette *s = &g_sil[found];
                int sx, sy, lab = ncomp;

                s->x = minx;
                s->y = miny;
                s->w = maxx - minx + 1;
                s->h = maxy - miny + 1;
                s->mask = (u8 *)calloc((size_t)s->w * (size_t)s->h, 1);
                if (s->mask == NULL) {
                    continue;
                }
                for (sy = 0; sy < s->h; sy++) {
                    for (sx = 0; sx < s->w; sx++) {
                        int q = (miny + sy) * CASE_W + minx + sx;

                        if (label[q] == lab) {
                            s->mask[sy * s->w + sx] = px[q] == 1 ? 1 : 2;
                        }
                    }
                }
                found++;
            }
        }
    }
    if (debug_on()) {
        fprintf(stderr, "ui: silhouettes found %d components %d\n", found, ncomp);
    }
    if (found == 8) {
        qsort(g_sil, 8, sizeof g_sil[0], sil_cmp);
        g_sil_n = 8;
    } else {
        for (x = 0; x < found; x++) {
            free(g_sil[x].mask);
            g_sil[x].mask = NULL;
        }
        g_sil_n = 0;
    }
}

/* Draw silhouette n scaled to fit a box (w x h), fill and outline colours;
 * each target pixel takes the share of the pieces' pixels it covers. */
static void sil_draw(EidosUiCtx *c, int n, int x, int y, int w, int h, u32 fill, u32 line)
{
    const Silhouette *s;
    int tw, th, dx, dy;

    if (g_sil_n != 8 || n < 0 || n > 7) {
        return;
    }
    s = &g_sil[n];
    /* fit: keep the aspect */
    th = h;
    tw = s->w * h / s->h;
    if (tw > w) {
        tw = w;
        th = s->h * w / s->w;
    }
    if (tw < 1) tw = 1;
    if (th < 1) th = 1;
    x += (w - tw) / 2;
    y += (h - th) / 2;
    for (dy = 0; dy < th; dy++) {
        int sy0 = dy * s->h / th, sy1 = (dy + 1) * s->h / th;

        if (sy1 <= sy0) sy1 = sy0 + 1;
        for (dx = 0; dx < tw; dx++) {
            int sx0 = dx * s->w / tw, sx1 = (dx + 1) * s->w / tw;
            int cnt = 0, fl = 0, ln = 0, sx, sy;

            if (sx1 <= sx0) sx1 = sx0 + 1;
            for (sy = sy0; sy < sy1 && sy < s->h; sy++) {
                for (sx = sx0; sx < sx1 && sx < s->w; sx++) {
                    u8 m = s->mask[sy * s->w + sx];

                    cnt++;
                    if (m == 1) fl++;
                    else if (m == 2) ln++;
                }
            }
            if (cnt > 0 && fl + ln > 0) {
                int a = (fl + ln) * 255 / cnt;

                ui_fill(c, x + dx, y + dy, 1, 1, ln * 2 > fl + ln ? line : fill, a);
            }
        }
    }
}

/* ---- the trainer's picture, from the card's own data ---- */

/* The card's front draws the player on a 256 colour background layer
 * (ov111 VIEWER_MAIN_LoadBgResources): the characters are a/0/4/0 member
 * 0x1F, the screen member 0x2B for the hero and 0x2C for the heroine, and
 * the figures' colours are entries 64 to 127 of the card's palettes (the
 * same in every one of members 5 to 0x14).  The figure stands inside the
 * picture window, x 160 to 239 and y 16 to 95 of the screen; colour 0 is
 * see-through. */
#define PIC_X 160
#define PIC_Y 16
#define PIC_CHARS   0x1F
#define PIC_SCREEN  0x2B
#define PIC_PALETTE 6

static u8 g_pic[PIC_W * PIC_H * 4];
int g_menu_pic_ok = -1;       /* -1 not loaded, 0 no data, 1 loaded */
int g_menu_pic_sex = -1;
u32 g_menu_pic_gen;           /* the game data the picture was read from (eidos_ui_data_generation) */
u32 g_menu_pic_look;          /* and the avatar's look (avatar_version) */
UiImage g_menu_pic_im = { PIC_W, PIC_H, g_pic };

/* The body of a section of a Nitro file, or NULL. */
static const u8 *nitro_block(const u8 *d, u32 size, const char *magic, u32 *bsize)
{
    u32 off = 16;

    while (off + 8 <= size) {
        u32 len = rd32(d, off + 4);

        if (memcmp(d + off, magic, 4) == 0 && len >= 8 && off + len <= size) {
            *bsize = len - 8;
            return d + off + 8;
        }
        if (len < 8) {
            break;
        }
        off += len;
    }
    return NULL;
}

void menu_pic_load(int sex)
{
    static u8 vidx[PIC_W * PIC_H];
    u32 cs = 0, ss = 0, ps = 0, cb, sb, pb;
    u8 *cf = ui_arc_member(UI_ARC_CARD, PIC_CHARS, &cs);
    u8 *sf = ui_arc_member(UI_ARC_CARD, PIC_SCREEN + (sex == 1), &ss);
    u8 *pf = ui_arc_member(UI_ARC_CARD, PIC_PALETTE, &ps);
    const u8 *chr = cf != NULL ? nitro_block(cf, cs, "RAHC", &cb) : NULL;
    const u8 *scr = sf != NULL ? nitro_block(sf, ss, "NRCS", &sb) : NULL;
    const u8 *pal = pf != NULL ? nitro_block(pf, ps, "TTLP", &pb) : NULL;

    g_menu_pic_ok = 0;
    g_menu_pic_sex = sex;
    g_menu_pic_gen = eidos_ui_data_generation();
    g_menu_pic_look = PIC_LOOK();
    if (chr != NULL && scr != NULL && pal != NULL && cb > 0x18 && sb > 0x0C && pb > 0x10) {
        u32 csize = rd32(chr, 0x10), ntiles, sw, x, y;
        const u8 *tiles = chr + 0x18;
        const u8 *map = scr + 0x0C;
        const u8 *cols = pal + 0x10;
        u32 ncols = rd32(pal, 0x08) / 2;

        if (csize > cb - 0x18) {
            csize = cb - 0x18;
        }
        ntiles = csize / 64;
        sw = rd16(scr, 0) / 8;
        for (y = 0; y < PIC_H; y++) {
            for (x = 0; x < PIC_W; x++) {
                u32 sx = PIC_X + x, sy = PIC_Y + y, at = (sy / 8) * sw + sx / 8;
                u32 e = at * 2 + 1 < sb - 0x0C ? rd16(map, at * 2) : 0;
                u32 t = e & 0x3FF, tx = sx & 7, ty = sy & 7, v = 0;
                u8 *d = g_pic + ((size_t)y * PIC_W + x) * 4;

                if (e & 0x400) tx = 7 - tx;
                if (e & 0x800) ty = 7 - ty;
                if (t < ntiles) {
                    v = tiles[t * 64 + ty * 8 + tx];
                }
                if (v != 0 && v < ncols) {
                    u32 c = rd16(cols, v * 2);

                    d[0] = (u8)((c & 31) * 255 / 31);
                    d[1] = (u8)(((c >> 5) & 31) * 255 / 31);
                    d[2] = (u8)(((c >> 10) & 31) * 255 / 31);
                    d[3] = 255;
                } else {
                    d[0] = d[1] = d[2] = d[3] = 0;
                }
                vidx[y * PIC_W + x] = (u8)(v < ncols ? v : 0);
            }
        }
        /* the player in the avatar's look (engine/avatar, avatar_recolor_tile8):
         * tile by tile, each in its one palette row */
        for (y = 0; avatar_recolor_tile8 != NULL && y < PIC_H; y += 8) {
            for (x = 0; x < PIC_W; x += 8) {
                u8 px[64], rgb[64 * 3];
                u16 row[16];
                u32 k, r = 16;

                for (k = 0; k < 64; k++) {
                    u32 v = vidx[(y + k / 8) * PIC_W + x + k % 8];

                    px[k] = (u8)(v & 15);
                    if (v != 0) {
                        r = r == 16 || r == v >> 4 ? v >> 4 : 17;
                    }
                }
                if (r >= 16 || r * 16 + 15 >= ncols) {
                    continue;           /* empty, or two rows */
                }
                for (k = 0; k < 16; k++) {
                    row[k] = (u16)rd16(cols, (r * 16 + k) * 2);
                }
                if (avatar_recolor_tile8(row, px, rgb)) {
                    for (k = 0; k < 64; k++) {
                        u8 *d = g_pic + ((size_t)(y + k / 8) * PIC_W + x + k % 8) * 4;

                        if (px[k] != 0) {
                            d[0] = rgb[k * 3];
                            d[1] = rgb[k * 3 + 1];
                            d[2] = rgb[k * 3 + 2];
                        }
                    }
                }
            }
        }
        g_menu_pic_ok = 1;
    }
    free(cf);
    free(sf);
    free(pf);
}

/* ---- the card ---- */

typedef struct CardState {
    int   scroll;           /* the back's list, in rows                      */
    u32   cool;             /* no new flip before this frame                 */
} CardState;

static CardState g_card;
static void *g_card_work;

/* The card's turn: the frame a turn was asked (0: none), the frame the game
 * showed the other face, and the face shown. */
static u32 g_flip_close, g_flip_open;
static int g_flip_face = -1;
/* The card's own turn: the face shown (the game's own turn runs behind it),
 * the frame the turn began, the frames the game's face has differed. */
static int g_card_show = -1;
static u32 g_turn_at;
static int g_turning, g_turn_differs;

static void card_reset(void)
{
    g_flip_close = g_flip_open = 0;
    g_flip_face = -1;
    g_card_show = -1;
    g_turning = 0;
    g_turn_differs = 0;
    memset(&g_card, 0, sizeof g_card);
    g_card_work = NULL;
    menu_pend_clear();
}

typedef struct TapQ { u32 at; int x, y; } TapQ;
static TapQ g_tapq[4];

static void tapq_put(u32 delay, int x, int y)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (g_tapq[i].at == 0) {
            g_tapq[i].at = g_menu_frame + delay + 1;
            g_tapq[i].x = x;
            g_tapq[i].y = y;
            return;
        }
    }
}

static void tapq_pump(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (g_tapq[i].at != 0 && g_menu_frame + 1 >= g_tapq[i].at) {
            tap(g_tapq[i].x, g_tapq[i].y);
            if (debug_on()) {
                fprintf(stderr, "ui: card tap %d,%d at %u\n", g_tapq[i].x, g_tapq[i].y, g_menu_frame);
            }
            g_tapq[i].at = 0;
        }
    }
}

static int tapq_busy(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (g_tapq[i].at != 0) {
            return 1;
        }
    }
    return 0;
}

/* The bottom-screen buttons of the card (ov111 d_021C8594): the badge
 * viewer's button, the turn button, the return button. */
#define CARD_TAP_BADGES_X 16
#define CARD_TAP_TURN_X   132
#define CARD_TAP_RETURN_X 240
#define CARD_TAP_Y        180

/* Turn the card: on the card one tap; on the badge viewer first to the
 * card, then the turn. */
static void card_flip(const CardInfo *ci, const EidosUiFrame *in)
{
    if (debug_on()) {
        fprintf(stderr, "ui: card flip kind %d cool %u busy %d\n", ci->kind, g_card.cool, tapq_busy());
    }
    if (in->frame < g_card.cool || tapq_busy()) {
        return;
    }
    if (ci->kind == CK_CARD && (g_turning || !ci->stable)) {
        return;                 /* a turn is on its way */
    }
    g_card.cool = in->frame + 24;
    if (ci->kind == CK_CARD) {
        g_turning = 1;          /* the card turns at once; the game's follows */
        g_turn_at = in->frame;
        g_turn_differs = 0;
    }
    if (ci->kind == CK_CARD) {
        tapq_put(0, CARD_TAP_TURN_X, CARD_TAP_Y);
    } else if (ci->kind == CK_BADGE) {
        tapq_put(0, CARD_TAP_BADGES_X, CARD_TAP_Y);
        tapq_put(70, CARD_TAP_TURN_X, CARD_TAP_Y);
    }
}

static void card_back(const CardInfo *ci)
{
    (void)ci;
    if (!tapq_busy()) {
        tap(CARD_TAP_RETURN_X, CARD_TAP_Y);
    }
}

static const char *bank_label(u32 idx, const char *fallback)
{
    const char *t = ui_game_text(2, 0xBB, idx);

    return t[0] != '\0' ? t : ui_tr(fallback);
}

/* A row of the card: label left, value right (with the pokedollar glyph
 * before a money value). */
static void card_row(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                     const char *value, int money)
{
    int vw = ui_text_w(value, UI_FONT_LARGE);
    (void)ui_box(c, "card-row", x, y, w, h, &ui_look_card_row);
    menu_box_text(c, x, y, w, h, label, UI_CARD_L, UI_CARD_D, UI_FONT_LARGE, 0, 6);
    menu_box_text(c, x, y, w, h, value, UI_WHITE, UI_CARD_D, UI_FONT_LARGE, 2, 8);
    if (money) {
        ui_text(c, x + w - 11 - vw - ui_text_w("$", UI_FONT_LARGE), y + menu_text_cy(h, UI_FONT_LARGE), "$", UI_WHITE,
                UI_CARD_D, UI_FONT_LARGE, 1);
    }
}

typedef struct BackRow { const char *label; char value[32]; } BackRow;

#define CARD_ROW_MAX 24

static int back_rows(const CardInfo *ci, BackRow *rows)
{
    void *p = ci->prof;
    int n = 0;
    u32 flags = rd32(p, 0x68);
    void *pt = rdp(p, 0x1C);
    static const u32 rec[7] = { 0x38, 0x3C, 0x40, 0x44, 0x4C, 0x50, 0x54 };
    int i;

    rows[n].label = bank_label(5, "ID No.");
    snprintf(rows[n++].value, sizeof rows[0].value, "%05u", rd16(p, 0x28));
    rows[n].label = bank_label(6, "TIME");
    if (pt != NULL && PLAYTIME_GetHours != NULL) {
        snprintf(rows[n].value, sizeof rows[0].value, "%u:%02u", (unsigned)PLAYTIME_GetHours(pt),
                 (unsigned)PLAYTIME_GetMinutes(pt));
    } else {
        rows[n].value[0] = '\0';
    }
    n++;
    rows[n].label = bank_label(7, "ADVENTURE STARTED");
    snprintf(rows[n++].value, sizeof rows[0].value, "%u/%u/%u", rd8(p, 0x30), rd8(p, 0x31),
             2000u + rd8(p, 0x2F));
    rows[n].label = bank_label(8, "HALL OF FAME DEBUT");
    if (rd8(p, 0x33) != 0u) {
        snprintf(rows[n++].value, sizeof rows[0].value, "%u/%u/%u", rd8(p, 0x33), rd8(p, 0x34),
                 2000u + rd8(p, 0x32));
    } else {
        snprintf(rows[n++].value, sizeof rows[0].value, "---");
    }
    for (i = 0; i < 7; i++) {
        rows[n].label = bank_label(9u + (u32)i, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd32(p, rec[i]));
    }
    rows[n].label = bank_label(16, "");
    snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd32(p, 0x58));
    if (flags & 1u) {
        rows[n].label = bank_label(17, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd16(p, 0x5C));
    }
    if (flags & 2u) {
        rows[n].label = bank_label(18, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd16(p, 0x5E));
    }
    if (flags & 4u) {
        rows[n].label = bank_label(19, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd16(p, 0x60));
    }
    if (flags & 8u) {
        rows[n].label = bank_label(20, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd16(p, 0x62));
    }
    if (flags & 16u) {
        rows[n].label = bank_label(21, "");
        snprintf(rows[n++].value, sizeof rows[0].value, "%u", rd16(p, 0x64));
    }
    return n;
}

/* The case along the card's bottom: the eight silhouettes, the earned
 * ones bright. */
/* The eight badges as the game's badge viewer draws them: one picture each,
 * composed once from its cell (the viewer's characters, cells and palette). */
#define BADGE_W 40
#define BADGE_H 64
static u8 g_badge_px[8][BADGE_W * BADGE_H * 4];
static UiImage g_badge_im[8];
static int g_badge_ok = -1;        /* -1 not tried, 0 failed, 1 loaded */

static void badge_load(void)
{
    u32 cs = 0, es = 0, ps = 0;
    const u8 *chr = arc_member_alloc("a/0/4/0", 27, &cs);
    const u8 *cer = arc_member_alloc("a/0/4/0", 45, &es);
    const u8 *clr = arc_member_alloc("a/0/4/0", 3, &ps);
    G2dNcgr ncgr;
    G2dNcer ncer;
    G2dPalette pal;
    int have_g = 0, have_e = 0, b;

    g_badge_ok = 0;
    memset(&pal, 0, sizeof pal);
    memset(g_badge_px, 0, sizeof g_badge_px);
    if (chr != NULL && cer != NULL && clr != NULL && (have_g = g2d_ncgr_parse(&ncgr, chr, cs) == 0) != 0 &&
        (have_e = g2d_ncer_parse(&ncer, cer, es) == 0) != 0 && g2d_palette_append_nclr(&pal, clr, ps) == 0 &&
        ncer.num_cells >= 8) {
        for (b = 0; b < 8; b++) {
            const G2dCell *cell = &ncer.cells[b];
            int o, x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999;

            for (o = 0; o < cell->num_oam; o++) {
                const G2dOam *oam = &cell->oams[o];

                x0 = oam->x < x0 ? oam->x : x0;
                y0 = oam->y < y0 ? oam->y : y0;
                x1 = oam->x + (int)oam->w > x1 ? oam->x + (int)oam->w : x1;
                y1 = oam->y + (int)oam->h > y1 ? oam->y + (int)oam->h : y1;
            }
            if (cell->num_oam == 0 || x1 - x0 > BADGE_W || y1 - y0 > BADGE_H) {
                continue;
            }
            /* the last entry is the farthest back */
            for (o = cell->num_oam - 1; o >= 0; o--) {
                const G2dOam *oam = &cell->oams[o];
                u32 tx, ty;

                for (ty = 0; ty < oam->h / 8u; ty++) {
                    for (tx = 0; tx < oam->w / 8u; tx++) {
                        /* the characters are a one-dimensional run of 4-bit
                         * tiles (the sheet has no size of its own) */
                        u32 t = ((u32)oam->tile_idx + ty * (oam->w / 8u) + tx) * 32u;
                        int px, py;

                        if (ncgr.tile_data == NULL || t + 32u > ncgr.tile_data_size) {
                            continue;
                        }
                        for (py = 0; py < 8; py++) {
                            for (px = 0; px < 8; px++) {
                                u8 bb = ncgr.tile_data[t + (u32)py * 4u + (u32)px / 2u];
                                u8 v = (px & 1) ? (u8)(bb >> 4) : (u8)(bb & 15);
                                int sx = (int)tx * 8 + px, sy = (int)ty * 8 + py, dx, dy;
                                u32 ci = (u32)oam->pal * 16u + v;
                                u8 *d;

                                if (v == 0 || ci >= pal.count) {
                                    continue;
                                }
                                dx = oam->x - x0 + (oam->hflip ? (int)oam->w - 1 - sx : sx);
                                dy = oam->y - y0 + (oam->vflip ? (int)oam->h - 1 - sy : sy);
                                d = g_badge_px[b] + ((size_t)dy * BADGE_W + (size_t)dx) * 4u;
                                d[0] = pal.colors[ci].r;
                                d[1] = pal.colors[ci].g;
                                d[2] = pal.colors[ci].b;
                                d[3] = 255;
                            }
                        }
                    }
                }
            }
            g_badge_im[b].w = BADGE_W;
            g_badge_im[b].h = y1 - y0;
            g_badge_im[b].rgba = g_badge_px[b];
            g_badge_ok = 1;
        }
    }
    if (have_g) {
        g2d_ncgr_free(&ncgr);
    }
    if (have_e) {
        g2d_ncer_free(&ncer);
    }
    g2d_palette_free(&pal);
    free((void *)chr);
    free((void *)cer);
    free((void *)clr);
}

/* How wide a badge's picture is (its last column with a pixel, plus one). */
static int badge_width(int b)
{
    int x, y, w = 0;

    for (y = 0; y < g_badge_im[b].h; y++) {
        for (x = BADGE_W - 1; x >= w; x--) {
            if (g_badge_px[b][((size_t)y * BADGE_W + (size_t)x) * 4u + 3u] != 0) {
                w = x + 1;
                break;
            }
        }
    }
    return w;
}

/* The case: the eight badges at their own size when it is tall enough
 * (CASE_TALL), their small shapes otherwise. */
#define CASE_TALL 68

static void card_case_tall(EidosUiCtx *c, int x, int cy, int w, u16 mask)
{
    int cw = (w - 8) / 8, cx0 = x + 4 + ((w - 8) - cw * 8) / 2, slot;

    (void)ui_box(c, "card-case", x, cy, w, CASE_TALL, &ui_look_card_case);
    for (slot = 0; slot < 8; slot++) {
        int earned = (mask >> slot) & 1;

        if (earned && g_badge_im[slot].rgba != NULL) {
            ui_image(c, cx0 + slot * cw + (cw - badge_width(slot)) / 2, cy + (CASE_TALL - g_badge_im[slot].h) / 2,
                     &g_badge_im[slot], 1);
        } else if (g_sil_n == 8) {
            sil_draw(c, slot, cx0 + slot * cw + 2, cy + 6, cw - 4, CASE_TALL - 12, 0x104032u, 0x185646u);
        }
    }
}

static void card_case(EidosUiCtx *c, int x, int cy, int w, u16 mask)
{
    int cw = (w - 8) / 8, cx0 = x + 4 + ((w - 8) - cw * 8) / 2, slot;

    (void)ui_box(c, "card-case", x, cy, w, 36, &ui_look_card_case);
    for (slot = 0; slot < 8; slot++) {
        int earned = (mask >> slot) & 1;

        if (g_sil_n == 8) {
            sil_draw(c, slot, cx0 + slot * cw + 2, cy + 3, cw - 4, 30,
                     earned ? UI_CARD : 0x104032u, earned ? UI_CARD_L : 0x185646u);
        } else {
            ui_ellipse(c, cx0 + slot * cw + cw / 2 - 5, cy + 13, 10, 10,
                       earned ? UI_CARD : 0x104032u, UI_NONE, 255);
        }
    }
}

extern void *GAME_DATA_GetTrainerCardSign(void *gameData) __attribute__((weak));
extern u8    TRCARD_SIGN_GetSeenBefore(const void *sign) __attribute__((weak));
extern u32   CURSOR_MOVE_GetTableKind(u32 x) __attribute__((weak));

static void card_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    CardInfo ci;
    Modal m;
    EidosUiRect hr;
    char buf[64], name[40];
    const char *pairs[6];
    int x, w, i, rows_w, hint, compact;
    const u16 *nm;
    int back_face, flip_w, tall_case;
    char card_app[8] = "card0";
    EidosUiRect flip_clip;

    g_menu_frame = in->frame;
    menu_pend_pump();
    tapq_pump();
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    if (!card_read(&ci)) {
        return;
    }
    if (ci.work != g_card_work) {
        card_reset();
        g_card_work = ci.work;
    }
    {
        static u32 gen;

        if (gen != eidos_ui_data_generation()) {
            /* another game's data: the case's picture is read again */
            int q;

            gen = eidos_ui_data_generation();
            for (q = 0; q < 8; q++) {
                free(g_sil[q].mask);
                g_sil[q].mask = NULL;
            }
            g_sil_n = -1;
        }
    }
    if (g_sil_n < 0) {
        sil_load();
    }

    if (ci.kind != CK_CARD) {
        g_card_show = 0;
        g_turning = 0;
    } else if (g_card_show < 0) {
        g_card_show = ci.back != 0;
    }
    if (ci.kind == CK_CARD && !g_turning) {
        /* the game's face is the truth: when it differs for long (its turn
         * did not start), the card follows it */
        if ((ci.back != 0) != g_card_show) {
            if (++g_turn_differs > 70) {
                g_card_show = ci.back != 0;
                g_turn_differs = 0;
            }
        } else {
            g_turn_differs = 0;
        }
    }
    if (g_turning && in->frame - g_turn_at == 6u) {
        g_card_show = !g_card_show;     /* the other face, at the turn's middle */
    }
    back_face = ci.kind == CK_CARD && g_card_show;

    compact = c->canvas->h - ui_bar_h(c) - 6 < 190;
    m = menu_modal_rect(c, 72, 300, 380, 80, compact ? 146 : 190, 220, compact ? 146 : 190);
    {
        static u32 gen;

        if (gen != eidos_ui_data_generation()) {
            gen = eidos_ui_data_generation();   /* the other version's data: its own badges */
            g_badge_ok = -1;
        }
    }
    if (g_badge_ok < 0) {
        badge_load();
    }
    /* the badges at their own size when the window has the room */
    tall_case = !compact && g_badge_ok == 1 && c->canvas->h - ui_bar_h(c) - 8 >= m.h + (CASE_TALL - 36);
    if (tall_case) {
        m.h += CASE_TALL - 36;
        m.y -= (CASE_TALL - 36) / 2;
    }
    {
        /* the turn: the card closes to its middle (6 frames) and opens on
         * the other face (6 frames) */
        int open = 256;

        if (g_turning) {
            u32 e = in->frame - g_turn_at;

            if (e >= 12u) {
                g_turning = 0;
            } else {
                open = e < 6u ? 256 - (int)e * 40 : 16 + (int)(e - 6u) * 40;
            }
        }
        flip_w = m.w * open / 256;
        ui_push(c, 0, 0, &flip_clip);
        if (open < 256) {
            ui_clip(c, m.x + (m.w - flip_w) / 2, 0, flip_w, c->canvas->h - ui_bar_h(c));
        }
    }
    {
        /* the card's stage (TrainerCardProfile.starCount, 0 to 5) */
        int stars = ci.prof != NULL ? ((const u8 *)ci.prof)[0x03] : 0;

        card_app[4] = (char)('0' + (stars > 5 ? 5 : stars));
    }
    (void)ui_window(c, card_app, &m.x, &m.y, &m.w, &m.h, &ui_look_card);
    ui_header(c, m.x + 4, m.y + 4, m.w - 8, ui_tr("TRAINER CARD"), back_face ? ui_tr("RECORDS") : NULL, NULL, UI_CARD);

    x = m.x + 8;
    w = m.w - 16;
    /* the flip button in the title bar */
    {
        const char *fl = ui_tr("FLIP");
        int fw = ui_text_w(fl, UI_FONT_SMALL) + 16, st;

        hr.x = m.x + m.w - 12 - fw; hr.y = m.y + 6; hr.w = fw; hr.h = 14;
        st = eidos_ui_hit(hr);
        menu_pill(c, hr.x, hr.y, fw, 14, fl, (st & EIDOS_UI_HOVER) ? 2 : 0, UI_CARD, UI_CARD_D,
             UI_FONT_SMALL);
        if (st & EIDOS_UI_CLICK) {
            card_flip(&ci, in);
        }
    }

    nm = (const u16 *)((const u8 *)ci.prof + 0x0A);
    (void)ui_utf8(nm, 8, name, (int)sizeof name, 0);

    if (!back_face) {
        void *pt = rdp(ci.prof, 0x1C);
        int cy = m.y + 32, rw = m.w - 112, picx = m.x + m.w - 96, picy = m.y + 43;
        u16 mask = (u16)rd16(ci.prof, 0x08);
        if (ui_theme_active() != NULL && ui_theme_active()->card_picture_left) {
            /* a theme's card: the picture at the left, the facts beside it */
            picx = m.x + 16;
            x = m.x + 104;
        }

        {
            /* six rows with the nature (the card itself, not the badge
             * viewer), a little closer; else the five */
            int six = ci.vw != NULL, rh = six ? 16 : 19, step = six ? 18 : 21;
            char nat[48];

            card_row(c, x, cy, rw, rh, bank_label(0, "NAME"), name, 0);
            cy += step;
            if (six) {
                /* the game's own row: its label (message 2), the nature's
                 * name (message 0x1F + ViewerInfo.listIndex) */
                snprintf(nat, sizeof nat, "%s", ui_game_text(2, 0xBB, 0x1Fu + (rd32(ci.prof, 0x48) % 25u)));
                card_row(c, x, cy, rw, rh, bank_label(2, "NATURE"), nat, 0);
                cy += step;
            }
            snprintf(buf, sizeof buf, "%05u", rd16(ci.prof, 0x28));
            card_row(c, x, cy, rw, rh, bank_label(5, "ID No."), buf, 0);
            cy += step;
            snprintf(buf, sizeof buf, "%u", rd32(ci.prof, 0x24));
            card_row(c, x, cy, rw, rh, bank_label(3, "POK\xC3\x89" "DEX"), buf, 0);
            cy += step;
            if (pt != NULL && PLAYTIME_GetHours != NULL) {
                snprintf(buf, sizeof buf, "%u:%02u", (unsigned)PLAYTIME_GetHours(pt),
                         (unsigned)PLAYTIME_GetMinutes(pt));
            } else {
                buf[0] = '\0';
            }
            card_row(c, x, cy, rw, rh, bank_label(6, "TIME"), buf, 0);
            cy += step;
            snprintf(buf, sizeof buf, "%u", rd32(ci.prof, 0x20));
            card_row(c, x, cy, rw, rh, bank_label(4, "MONEY"), buf, 1);
        }

        /* the picture, over the card's ring */
        ui_ellipse(c, picx - 4, picy - 4, 88, 88, 0x0A3A2Eu, 0x0A4636u, 200);
        ui_ellipse(c, picx + 16, picy + 16, 48, 48, 0x06281Fu, 0x0A4636u, 200);
        ui_ellipse(c, picx + 6, picy + 66, 68, 12, 0x0A4636u, UI_NONE, 220);
        {
            void *gd = game_data();
            void *me = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd)
                                                                  : NULL;
            int sex = me != NULL && MYSTATUS_GetSex != NULL && MYSTATUS_GetSex(me) == 1;

            /* the card's own trainer (another player's card in a Union Room
             * greeting): TrainerCardProfile byte 4 bit 1, the sex the card's
             * screen picks (ov111 VIEWER_MAIN_LoadBgResources) */
            if (ci.prof != NULL) {
                sex = (((const u8 *)ci.prof)[4] >> 1) & 1;
            }
            if (PIC_STALE(sex)) {
                menu_pic_load(sex);
            }
            if (g_menu_pic_ok == 1) {
                ui_image(c, picx, picy, &g_menu_pic_im, 1);
            }
        }
        if (ci.vw != NULL) {
            /* the trainer's class over the picture, as the card's own code
             * picks it (ov111 VIEWER_TEXT_DrawTable: bank 0xBF, the row of
             * the outfit once the card has been signed in a link, else 0) */
            void *gd2 = game_data();
            void *sign = gd2 != NULL && GAME_DATA_GetTrainerCardSign != NULL ? GAME_DATA_GetTrainerCardSign(gd2) : NULL;
            u32 row = 0;
            const char *cls;

            if (sign != NULL && TRCARD_SIGN_GetSeenBefore != NULL && TRCARD_SIGN_GetSeenBefore(sign) &&
                CURSOR_MOVE_GetTableKind != NULL) {
                row = CURSOR_MOVE_GetTableKind(((const u8 *)ci.prof)[0x06]);
            }
            cls = ui_game_text(2, 0xBF, row);
            if (cls[0] != '\0') {
                ui_text(c, picx + 40 - ui_text_w(cls, UI_FONT_SMALL) / 2, picy - 13, cls, UI_WHITE, UI_CARD_D, UI_FONT_SMALL,
                        1);
            }
        }

        /* the badge case (a short canvas leaves it out) */
        if (tall_case) {
            card_case_tall(c, m.x + 8, m.y + m.h - 8 - CASE_TALL, w, mask);
        } else if (!compact) {
            card_case(c, m.x + 8, m.y + m.h - 44, w, mask);
        }
    } else {
        BackRow rows[CARD_ROW_MAX];
        int n = back_rows(&ci, rows), shown, top, ry, rh = 15, step = 17;
        int area_y = m.y + 32, area_h = m.h - 32 - 10;

        shown = area_h / step;
        if (shown > n) shown = n;
        rows_w = m.w - 16 - 8;
        i = eidos_ui_wheel((EidosUiRect){ x, area_y, w, area_h });
        g_card.scroll -= i;
        if (g_card.scroll > n - shown) g_card.scroll = n - shown;
        if (g_card.scroll < 0) g_card.scroll = 0;
        top = g_card.scroll;
        ry = area_y;
        for (i = top; i < top + shown && i < n; i++) {
            ui_panel(c, x, ry, rows_w, rh, CUT_DEF, 3, 0x04201Au, 0x0A4636u, 235);
            menu_box_text(c, x, ry, rows_w, rh, rows[i].label, UI_CARD_L, UI_CARD_D, UI_FONT_LARGE, 0, 6);
            menu_box_text(c, x, ry, rows_w, rh, rows[i].value, UI_WHITE, UI_CARD_D, UI_FONT_LARGE, 2, 8);
            ry += step;
        }
        if (n > shown) {
            ui_scrollbar(c, x + rows_w + 2, area_y, shown * step - 2, top, shown, n, UI_CARD);
        }
    }

    if (flip_w < m.w) {
        /* the card's edges where it is closed to */
        ui_fill(c, m.x + (m.w - flip_w) / 2, m.y + 4, 2, m.h - 8, UI_WHITE, 220);
        ui_fill(c, m.x + (m.w + flip_w) / 2 - 2, m.y + 4, 2, m.h - 8, UI_WHITE, 220);
    }
    ui_pop(c, 0, 0, &flip_clip);
    /* the footer */
    pairs[0] = "A"; pairs[1] = "Flip";
    pairs[2] = "B"; pairs[3] = "Back";
    hint = menu_hint_bar(c, in, pairs, 2);
    if (hint == 0) {
        card_flip(&ci, in);
    } else if (hint == 1) {
        card_back(&ci);
    }
    if (eidos_ui_right_click() || menu_outside_click(c, m)) {
        card_back(&ci);
    }
    /* the arrow keys turn the card on the card itself; on the badge viewer
     * they turn a badge, so the turn is made here */
    {
        u32 edge = eidos_ui_keys_pressed();

        /* A and the arrows turn the card (the game's own turn is asked for
         * by its button, so no key turns it twice) */
        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
        if ((edge & (BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A)) != 0u) {
            card_flip(&ci, in);
        }
    }
    if (debug_on() && (in->frame % 120u) == 0) {
        fprintf(stderr, "ui: card kind %d back %d stable %d pic %d sil %d\n", ci.kind, ci.back,
                ci.stable, g_menu_pic_ok, g_sil_n);
    }
}

/* The card, for speech (spoken.h). */
int card_ui_now(const void **profile, int *back)
{
    CardInfo ci;

    if (!card_read(&ci) || ci.prof == NULL) {
        return 0;
    }
    *profile = ci.prof;
    *back = ci.kind == CK_CARD && (eidos_ui_enabled() ? g_card_show > 0 : ci.back);     /* (the DS layouts: the game's own) */
    return 1;
}

int card_ui_record(int i, const char **label, char *value, int cap)
{
    BackRow rows[CARD_ROW_MAX];
    CardInfo ci;

    if (!card_read(&ci) || ci.prof == NULL || i < 0 || i >= back_rows(&ci, rows)) {
        return 0;
    }
    *label = rows[i].label;
    snprintf(value, (size_t)cap, "%s", rows[i].value);
    return 1;
}

const EidosUiRecipe menu_recipe_card = { "card", card_match, card_run, card_reset, 0 };

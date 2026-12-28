/*
 * engine/ui/menus/card_page.c -- the Trainer Card as a page the theme
 * draws (pages/card.h): the model from the card's profile, with the game's
 * own pictures of the card and of the Leaders, and the pointer on it.
 */

#include "../../g3d/g3d.h"
#include "menus.h"
#include "../theme_pages.h"
#include "card_page.h"

/* TrainerCardProfile (src/game/ov010/field_event_types.h) */
#define TC_VERSION 0x00u        /* the game the card is of: 0x14 White, 0x15 Black */
#define TC_STAGE   0x03u
#define TC_BITS    0x04u        /* bit 1 the sex, bit 2 the Pokedex's row shows */
#define TC_BADGES  0x08u
#define TC_NAME    0x0Au
#define TC_DEX     0x24u
#define TC_ID      0x28u
#define TC_NATURE  0x48u
#define TC_WORDS   0x6Cu        /* the easy chat sentence                    */
#define VERSION_WHITE 0x14u
/* ViewerWork (src/game/ov111/viewer_types.h) */
#define VIEWER_HEAP 0x00u

#define NATURE_TEXTS 0x1Fu

/* ---- the game's pictures ---- */

/* The archive of the card (UI_ARC_CARD): each game's characters, the screens
 * of its front and its back (ov111 VIEWER_MAIN_GetBgParamA, _GetBgParamB,
 * d_021C85D8), the first of its palettes, one a stage (d_021C8E20), and the
 * textures of its eight Leaders' faces. */
static const struct { u32 chars, screen[2], palette, faces; } k_art[2] = {
    { 0x1C, { 0x29, 0x24 }, 5, 50 },    /* Black */
    { 0x20, { 0x2A, 0x27 }, 15, 49 },   /* White */
};

static UiImage g_face_picture[2], g_leader[UI_CARD_BADGES], g_badge[UI_CARD_BADGES];
static int g_art_white = -1, g_art_stage = -1;
static u32 g_art_gen;

static UiImage picture_new(int w, int h)
{
    UiImage im = { 0, 0, NULL };

    im.rgba = (u8 *)calloc((size_t)w * (size_t)h, 4);
    if (im.rgba != NULL) {
        im.w = w;
        im.h = h;
    }
    return im;
}

static void picture_free(UiImage *im)
{
    free((void *)im->rgba);
    im->rgba = NULL;
    im->w = im->h = 0;
}

/* The part of `from` at (x, y), w x h, as a picture of its own. */
static UiImage picture_cut(const u8 *from, int from_w, int x, int y, int w, int h)
{
    UiImage im = picture_new(w, h);
    int row;

    for (row = 0; im.rgba != NULL && row < h; row++) {
        memcpy((u8 *)im.rgba + (size_t)row * (size_t)w * 4, from + ((size_t)(y + row) * (size_t)from_w + (size_t)x) * 4,
               (size_t)w * 4);
    }
    return im;
}

/* A face of the card: its screen of 256 colour tiles. */
static UiImage card_picture(u32 chars, u32 screen, u32 palette)
{
    u32 cs = 0, ss = 0, ps = 0, x, y;
    u8 *chr = ui_arc_member(UI_ARC_CARD, chars, &cs), *scr = ui_arc_member(UI_ARC_CARD, screen, &ss),
       *pal = ui_arc_member(UI_ARC_CARD, palette, &ps);
    G2dNcgr ncgr;
    G2dNscr nscr;
    G2dPalette colors = { NULL, 0 };
    const int have_g = chr != NULL && g2d_ncgr_parse(&ncgr, chr, cs) == 0;
    const int have_s = scr != NULL && g2d_nscr_parse(&nscr, scr, ss) == 0;
    UiImage im = { 0, 0, NULL };

    if (have_g && have_s && pal != NULL && g2d_palette_append_nclr(&colors, pal, ps) == 0 && ncgr.bytes_per_tile == 64) {
        im = picture_new(UI_CARD_PICTURE_W, UI_CARD_PICTURE_H);
    }
    for (y = 0; im.rgba != NULL && y < UI_CARD_PICTURE_H / 8u && y < nscr.tiles_high; y++) {
        for (x = 0; x < UI_CARD_PICTURE_W / 8u && x < nscr.tiles_wide; x++) {
            const u16 e = nscr.entries[y * nscr.tiles_wide + x];
            u8 px[64];
            u32 i;

            g2d_bg_tile(&ncgr, G2D_SCR_TILE(e), G2D_SCR_HFLIP(e), G2D_SCR_VFLIP(e), px);
            for (i = 0; i < 64; i++) {
                u8 *q = (u8 *)im.rgba + ((size_t)(y * 8 + i / 8) * UI_CARD_PICTURE_W + x * 8 + i % 8) * 4;

                if (px[i] != 0 && px[i] < colors.count) {
                    q[0] = colors.colors[px[i]].r;
                    q[1] = colors.colors[px[i]].g;
                    q[2] = colors.colors[px[i]].b;
                    q[3] = 255;
                }
            }
        }
    }
    if (have_g) {
        g2d_ncgr_free(&ncgr);
    }
    if (have_s) {
        g2d_nscr_free(&nscr);
    }
    g2d_palette_free(&colors);
    free(chr);
    free(scr);
    free(pal);
    return im;
}

/* The Leaders' faces: a texture each, the face in the middle 48 x 48 of 64 x 64. */
static void leaders_load(u32 member)
{
    u32 size = 0, bs = 0, i;
    u8 *data = ui_arc_member(UI_ARC_CARD, member, &size);
    const u8 *blk = data != NULL ? g3d_container_block(data, size, "TEX0", &bs) : NULL;
    G3dTex0 t;

    for (i = 0; blk != NULL && g3d_tex0_parse(&t, blk, bs) == 0 && i < UI_CARD_BADGES; i++) {
        G3dTexture tex;

        memset(&tex, 0, sizeof tex);
        if (g3d_tex0_decode(&t, i, &tex) == 0 && tex.rgba != NULL && tex.width >= 56 && tex.height >= 56) {
            g_leader[i] = picture_cut(tex.rgba, (int)tex.width, 8, 8, 48, 48);
        }
        g3d_texture_free(&tex);
    }
    free(data);
}

/* A badge without the empty rows and columns round it. */
static UiImage badge_cut(const UiImage *im)
{
    int x, y, x0 = im->w, y0 = im->h, x1 = -1, y1 = -1;
    const UiImage none = { 0, 0, NULL };

    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4 + 3] != 0) {
                x0 = x < x0 ? x : x0;
                x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0;
                y1 = y > y1 ? y : y1;
            }
        }
    }
    return x1 < x0 ? none : picture_cut(im->rgba, im->w, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

static void art_load(int white, int stage)
{
    int i;

    if (g_art_gen != eidos_ui_data_generation() || g_art_white != white) {
        for (i = 0; i < UI_CARD_BADGES; i++) {
            const UiImage *b = card_badge(i);

            picture_free(&g_leader[i]);
            picture_free(&g_badge[i]);
            if (b != NULL) {
                g_badge[i] = badge_cut(b);
            }
        }
        leaders_load(k_art[white].faces);
        g_art_stage = -1;
    }
    if (g_art_stage != stage) {
        for (i = 0; i < 2; i++) {
            picture_free(&g_face_picture[i]);
            g_face_picture[i] = card_picture(k_art[white].chars, k_art[white].screen[i], k_art[white].palette + (u32)stage);
        }
    }
    g_art_white = white;
    g_art_stage = stage;
    g_art_gen = eidos_ui_data_generation();
}

/* ---- what the player says ---- */

extern void *PMSI_PARAM_ToString(const void *sentence, unsigned int heapId) MN_WEAK;
extern void  STRBUF_Delete(void *strbuf) MN_WEAK;
extern u16  *STRBUF_GetChars(void *strbuf) MN_WEAK;
extern u16   STRBUF_GetLength(void *strbuf) MN_WEAK;

/* Put into words by the game, on its own thread (it uses the game's heap), once a card. */
static struct {
    u8 sentence[8];
    u32 heap;
    char text[120];
    int made;
    volatile int busy;
} g_words;

static void words_make(void *arg)
{
    (void)arg;
    g_words.text[0] = '\0';
    if (PMSI_PARAM_ToString != NULL && STRBUF_GetChars != NULL && STRBUF_GetLength != NULL) {
        void *sb = PMSI_PARAM_ToString(g_words.sentence, g_words.heap);

        if (sb != NULL) {
            (void)ui_strbuf_utf8(sb, g_words.text, (int)sizeof g_words.text, 0);
            if (STRBUF_Delete != NULL) {
                STRBUF_Delete(sb);
            }
        }
    }
    g_words.made = 1;
    g_words.busy = 0;
}

static const char *words_of(const CardInfo *ci)
{
    if (g_words.busy) {
        return "";
    }
    if (g_words.made && memcmp(g_words.sentence, (const u8 *)ci->prof + TC_WORDS, 8) == 0) {
        return g_words.text;
    }
    if (ci->kind == CK_CARD) {
        memcpy(g_words.sentence, (const u8 *)ci->prof + TC_WORDS, 8);
        g_words.heap = rd16(ci->vw, VIEWER_HEAP);
        g_words.made = 0;
        g_words.busy = 1;
        if (!eidos_ui_game_call(words_make, NULL)) {
            g_words.busy = 0;
        }
    }
    return "";
}

/* ---- the page ---- */

static void add_fact(UiCardPage *m, int kind, u32 label, const char *word, const char *value)
{
    UiCardFact *f = &m->fact[m->n_fact++];

    f->kind = kind;
    f->label = card_label(label, word);
    f->value = value;
}

static void read_front(UiCardPage *m, const CardInfo *ci)
{
    static char name[40], nature[48], id[8], dex[8], played[16], money[24];
    const u32 bits = rd8(ci->prof, TC_BITS), badges = rd16(ci->prof, TC_BADGES);
    const int sex = (int)(bits >> 1 & 1u);
    int i;

    m->n_fact = 0;
    (void)ui_utf8((const u16 *)((const u8 *)ci->prof + TC_NAME), 8, name, (int)sizeof name, 0);
    add_fact(m, UI_CARD_NAME, 0, "NAME", name);
    snprintf(nature, sizeof nature, "%s", ui_game_text(2, 0xBB, NATURE_TEXTS + rd32(ci->prof, TC_NATURE) % 25u));
    add_fact(m, UI_CARD_NATURE, 2, "NATURE", nature);
    snprintf(id, sizeof id, "%05u", rd16(ci->prof, TC_ID));
    add_fact(m, UI_CARD_ID, 5, "ID No.", id);
    if ((bits & 4u) != 0u) {
        snprintf(dex, sizeof dex, "%u", rd32(ci->prof, TC_DEX));
        add_fact(m, UI_CARD_DEX, 3, "POK\xC3\x89" "DEX", dex);
    }
    card_time(ci, played, (int)sizeof played);
    add_fact(m, UI_CARD_TIME, 6, "TIME", played);
    card_money(ci, money, (int)sizeof money);
    add_fact(m, UI_CARD_MONEY, 4, "MONEY", money);

    if (PIC_STALE(sex)) {
        menu_pic_load(sex);
    }
    m->player = g_menu_pic_ok == 1 ? &g_menu_pic_im : NULL;
    m->stage = ui_clamp((int)rd8(ci->prof, TC_STAGE), 0, 5);
    art_load(rd8(ci->prof, TC_VERSION) == VERSION_WHITE, m->stage);
    m->n_won = 0;
    for (i = 0; i < 2; i++) {
        m->picture[i] = g_face_picture[i].rgba != NULL ? &g_face_picture[i] : NULL;
    }
    for (i = 0; i < UI_CARD_BADGES; i++) {
        m->badge[i].won = (int)(badges >> i & 1u);
        m->n_won += m->badge[i].won;
        m->badge[i].badge = g_badge[i].rgba != NULL ? &g_badge[i] : NULL;
        m->badge[i].leader = g_leader[i].rgba != NULL ? &g_leader[i] : NULL;
    }
}

int card_page(EidosUiCtx *c, const EidosUiFrame *in, const CardInfo *ci, int back_face, u32 turn_age, int *scroll)
{
    static UiCardPage m;
    static BackRow rows[CARD_ROW_MAX];
    static u32 seen, opened;
    static char clock[8], class_name[48];
    int i, hint;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = in->frame;
        g_words.made = 0;               /* (the player may have changed the sentence) */
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    snprintf(class_name, sizeof class_name, "%s", card_class(ci));
    ui_page_top(&m.top, ui_tr("TRAINER CARD"), class_name, clock, (int)sizeof clock);
    m.face = back_face ? UI_CARD_BACK : UI_CARD_FRONT;
    m.turn_age = turn_age;
    m.records_title = ui_tr("RECORDS");
    m.badges_title = ui_tr("GYM BADGES");
    m.words = words_of(ci);
    read_front(&m, ci);

    m.records.total = card_back_rows(ci, rows);
    for (i = 0; i < m.records.total; i++) {
        m.records.row[i].label = rows[i].label;
        m.records.row[i].value = rows[i].value;
    }
    if (m.records.seen > 0) {
        *scroll -= eidos_ui_wheel(ui_spot_box(&m.records.list));
        *scroll = ui_clamp(*scroll, 0, m.records.total > m.records.seen ? m.records.total - m.records.seen : 0);
    }
    m.records.first = *scroll;

    m.hints.n = 0;
    m.hints.right = "";
    m.hints.hint[m.hints.n].key = "A";
    m.hints.hint[m.hints.n++].what = ui_tr("Flip");
    m.hints.hint[m.hints.n].key = "B";
    m.hints.hint[m.hints.n++].what = ui_tr("Back");

    ui_theme_pages()->card(c, &m);

    hint = ui_page_hints_tapped(&m.hints);
    if (hint == 1 || eidos_ui_right_click()) {
        return CARD_DO_LEAVE;
    }
    if (hint == 0 || (hint == -1 && (ui_spot_hit(&m.card) & EIDOS_UI_CLICK) != 0)) {
        return CARD_DO_TURN;
    }
    return CARD_DO_NOTHING;
}

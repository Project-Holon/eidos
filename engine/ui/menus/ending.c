/*
 * engine/ui/menus/ending.c -- the Hall of Fame, the staff roll, the save after it and The End.
 */

#include "menus.h"

extern const u16 *MYSTATUS_GetName(const void *status) MN_WEAK;
extern u16    MYSTATUS_GetIdLow16(const void *status) MN_WEAK;
extern u16    PLAYTIME_GetHours(const void *t) MN_WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) MN_WEAK;
extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) MN_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */
/* (a party Pokemon starts with its box record: the box's test reads both) */
extern u32 POKE_TOOL_IsBoxShiny(void *boxMon) MN_WEAK;

/* A screen at the end of the story that is another one in Black 2 and White 2:
 * its overlay, and how it is drawn (games/bw2/ui/sets/menus/ending_own.c). */
int ending_own(int ov)
{
    (void)ov;
    return 0;
}

void ending_own_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    (void)c;
    (void)view;
    (void)in;
}

static int ending_overlay(void)
{
    void *gs = ui_game_system(), *cur;
    int ov;

    if (gs == NULL || (cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS))) == NULL || rd32(cur, 0x08) < 2u) {
        return -1;
    }
    ov = (int)rd32(cur, 0x04);
    if (ending_own(ov)) {
        return ov;
    }
    return ov == 180 || ov == 181 || ov == 182 || ov == 205 ? ov : -1;
}

static int ending_match(void)
{
    return ending_overlay() >= 0;
}

extern void bw_ui_hof_mark(void) MN_WEAK;
extern void bw_ui_hof_view_set(s32 top, s32 bottom, s32 left, s32 right) MN_WEAK;
extern void bw_ui_hof_stage_set(s32 x0, s32 y0, s32 w, s32 h) MN_WEAK;
extern u16 bw_io_read16(u32 addr) MN_WEAK;
extern int g2d_hw_main_bgs_dsmem(int sx, int sy, u8 *out) MN_WEAK;
extern int g2d_hw_sub_graphics_dsmem(u8 *out) MN_WEAK;
extern int g2d_hw_objs_at_dsmem(int screen, int dx, int dy, u8 *out) MN_WEAK;

/* HallOfFameWork (ov180 hall_of_fame_types.h): what the scene follows */
#define HOF_ARGS        0x0000u     /* HallOfFameArgs: party, myStatus, playTime */
#define HOF_RENDER      0x0008u     /* 1 a Pokemon, 2 the champion */
#define HOF_PARTY       0x9140u     /* the members that are not Eggs */
#define HOF_INDEX       0x915Du
#define HOF_COUNT       0x915Eu
#define HOF_JIT_INDEX   0x915Fu
#define HOF_JIT_X       0x9164u     /* s16[8], -4..3 */
#define HOF_JIT_Y       0x9174u
#define HOF_COUNTER     0x9188u
#define HOF_STATE       0x918Cu     /* 5 a Pokemon's sequence, 8 the champion */
#define HOF_STEP        0x9190u

/* The Hall of Fame's own lines (a/0/0/2 member 32): 0 "The Hall of Fame!", 1
 * the nickname, 2 "Lv.", 3 the level, 4 "League Champion!  Congratulations!",
 * 5 the trainer's name, 6 "ID No. <n>", 7 the time played. */
#define HOF_BANK 32

/* A party Pokemon's nickname, as the game's plate prints it. */
static void mn_nick(void *mon, char *out, int cap)
{
    u16 buf[32];

    memset(buf, 0xFF, sizeof buf);
    (void)POKE_TOOL_GetPartyValue(mon, 0x74, (u32)(uintptr_t)buf);
    (void)ui_utf8(buf, 12, out, cap, 0);
}

static int mon_shiny_box(void *mon)
{
    return POKE_TOOL_IsBoxShiny != NULL && POKE_TOOL_IsBoxShiny(mon) != 0;
}

/* The frames since the work's (member, state, step) last changed. */
static u32 hof_since(const u8 *hw, u32 frame)
{
    static u32 key = 0xFFFFFFFFu, t0;
    u32 now = rd8(hw, HOF_INDEX) << 8 | rd32(hw, HOF_STEP) << 16 | rd32(hw, HOF_STATE);

    if (now != key) {
        key = now;
        t0 = frame;
    }
    return frame - t0;
}

/* 0..256 over `dur` frames, easing out (a plate slides as the game's do,
 * fast then settling). */
static int hof_ease(u32 t, u32 dur)
{
    int p = t >= dur ? 256 : (int)(t * 256u / dur), q = 256 - p;

    return 256 - q * q / 256;
}

/* The game's shake after a piece lands (HALL_OF_FAME_ApplyJitterStep): its
 * own offsets, -4..3 DS pixels, one a frame for eight frames, at twice the
 * DS's size as the pieces are. */
static void hof_jitter(const u8 *hw, int *dx, int *dy)
{
    u32 i = rd8(hw, HOF_JIT_INDEX);

    *dx = *dy = 0;
    if (i >= 1u && i <= 8u) {
        *dx = (s16)rd16(hw, HOF_JIT_X + (i - 1u) * 2u) * 2;
        *dy = (s16)rd16(hw, HOF_JIT_Y + (i - 1u) * 2u) * 2;
    }
}

/* How far the game has faded its screens to black (MASTER_BRIGHT), 0..16. */
static int hof_fade(void)
{
    u32 mb = bw_io_read16 != NULL ? bw_io_read16(0x0400006Cu) : 0u, mode = mb >> 14 & 3u, f = mb & 0x1Fu;

    return (mode == 1u || mode == 2u) ? (int)(f > 16u ? 16u : f) : 0;
}

/* ---- eidos's own pieces (Kosmos): cards with cut corners ---- */

/* A type's tag at the size of the card's words. */
static int hof_type_tag(EidosUiCtx *c, int x, int y, int type)
{
    const char *name = ui_type_name(type);
    u32 col = ui_type_color(type);
    u32 dark = ((col >> 17) & 0x7F) << 16 | ((col >> 9) & 0x7F) << 8 | ((col >> 1) & 0x7F);
    int w = ui_text_w(name, UI_FONT_LARGE) + 24;

    ui_panel(c, x, y, w, 22, UI_CUT_TL | UI_CUT_BR, 5, UI_RAW(col), UI_RAW(col), 255);
    ui_text(c, x + 12, y + 3, name, UI_WHITE, (s32)UI_RAW(dark), UI_FONT_LARGE, 1);
    return x + w;
}

/*
 * A Pokemon's turn.  The heading is the screen's title in its tab, top
 * left; the Pokemon stands left of the middle, large; its card sits at
 * the window's foot on the right, over the Pokemon where the two meet:
 * the name, the level at the card's right end, a rule, the types under
 * it.
 */
static void hof_mon_kosmos(EidosUiCtx *c, const UiHofMon *m)
{
    int cw = c->canvas->w, ch = c->canvas->h, sz = 96 * m->k;
    int nw = ui_text_w(m->name, UI_FONT_LARGE) * 2, lw = ui_text_w(m->level, UI_FONT_LARGE) * 2;
    int card_w = nw + lw + 76 < 280 ? 280 : nw + lw + 76, card_x = cw - card_w - 24;

    if (m->part == 0 && m->p_mon > 0) {
        /* (the picture's left end stays in the window) */
        int x0 = cw * 32 / 100 - sz / 2, least = 4 - (sz - m->w * m->k) / 2, y = ch - sz - 8 + m->jy[2];
        int x;

        x0 = x0 < least ? least : x0;
        x = -sz + (x0 + sz) * m->p_mon / 256 + m->jx[2];
        ui_mon_front_form_draw_at(c, (u16)m->species, (u8)m->form, m->gender, m->shiny, m->frame, x, y, sz, sz, m->k);
    }
    if (m->part == 1 && m->p_title > 0) {
        int w = ui_text_w(m->title, UI_FONT_LARGE) * 2 + 44, h = 42, x0 = 20, y = 18 + m->jy[0];
        int x = -w + (x0 + w) * m->p_title / 256 + m->jx[0];

        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 10, IN_MBODY, IN_MEDGE, 240);
        ui_text(c, x + 22, y + (h - 30) / 2, m->title, IN_TITLE, IN_SHADOW, UI_FONT_LARGE, 2);
    }
    if (m->part == 0 && m->p_name > 0) {
        int w = card_w, h = 98, x0 = card_x, y = ch - h - 28 + m->jy[1];
        int x = x0 + (cw - x0) * (256 - m->p_name) / 256 + m->jx[1], tx;

        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 12, IN_MBODY, IN_MEDGE, 240);
        ui_text(c, x + 22, y + 12, m->name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 2);
        ui_text(c, x + w - 22 - lw, y + 12, m->level, IN_TITLE, IN_SHADOW, UI_FONT_LARGE, 2);
        ui_fill(c, x + 16, y + 52, w - 32, 1, IN_MEDGE, 255);
        tx = hof_type_tag(c, x + 22, y + 63, m->type1);
        if (m->type2 != m->type1) {
            (void)hof_type_tag(c, tx + 8, y + 63, m->type2);
        }
    }
}

/*
 * The champion.  The words in a card in the middle of the window's top;
 * the three facts in one card at its foot, a cell each.  The cards open
 * from their middle as the game's bands do.
 */
static void hof_champion_kosmos(EidosUiCtx *c, UiHofChampion *m, int measure)
{
    int cw = c->canvas->w, ch = c->canvas->h, th = 46, bh = 50;

    m->top = 14 + th + 6;
    m->foot = bh + 16 + 6;
    if (measure || m->p_bands <= 0) {
        return;
    }
    {
        int tw = ui_text_w(m->title, UI_FONT_LARGE) * 2, wf = tw + 80, w = 24 + (wf - 24) * m->p_bands / 256;

        ui_panel(c, (cw - w) / 2, 14, w, th, UI_CUT_TL | UI_CUT_BR, 12, IN_MBODY, IN_MEDGE, 245);
        if (m->show_title && m->p_bands >= 256) {
            ui_text(c, (cw - tw) / 2, 14 + (th - 30) / 2, m->title, IN_TITLE, IN_SHADOW, UI_FONT_LARGE, 2);
        }
    }
    {
        int wf = cw - 64 > 560 ? 560 : cw - 64, w = 24 + (wf - 24) * m->p_bands / 256, x = (cw - w) / 2, y = ch - 16 - bh;
        int ty = y + (bh - 30) / 2;

        ui_panel(c, x, y, w, bh, UI_CUT_TL | UI_CUT_BR, 12, IN_MBODY, IN_MEDGE, 245);
        if (m->show_info && m->p_bands >= 256) {
            /* a cell as wide as its words and a third of the room left */
            int w1 = ui_text_w(m->name, UI_FONT_LARGE) * 2, w2 = ui_text_w(m->id, UI_FONT_LARGE) * 2;
            int w3 = ui_text_w(m->time, UI_FONT_LARGE) * 2, pad = (wf - w1 - w2 - w3) / 3;
            int x1 = x + w1 + pad, x2 = x1 + w2 + pad;

            ui_fill(c, x1, y + 10, 1, bh - 20, IN_MEDGE, 255);
            ui_fill(c, x2, y + 10, 1, bh - 20, IN_MEDGE, 255);
            ui_text(c, x + pad / 2, ty, m->name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 2);
            ui_text(c, x1 + pad / 2, ty, m->id, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 2);
            ui_text(c, x2 + pad / 2, ty, m->time, IN_TITLE, IN_SHADOW, UI_FONT_LARGE, 2);
        }
    }
}

/* ---- the scene ---- */

/*
 * The party as the champion scene shows it: each Pokemon's picture and its
 * standing box, and the starter if the party has one: the first Pokemon
 * of Snivy's, Tepig's or Oshawott's line (the species 495 to 503: the
 * three starters and their evolutions).  With a starter the trainer and
 * it stand together in the window's middle, so the trainer is half the
 * pair's other part left of the middle.
 */
#define HOF_STARTER_FIRST 495
#define HOF_STARTER_LAST  503
#define HOF_TRAINER_W     36    /* the trainer's width, DS pixels */
#define HOF_PAIR_GAP      6     /* between the trainer and the starter */

typedef struct HofParty {
    struct { u16 species; u8 form, gender; int shiny, w, h; } mon[6];
    int n;
    int starter;            /* its place in mon[]; -1: none */
    int trainer_dx;         /* the trainer's middle from the window's, DS pixels */
} HofParty;

static void hof_party(const u8 *hw, HofParty *pt)
{
    int i;

    memset(pt, 0, sizeof *pt);
    pt->starter = -1;
    if (hw == NULL || POKE_TOOL_GetPartyValue == NULL) {
        return;
    }
    for (i = 0; i < 6 && i < (int)rd8(hw, HOF_COUNT); i++) {
        void *pp = rdp(hw, HOF_PARTY + (u32)i * 4u);
        int k = pt->n;

        if (pp == NULL) {
            continue;
        }
        pt->mon[k].species = (u16)POKE_TOOL_GetPartyValue(pp, 5, 0);
        pt->mon[k].form = (u8)POKE_TOOL_GetPartyValue(pp, 0x6F, 0);
        pt->mon[k].gender = (u8)POKE_TOOL_GetPartyValue(pp, PARAM_GENDER, 0);
        pt->mon[k].shiny = mon_shiny_box(pp);
        if (ui_mon_front_form_size(pt->mon[k].species, pt->mon[k].form, pt->mon[k].gender, pt->mon[k].shiny, &pt->mon[k].w,
                                   &pt->mon[k].h) != 0) {
            continue;
        }
        if (pt->starter < 0 && pt->mon[k].species >= HOF_STARTER_FIRST && pt->mon[k].species <= HOF_STARTER_LAST) {
            pt->starter = k;
        }
        pt->n++;
    }
    if (pt->starter >= 0) {
        pt->trainer_dx = -(HOF_PAIR_GAP + pt->mon[pt->starter].w) / 2;
    }
}

/*
 * The champion's stage: the window at a whole number of canvas pixels a DS
 * pixel (twice, at the canvas's 360 rows).  The trainer (the game's: x 88,
 * feet 141 down the lower screen) stands in the window's middle, or beside
 * it with the party's starter (hof_party), its feet a little above the
 * style's lower band.  Told to the game every frame of the Hall of Fame
 * (the ov180 patch gives its sprites that surface when it makes them,
 * before the scene shows; the party is the same all through it).
 */
static void hof_stage(EidosUiCtx *c, const u8 *hw, UiHofChampion *m, int *s, int *x0, int *y0, int *cols, int *rows)
{
    const UiThemeOps *th = ui_theme_active();
    int cw = c->canvas->w, ch = c->canvas->h;
    HofParty pt;

    memset(m, 0, sizeof *m);
    if (th != NULL && th->hof_champion != NULL) {
        th->hof_champion(c, m, 1);
    } else {
        hof_champion_kosmos(c, m, 1);
    }
    *s = ch / 180 < 1 ? 1 : ch / 180;
    *cols = (cw + *s - 1) / *s;
    *rows = (ch + *s - 1) / *s;
    *cols = *cols > 448 ? 448 : *cols;
    *rows = *rows > 192 ? 192 : *rows;
    hof_party(hw, &pt);
    *x0 = 88 - (*cols / 2 + pt.trainer_dx);
    *y0 = 141 - (*rows - m->foot / *s - 5);
    if (bw_ui_hof_stage_set != NULL) {
        bw_ui_hof_stage_set(*x0, *y0, *cols, *rows);
    }
}

/*
 * A Pokemon's turn (the work's render mode 1).  The world is the type's
 * effect; the pieces are the style's, at the game's steps
 * (HALL_OF_FAME_StateMonSequence):
 *   4      the Pokemon comes in on black (the game's first sprite, 22
 *          frames), and stays;
 *   5, 6   the effect starts;
 *   7      the heading comes in, 9 the name (the game shakes each when it
 *          has landed: the heading during 9, the name during 10);
 *   11     the cry: the Pokemon shakes, its picture plays;
 *   13     the Pokemon leaves, 14 the name, 15 the heading.
 * The heading is the ceremony's: it comes with the first Pokemon and
 * leaves with the last (the game slides it out and in between two), and
 * the game's fade to black between two Pokemon (`fade`, 0..16) goes under
 * it: the style draws the Pokemon and the name, then the fade, then the
 * heading.
 */
static void hof_mon(EidosUiCtx *c, const EidosUiFrame *in, const u8 *hw, int fade)
{
    static char title[48], name[32], level[24];
    static u32 cry_t0;
    u32 step = rd32(hw, HOF_STEP), t = hof_since(hw, in->frame), idx = rd8(hw, HOF_INDEX);
    void *mon = idx < 6u ? rdp(hw, HOF_PARTY + idx * 4u) : NULL;
    int first = idx == 0u, last = idx + 1u >= rd8(hw, HOF_COUNT), jx, jy;
    const UiThemeOps *th = ui_theme_active();
    UiHofMon m;

    if (mon == NULL || POKE_TOOL_GetPartyValue == NULL) {
        return;
    }
    memset(&m, 0, sizeof m);
    m.species = (int)POKE_TOOL_GetPartyValue(mon, 5, 0);
    m.form = (int)POKE_TOOL_GetPartyValue(mon, 0x6F, 0);
    m.gender = (int)POKE_TOOL_GetPartyValue(mon, PARAM_GENDER, 0);
    m.shiny = mon_shiny_box(mon);
    m.type1 = (int)POKE_TOOL_GetPartyValue(mon, 0xAE, 0);       /* the type the effect is of */
    m.type2 = (int)POKE_TOOL_GetPartyValue(mon, 0xAF, 0);
    snprintf(title, sizeof title, "%s", ui_game_text(2, HOF_BANK, 0));
    name[0] = '\0';
    mn_nick(mon, name, (int)sizeof name);
    if (name[0] == '\0') {
        ui_species_name(m.species, name, (int)sizeof name);
    }
    snprintf(level, sizeof level, "%s%d", ui_game_text(2, HOF_BANK, 2), (int)POKE_TOOL_GetPartyValue(mon, 0x9E, 0));
    {
        /* the Pokemon's size: the largest whole one whose box (96 picture
         * pixels) is within 110 hundredths of the window's height (4 at the
         * canvas's 360 rows; a picture fills less than its box), one less
         * for a picture too tall for the window at that size */
        int ch = c->canvas->h, bw = 96, bh = 96, k = ch * 110 / 100 / 96;

        (void)ui_mon_front_form_size((u16)m.species, (u8)m.form, m.gender, m.shiny, &bw, &bh);
        k = k < 1 ? 1 : k;
        while (k > 1 && bh * k > ch - 8) {
            k--;
        }
        m.k = k;
        m.w = bw;
    }
    m.title = title;
    m.name = name;
    m.level = level;
    m.p_title = first && step < 7u ? 0
                : first && step == 7u ? hof_ease(t, 12u)
                : last && step == 15u ? 256 - hof_ease(t, 10u)
                : last && step > 15u ? 0 : 256;
    m.p_name = step < 9u ? 0 : step == 9u ? hof_ease(t, 12u) : step <= 13u ? 256 : step == 14u ? 256 - hof_ease(t, 10u) : 0;
    m.p_mon = step < 4u ? 0
              : step == 4u ? hof_ease(rd32(hw, HOF_COUNTER) > 22u ? 22u : rd32(hw, HOF_COUNTER), 22u)
              : step <= 12u ? 256 : step == 13u ? 256 - hof_ease(t, 12u) : 0;
    hof_jitter(hw, &jx, &jy);
    if (step == 9u && first) {
        m.jx[0] = jx;
        m.jy[0] = jy;
    } else if (step == 10u) {
        m.jx[1] = jx;
        m.jy[1] = jy;
    } else if (step == 11u) {
        m.jx[2] = jx;
        m.jy[2] = jy;
    }
    if (step == 11u || step == 12u) {
        if (step == 11u && t == 0u) {
            cry_t0 = in->frame;
        }
        m.frame = in->frame - cry_t0 + 1u;
    }
    for (m.part = 0; m.part < 2; m.part++) {
        if (th != NULL && th->hof_mon != NULL) {
            th->hof_mon(c, &m);
        } else {
            hof_mon_kosmos(c, &m);
        }
        if (m.part == 0 && fade > 0) {
            ui_fill(c, 0, 0, c->canvas->w, c->canvas->h, 0x000000u, fade >= 16 ? 255 : fade * 16);
        }
    }
}

/*
 * The party around the trainer, all of it at once.  A place is a
 * Pokemon's middle from the window's and how far its feet are over the
 * front row's (canvas pixels), its size (canvas pixels a picture pixel),
 * the edge it comes in from, and its layer (drawn low to high).
 *
 * Without a starter (hof_place_row).  All at the stage's size.  The front
 * row: up to four Pokemon, in the party's order the first at the
 * trainer's left, the second at its right, the third and the fourth at
 * the ends, each side packed from the trainer out by the pictures' own
 * widths (4 DS pixels apart, or as much over each other as the window's
 * half asks).  Behind it: the fifth and the sixth of a party that has
 * them, and those are the two tallest pictures, so they show over the
 * row (a short one there would be hidden); each stands behind the place
 * where its side's two meet, raised by up to 30 DS pixels (less when its
 * head would reach the style's upper band, never under 16).
 *
 * With a starter (hof_place_starter).  The trainer and the starter stand
 * alone in front, in the window's middle.  The others stand behind them
 * in one row over the window's width, five cells of one width, all
 * raised alike (up to 34 DS pixels, by the tallest of them; never under
 * 16): five fill the cells in the party's order, the tallest of them in
 * the middle cell, behind the pair, so its head shows over them; four
 * take the two cells at each end, three the two ends and the middle (the
 * tallest), two the ends, one the left end.  The scene behind the pair
 * (the ball, the row) is then darkened a little (HOF_BACK_DIM), so the
 * pair stands out of it; the trainer, the starter and the sparkles keep
 * their light.
 *
 * `s`: the stage's size; `half`: half the window, canvas pixels; `room`:
 * the rows from the front row's feet up to the style's upper band, DS
 * pixels.  Layers 0 and 1 are behind the darkening, 2 in front of it.
 */
#define HOF_BACK_DIM 96

typedef struct HofPlace {
    int x, up, k, right, layer;
} HofPlace;

static void hof_place_row(const HofParty *pt, HofPlace *pl, int s, int half, int room)
{
    int i, k, nf = 0, nb = 0, order[6], back[6] = { 0, 0, 0, 0, 0, 0 }, in_w[2] = { 0, 0 }, out_w[2] = { 0, 0 };
    const int trainer = HOF_TRAINER_W / 2;

    half /= s;
    for (k = 0; k < pt->n - 4; k++) {
        int best = -1;

        for (i = 0; i < pt->n; i++) {
            if (!back[i] && (best < 0 || pt->mon[i].h > pt->mon[best].h)) {
                best = i;
            }
        }
        back[best] = 1;
    }
    for (i = 0; i < pt->n; i++) {
        if (!back[i]) {
            pl[i].right = nf & 1;
            if (nf < 2) {
                in_w[nf & 1] = pt->mon[i].w;
            } else {
                out_w[nf & 1] = pt->mon[i].w;
            }
            order[i] = nf++;
        } else {
            pl[i].right = nb & 1;
            order[i] = 4 + nb++;
        }
    }
    for (i = 0; i < pt->n; i++) {
        int side = pl[i].right, gap = (half - 8 - trainer - in_w[side] - out_w[side]) / 2;     /* (8: a loop's reach past its standing box) */
        int in_cx, out_cx, cx;

        gap = gap > 4 ? 4 : gap;
        in_cx = trainer + gap + in_w[side] / 2;
        out_cx = trainer + gap + in_w[side] + gap + out_w[side] / 2;
        pl[i].up = 0;
        pl[i].k = s;
        if (order[i] < 2) {
            cx = in_cx;
            pl[i].layer = 2;
        } else if (order[i] < 4) {
            cx = out_cx;
            pl[i].layer = 1;
        } else {
            int up = room - pt->mon[i].h;

            cx = out_w[side] > 0 ? (in_cx + out_cx) / 2 : in_cx + in_w[side] / 2;
            pl[i].up = (up > 30 ? 30 : up < 16 ? 16 : up) * s;
            pl[i].layer = 0;
        }
        pl[i].x = (side ? cx : -cx) * s;
    }
}

static void hof_place_starter(const HofParty *pt, HofPlace *pl, int s, int half, int room)
{
    static const signed char k_cells[6][5] = {
        { -1, -1, -1, -1, -1 }, { 0, -1, -1, -1, -1 }, { 0, 4, -1, -1, -1 }, { 0, 4, -1, -1, -1 }, { 0, 1, 3, 4, -1 },
        { 0, 1, 3, 4, -1 },
    };
    int st = pt->starter, others = pt->n - 1, i, mid = -1, maxh = 0, up, placed = 0;
    int width = half * 2 / s - 16, cell = width / 5;

    for (i = 0; i < pt->n; i++) {
        if (i != st) {
            maxh = pt->mon[i].h > maxh ? pt->mon[i].h : maxh;
        }
    }
    up = room - maxh;
    up = (up > 34 ? 34 : up < 16 ? 16 : up) * s;
    pl[st].x = (pt->trainer_dx + HOF_TRAINER_W / 2 + HOF_PAIR_GAP + pt->mon[st].w / 2) * s;
    pl[st].up = 0;
    pl[st].k = s;
    pl[st].right = 1;
    pl[st].layer = 2;
    if (others == 5 || others == 3) {
        /* the middle cell: the tallest */
        for (i = 0; i < pt->n; i++) {
            if (i != st && (mid < 0 || pt->mon[i].h > pt->mon[mid].h)) {
                mid = i;
            }
        }
    }
    for (i = 0; i < pt->n; i++) {
        int j;

        if (i == st) {
            continue;
        }
        j = i == mid ? 2 : k_cells[others][placed++];
        pl[i].x = (-width / 2 + cell * j + cell / 2) * s;
        pl[i].up = up;
        pl[i].k = s;
        pl[i].right = j > 2 || (j == 2 && (i & 1));
        pl[i].layer = j == 1 || j == 3 ? 1 : 0;
    }
}

/*
 * The party, `t` frames after it came: each side glides in from its edge
 * of the window, all at once, 24 frames; then every picture plays its
 * idle loop.  `feet`: the front row's feet (canvas rows); `top`: the rows
 * the upper band takes.
 */
#define HOF_TEAM_IN 24u

static void hof_team(EidosUiCtx *c, const u8 *hw, u32 t, int s, int feet, int top)
{
    HofParty pt;
    HofPlace pl[6];
    int cw = c->canvas->w, i, pass;
    int p = hof_ease(t > HOF_TEAM_IN ? HOF_TEAM_IN : t, HOF_TEAM_IN);
    u32 clock = t > HOF_TEAM_IN ? t - HOF_TEAM_IN : 0u;

    hof_party(hw, &pt);
    if (pt.n == 0) {
        return;
    }
    if (pt.starter >= 0) {
        hof_place_starter(&pt, pl, s, cw / 2, (feet - top) / s);
    } else {
        hof_place_row(&pt, pl, s, cw / 2, (feet - top) / s);
    }
    for (pass = 0; pass < 3; pass++) {
        if (pass == 2 && pt.starter >= 0) {
            ui_fill(c, 0, 0, cw, c->canvas->h, 0x000000u, HOF_BACK_DIM * p / 256);
        }
        for (i = 0; i < pt.n; i++) {
            int cx, away, k = pl[i].k;

            if (pl[i].layer != pass) {
                continue;
            }
            cx = cw / 2 + pl[i].x;
            away = (cw / 2 + 96 * s) * (256 - p) / 256;        /* from past its edge of the window */
            cx += pl[i].right ? away : -away;
            ui_mon_front_form_draw_at(c, pt.mon[i].species, pt.mon[i].form, pt.mon[i].gender, pt.mon[i].shiny,
                                      p < 256 ? 0u : clock + 1u,
                                      cx - 48 * k, feet - pl[i].up - 96 * k, 96 * k, 96 * k, k);
        }
    }
}

/*
 * The champion (render mode 2), drawn for the window from the game's own
 * screen.  The DS's lower screen shows a part of a turning Poke Ball (BG3,
 * an affine picture of 512 x 512, larger than the screen), the trainer on
 * it, sparkles, and each Pokemon of the party gliding in from the right to
 * the screen's left edge, where half of it shows, one after the other.
 * The stage here is the window at twice the DS's size (a whole number, so
 * the game's pixels stay square and even): the ball where the game turns
 * it, read through its matrix past the DS screen's edges
 * (g2d_hw_main_bgs_dsmem); the trainer in the window's middle, or beside
 * it with the party's starter; the sprites
 * from the game's OAM, where the ov180 patch keeps them at their places on
 * the stage (stubs/ov/patch_ov180_hall_of_fame_sprites.c: a surface as
 * large as the stage, the trainer moved onto it, the sparkles all over
 * it).  The party stands around the trainer, all of it at once
 * (hof_team): the window has the room the DS screen had not.
 */
static void hof_champion(EidosUiCtx *c, const EidosUiFrame *in, const u8 *hw)
{
    static u8 *buf;
    static char title[64], name[24], id[32], tm[24];
    static u32 team_t0;
    static int team_on;
    int cw = c->canvas->w, ch = c->canvas->h, s, cols, rows, x0, y0, tile, x, y;
    u32 step = rd32(hw, HOF_STEP), t = hof_since(hw, in->frame);
    void *args = rdp(hw, HOF_ARGS), *st = args != NULL ? rdp(args, 0x04) : NULL, *pt = args != NULL ? rdp(args, 0x08) : NULL;
    const UiThemeOps *th = ui_theme_active();
    UiHofChampion m;

    hof_stage(c, hw, &m, &s, &x0, &y0, &cols, &rows);
    ui_fill(c, 0, 0, cw, ch, 0x000000u, 255);
    if (buf == NULL && (buf = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL) {
        return;
    }
    /* the ball: the BG layers of the stage, a screen's width at a time */
    for (tile = 0; tile * 256 < cols && g2d_hw_main_bgs_dsmem != NULL; tile++) {
        int w = cols - tile * 256 > 256 ? 256 : cols - tile * 256;

        if (g2d_hw_main_bgs_dsmem(x0 + tile * 256, y0, buf) == 0) {
            ui_blit_screen(c, tile * 256 * s, 0, buf, 0, 0, w, rows, s, 0);
        }
    }
    /* the party, from the game's step 8 (where its parade starts) */
    if (step < 8u) {
        team_on = 0;
    } else if (!team_on) {
        team_on = 1;
        team_t0 = in->frame;
    }
    if (team_on) {
        hof_team(c, hw, in->frame - team_t0, s, (141 + 3 - y0) * s, m.top);
    }
    /* the game's sprites on the stage: OAM x 0 to 255, then 256 on */
    for (tile = 0; tile * 256 < cols && g2d_hw_objs_at_dsmem != NULL; tile++) {
        if (g2d_hw_objs_at_dsmem(1, -tile * 256, 0, buf) != 0) {
            continue;
        }
        for (y = 0; y < rows; y++) {
            for (x = 0; x < 256 && tile * 256 + x < cols; x++) {
                const u8 *p = buf + ((size_t)y * 256 + (size_t)x) * 4;

                if (p[3] != 0) {
                    ui_fill(c, (tile * 256 + x) * s, y * s, s, s, UI_RAW((u32)p[0] << 16 | (u32)p[1] << 8 | p[2]), 255);
                }
            }
        }
    }
    /* the bands (the game plays them open when step 3 runs, after its
     * wait, and is at step 4 while they do; step 5 turns the lower one's
     * words on and step 6 the upper one's, each after its wait, so the
     * words are on from 6 and from 7) */
    snprintf(title, sizeof title, "%s", ui_game_text(2, HOF_BANK, 4));
    name[0] = id[0] = tm[0] = '\0';
    if (st != NULL) {
        char nb[12], hb[8], mb[8];
        const char *sl[2];

        if (MYSTATUS_GetName != NULL) {
            (void)ui_utf8(MYSTATUS_GetName(st), 8, name, (int)sizeof name, 0);
        }
        snprintf(nb, sizeof nb, "%05u", MYSTATUS_GetIdLow16 != NULL ? (unsigned)MYSTATUS_GetIdLow16(st) : 0u);
        sl[0] = nb;
        ui_game_text_fill(2, HOF_BANK, 6, sl, 1, id, (int)sizeof id);
        if (pt != NULL && PLAYTIME_GetHours != NULL && PLAYTIME_GetMinutes != NULL) {
            snprintf(hb, sizeof hb, "%u", (unsigned)PLAYTIME_GetHours(pt));
            snprintf(mb, sizeof mb, "%02u", (unsigned)PLAYTIME_GetMinutes(pt));
            sl[0] = hb;
            sl[1] = mb;
            ui_game_text_fill(2, HOF_BANK, 7, sl, 2, tm, (int)sizeof tm);
        }
    }
    m.title = title;
    m.name = name;
    m.id = id;
    m.time = tm;
    m.p_bands = step < 4u ? 0 : step == 4u ? hof_ease(t, 16u) : 256;
    m.show_info = step >= 6u;
    m.show_title = step >= 7u;
    if (th != NULL && th->hof_champion != NULL) {
        th->hof_champion(c, &m, 0);
    } else {
        hof_champion_kosmos(c, &m, 0);
    }
}

/* A pixel of a DS picture under its engine's MASTER_BRIGHT `mb`. */
u32 ending_lit(const u8 *p, u32 mb)
{
    const u32 mode = mb >> 14 & 3u, by = (mb & 31u) > 16u ? 16u : mb & 31u, to = mode == 1u ? 255u : 0u;
    const u32 f = mode == 1u || mode == 2u ? by : 0u;

    return UI_RAW(((p[0] * (16u - f) + to * f) / 16u) << 16 | ((p[1] * (16u - f) + to * f) / 16u) << 8
                  | (p[2] * (16u - f) + to * f) / 16u);
}

/* Rows of a DS picture, a canvas pixel a pixel, without its ground (the
 * colour of the picture's corner, where no text comes: black, in White
 * white).  What lies outside the canvas is not drawn. */
static void roll_rows(EidosUiCtx *c, const u8 *px, int from, int n, int x, int y, u32 mb)
{
    int dx, dy;

    for (dy = 0; dy < n; dy++) {
        const u8 *p = px + (size_t)(from + dy) * 256 * 4;

        if (y + dy < 0 || y + dy >= c->canvas->h) {
            continue;
        }
        for (dx = 0; dx < 256; dx++, p += 4) {
            if (p[3] != 0 && (p[0] != px[0] || p[1] != px[1] || p[2] != px[2])) {
                ui_fill(c, x + dx, y + dy, 1, 1, ending_lit(p, mb), 255);
            }
        }
    }
}

/*
 * The staff roll.  Its text runs through two planes: the upper screen's is
 * 200 rows tall (ov181 staff_roll.c, STAFF_ROLL_ScrollWindows: 25 rows of
 * tiles), of which the DS shows 192, the lower screen's goes on under it.
 * The eight rows between them stood behind the DS's hinge.  Here the three
 * are one column, a canvas pixel a pixel, in the window's middle.  At first
 * the ground is the screens' (black, in White white).  From its second part
 * on the upper screen has a 3D scene behind the names, which fades in with a
 * brightness of its own (STAFF_ROLL_UpdateBrightness): the scene is the
 * window's world, and that fade is laid over it here (own_fade: the words
 * stay lit through it).  Both planes are read as they stand now: the
 * screens' last pictures (eidos_ui_screen) are a frame older, a row of the
 * roll lower.
 */
#define ROLL_TOP   200
#define ROLL_ALL   (ROLL_TOP + 192)
#define ROLL_ABOVE 24   /* rows of it over the window at most: the first lines stand from row 40 on */

#define ROLL_MAIN_BRIGHT (bw_io_read16(0x0400006Cu))
#define ROLL_SUB_BRIGHT  (bw_io_read16(0x0400106Cu))

/* One DS picture to compose into, or NULL (the window is then left black). */
static u8 *roll_buffer(EidosUiCtx *c, EidosUiView *view)
{
    static u8 *buf;

    view->zoom = 1.0f;
    view->hide_2d = 1;
    view->own_fade = 1;
    if (g2d_hw_main_bgs_dsmem != NULL && g2d_hw_sub_graphics_dsmem != NULL && bw_io_read16 != NULL
        && (buf != NULL || (buf = (u8 *)malloc((size_t)256 * 192 * 4)) != NULL)) {
        return buf;
    }
    ui_fill(c, 0, 0, c->canvas->w, c->canvas->h, 0x000000u, 255);
    return NULL;
}

static void roll_run(EidosUiCtx *c, EidosUiView *view)
{
    u8 *buf = roll_buffer(c, view);
    const int cw = c->canvas->w, ch = c->canvas->h, x = (cw - 256) / 2;
    int y = (ch - ROLL_ALL) / 2, mode, step;

    if (buf == NULL || g2d_hw_sub_graphics_dsmem(buf) != 0) {
        return;
    }
    y = y < -ROLL_ABOVE ? -ROLL_ABOVE : y;
    if ((bw_io_read16(0x04000000u) & 0x0108u) != 0x0108u) {     /* DISPCNT: BG0 is not shown, or not the 3D */
        ui_fill(c, 0, 0, cw, ch, ending_lit(buf, ROLL_SUB_BRIGHT), 255);
    } else {
        /* BLDCNT's effect (2 brighter, 3 darker) on the 3D's plane, and BLDY */
        mode = (bw_io_read16(0x04000050u) >> 6) & 3;
        step = bw_io_read16(0x04000054u) & 31;
        step = step > 16 ? 16 : step;
        if (mode >= 2 && (bw_io_read16(0x04000050u) & 1u) != 0u && step > 0) {
            ui_fill(c, 0, 0, cw, ch, mode == 2 ? UI_RAW(0xFFFFFFu) : UI_RAW(0x000000u), step * 255 / 16);
        }
    }
    roll_rows(c, buf, 0, 192, x, y + ROLL_TOP, ROLL_SUB_BRIGHT);
    if (g2d_hw_main_bgs_dsmem(0, 0, buf) == 0) {
        roll_rows(c, buf, 0, 192, x, y, ROLL_MAIN_BRIGHT);
    }
    if (g2d_hw_main_bgs_dsmem(0, ROLL_TOP - 192, buf) == 0) {
        roll_rows(c, buf, 192 - (ROLL_TOP - 192), ROLL_TOP - 192, x, y + 192, ROLL_MAIN_BRIGHT);
    }
}

/* The End (ov182 the_end_graphic.c): a picture in the upper screen's BG1 on a
 * plain ground, which is the whole window's here. */
static void ending_end(EidosUiCtx *c, EidosUiView *view)
{
    u8 *buf = roll_buffer(c, view);
    const int cw = c->canvas->w, ch = c->canvas->h;

    if (buf != NULL && g2d_hw_main_bgs_dsmem(0, 0, buf) == 0) {
        ui_fill(c, 0, 0, cw, ch, ending_lit(buf, ROLL_MAIN_BRIGHT), 255);
        roll_rows(c, buf, 0, 192, (cw - 256) / 2, (ch - 192) / 2, ROLL_MAIN_BRIGHT);
    }
}

/*
 * The save after the ending (ov205 save_screen.c): one text window on the
 * screen's ground (black, in White white).  Here the window is the style's
 * box, the ground the whole window's.  Two programs share the overlay: the
 * save (SaveScreenWork, its window at 0x1C) and the notice that nothing can
 * be saved (SaveScreenNoticeWork, 0x14, where the other has its message bank).
 */
static void ending_save(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = (const u8 *)app_work(205), *top = eidos_ui_screen(in, 0), *win = NULL;
    const int cw = c->canvas->w, ch = c->canvas->h, bw = cw - 16 < 300 ? cw - 16 : 300;
    int bh;

    view->hide_2d = 1;
    ui_fill(c, 0, 0, cw, ch, top != NULL ? UI_RAW((u32)top[0] << 16 | (u32)top[1] << 8 | top[2]) : 0x000000u, 255);
    if (w != NULL) {
        win = (const u8 *)rdp(w, 0x14);
        if (ui_bmpwin_bmp(win) == NULL) {
            win = (const u8 *)rdp(w, 0x1C);
        }
    }
    if (win != NULL && ui_bmpwin_bmp(win) != NULL && (bh = ui_textbox_h(win)) > 0) {
        ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, (cw - bw) / 2, ch - ui_bar_h(c) - 6 - bh, bw, win, -1, -1);
    }
}

static void ending_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    int cw = c->canvas->w, ch = c->canvas->h, ov = ending_overlay();
    EidosUiRect all;

    view->mode = EIDOS_VIEW_WORLD;
    if (ending_own(ov)) {
        ending_own_run(c, view, in);
    } else if (ov == 180) {
        /* The Hall of Fame.  A Pokemon's turn (render mode 1): the type's
         * effect is the window's world, through one camera as wide as the
         * effect (the DS's: 10.67 units across; its lower screen's 8 units
         * of height from the foot up, cut to the window's shape), the
         * game's 2D left out and the pieces the style's.  The game swaps
         * its two screens every frame there (the double 3D display), so
         * the world follows the 3D (follow_3d).  The champion
         * (2): drawn here whole.  Between them (0, the fades' black)
         * nothing.  The game's fade to black is drawn over the pieces
         * here (own_fade; the world has the game's own), under the heading
         * during the Pokemon's turns. */
        const u8 *hw = (const u8 *)app_work(180);
        u32 mode = hw != NULL ? rd32(hw, HOF_RENDER) : 0u;
        int fade = hof_fade();

        if (bw_ui_hof_mark != NULL) {
            bw_ui_hof_mark();
        }
        if (bw_ui_hof_view_set != NULL && cw > 0) {
            s32 hgt = (s32)(43691LL * ch / cw);     /* 10.667 units across, the window's shape */

            hgt = hgt > 0x12000 ? 0x12000 : hgt;
            bw_ui_hof_view_set(-0x4000 + hgt, -0x4000, -hgt * 2 / 3, hgt * 2 / 3);
        }
        view->zoom = 1.0f;
        view->hide_2d = 1;
        view->follow_3d = 1;
        view->own_fade = 1;
        if (mode != 2u) {
            UiHofChampion m;
            int s, x0, y0, cols, rows;

            hof_stage(c, hw, &m, &s, &x0, &y0, &cols, &rows);   /* (the stage, before the champion's sprites are made) */
        }
        if (mode == 1u) {
            hof_mon(c, in, hw, fade);
        } else if (mode == 2u) {
            hof_champion(c, in, hw);
        } else {
            ui_fill(c, 0, 0, cw, ch, 0x000000u, 255);
        }
        if (fade > 0 && mode != 1u) {
            ui_fill(c, 0, 0, cw, ch, 0x000000u, fade >= 16 ? 255 : fade * 16);
        }
    } else if (ov == 182) {
        ending_end(c, view);
    } else if (ov == 205) {
        ending_save(c, view, in);
    } else {
        roll_run(c, view);
    }
    all.x = 0; all.y = 0; all.w = cw; all.h = ch;
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
}

static void ending_reset(void)
{
}

const EidosUiRecipe menu_recipe_ending = {
    "ending", ending_match, ending_run, ending_reset, 0
};

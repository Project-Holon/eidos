/*
 * engine/ui/menus/card_sign.c -- signing the Trainer Card: the pen, the
 * eraser and the buttons of the back's paper (UiCardSign, pages/card.h).
 *
 * The game's viewer keeps the paper as a byte a dot (ViewerWork.pix) and
 * packs it into the player's card and the save when the card closes
 * (VIEWER_MAIN_Delete), with the style bit that lets the halves take turns.
 * A dot drawn here goes into both, so what is shown is what is saved.
 */

#include "g3d.h"
#include "menus.h"
#include "../theme_pages.h"
#include "card_page.h"

/* TrainerCardProfile (src/game/ov010/field_event_types.h) */
#define TC_STYLE   0x04u        /* bit 4: the halves take turns, bit 5: another player's card, bit 6: the paper takes a pen */
#define STYLE_MOVES 0x10u
#define STYLE_OTHER 0x20u
#define STYLE_CAN   0x40u
#define TC_SIGNED  0x74u        /* a bit a dot, 24 x 8 tiles of 8 x 8 */
/* ViewerWork (src/game/ov111/viewer_types.h) */
#define VIEWER_PIX 0x2Cu        /* a byte a dot, in the same tiles */
#define DOT_INK    7u

#define HALF_FRAMES 21u         /* each half of a card that moves */

static struct {
    int on, tool, large;
    int stroke;                 /* a stroke is on its way, from last_x, last_y */
    int last_x, last_y;
    int pen_x, pen_y;           /* the pad's pen */
    int by_keys;                /* the pen follows the keys, not the pointer */
    u32 seen;
} g_sign;

static void dot_set(const CardInfo *ci, int x, int y, int ink)
{
    const u32 tile = (u32)(y / 8 * 24 + x / 8);
    u8 *pix = (u8 *)ci->vw + VIEWER_PIX, *bits = (u8 *)ci->prof + TC_SIGNED;

    pix[tile * 64u + (u32)(y % 8 * 8 + x % 8)] = ink ? DOT_INK : 0u;
    if (ink) {
        bits[tile * 8u + (u32)(y % 8)] |= (u8)(1u << (x % 8));
    } else {
        bits[tile * 8u + (u32)(y % 8)] &= (u8)~(1u << (x % 8));
    }
}

/* 4 x 4 dots without the corners, 2 x 2 on the large paper (d_021C86A8) */
static void pen_at(const CardInfo *ci, int x, int y)
{
    const int w = g_sign.large ? 2 : 4;
    int i, j;

    for (j = 0; j < w; j++) {
        for (i = 0; i < w; i++) {
            const int dx = x - w / 2 + i, dy = y - w / 2 + j;

            if (w == 4 && (i == 0 || i == 3) && (j == 0 || j == 3)) {
                continue;
            }
            if (dx >= 0 && dy >= 0 && dx < UI_SIGN_W && dy < UI_SIGN_H) {
                dot_set(ci, dx, dy, g_sign.tool == UI_SIGN_PEN);
            }
        }
    }
}

/* From the stroke's last place to this one, every dot on the way. */
static void stroke_to(const CardInfo *ci, int x, int y)
{
    int n, i, dx, dy;

    if (!g_sign.stroke) {
        g_sign.last_x = x;
        g_sign.last_y = y;
        g_sign.stroke = 1;
    }
    dx = x - g_sign.last_x;
    dy = y - g_sign.last_y;
    n = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    for (i = 0; i <= n; i++) {
        pen_at(ci, n != 0 ? g_sign.last_x + dx * i / n : x, n != 0 ? g_sign.last_y + dy * i / n : y);
    }
    g_sign.last_x = x;
    g_sign.last_y = y;
}

static void clear_all(const CardInfo *ci)
{
    memset((u8 *)ci->vw + VIEWER_PIX, 0, UI_SIGN_W * UI_SIGN_H);
    memset((u8 *)ci->prof + TC_SIGNED, 0, UI_SIGN_W * UI_SIGN_H / 8);
}

static int moves(const CardInfo *ci)
{
    return (rd8(ci->prof, TC_STYLE) & STYLE_MOVES) != 0u;
}

int card_signing(void)
{
    return g_sign.on;
}

/* Before the page is drawn. */
void card_sign_fill(UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in, int still_back)
{
    UiCardSign *s = &m->sign;
    const u32 style = rd8(ci->prof, TC_STYLE);
    int i;

    if (in->frame - g_sign.seen > 2u) {
        memset(&g_sign, 0, sizeof g_sign);
        g_sign.pen_x = UI_SIGN_W / 2;
        g_sign.pen_y = UI_SIGN_H / 2;
    }
    g_sign.seen = in->frame;
    s->can = ci->kind == CK_CARD && (style & STYLE_OTHER) == 0u && (style & STYLE_CAN) != 0u;
    if (!s->can || !still_back) {
        g_sign.on = 0;
    }
    s->on = g_sign.on;
    s->tool = g_sign.tool;
    s->large = g_sign.on && g_sign.large;
    s->moving = moves(ci);
    s->half = (int)(in->frame / HALF_FRAMES & 1u);
    s->dot_w = g_sign.large ? 2 : 4;
    if (!g_sign.on || s->moving) {
        s->dot_x = s->dot_y = -1;
    } else if (g_sign.by_keys) {
        s->dot_x = g_sign.pen_x;
        s->dot_y = g_sign.pen_y;
    }
    s->button[UI_SIGN_PEN].word = ui_tr("PEN");
    s->button[UI_SIGN_ERASER].word = ui_tr("ERASER");
    s->button[UI_SIGN_ENLARGE].word = ui_tr("ZOOM");
    s->button[UI_SIGN_MOVING].word = ui_tr("ANIMATE");
    s->button[UI_SIGN_CLEAR].word = ui_tr("CLEAR");
    s->button[UI_SIGN_DONE].word = ui_tr("DONE");
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        s->button[i].off = s->moving && i != UI_SIGN_MOVING && i != UI_SIGN_DONE;
    }
    if (g_sign.on) {
        static const char *const key[6] = { "A", "Arrows", "SELECT", "X", "Y", "B" };
        static const char *const what[6] = { "Draw", "Move", "Tool", "Zoom", "Animate", "Done" };

        for (i = 0; i < 6; i++) {
            m->hints.hint[i].key = key[i];
            m->hints.hint[i].what = ui_tr(what[i]);
            m->hints.hint[i].off = s->moving && i < 4;
        }
        m->hints.n = 6;
    }
}

static void button(const CardInfo *ci, int which)
{
    switch (which) {
    case UI_SIGN_PEN:
    case UI_SIGN_ERASER:
        g_sign.tool = which;
        break;
    case UI_SIGN_ENLARGE:
        g_sign.large = !g_sign.large;
        break;
    case UI_SIGN_MOVING:
        ((u8 *)ci->prof)[TC_STYLE] ^= STYLE_MOVES;
        break;
    case UI_SIGN_CLEAR:
        clear_all(ci);
        break;
    default:
        g_sign.on = 0;
        break;
    }
    g_sign.stroke = 0;
}

/* The dot under the pointer; 0 when it is not over the paper. */
static int dot_under(const UiCardSign *s, int px, int py, int *x, int *y)
{
    const EidosUiRect r = s->paper.r;

    if (r.w <= 0 || r.h <= 0 || px < 0 || py < 0) {
        return 0;
    }
    *x = px >= r.x ? (px - r.x) * UI_SIGN_W / r.w : -1;
    *y = py >= r.y ? (py - r.y) * UI_SIGN_H / r.h : -1;
    return *x >= 0 && *y >= 0 && *x < UI_SIGN_W && *y < UI_SIGN_H;
}

/* After the page is drawn, its spots are this frame's.  1: the input was the signing's. */
int card_sign_input(UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in)
{
    UiCardSign *s = &m->sign;
    const u32 arrows = BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_UP | BW_KEY_DOWN;
    u32 edge, held;
    int px, py, pressed, released, down, over, x = 0, y = 0, i;

    if (!s->can || m->face != UI_CARD_BACK || m->turn_age != UI_NEVER) {
        return 0;
    }
    if (s->paper.r.w <= 0) {                    /* (a theme that has no paper to write on) */
        g_sign.on = 0;
        return 0;
    }
    down = eidos_ui_pointer(&px, &py, &pressed, &released);
    over = dot_under(s, px, py, &x, &y);
    if (!g_sign.on) {
        eidos_ui_take_keys(BW_KEY_START);
        if ((pressed && over) || (eidos_ui_keys_pressed() & BW_KEY_START) != 0u) {
            g_sign.on = 1;
            g_sign.stroke = 0;
            g_sign.by_keys = !pressed;
        } else {
            return over && released;            /* (a tap on the paper does not turn the card) */
        }
    }
    eidos_ui_take_keys(BW_KEY_A | BW_KEY_B | BW_KEY_X | BW_KEY_Y | BW_KEY_START | BW_KEY_SELECT | BW_KEY_L | BW_KEY_R | arrows);
    edge = eidos_ui_keys_pressed();
    (void)ui_page_hints_input(&m->hints);       /* (a hint tapped is its key on the next frame) */
    held = bw_input_player_buttons();
    if (eidos_ui_right_click() || (edge & BW_KEY_B) != 0u) {
        button(ci, UI_SIGN_DONE);
        return 1;
    }
    if ((edge & BW_KEY_Y) != 0u) {
        button(ci, UI_SIGN_MOVING);
    }
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        if (s->button[i].word != NULL && !s->button[i].off && (ui_spot_hit(&s->button[i].spot) & EIDOS_UI_CLICK) != 0) {
            button(ci, i);
            return 1;
        }
    }
    if (moves(ci)) {
        g_sign.stroke = 0;
        return 1;
    }
    if ((edge & BW_KEY_SELECT) != 0u) {
        button(ci, g_sign.tool == UI_SIGN_PEN ? UI_SIGN_ERASER : UI_SIGN_PEN);
    }
    if ((edge & BW_KEY_X) != 0u) {
        button(ci, UI_SIGN_ENLARGE);
        return 1;                               /* (the paper's spot is the old size's) */
    }
    if ((held & (arrows | BW_KEY_A)) != 0u) {
        g_sign.by_keys = 1;
    } else if (down || pressed) {
        g_sign.by_keys = 0;
    }
    if (g_sign.by_keys) {
        g_sign.pen_x = ui_clamp(g_sign.pen_x + ((held & BW_KEY_RIGHT) != 0u) - ((held & BW_KEY_LEFT) != 0u), 0, UI_SIGN_W - 1);
        g_sign.pen_y = ui_clamp(g_sign.pen_y + ((held & BW_KEY_DOWN) != 0u) - ((held & BW_KEY_UP) != 0u), 0, UI_SIGN_H - 1);
        if ((held & BW_KEY_A) != 0u) {
            stroke_to(ci, g_sign.pen_x, g_sign.pen_y);
        } else {
            g_sign.stroke = 0;
        }
        return 1;
    }
    s->dot_x = over ? x : -1;
    s->dot_y = over ? y : -1;
    if (over) {
        g_sign.pen_x = x;
        g_sign.pen_y = y;
    }
    if (down && over) {
        stroke_to(ci, x, y);
    } else {
        g_sign.stroke = 0;
    }
    return 1;
}

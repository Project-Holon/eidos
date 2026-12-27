/*
 * engine/ui/core/notices.c -- what lies over every scene: sounds and cries asked for, a
 * save that cannot be written, the game speed, the card over a held game.
 */

#include "core.h"

u32 g_ui_sound[4];
volatile int g_ui_sound_n;

void eidos_ui_sound(u32 seq)
{
    if (g_ui_sound_n < 4) {
        g_ui_sound[g_ui_sound_n] = seq;
        g_ui_sound_n++;
    }
}

volatile u32 g_ui_cry;              /* a species whose cry is queued */

void eidos_ui_cry(u32 species)
{
    g_ui_cry = species;
}

/* The spot editor's Preview in game (and tests): EIDOS_DEBUG_PARTY="species,species,..." and
 * EIDOS_DEBUG_LEVEL replace the party's members, once the field runs, with
 * fresh Pokemon of those species (the player's own trainer ID), on the
 * game's thread through the game's own functions.  A member may name its
 * own level and its experience: "species:level" or "species:level:-N",
 * N experience points short of the next level (-1: the next point levels
 * it up).  Members past the party's count are added.
 * EIDOS_DEBUG_ITEMS="item:count,..." puts items in the bag. */

extern u32 bw_arm7_backup_failures(void) __attribute__((weak));

void ui_save_failing_notice(EidosUiCtx *c)
{
    static u32 shown;               /* frames it has been up this time      */
    const char *msg = ui_tr("The save could not be written to storage. Do not close the game.");
    int w, x, a;

    if (bw_arm7_backup_failures == NULL || bw_arm7_backup_failures() < 2u) {
        shown = 0;                  /* written: the next failure shows it again */
        return;
    }
    /* up for eight seconds, the last one fading; it does not stay over
     * the game while the writer keeps retrying */
    if (shown >= SAVE_NOTICE_FRAMES) {
        return;
    }
    shown++;
    a = shown + 60u > SAVE_NOTICE_FRAMES ? (int)(SAVE_NOTICE_FRAMES - shown) * 245 / 60 : 245;
    w = ui_text_w(msg, UI_FONT_LARGE) + 24;
    x = (c->canvas->w - w) / 2;
    ui_panel(c, x, 22, w, 22, UI_CUT_TL | UI_CUT_BR, 5, 0x3A0A10u, 0xE04050u, a);
    if (a > 120) {
        ui_text(c, x + 12, 22 + ui_text_y(22, UI_FONT_LARGE), msg, UI_WHITE, 0x200508u, UI_FONT_LARGE, 1);
    }
}

/* Fast forward: while it runs, a badge says how fast (x2 with Tab, x4 with
 * Tab and F, MAX with left Shift and Tab), drawn the style's way
 * (ui_speed_badge): at the top right under the field's bar, at the top's
 * middle in a battle (the styles' plates take its corners).  The boot loop
 * passes the speed in every frame. */
int g_ui_speed = 1;
int g_ui_badge_kn;              /* the interface's own scale for this window (eidos_ui_scale), set each frame */
int g_ui_st_speed = UI_SPEED_NONE;  /* ui_steady_over: the fast-forward badge's factor asked for this frame */
const u8 *g_ui_st_card;         /* ui_steady_over: the Dowsing Machine card's picture asked for this frame */

void eidos_ui_set_speed(int speed)
{
    g_ui_speed = speed;
}

/*
 * On a phone the badge is a button too: it stands in the field and in battles
 * with no factor while the game runs at its own speed, and a tap on it starts
 * or ends fast forward (elsewhere it shows, as on a computer, only while it
 * runs, and a tap ends it).  The press is the button's alone: it is taken out
 * of the pointer before any scene reads it, until it lifts.
 */
extern void eidos_platform_fast_touch_toggle(void) __attribute__((weak));
extern int  eidos_platform_fast_forward_locked(void) __attribute__((weak));

static EidosUiRect g_button;    /* the badge as last drawn, window pixels (w 0: none) */
static int g_button_held;       /* the press went down on it (2: it ended this frame) */

static int button_ready(void)
{
    return eidos_ui_touchpad_available() && eidos_platform_fast_touch_toggle != NULL
           && eidos_platform_fast_forward_locked != NULL && !eidos_platform_fast_forward_locked();
}

int ui_speed_shown(const char *scene)
{
    return g_ui_speed > 1
           || (scene != NULL && button_ready()
               && (strncmp(scene, "battle", 6) == 0 || strcmp(scene, "field") == 0 || strcmp(scene, "field-lower") == 0));
}

static struct { int x, y, down, released; } g_taken;      /* the pointer while the button holds it */

/* Once a frame, after the pointer is read and before any scene. */
void ui_speed_button_input(void)
{
    /* a finger is down one frame before its press is told now and then: the field's stick starts with the first of
     * the two, so the button does too */
    static int was_down;
    const int start = g_ui_pressed || (g_ui_down && !was_down);

    if (g_button_held == 2) {
        g_button_held = 0;
    }
    was_down = g_ui_down;
    if (!g_button_held && start && button_ready() && g_button.w > 0
        && g_ui_wx >= g_button.x && g_ui_wx < g_button.x + g_button.w
        && g_ui_wy >= g_button.y && g_ui_wy < g_button.y + g_button.h) {
        g_button_held = 1;
        ui_speed_button_keep();
    }
    if (g_button_held && !g_taken.down) {
        if (g_taken.released && g_taken.x >= g_button.x && g_taken.x < g_button.x + g_button.w
            && g_taken.y >= g_button.y && g_taken.y < g_button.y + g_button.h) {
            eidos_platform_fast_touch_toggle();
        }
        was_down = 0;
        g_button_held = 2;          /* (over, but still no scene's for the rest of this frame) */
    }
    g_button.w = 0;                 /* (drawn again this frame, or not there) */
}

/* Each time the pointer is read: a press the button took is no scene's. */
void ui_speed_button_keep(void)
{
    if (g_button_held) {
        if (g_ui_wx >= 0) {
            g_taken.x = g_ui_wx;
            g_taken.y = g_ui_wy;
        }
        g_taken.down = g_ui_down;
        g_taken.released = g_ui_released;
        g_ui_mx = g_ui_my = g_ui_wx = g_ui_wy = -1;
        g_ui_down = g_ui_pressed = g_ui_released = 0;
        g_ui_down_x = g_ui_down_y = g_ui_down_wx = g_ui_down_wy = -1;
    }
}

/* The badge at its place on `c`; `factor` as ui_speed_badge's. */
static void badge(EidosUiCtx *c, int battle, int factor)
{
    const int x = battle ? c->canvas->w / 2 : c->canvas->w - 6 - c->safe_r;
    const int y = battle ? 5 : ui_top_bar_h() + 4, k = c->canvas->k;
    const int w = factor < 0 ? 40 : 64;             /* (the styles' badges are 26 to 56 wide) */

    ui_speed_badge(c, x, y, battle, factor);
    g_button.x = (battle ? x - w / 2 : x - w + 6) * k;
    g_button.y = (y - 4) * k;
    g_button.w = w * k;
    g_button.h = 28 * k;
}

void ui_speed_note(EidosUiCtx *c, const char *scene)
{
    const int battle = scene != NULL && strncmp(scene, "battle", 6) == 0;
    const int factor = g_ui_speed <= 1 ? -1 : g_ui_speed >= 100 ? 0 : g_ui_speed;

    if (!ui_speed_shown(scene)) {
        return;
    }
    if (!battle && g_ui_badge_kn > 0 && c->canvas->k > g_ui_badge_kn) {
        /* the canvas at the game's text size (a message on the field): the badge is drawn at the interface's
         * own scale on the second canvas (ui_steady_over), so it does not grow and shrink with the text (#83) */
        g_ui_st_speed = factor;
    } else {
        badge(c, battle, factor);
    }
}

/*
 * The steady parts (#83).  While the game's text is up on the field the
 * canvas has the game's text size: larger pixels than the interface's own
 * (5 window pixels against 3 in a 1080-row window).  What stays on screen
 * across that change grew with the canvas and shrank again when the text
 * went: the Dowsing Machine's card and the fast-forward badge.  Two scales
 * with no common factor cannot share one canvas, so in such a frame these
 * parts go on a second canvas at the interface's own scale, drawn as a
 * frame with no text draws them, and the presenter lays it over the first
 * (eidos_platform_set_ui_over).  They are then the same pixels with and
 * without text.  eidos_ui_over gives that canvas: NULL in a frame with
 * neither part, or with the canvas at the interface's own scale.
 *
 * The second canvas is not in the scene crossfade (ui_fade_apply).  A part
 * that is there before and after a change of scene stays as it is, which is
 * what the crossfade of two equal pictures gives; one that first shows
 * with the change is there at once, not over FADE_FRAMES frames.
 */
static EidosUiCanvas g_over;
static int g_over_on;

void eidos_ui_steady_card(const u8 *pic)
{
    g_ui_st_card = pic;
}

const EidosUiCanvas *eidos_ui_over(void)
{
    return g_over_on ? &g_over : NULL;
}

/* Draws the frame's steady parts and the phone's controller.  The controller
 * is one of them: its small buttons and its margins are sizes in canvas
 * pixels too. */
void ui_steady_over(const EidosUiFrame *in, EidosUiCanvas *cv)
{
    static u32 gen;
    EidosUiCtx oc;
    int kn = eidos_ui_scale(in->win_w, in->win_h), ow, oh;
    int speed = g_ui_st_speed;
    const u8 *card = g_ui_st_card;

    g_ui_st_speed = UI_SPEED_NONE;
    g_ui_st_card = NULL;
    g_over_on = 0;
    if (cv->k <= kn || (speed == UI_SPEED_NONE && card == NULL && !eidos_ui_touchpad_on()) || in->win_w < 1 || in->win_h < 1) {
        ui_touchpad_draw(&g_ui_ctx, in, cv);       /* (on the canvas, as it is at the interface's own scale) */
        return;
    }
    /* the canvas of a frame with no text (eidos_ui_frame's first ui_begin) */
    ow = (in->win_w + kn - 1) / kn;
    oh = (in->win_h + kn - 1) / kn;
    if (g_over.rgba == NULL || g_over.w != ow || g_over.h != oh) {
        u8 *p = (u8 *)realloc(g_over.rgba, (size_t)ow * (size_t)oh * 4);

        if (p == NULL) {
            ui_touchpad_draw(&g_ui_ctx, in, cv);
            return;
        }
        g_over.rgba = p;
        g_over.w = ow;
        g_over.h = oh;
    }
    g_over.k = kn;
    g_over.sub = 1;
    memset(g_over.rgba, 0, (size_t)ow * (size_t)oh * 4);
    /* (not ui_begin: it starts a frame, with the style's own hook) */
    oc = g_ui_ctx;
    oc.canvas = &g_over;
    oc.ox = oc.oy = 0;
    oc.clip.x = oc.clip.y = 0;
    oc.clip.w = ow;
    oc.clip.h = oh;
    oc.safe_l = in->safe_l > 0 ? (in->safe_l + kn - 1) / kn : 0;
    oc.safe_t = in->safe_t > 0 ? (in->safe_t + kn - 1) / kn : 0;
    oc.safe_r = in->safe_r > 0 ? (in->safe_r + kn - 1) / kn : 0;
    oc.safe_b = in->safe_b > 0 ? (in->safe_b + kn - 1) / kn : 0;
    if (speed != UI_SPEED_NONE) {
        badge(&oc, 0, speed);
    }
    if (card != NULL) {
        eidos_ui_dowsing_card_draw(&oc, card);
    }
    g_over.generation = ++gen & 0x7FFFFFFFu;    /* (a new picture each frame: the badge and the card move) */
    ui_touchpad_draw(&oc, in, &g_over);
    g_over_on = 1;
}

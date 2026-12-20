/*
 * engine/ui/field/stick.c -- walking with the stick.
 */

#include "field.h"

Stick g_field_stick;

/* `top`: the world starts under it (the bar); `blocked`: an event runs or
 * the bar moves, so no stick starts and a held one lets go. */
/* A card over the world (the Union Room's, the Entralink's): the rectangle
 * it took last frame, where a press is the card's, not the stick's. */
EidosUiRect g_field_card;

void field_stick(EidosUiCtx *c, const EidosUiFrame *in, int top, int blocked)
{
    int x, y, pressed, released, down, dx, dy, adx, ady, kx, ky;
    double dist;
    u32 key;

    down = eidos_ui_pointer(&x, &y, &pressed, &released);
    if (pressed && g_field_card.w > 0 && x >= g_field_card.x && x < g_field_card.x + g_field_card.w && y >= g_field_card.y
        && y < g_field_card.y + g_field_card.h) {
        pressed = 0;                    /* on a card: the card's            */
    }
    if (pressed && !blocked && x >= 0 && y > top) {
        g_field_stick.on = 1;
        g_field_stick.ax = x;
        g_field_stick.ay = y;
        g_field_stick.moved = 0;
        g_field_stick.since = in->frame;
    }
    if (!g_field_stick.on) {
        return;
    }
    if (!down || blocked) {
        if (released && !blocked && !g_field_stick.moved && in->frame - g_field_stick.since < STICK_TAP) {
            eidos_ui_press(BW_KEY_A, 4);
        }
        g_field_stick.on = 0;
        return;
    }
    dx = x - g_field_stick.ax;
    dy = y - g_field_stick.ay;
    dist = sqrt((double)dx * dx + (double)dy * dy);
    if (dist >= STICK_DEAD) {
        g_field_stick.moved = 1;
    }
    if (g_field_stick.moved && dist >= STICK_DEAD) {
        adx = dx < 0 ? -dx : dx;
        ady = dy < 0 ? -dy : dy;
        key = adx >= ady ? (dx > 0 ? BW_KEY_RIGHT : BW_KEY_LEFT) : (dy > 0 ? BW_KEY_DOWN : BW_KEY_UP);
        if (dist >= STICK_R) {
            key |= BW_KEY_B;
        }
        eidos_ui_press(key, 2);
    }
    /* the ring where it went down, the knob under the finger, kept on the
     * ring; the ring turns cyan while running */
    kx = dx;
    ky = dy;
    if (dist > STICK_R) {
        kx = (int)(dx * STICK_R / dist);
        ky = (int)(dy * STICK_R / dist);
    }
    ui_ellipse(c, g_field_stick.ax - STICK_R, g_field_stick.ay - STICK_R, 2 * STICK_R + 1, 2 * STICK_R + 1,
               UI_INK, UI_NONE, 90);
    ui_ellipse(c, g_field_stick.ax - STICK_R, g_field_stick.ay - STICK_R, 2 * STICK_R + 1, 2 * STICK_R + 1,
               UI_NONE, dist >= STICK_R ? UI_CYAN : UI_WHITE, dist >= STICK_R ? 220 : 120);
    ui_ellipse(c, g_field_stick.ax + kx - STICK_KNOB, g_field_stick.ay + ky - STICK_KNOB, 2 * STICK_KNOB + 1,
               2 * STICK_KNOB + 1, UI_WHITE, UI_NONE, 150);
    ui_ellipse(c, g_field_stick.ax + kx - STICK_KNOB, g_field_stick.ay + ky - STICK_KNOB, 2 * STICK_KNOB + 1,
               2 * STICK_KNOB + 1, UI_NONE, UI_WHITE, 230);
}

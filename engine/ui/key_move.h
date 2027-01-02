/*
 * engine/ui/key_move.h -- the arrow keys over boxes on screen: which box the
 * cursor goes to from the one it is on.
 *
 * For a screen whose boxes stand where its theme puts them, so that no row
 * or column order fits every theme.  Boxes are compared by their middles:
 * the nearest one in the arrow's direction, a step across the arrow costing
 * `across_w` steps along it.  A screen with a fixed order (a list, the DS's
 * own 2 x 3 menu) moves by that order and does not need this.
 */

#ifndef EIDOS_ENGINE_UI_KEY_MOVE_H
#define EIDOS_ENGINE_UI_KEY_MOVE_H

#include "input.h"
#include "ui.h"

#define UI_KEY_ARROWS (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT)

/* The one direction the keys `k` ask for (left and right before up and
 * down); 0: none. */
static inline int ui_key_arrow(u32 k, int *dx, int *dy)
{
    *dx = (k & BW_KEY_RIGHT) ? 1 : (k & BW_KEY_LEFT) ? -1 : 0;
    *dy = *dx != 0 ? 0 : (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;
    return *dx != 0 || *dy != 0;
}

/* A native vertical list drawn as a row. Leave wrapping to the game when
 * both directions are available, as on the move summary. */
static inline u32 ui_key_row(int can_left, int can_right)
{
    const u32 keys = eidos_ui_keys_pressed() & (BW_KEY_LEFT | BW_KEY_RIGHT);

    eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
    if (keys == BW_KEY_LEFT && can_left) return BW_KEY_UP;
    if (keys == BW_KEY_RIGHT && can_right) return BW_KEY_DOWN;
    return 0;
}

/* A row whose two ends meet: the place Left or Right leads to. */
static inline int ui_key_ring(u32 keys, int cur, int count)
{
    keys &= BW_KEY_LEFT | BW_KEY_RIGHT;
    if (cur < 0 || cur >= count) return cur;
    if (keys == BW_KEY_LEFT) return (cur + count - 1) % count;
    if (keys == BW_KEY_RIGHT) return (cur + 1) % count;
    return cur;
}

/* A grid in reading order. Stop at the edges and use the last available
 * cell when stepping down into a short final row. */
static inline int ui_key_grid(u32 keys, int cur, int count, int cols)
{
    int dx, dy, to;

    if (cols <= 0 || cur < 0 || cur >= count || !ui_key_arrow(keys, &dx, &dy)) return cur;
    if (dx && (cur % cols + dx < 0 || cur % cols + dx >= cols)) return cur;
    to = cur + dx + dy * cols;
    if (dy > 0 && to >= count && cur / cols < (count - 1) / cols) return count - 1;
    return to >= 0 && to < count ? to : cur;
}

#define UI_KEY_WRAP 1   /* nothing that way: the farthest box the other way */
#define UI_KEY_CONE 2   /* first only boxes mostly that way (within about 63
                           degrees of the arrow), then the whole half      */

/* The box of the `n` at `at` the arrow (dx, dy) goes to from `cur`; those
 * with enabled[i] 0 are passed over (enabled NULL: none are); -1: none. */
static inline int ui_key_nearest(const EidosUiRect *at, const int *enabled, int n, int cur, int dx, int dy,
                                 int across_w, int how)
{
    int pass;

    for (pass = (how & UI_KEY_CONE) ? 0 : 1; pass < ((how & UI_KEY_WRAP) ? 3 : 2); pass++) {
        int i, best = -1, best_cost = 0;

        for (i = 0; i < n; i++) {
            int ex = (at[i].x + at[i].w / 2) - (at[cur].x + at[cur].w / 2);
            int ey = (at[i].y + at[i].h / 2) - (at[cur].y + at[cur].h / 2);
            int along = ex * dx + ey * dy, across = ex * dy + ey * dx, cost;

            if (across < 0) {
                across = -across;
            }
            if (i == cur || (enabled != NULL && !enabled[i]) || (pass < 2 ? along <= 0 : along >= 0)
                || (pass == 0 && 2 * along < across)) {
                continue;
            }
            cost = along + across_w * across;   /* (wrapping: along < 0, the farthest costs least) */
            if (best < 0 || cost < best_cost) {
                best = i;
                best_cost = cost;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

#endif /* EIDOS_ENGINE_UI_KEY_MOVE_H */

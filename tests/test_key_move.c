/* Directional navigation in a move row, a prompt, the battle Bag and a shop grid. */
#include "key_move.h"
#include "port_test.h"

static u32 pressed, taken;

u32 eidos_ui_keys_pressed(void) { return pressed; }
void eidos_ui_take_keys(u32 keys) { taken |= keys; }

int main(void)
{
    pressed = BW_KEY_LEFT;
    BW_CHECK_EQ("previous move", ui_key_row(1, 1), BW_KEY_UP);
    BW_CHECK_EQ("only horizontal keys taken", taken, BW_KEY_LEFT | BW_KEY_RIGHT);
    BW_CHECK_EQ("first answer", ui_key_row(0, 1), 0);
    pressed = BW_KEY_RIGHT;
    BW_CHECK_EQ("next move", ui_key_row(1, 1), BW_KEY_DOWN);
    BW_CHECK_EQ("last answer", ui_key_row(1, 0), 0);
    pressed = BW_KEY_LEFT | BW_KEY_RIGHT;
    BW_CHECK_EQ("opposite keys", ui_key_row(1, 1), 0);

    BW_CHECK_EQ("next pocket", ui_key_ring(BW_KEY_RIGHT, 0, 6), 1);
    BW_CHECK_EQ("last pocket to the last item", ui_key_ring(BW_KEY_RIGHT, 3, 6), 4);
    BW_CHECK_EQ("Back to the last item", ui_key_ring(BW_KEY_LEFT, 5, 6), 4);
    BW_CHECK_EQ("first pocket to Back", ui_key_ring(BW_KEY_LEFT, 0, 6), 5);
    BW_CHECK_EQ("Back to the first pocket", ui_key_ring(BW_KEY_RIGHT, 5, 6), 0);
    BW_CHECK_EQ("no row movement on Down", ui_key_ring(BW_KEY_DOWN, 0, 6), 0);
    BW_CHECK_EQ("no row movement on both", ui_key_ring(BW_KEY_LEFT | BW_KEY_RIGHT, 2, 6), 2);

    BW_CHECK_EQ("next item", ui_key_grid(BW_KEY_RIGHT, 1, 10, 4), 2);
    BW_CHECK_EQ("previous item", ui_key_grid(BW_KEY_LEFT, 2, 10, 4), 1);
    BW_CHECK_EQ("right edge", ui_key_grid(BW_KEY_RIGHT, 3, 10, 4), 3);
    BW_CHECK_EQ("left edge", ui_key_grid(BW_KEY_LEFT, 4, 10, 4), 4);
    BW_CHECK_EQ("next row", ui_key_grid(BW_KEY_DOWN, 3, 10, 4), 7);
    BW_CHECK_EQ("previous row", ui_key_grid(BW_KEY_UP, 7, 10, 4), 3);
    BW_CHECK_EQ("short last row", ui_key_grid(BW_KEY_DOWN, 7, 10, 4), 9);
    BW_CHECK_EQ("below Quit", ui_key_grid(BW_KEY_DOWN, 9, 10, 4), 9);
    BW_CHECK_EQ("past Quit", ui_key_grid(BW_KEY_RIGHT, 9, 10, 4), 9);
    BW_CHECK_EQ("no movement on A", ui_key_grid(BW_KEY_A, 2, 10, 4), 2);
    BW_REPORT("test_key_move");
}

/*
 * tests/test_page_hints.c -- a click or a tap on a page's key hint presses
 * the hint's key (engine/ui/theme_pages.c, ui_page_hints_input): one key as
 * it stands, "L R" L on its left half and R on its right half.
 */
#include "../engine/ui/theme_pages.c"

#include "port_test.h"

/* ---- stand-ins for the interface layer: the pointer and the pressed key ---- */

EidosUiCanvas g_ui_canvas;
int g_ui_fade_left, g_ui_world_foot, g_ui_world_right[4];

static int g_x, g_y;
static u32 g_pressed;
static int g_presses;

int eidos_ui_hit(EidosUiRect r)
{
    return g_x >= r.x && g_x < r.x + r.w && g_y >= r.y && g_y < r.y + r.h ? EIDOS_UI_HOVER | EIDOS_UI_CLICK : 0;
}

int eidos_ui_mouse_pos(int *x, int *y)
{
    *x = g_x;
    *y = g_y;
    return 1;
}

void eidos_ui_hint_press(u32 keys)
{
    g_pressed |= keys;
    g_presses++;
}

int eidos_ui_touchpad_available(void) { return 0; }
int eidos_ui_touchpad_on(void) { return 0; }
void eidos_ui_touchpad_set(int on) { (void)on; }
const EidosUiFrame *eidos_ui_frame_in(void) { return NULL; }
void eidos_ui_want_ds_scale_size(int rows, int cols) { (void)rows; (void)cols; }
int eidos_settings_get(int id) { (void)id; return 0; }
int eidos_shown_fps(void) { return 0; }
u32 bw_input_frame_number(void) { return 0; }
int bw_localtime(long long t, struct tm *out) { (void)t; memset(out, 0, sizeof *out); return 1; }
const char *ui_getenv(const char *name) { (void)name; return NULL; }
const char *ui_key_label(const char *ds) { return ds; }
int ui_pad_family(void) { return 0; }
const UiThemeOps *ui_theme_active(void) { return NULL; }

/* ---- the check ---- */

static UiPageHints g_h;

static int tap(int x, u32 *pressed)
{
    int i;

    g_x = x;
    g_y = 705;
    g_pressed = 0;
    g_presses = 0;
    i = ui_page_hints_input(&g_h);
    *pressed = g_pressed;
    return i;
}

int main(void)
{
    static const struct { const char *key; u32 left, right; } want[] = {
        { "A", BW_KEY_A, BW_KEY_A }, { "B", BW_KEY_B, BW_KEY_B }, { "X", BW_KEY_X, BW_KEY_X }, { "Y", BW_KEY_Y, BW_KEY_Y },
        { "START", BW_KEY_START, BW_KEY_START }, { "SELECT", BW_KEY_SELECT, BW_KEY_SELECT },
        { "L", BW_KEY_L, BW_KEY_L }, { "R", BW_KEY_R, BW_KEY_R },
        { "L R", BW_KEY_L, BW_KEY_R }, { "Up Down", 0, 0 },
    };
    const int n = (int)(sizeof want / sizeof want[0]);
    u32 key;
    int i;

    g_h.right = "";
    for (i = 0; i < n; i++) {
        const EidosUiRect r = { 100 * i, 690, 80, 30 };

        ui_page_hint(&g_h, want[i].key, "word");
        g_h.hint[i].spot.r = r;
        g_h.hint[i].spot.lean_l = g_h.hint[i].spot.lean_r = i % 2 ? 0.25f : 0.0f;
    }
    for (i = 0; i < n; i++) {
        BW_CHECK_EQ("the hint under the left half", tap(100 * i + 10, &key), i);
        BW_CHECK_EQ("its key", key, want[i].left);
        BW_CHECK_EQ("pressed once", g_presses, want[i].left != 0u);
        BW_CHECK_EQ("the hint under the right half", tap(100 * i + 70, &key), i);
        BW_CHECK_EQ("its key", key, want[i].right);
        BW_CHECK_EQ("pressed once", g_presses, want[i].right != 0u);
    }
    BW_CHECK_EQ("between two hints", tap(90, &key), -1);
    BW_CHECK_EQ("no key there", key, 0);
    g_h.hint[8].off = 1;
    BW_CHECK_EQ("a hint that is off", tap(870, &key), -1);
    BW_CHECK_EQ("no key from it", key, 0);
    BW_REPORT("test_page_hints");
}

/*
 * engine/access/apps_touch.c -- a screen of the game that takes the stylus
 * alone: the Vs. Recorder (overlay 187, its pages in 183 to 185).  Its key
 * item is in every player's Bag, and no key does anything on it, not even B.
 *
 * Its buttons are bitmaps shown as sprites (arm9/bmp_oam.c), heard as they are
 * made (heard.c), with their words printed into them; others are text windows
 * in a painted frame; its records are rows of a list (ov186/br_util.c,
 * BrListMenu), found by the table of areas the list looks for the stylus in.
 * What only stands there is among them, and a touch does it no harm.  The arrows go from one
 * to the next, A touches its middle, B the way back.  The game sees a touch
 * and nothing else.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps.h"
#include "apps_words.h"
#include "game_mem.h"
#include "game_text.h"
#include "game_state.h"
#include "dsmem.h"
#include "input.h"
#include "textbox.h"
#include "ui.h"
#include "ui_lang.h"

extern int bw_overlay_is_loaded(u32 id);

struct BmpOam;
extern void BMP_OAM_GetPos(struct BmpOam *bmpOam, s16 *outX, s16 *outY) __attribute__((weak));
extern int BMP_OAM_GetEnabled(const struct BmpOam *bmpOam) __attribute__((weak));

/* BmpOam (tools/game_offsets.tsv) */
#define BO_BMP     0x00u        /* Bmp* */
#define BO_ENGINE  0x64u        /* 1: the lower screen */
#define BO_COLUMNS 0xCAu        /* u8, of 32 pixels */
#define BO_ROWS    0xCBu        /* u8, of 16 */

/* BmpWin */
#define BW_MAGIC   0x7FB2u      /* u16 at 0x00, while it lives (the top bit is another's) */
#define BW_LAYER   0x02u        /* u8, 4 to 7 the lower screen's */
#define BW_X       0x03u        /* u8 x, y, width, height, in tiles of 8 pixels */
#define BW_Y       0x04u
#define BW_W       0x05u
#define BW_H       0x06u
/* BrListMenu */
#define LM_COUNT   0x04u        /* u32 */
#define LM_START   0x42u        /* u16: the row at the top */
#define LM_VISIBLE 0x44u        /* u16 */
#define LM_AREAS   0x5Cu        /* u8 top, bottom, left, right, each row on show */
#define LM_BITMAPS 0x8Cu        /* Bmp*, each row */

#define RECORDER_OVERLAY 187
#define SPRITES  48
#define ITEMS    24
#define SETTLE   20u            /* frames the buttons stand still before they are told */
#define LONE     90u            /* and after which none is taken to come */

static const void *g_sprite[SPRITES];

void acc_sprite_made(const void *sprite)
{
    int i;

    for (i = 0; sprite != NULL && acc_on() && i < SPRITES; i++) {
        if (g_sprite[i] == NULL) {
            g_sprite[i] = sprite;
            return;
        }
    }
}

void acc_sprite_gone(const void *sprite)
{
    int i;

    for (i = 0; sprite != NULL && i < SPRITES; i++) {
        g_sprite[i] = g_sprite[i] == sprite ? NULL : g_sprite[i];
    }
}

static const void *g_window[SPRITES];

/* While speech is off nobody tells of a sprite that goes. */
void acc_touch_forget(void)
{
    memset(g_sprite, 0, sizeof g_sprite);
    memset(g_window, 0, sizeof g_window);
}

void acc_window_made(const void *win)
{
    static int at;

    if (win != NULL && bw_overlay_is_loaded(RECORDER_OVERLAY)) {
        g_window[at] = win;             /* (a dead one is known by its first number) */
        at = (at + 1) % SPRITES;
    }
}

static struct { const u8 *menu; u32 frame; } g_rows;

void acc_touch_areas(const void *table)
{
    const u8 *menu = (const u8 *)table - LM_AREAS;

    if (bw_overlay_is_loaded(RECORDER_OVERLAY) && bw_ds_game_ptr(menu)) {
        g_rows.menu = menu;
        g_rows.frame = bw_input_frame_number();
    }
}

typedef struct Item {
    const void *bmp;
    int x, y;                   /* its middle */
} Item;

static struct {
    Item item[ITEMS];
    int n, at;
    u32 hash, still, keys, from;
    int told;
} g_t;

/* One more, in its place from the top down and from the left. */
static int put(Item *out, int n, const void *bmp, int x, int y)
{
    int k = n;

    if (x < 0 || x > 255 || y < 0 || y > 191 || n >= ITEMS) {
        return n;
    }
    for (; k > 0 && (out[k - 1].y > y + 4 || (out[k - 1].y >= y - 4 && out[k - 1].x > x)); k--) {
        out[k] = out[k - 1];
    }
    out[k].bmp = bmp;
    out[k].x = x;
    out[k].y = y;
    return n + 1;
}

/* The buttons on the lower screen, from the top down; the length.  `coming`:
 * some still fly in from its edge. */
static int items_read(Item *out, int *coming)
{
    char text[8];
    int i, k, n = 0;

    *coming = 0;
    for (i = 0; i < SPRITES; i++) {
        const u8 *s = (const u8 *)g_sprite[i];
        s16 x = 0, y = 0;
        int mx, my;

        if (s == NULL || BMP_OAM_GetPos == NULL || BMP_OAM_GetEnabled == NULL
            || BMP_OAM_GetEnabled((const struct BmpOam *)(const void *)s) == 0 || rd32(s, BO_ENGINE) != 1u
            || acc_print_read(rdp(s, BO_BMP), text, (int)sizeof text) <= 0) {
            continue;
        }
        acc_print_button(rdp(s, BO_BMP));
        BMP_OAM_GetPos((struct BmpOam *)(uintptr_t)s, &x, &y);
        mx = x + 16 * (int)rd8(s, BO_COLUMNS);
        my = y + 8 * (int)rd8(s, BO_ROWS);
        *coming |= my >= 192;
        n = put(out, n, rdp(s, BO_BMP), mx, my);
    }
    for (i = 0; i < SPRITES; i++) {
        const u8 *w = (const u8 *)g_window[i];
        const void *bmp;

        if (w == NULL || !bw_ds_game_ptr(w) || (rd16(w, 0) & 0x7FFFu) != BW_MAGIC || rd8(w, BW_LAYER) < 4u || rd8(w, BW_LAYER) > 7u
            || (bmp = ui_bmpwin_bmp(w)) == NULL || acc_print_read(bmp, text, (int)sizeof text) <= 0) {
            continue;
        }
        for (k = 0; k < n && out[k].bmp != bmp; k++) {
        }
        if (k == n) {
            acc_print_button(bmp);
            n = put(out, n, bmp, 8 * (int)rd8(w, BW_X) + 4 * (int)rd8(w, BW_W), 8 * (int)rd8(w, BW_Y) + 4 * (int)rd8(w, BW_H));
        }
    }
    if (g_rows.menu != NULL && bw_input_frame_number() - g_rows.frame <= 2u) {
        const u8 *m = g_rows.menu;
        const int count = (int)rd32(m, LM_COUNT), start = (int)rd16(m, LM_START), shown = (int)rd16(m, LM_VISIBLE);

        for (i = 0; count > 0 && count <= 64 && shown <= 10 && i < shown && start + i < count && n < ITEMS; i++) {
            const u8 *a = m + LM_AREAS + 4 * i;
            const void *bmp = rdp(m, LM_BITMAPS + 4u * (u32)(start + i));

            if (bmp == NULL || !bw_ds_game_ptr(bmp) || acc_print_read(bmp, text, (int)sizeof text) <= 0) {
                break;                  /* another table than a list's */
            }
            acc_print_button(bmp);
            n = put(out, n, bmp, (a[2] + a[3]) / 2, (a[0] + a[1]) / 2);
        }
    }
    return n;
}

static int touch_match(void)
{
    return ui_game_app(RECORDER_OVERLAY) != NULL && !acc_battle_on();
}

static void say_item(int first)
{
    char text[300];
    AccLine l;

    acc_line_start(&l);
    (void)acc_print_read(g_t.item[g_t.at].bmp, text, (int)sizeof text);
    acc_part(&l, "%s", text);
    acc_position(&l, g_t.at + 1, g_t.n);
    acc_line_say(&l, first ? ACC_QUEUE : ACC_NOW);
}

static void touch_poll(int entering)
{
    const u32 held = bw_input_player_buttons(), edge = held & ~g_t.keys;
    Item now[ITEMS];
    int coming;
    const int n = items_read(now, &coming);
    u32 h = acc_print_seq() * 31u + (u32)n;
    int i;

    g_t.keys = held;
    for (i = 0; i < n; i++) {
        h = (h ^ (u32)(uintptr_t)now[i].bmp ^ (u32)(now[i].x * 256 + now[i].y)) * 16777619u;
    }
    if (entering) {
        g_t.told = 0;
        g_t.from = 0;
    }
    if (h != g_t.hash) {
        /* another page, or its buttons still fly in */
        g_t.hash = h;
        g_t.still = 0;
        g_t.told = 0;
        return;
    }
    if (++g_t.still < SETTLE) {
        return;
    }
    if (g_t.told && g_t.still == LONE && g_t.n == 0) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{A}: go on.")));    /* no button came: a touch anywhere */
    }
    if (!g_t.told) {
        char text[900];

        if (n == 0 && coming) {
            return;
        }
        if (n == 0 && acc_print_after(g_t.from, text, (int)sizeof text) == 0) {
            return;                     /* it still builds its page */
        }
        g_t.told = 1;
        for (i = 0; i < n && (g_t.n == 0 || now[i].bmp != g_t.item[g_t.at].bmp); i++) {
        }
        g_t.at = i < n ? i : 0;         /* the same button, if only the words beside it changed */
        memcpy(g_t.item, now, sizeof g_t.item);
        g_t.n = n;
        if (acc_print_after(g_t.from, text, (int)sizeof text) > 0) {
            acc_say(ACC_QUEUE, text);
        }
        g_t.from = acc_print_seq();
        if (n > 0) {
            say_item(1);
        }
        return;
    }
    if ((edge & (BW_KEY_DOWN | BW_KEY_RIGHT | BW_KEY_UP | BW_KEY_LEFT)) != 0u && g_t.n > 0) {
        g_t.at = (g_t.at + ((edge & (BW_KEY_DOWN | BW_KEY_RIGHT)) != 0u ? 1 : g_t.n - 1)) % g_t.n;
        say_item(0);
    } else if ((edge & BW_KEY_A) != 0u) {
        /* with no button: "TAP HERE!", in the middle */
        eidos_ui_tap(g_t.n > 0 ? g_t.item[g_t.at].x : 128, g_t.n > 0 ? g_t.item[g_t.at].y : 96, 3);
    } else if ((edge & BW_KEY_B) != 0u && g_t.n > 0) {
        /* the way back is the last button of every page */
        eidos_ui_tap(g_t.item[g_t.n - 1].x, g_t.item[g_t.n - 1].y, 3);
    }
}

const AccScreen app_screen_touch = { "touch screen", touch_match, touch_poll, NULL };

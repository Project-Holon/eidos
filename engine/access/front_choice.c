/*
 * engine/access/front_choice.c -- the lists and yes/no windows the game's
 * scripts and screens share, and the professor's boy or girl.
 *
 * The game runs an open list once a frame; heard.c
 * says so (acc_choice_seen).  A list belongs to this file on the field, in
 * the professor's intro, and in a screen that no other reader knows.
 *
 * BmpMenuList (arm9/bmp_menulist.c): items 0x00, count 0x10 (u16), scroll
 * 0x40, row 0x42 (u16).  BmpMenu (arm9/bmp_menu_types.h): items 0x00,
 * columns 0x09, rows 0x0A, selected 0x2D.  Both take their items 8 bytes
 * each: a Strbuf and a value.  TaskMenuWork: ui/choice_list.c.
 */
#include <stdio.h>
#include <string.h>

#include "apps_words.h"
#include "apps.h"
#include "dsmem.h"
#include "front.h"
#include "input.h"
#include "offsets.h"
#include "title/title.h"

#define ITEM_LINE    0xFFFFFFFDu    /* the value of a row the cursor passes over */

typedef struct Choice {
    int kind;
    const u8 *menu;
    int count, cur;
} Choice;

static struct { int kind; const u8 *menu; u32 frame; } g_seen;

extern int eidos_ui_shop_up(void);
extern const AccScreen menu_screen_shortcut;        /* menus_x.c: the registered items */
extern void BMP_MENULIST_GetPos(void *menu, u16 *outScroll, u16 *outRow) TT_WEAK;

void acc_choice_seen(int kind, const void *menu)
{
    g_seen.kind = kind;
    g_seen.menu = (const u8 *)menu;
    g_seen.frame = bw_input_frame_number();
}

/* Where item i's string is; 0 when the menu is gone. */
static int item_of(const Choice *c, int i, const u8 **sb, u32 *value)
{
    const u32 step = c->kind == ACC_CHOICE_TASK ? 0x0Cu : 8u;
    const u8 *items = rdp(c->menu, c->kind == ACC_CHOICE_TASK ? TASK_ITEMS : LIST_ITEMS /* BmpMenu: the same */);

    *sb = NULL;
    *value = 0;
    if (items == NULL || !bw_ds_game_ptr(items)) {
        return 0;
    }
    *sb = rdp(items, step * (u32)i);
    if (c->kind == ACC_CHOICE_TASK) {
        /* many programs delete the strings once the buttons are made; the
         * words are then what the game printed into each (task_text) */
        *sb = *sb != NULL && ((uintptr_t)*sb & 3u) == 0 && bw_ds_game_ptr(*sb) && rd32(*sb, STR_MAGIC) == STRBUF_LIVE ? *sb : NULL;
        return 1;
    }
    *value = rd32(items, step * (u32)i + 4u);
    return *sb == NULL
           || (((uintptr_t)*sb & 3u) == 0 && bw_ds_game_ptr(*sb) && rd32(*sb, STR_MAGIC) == STRBUF_LIVE);
}

/* TaskMenuWork: a window an entry. */
static void task_text(const Choice *c, int i, char *out, int cap)
{
    const u8 *wins = rdp(c->menu, TASK_WINS);

    out[0] = '\0';
    if (wins != NULL && bw_ds_game_ptr(wins)) {
        (void)acc_print_window(rdp(wins, 4u * (u32)i), out, cap);
    }
}

static int choice_now(Choice *c)
{
    const u8 *m = g_seen.menu;

    if (m == NULL || bw_input_frame_number() - g_seen.frame > 2u || !bw_ds_game_ptr(m)) {
        return 0;
    }
    c->kind = g_seen.kind;
    c->menu = m;
    if (c->kind == ACC_CHOICE_LIST) {
        u16 scroll = 0, row = 0;

        if (BMP_MENULIST_GetPos == NULL) {
            return 0;
        }
        BMP_MENULIST_GetPos((void *)m, &scroll, &row);
        c->count = (int)rd16(m, LIST_COUNT);
        c->cur = scroll + row;
    } else if (c->kind == ACC_CHOICE_MENU) {
        c->count = (int)(rd8(m, MENU_COLUMNS) * rd8(m, MENU_ROWS));
        c->cur = (int)rd8(m, MENU_SELECTED);
    } else {
        if (app_starter_owns_choice(m)) {
            return 0;
        }
        c->count = ui_taskmenu_count(m);
        c->cur = (int)rd8(m, TASK_CURSOR);
    }
    return c->count >= 1 && c->count <= 128 && c->cur >= 0 && c->cur < c->count;
}

/* A battle's, a shop's and another reader's lists are theirs. */
static int choice_ours(void)
{
    const char *screen = acc_screen_name();

    if (acc_battle_on() || eidos_ui_shop_up() || menu_screen_shortcut.match()) {
        return 0;
    }
    if (strcmp(screen, "words") == 0 && acc_drawn_focus()[0] == '\0') {
        return 1;                       /* (the interface shows its words with no row lit: the globe) */
    }
    if (screen[0] == '\0' || strcmp(screen, "choice") == 0 || strcmp(screen, "typed") == 0
        || strcmp(screen, "plain") == 0 || title_intro_cmd_work() != NULL) {
        return 1;
    }
    /* the map is up: no app is over it, whatever program runs it */
    return ui_game_field() != NULL;
}

static int choice_match(void)
{
    Choice c;

    return choice_now(&c) && choice_ours();
}

static int g_open;              /* this list has been told */
static u32 g_left;              /* when it was gone last   */

static void choice_poll(int entering)
{
    static const u8 *last_menu;
    static int last_cur;
    static u32 last_words;
    Choice c;
    char text[160] = "";
    const u8 *sb;
    u32 value;
    int i, place = 0, count = 0, fresh;
    AccLine l;

    (void)entering;
    if (!choice_now(&c)) {
        return;
    }
    if (!g_open && c.menu == last_menu && c.cur == last_cur && acc_message_count() == last_words
        && bw_input_frame_number() - g_left < 20u) {
        g_open = 1;                 /* away for a moment, as the game took the answer: not told again */
        return;
    }
    fresh = !g_open || c.menu != last_menu;
    if (!fresh && c.cur == last_cur) {
        return;
    }
    for (i = 0; i < c.count; i++) {
        if (!item_of(&c, i, &sb, &value)) {
            return;
        }
        count += value != ITEM_LINE;
        if (i == c.cur) {
            place = count;
            if (sb != NULL) {
                (void)ui_strbuf_utf8(sb, text, (int)sizeof text, 0);
            } else if (c.kind == ACC_CHOICE_TASK) {
                task_text(&c, i, text, (int)sizeof text);
            }
        }
    }
    g_open = 1;
    last_words = acc_message_count();
    last_menu = c.menu;
    last_cur = c.cur;
    acc_line_start(&l);
    acc_part(&l, "%s", text);
    acc_position(&l, place, count);
    /* the question is still being said when its answers open */
    acc_line_say(&l, fresh ? ACC_QUEUE : ACC_NOW);
}

static void choice_leave(void)
{
    g_left = bw_input_frame_number();
    g_open = 0;
}

const AccScreen acc_screen_choice = { "choice", choice_match, choice_poll, choice_leave };

/* ---- boy or girl ---- */

/* The choice's steps: 1 waits for a key, 4 turns to the one chosen. */
static int gender_match(void)
{
    const u32 *g = title_intro_gender();

    return g != NULL && (g[0] == 1u || g[0] == 4u);
}

static int g_gender_open;

static void gender_poll(int entering)
{
    static u32 last;
    const u32 *g = title_intro_gender();
    const int fresh = !g_gender_open;
    AccLine l;

    if (g == NULL || (!entering && g[1] == last)) {
        return;
    }
    g_gender_open = 1;
    last = g[1];
    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr(last == 0u ? "Boy" : "Girl"));
    acc_position(&l, (int)last + 1, 2);
    if (entering) {
        acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT} to change, {A} to choose")));
    }
    acc_line_say(&l, fresh ? ACC_QUEUE : ACC_NOW);
}

static void gender_leave(void)
{
    g_gender_open = 0;
}

const AccScreen acc_screen_gender = { "boy or girl", gender_match, gender_poll, gender_leave };

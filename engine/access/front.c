/*
 * engine/access/front.c -- the front group: its screens in order, and what
 * they share.
 */
#include <stdio.h>
#include <string.h>

#include "front.h"
#include "game_text.h"
#include "settings.h"
#include "ui_lang.h"

const char *acc_front_key(int button)
{
    static char name[48];
    int slot, sc;

    for (slot = 0; slot < EIDOS_BIND_SLOTS; slot++) {
        sc = eidos_settings_get_key(button, slot);
        if (sc != 0) {
            return eidos_scancode_name(sc, name, sizeof name);
        }
    }
    return "";
}

int acc_front_settled(int *count, int entering)
{
    if (entering) {
        *count = 6;
    }
    if (*count > 0) {
        --*count;
        return *count == 0;
    }
    return 0;
}

const char *acc_front_char(u32 code, char *buf, int cap)
{
    /* the marks a screen reader may leave out, and the game's own signs,
     * which stand at codes of its font */
    static const struct { u16 code; const char *word; } k[] = {
        { ' ', "space" }, { 0x3000, "space" }, { ',', "comma" }, { '.', "period" }, { ':', "colon" },
        { ';', "semicolon" }, { '!', "exclamation mark" }, { '?', "question mark" }, { '"', "quote" },
        { '\'', "apostrophe" }, { '(', "left parenthesis" }, { ')', "right parenthesis" }, { '-', "dash" },
        { '_', "underscore" }, { '~', "tilde" }, { '#', "number sign" }, { '%', "percent" }, { '+', "plus" },
        { '*', "star" }, { '/', "slash" }, { '\\', "backslash" }, { '=', "equals" }, { '$', "dollar" },
        { '&', "and sign" }, { '<', "less than" }, { '>', "greater than" }, { '@', "at sign" },
        { '[', "left bracket" }, { ']', "right bracket" }, { '^', "caret" }, { '`', "backquote" },
        { '{', "left brace" }, { '|', "vertical bar" }, { '}', "right brace" },
        { 0x201C, "opening quote" }, { 0x201D, "closing quote" }, { 0x2018, "opening single quote" },
        { 0x2019, "apostrophe" }, { 0x2026, "ellipsis" }, { 0x246D, "male sign" }, { 0x246E, "female sign" },
        { 0xFF65, "middle dot" },
        { 0x246C, "ellipsis" }, { 0x246F, "spade" }, { 0x2470, "club" }, { 0x2471, "heart" }, { 0x2472, "diamond" },
        { 0x2473, "star sign" }, { 0x2474, "double circle" }, { 0x2475, "circle" }, { 0x2476, "square" },
        { 0x2477, "triangle" }, { 0x2478, "hollow diamond" }, { 0x2479, "music note" }, { 0x247A, "sun" },
        { 0x247B, "cloud" }, { 0x247C, "umbrella" }, { 0x247D, "snowman" }, { 0x247E, "smiling face" },
        { 0x247F, "laughing face" }, { 0x2480, "upset face" }, { 0x2481, "frowning face" },
        { 0x2482, "arrow curving up" }, { 0x2483, "arrow curving down" }, { 0x2484, "sleeping sign" },
    };
    unsigned i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].code == code) {
            return ui_tr(k[i].word);
        }
    }
    buf[ui_utf8_put(buf, 0, cap, code)] = '\0';
    return buf;
}

/* The buttons and their keys, for F8 on the group's screens. */
static const char *help(void)
{
    static char out[900];
    static const char *const name[] = { "A", "B", "X", "Y", "L", "R", "START", "SELECT" };
    const char *screen = acc_screen_name();
    int n, i;

    if (strncmp(screen, "title", 5) != 0 && strcmp(screen, "choice") != 0 && strcmp(screen, "boy or girl") != 0
        && screen[0] != '\0') {
        return NULL;
    }
    n = snprintf(out, sizeof out, "%s ", ui_tr("The game's buttons on the keyboard:"));
    for (i = 0; i < 8 && n < (int)sizeof out; i++) {
        const char *key = acc_front_key(i);

        if (key[0] != '\0') {
            n += snprintf(out + n, sizeof out - (size_t)n, "%s: %s. ", name[i], key);
        }
    }
    if (n < (int)sizeof out) {
        snprintf(out + n, sizeof out - (size_t)n, "%s", acc_title_help());
    }
    return out;
}

static const AccScreen *const k_screens[] = {
    &acc_screen_keyboard, &acc_screen_name_entry, &acc_screen_style, &acc_screen_prepare, &acc_screen_menu_ask,
    &acc_screen_menu, &acc_screen_title, &acc_screen_opening, &acc_screen_gender,
    &acc_screen_save, &acc_screen_choice, NULL
};

const AccGroup acc_group_front = { "front", k_screens, NULL, NULL, help, NULL };

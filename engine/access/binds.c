/*
 * engine/access/binds.c -- which control of a gamepad gives which command.
 *
 * The left trigger is held and a button pressed (pad.c); the lines are on the
 * right stick by itself and the money on the left stick's click, which the
 * game does not use.  With the trigger a command follows the game's button, so a
 * player who moves the game's A moves "directions" with it.  Only the left and
 * the upper face button are taken by their place: Nintendo's pads and the
 * others name them the other way round.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "access.h"
#include "input.h"
#include "platform.h"
#include "settings.h"
#include "ui_lang.h"

#define BUTTON EIDOS_PADBIND_BUTTON
#define PLUS   EIDOS_PADBIND_AXIS_POS
#define MINUS  EIDOS_PADBIND_AXIS_NEG
#define RS_X   2                /* SDL's axes of the right stick              */
#define RS_Y   3
#define LS_CLICK 7              /* SDL's buttons: the left stick pressed in,  */
#define FACE_LEFT 2             /* and the left one of the four on the right  */

static const AccBind k_bind[ACC_BINDS] = {
    { "the next line of what the screen shows", ACC_KEY_PERIOD, 0, 0, PLUS, RS_Y, BW_KEY_DOWN, 0 },
    { "the line before", ACC_KEY_COMMA, 0, 0, MINUS, RS_Y, BW_KEY_UP, 0 },
    { "the next section", ACC_KEY_PERIOD, ACC_MOD_SHIFT, 0, PLUS, RS_X, BW_KEY_RIGHT, 0 },
    { "the section before", ACC_KEY_COMMA, ACC_MOD_SHIFT, 0, MINUS, RS_X, BW_KEY_LEFT, 0 },
    { "the last line again", ACC_KEY_T, 0, 0, -1, 0, BW_KEY_SELECT, 0 },
    { "stop speaking", ACC_KEY_HUSH, 0, 0, -1, 0, BW_KEY_B, 0 },
    { "this help", ACC_KEY_PADHELP, 0, 0, -1, 0, BW_KEY_START, 0 },
    { "game speed, multiplayer and mod status", ACC_KEY_F9, 0, 0, -1, 0, BW_KEY_R, BW_KEY_Y },
    { "the next thing", SC_L, 0, ACC_AT_WALK, -1, 0, BW_KEY_RIGHT, 0 },
    { "the thing before", SC_J, 0, ACC_AT_WALK, -1, 0, BW_KEY_LEFT, 0 },
    { "the next kind", SC_L, ACC_MOD_SHIFT, ACC_AT_WALK | ACC_AT_FLY, -1, 0, BW_KEY_DOWN, 0 },
    { "the kind of thing before", SC_J, ACC_MOD_SHIFT, ACC_AT_WALK | ACC_AT_FLY, -1, 0, BW_KEY_UP, 0 },
    { "directions to it, and again to stop", SC_K, 0, ACC_AT_WALK | ACC_AT_FLY, -1, 0, BW_KEY_A, 0 },
    { "walk there, any button stops it", SC_K, ACC_MOD_SHIFT, ACC_AT_WALK, -1, 0, BW_KEY_X, 0 },
    { "where you are", SC_P, 0, ACC_AT_WALK, -1, 0, BW_KEY_Y, 0 },
    { "the C-Gear's next part", SC_G, 0, ACC_AT_GEAR, -1, 0, BW_KEY_R, BW_KEY_RIGHT | BW_KEY_DOWN },
    { "the C-Gear's part before", SC_G, ACC_MOD_SHIFT, ACC_AT_GEAR, -1, 0, 0, BW_KEY_LEFT | BW_KEY_UP },
    { "opens the C-Gear's part", SC_G, ACC_MOD_CTRL, ACC_AT_GEAR, -1, 0, 0, BW_KEY_A },
    { "the news board of a gate", SC_N, 0, ACC_AT_FIELD, -1, 0, 0, BW_KEY_B },
    { "a mod's Tracker", ACC_KEY_F10, 0, 0, -1, 0, 0, BW_KEY_X },
    { "your side's HP and condition", SC_H, 0, ACC_AT_BATTLE, -1, 0, BW_KEY_UP, 0 },
    { "the foe's side", SC_H, ACC_MOD_SHIFT, ACC_AT_BATTLE, -1, 0, BW_KEY_DOWN, 0 },
    { "your money", SC_M, ACC_MOD_SHIFT, ACC_AT_MENU, BUTTON, LS_CLICK, BW_KEY_X, 0 },
};

const char *acc_bind_what(int i, unsigned at)
{
    if ((at & k_bind[i].at & ACC_AT_FLY) != 0u) {       /* the list's commands go through the towns there */
        return k_bind[i].key == SC_K ? "flies there" : k_bind[i].key == SC_L ? "the next town" : "the town before";
    }
    return k_bind[i].what;
}

const AccBind *acc_bind(int i)
{
    return &k_bind[i];
}

/* ---- what is on what ------------------------------------------------ */

/* The player gave one of the game's buttons this control: it is theirs.  The right
 * stick is one thing, whichever way of it they took. */
static int is_the_games(int control, int number)
{
    const int stick = control != BUTTON && (number == RS_X || number == RS_Y);
    int b, s, kind, index;

    for (b = 0; b < eidos_settings_button_count(); b++) {
        for (s = 0; s < EIDOS_BIND_SLOTS; s++) {
            if (eidos_settings_get_pad(b, s, &kind, &index) == 0
                && (stick ? (kind == PLUS || kind == MINUS) && (index == RS_X || index == RS_Y) : kind == control && index == number)) {
                return 1;
            }
        }
    }
    return 0;
}

/* On a pad whose left face button is the game's Y, X and Y change places: the table means the place. */
static u32 by_place(u32 button)
{
    int b, s, kind, index;

    if (button != BW_KEY_X && button != BW_KEY_Y) {
        return button;
    }
    for (b = 0; b < eidos_settings_button_count(); b++) {
        for (s = 0; s < EIDOS_BIND_SLOTS && eidos_settings_button(b)->mask == EIDOS_PAD_Y; s++) {
            if (eidos_settings_get_pad(b, s, &kind, &index) == 0 && kind == BUTTON && index == FACE_LEFT) {
                return button ^ (BW_KEY_X | BW_KEY_Y);
            }
        }
    }
    return button;
}

/* A command of one place only goes before one of everywhere. */
int acc_bind_on(int kind, int index, unsigned at)
{
    int pass, i;

    for (pass = 0; pass < 2 && !is_the_games(kind, index); pass++) {
        for (i = 0; i < ACC_BINDS; i++) {
            const AccBind *b = &k_bind[i];

            if ((pass == 0 ? (b->at & at) != 0 : b->at == 0) && b->kind == kind && b->index == index) {
                return i;
            }
        }
    }
    return -1;
}

int acc_bind_under(u32 button, unsigned at, int more)
{
    int pass, i;

    button = by_place(button);
    for (pass = more ? 0 : 1; pass < 3; pass++) {
        for (i = 0; i < ACC_BINDS; i++) {
            const AccBind *b = &k_bind[i];

            if (b->at != 0 && (b->at & at) == 0) {
                continue;
            }
            if (pass == 0 ? (b->more & button) != 0 && (at & ACC_AT_FIELD) != 0
                          : (b->held & button) != 0 && (b->at != 0) == (pass == 1)) {
                return i;
            }
        }
    }
    return -1;
}

int acc_bind_is(int i, unsigned at)
{
    return k_bind[i].held != 0 && acc_bind_under(by_place(k_bind[i].held), at, 0) == i;
}

/* ---- in words ------------------------------------------------------- */

const char *acc_bind_control_name(int kind, int index, char *out, int cap)
{
    static const char *const k_way[2][4] = {
        { "left stick left", "left stick right", "left stick up", "left stick down" },
        { "right stick left", "right stick right", "right stick up", "right stick down" },
    };
    static const char *const k_dpad[4] = { "D-pad up", "D-pad down", "D-pad left", "D-pad right" };

    if (kind != BUTTON && index >= 0 && index <= RS_Y) {
        snprintf(out, (size_t)cap, "%s", ui_tr(k_way[index / 2][(index % 2) * 2 + (kind == PLUS)]));
    } else if (kind == BUTTON && index >= 11 && index <= 14) {      /* SDL's D-pad */
        snprintf(out, (size_t)cap, "%s", ui_tr(k_dpad[index - 11]));
    } else {
        (void)acc_pad_control(kind, index, out, cap);
    }
    return out;
}

/* The game's button by its first control: "LB"; a direction as "D-pad up". */
static const char *button_name(u32 mask, char *out, int cap)
{
    int b, s, kind, index;

    mask = by_place(mask);
    for (b = 0; b < eidos_settings_button_count(); b++) {
        for (s = 0; s < EIDOS_BIND_SLOTS && eidos_settings_button(b)->mask == mask; s++) {
            if (eidos_settings_get_pad(b, s, &kind, &index) == 0 && kind >= 0) {
                return acc_bind_control_name(kind, index, out, cap);
            }
        }
    }
    return acc_pad_names(mask, 0, out, cap);
}

const char *acc_bind_held_name(int i, int after, char *out, int cap)
{
    char a[48], b[48];

    out[0] = '\0';
    if (k_bind[i].held != 0 && !after) {
        return button_name(k_bind[i].held, out, cap);
    }
    if (k_bind[i].more != 0) {
        const u32 more = k_bind[i].more;

        snprintf(out, (size_t)cap, ui_trf("%s, then %s"), button_name(BW_KEY_R, a, (int)sizeof a),
                 button_name((more & (BW_KEY_LEFT | BW_KEY_RIGHT)) != 0 ? more & (BW_KEY_LEFT | BW_KEY_RIGHT) : more, b,
                             (int)sizeof b));
    }
    return out;
}

void acc_bind_words(int i, char *out, int cap)
{
    char hold[96], under[128];

    snprintf(out, (size_t)cap, ui_trf("hold %s and press %s"), acc_pad_holder(hold, (int)sizeof hold),
             acc_bind_held_name(i, 0, under, (int)sizeof under));
}

/* A key of the keyboard that is a command: a button of the game put on it does both. */
int acc_bind_key(int scancode)
{
    int i, yes = scancode == ACC_KEY_F7 || scancode == ACC_KEY_F8;

    for (i = 0; i < ACC_BINDS; i++) {
        yes |= k_bind[i].key == scancode && k_bind[i].mods == 0;
    }
    return yes;
}

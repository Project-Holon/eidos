/*
 * engine/access/keys.c -- the player's own names for the game's buttons.
 *
 * A hint names a button as "{A}"; what is said is the key or the gamepad's
 * control it is bound to, on the device used last, as the hint bar decides it
 * (ui_key_label: a glyph's token for a pad).
 */
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "kit.h"
#include "padglyph.h"
#include "platform.h"
#include "settings.h"
#include "ui_lang.h"

/* By the bits of BW_KEY_* and EIDOS_PAD_*; `label` is the kit's. */
static const struct {
    const char *token, *label, *word;
} k_button[12] = {
    { "A", "A", "A" }, { "B", "B", "B" }, { "SELECT", "SELECT", "Select" }, { "START", "START", "Start" },
    { "RIGHT", "RIGHT", "Right" }, { "LEFT", "LEFT", "Left" }, { "UP", "UP", "Up" }, { "DOWN", "DOWN", "Down" },
    { "R", "R", "R" }, { "L", "L", "L" }, { "X", "X", "X" }, { "Y", "Y", "Y" },
};

/* A pad's control by the name printed on it (the letters of the icons,
 * engine/ui/padglyph.c); NULL for one without a name. */
static const char *pad_word(int control)
{
    static const char *const face[4][4] = {
        { "A", "B", "X", "Y" }, { "Cross", "Circle", "Square", "Triangle" },
        { "B", "A", "Y", "X" }, { "A", "X", "B", "Y" },
    };
    static const char *const shoulder[4][4] = {
        { "LB", "RB", "LT", "RT" }, { "L1", "R1", "L2", "R2" }, { "L", "R", "ZL", "ZR" }, { "L", "Z", "L", "R" },
    };
    static const char *const middle[UI_PAD_FAMILIES][2] = {
        { "Back", "Start" }, { "View", "Menu" }, { "Select", "Start" }, { "Share", "Options" }, { "Create", "Options" },
        { "Minus", "Plus" }, { "Select", "Start" }, { "View", "Menu" },
    };
    static const char *const way[4] = { "Up", "Down", "Left", "Right" };
    const int fam = ui_pad_family() >= 0 && ui_pad_family() < UI_PAD_FAMILIES ? ui_pad_family() : UI_PAD_XBOXONE;
    const int f = fam == UI_PAD_PS3 || fam == UI_PAD_PS4 || fam == UI_PAD_PS5 ? 1
                  : fam == UI_PAD_SWITCH ? 2 : fam == UI_PAD_GAMECUBE ? 3 : 0;
    const int s = fam == UI_PAD_STEAMDECK ? 1 : f;

    if (control >= UI_PAD_SOUTH && control <= UI_PAD_NORTH) {
        return face[f][control];
    }
    switch (control) {
    case UI_PAD_BACK:      return middle[fam][0];
    case UI_PAD_START:     return middle[fam][1];
    case UI_PAD_LSTICK:    return ui_tr("left stick click");
    case UI_PAD_RSTICK:    return ui_tr("right stick click");
    case UI_PAD_LSHOULDER: return shoulder[s][0];
    case UI_PAD_RSHOULDER: return shoulder[s][1];
    case UI_PAD_LTRIGGER:  return shoulder[s][2];
    case UI_PAD_RTRIGGER:  return shoulder[s][3];
    default:
        break;
    }
    if (control >= UI_PAD_DUP && control <= UI_PAD_DRIGHT) {
        return ui_tr(way[control - UI_PAD_DUP]);
    }
    return control >= UI_PAD_LS_UP && control <= UI_PAD_LS_RIGHT ? ui_tr(way[control - UI_PAD_LS_UP]) : NULL;
}

const char *acc_pad_control(int kind, int index, char *out, int cap)
{
    int control = -1;
    const char *w;

    if (kind == EIDOS_PADBIND_BUTTON) {
        control = index <= UI_PAD_DRIGHT ? index : -1;          /* padglyph.h: SDL's order */
    } else if (kind == EIDOS_PADBIND_AXIS_POS && (index == 4 || index == 5)) {
        control = index == 4 ? UI_PAD_LTRIGGER : UI_PAD_RTRIGGER;
    }
    w = control >= 0 ? pad_word(control) : NULL;
    if (w != NULL) {
        snprintf(out, (size_t)cap, "%s", w);
    } else {
        (void)eidos_pad_control_name(kind, index, out, (size_t)cap);
    }
    return out;
}

const char *acc_pad_names(u32 mask, int all, char *out, int cap)
{
    int i, slot, kind, index, n = 0;

    out[0] = '\0';
    for (i = 0; i < eidos_settings_button_count(); i++) {
        if (eidos_settings_button(i)->mask != mask) {
            continue;
        }
        for (slot = 0; slot < EIDOS_BIND_SLOTS && n < cap && (all || n == 0); slot++) {
            char name[48];

            if (eidos_settings_get_pad(i, slot, &kind, &index) == 0 && kind >= 0) {
                n += snprintf(out + n, (size_t)(cap - n), n > 0 ? ui_trf(" or %s") : "%s",
                              acc_pad_control(kind, index, name, (int)sizeof name));
            }
        }
        for (slot = 0; slot < EIDOS_BIND_SLOTS && n == 0; slot++) {
            const int sc = eidos_settings_get_key(i, slot);

            if (sc != 0) {
                n = (int)strlen(eidos_scancode_name(sc, out, (size_t)cap));
            }
        }
    }
    return out;
}

int acc_on_pad(void)
{
    return ui_key_label("A")[0] == UI_PAD_TOKEN;
}

const char *acc_key_name(u32 mask, char *out, int cap)
{
    const char *label;
    int bit = 0, i, slot;

    while (bit < 12 && mask != 1u << bit) {
        bit++;
    }
    out[0] = '\0';
    if (bit == 12) {
        return out;
    }
    label = ui_key_label(k_button[bit].label);
    if (label[0] == UI_PAD_TOKEN) {
        const char *w = pad_word(label[1] - 'A');

        snprintf(out, (size_t)cap, "%s", w != NULL ? w : ui_tr(k_button[bit].word));
        return out;
    }
    for (i = 0; i < eidos_settings_button_count(); i++) {
        const EidosButtonInfo *b = eidos_settings_button(i);

        if (b == NULL || b->mask != mask) {
            continue;
        }
        for (slot = 0; slot < EIDOS_BIND_SLOTS; slot++) {
            const int sc = eidos_settings_get_key(i, slot);

            if (sc != 0) {
                return eidos_scancode_name(sc, out, (size_t)cap);
            }
        }
    }
    /* bound to nothing on this device: the button's own name */
    snprintf(out, (size_t)cap, "%s", ui_tr(k_button[bit].word));
    return out;
}

const char *acc_keys(const char *text)
{
    static char ring[4][700];
    static int turn;
    char *out = ring[turn = (turn + 1) % 4];
    const int cap = (int)sizeof ring[0];
    int at = 0, i;

    while (*text != '\0' && at < cap - 1) {
        for (i = 0; *text == '{' && i < 12; i++) {
            const size_t n = strlen(k_button[i].token);

            if (strncmp(text + 1, k_button[i].token, n) == 0 && text[n + 1] == '}') {
                break;
            }
        }
        if (*text != '{' || i == 12) {
            out[at++] = *text++;
            continue;
        }
        (void)acc_key_name(1u << i, out + at, cap - at);
        at += (int)strlen(out + at);
        text += strlen(k_button[i].token) + 2;
    }
    out[at] = '\0';
    return out;
}

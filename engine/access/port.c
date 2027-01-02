/*
 * engine/access/port.c -- the screens and notices eidos adds to the game:
 * the group, its keys, and the words its files share.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "acc_port.h"
#include "kit.h"
#include "mod_tracker.h"
#include "settings.h"
#include "ui_lang.h"

#define SC_F9  66       /* SDL's scancodes */
#define SC_F10 67

/* ------------------------------------------------------------------ */
/* Shared words                                                        */
/* ------------------------------------------------------------------ */

u32 port_hash(u32 h, const char *s)
{
    while (*s != '\0') {
        h = (h ^ (unsigned char)*s++) * 16777619u;
    }
    return (h ^ 0xFFu) * 16777619u;     /* "ab", "c" is not "a", "bc" */
}

void port_text(AccLine *l, const char *s)
{
    int n = (int)strlen(s);

    while (n > 0 && (s[n - 1] == '.' || s[n - 1] == ' ' || s[n - 1] == '\n')) {
        n--;                            /* a comma follows: "window., 2 of 8" */
    }
    acc_part(l, "%.*s", n, s);
}

static const char *pad_words(int kind, int index, char *buf, int cap)
{
    char name[48];

    snprintf(buf, (size_t)cap, ui_trf("pad %s"), acc_pad_control(kind, index, name, (int)sizeof name));
    return buf;
}

void port_bind_words(int button, char *out, int cap)
{
    char key[48] = "", pad[48] = "";
    int slot, kind, index;

    for (slot = 0; slot < EIDOS_BIND_SLOTS && key[0] == '\0'; slot++) {
        int sc = eidos_settings_get_key(button, slot);

        if (sc != 0) {
            (void)eidos_scancode_name(sc, key, sizeof key);
        }
    }
    for (slot = 0; slot < EIDOS_BIND_SLOTS && pad[0] == '\0'; slot++) {
        if (eidos_settings_get_pad(button, slot, &kind, &index) == 0 && kind >= 0) {
            (void)pad_words(kind, index, pad, (int)sizeof pad);
        }
    }
    if (pad[0] == '\0' && eidos_settings_button(button)->mask == EIDOS_PAD_SPEECH && eidos_settings_speech_trigger()) {
        (void)pad_words(EIDOS_PADBIND_AXIS_POS, ACC_LEFT_TRIGGER, pad, (int)sizeof pad);
    }
    if (key[0] != '\0' && pad[0] != '\0') {
        snprintf(out, (size_t)cap, ui_trf("key %s, or %s"), key, pad);
    } else if (key[0] != '\0') {
        snprintf(out, (size_t)cap, ui_trf("key %s"), key);
    } else {
        snprintf(out, (size_t)cap, "%s", pad[0] != '\0' ? pad : ui_tr("None"));
    }
}

const char *port_key_for(u32 mask, char *out, int cap)
{
    return acc_key_name(mask, out, cap);
}

void port_spell(const char *code, int phonetic, char *out, int cap)
{
    static const char *const word[26] = {
        "Alfa", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot", "Golf", "Hotel", "India", "Juliett", "Kilo", "Lima",
        "Mike", "November", "Oscar", "Papa", "Quebec", "Romeo", "Sierra", "Tango", "Uniform", "Victor", "Whiskey",
        "X-ray", "Yankee", "Zulu",
    };
    int at = 0;

    out[0] = '\0';
    for (; *code != '\0' && at < cap - 1; code++) {
        const char *sep = at > 0 ? ", " : "";
        int up = *code >= 'a' && *code <= 'z' ? *code - 32 : *code;

        if (phonetic && up >= 'A' && up <= 'Z') {
            at += snprintf(out + at, (size_t)(cap - at), "%s%s", sep, word[up - 'A']);
        } else {
            at += snprintf(out + at, (size_t)(cap - at), "%s%c", sep, *code);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Outside the game's frames                                           */
/* ------------------------------------------------------------------ */

void acc_port_notice(const char *line)
{
    static u32 said;
    const u32 h = line != NULL && line[0] != '\0' ? port_hash(PORT_HASH0, line) : 0;

    if (h != said) {
        said = h;
        acc_say(ACC_QUEUE, line);
    }
}

/* ------------------------------------------------------------------ */
/* The group                                                           */
/* ------------------------------------------------------------------ */

static void tick(void)
{
    acc_port_notice("");        /* the game runs: the next hold is told again */
    port_title_tick();
    port_online_tick();
    port_notices_tick();
}

static int key(int sc, unsigned mods)
{
    extern int g_ui_tracker_want;       /* engine/ui/field/field.c */

    (void)mods;
    if (sc != SC_F9 && sc != SC_F10) {
        return 0;
    }
    if (sc == SC_F10) {
        /* the Tracker has only a mouse button on the field's bar */
        if (bw_mod_tracker_text()[0] != '\0') {
            g_ui_tracker_want = 1;
        } else {
            acc_say(ACC_NOW, ui_tr("No tracker in this game"));
        }
    } else {
        port_notices_status();
    }
    return 1;
}

static const char *help(void)
{
    static char out[700];

    snprintf(out, sizeof out, "%s %s%s", ui_tr("F9: game speed, multiplayer and mod status. F10: a mod's Tracker."),
             port_title_help(), port_settings_help());
    return out;
}

static const AccScreen *const k_screens[] = {
    &port_screen_online, &port_screen_settings, &port_screen_mods, &port_screen_saves, &port_screen_dialog,
    &port_screen_tracker, NULL
};

const AccGroup acc_group_port = { "port", k_screens, tick, key, help, NULL };

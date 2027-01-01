/*
 * tests/ui_page_samples_name.c -- the name entry of ui_page_samples.c.
 */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "item_show.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is named, and what the cursor is on */
enum { TEPIG, PLAYER, GIRL, BOX, RIVAL, LOWER, OTHERS, QWERTY, SHIFTED, PORT, FULL, DONE, NOTHING, ON_TAB, ON_BUTTON, ON_EMPTY, REFUSED, WIDE, GERMAN, READY, READY_QWERTY };

static UiNamePage g_m;

/* The game's field: thirteen letters a row, a star for an empty place. */
static const char *const k_field[4][5] = {
    { "ABCDEFGHIJ*,.", "KLMNOPQRST*'-", "UVWXYZ*****MF", "*************", "0123456789***" },
    { "abcdefghij*,.", "klmnopqrst*'-", "uvwxyz*****MF", "*************", "0123456789***" },
    { ",.:;!?*MF****", "\"'()*********", "~@#%+-*/=&***", "*************", "0123456789***" },
    { "qwertyuiop", "asdfghjkl'", "zxcvbnm,.-", NULL, NULL },
};

static void keys(UiNamePage *m)
{
    const int qwerty = m->tab == 3;
    int x, y;

    m->rows = qwerty ? 3 : 5;
    m->cols = qwerty ? 21 : 26;
    for (y = 0; y < m->rows; y++) {
        for (x = 0; k_field[m->tab][y][x] != '\0'; x++) {
            const char ch = k_field[m->tab][y][x];
            UiNameKey *k = &m->key[m->n_key];

            if (ch == '*') {
                continue;
            }
            snprintf(k->word, sizeof k->word, "%c", m->shift && ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
            if ((ch == 'M' || ch == 'F') && !qwerty && y != 1 && x >= 7) {
                snprintf(k->word, sizeof k->word, "%s", ch == 'M' ? "\xE2\x99\x82" : "\xE2\x99\x80");
            }
            k->col = qwerty ? 2 * x + y : 2 * x;
            k->row = y;
            m->n_key++;
        }
    }
}

static void word(UiNamePage *m, const char *t)
{
    for (m->n = 0; t[m->n] != '\0'; m->n++) {
        m->letter[m->n][0] = t[m->n];
        m->letter[m->n][1] = '\0';
    }
    m->at = m->n;
}

static void who(UiNamePage *m, int species, const char *name, int gender)
{
    m->mon.species = species;
    m->mon.name = name;
    m->mon.gender = gender;
    m->mon.icon = ui_mon_icon((u16)species, 0, gender, 0);
}

int sample_name(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const tab[2][4] = { { "UPPER", "lower", "Others", "qwerty" }, { "GROSS", "klein", "Sonstige", "qwerty" } };
    static const char *const button[2][UI_NAME_BUTTONS] = { { "BACK", "Shift", "SPACE", "DELETE", "OK" }, { "ZUR\xC3\x9C" "CK", "Umschalt", "LEERZEICHEN", "L\xC3\x96SCHEN", "OK" } };
    static const char *const key[5] = { "A", "B", "START", "SELECT", "Arrows" }, *const what[5] = { "Type", "Delete", "OK", "Page", "Move" };
    static const char *const ready[UI_NAME_READY] = { "Hello!", "Thanks!", "MWMWMWMW" };
    UiNamePage *m = &g_m;
    int i, n = 0;

    if (t->name == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = own == TEPIG || own >= LOWER ? "NICKNAME" : own == BOX ? "BOX NAME" : own == RIVAL ? "NAME" : "YOUR NAME";
    m->top.clock = "20:55";
    m->top.colon = 1;
    m->top.right = "";
    m->mon.name = "";
    m->mon.gender = 2;
    m->mon.status = UI_NO_VALUE;
    m->cur = m->cur_col = m->cur_tab = m->hot = -1;
    m->max = 10;
    m->n_tab = 4;
    m->kind = UI_NAME_POKEMON;
    switch (own) {
    case PLAYER: case GIRL:
        m->kind = UI_NAME_PLAYER;
        m->girl = own == GIRL;
        m->question = "Your name?";
        m->max = 7;
        m->tab = 1;
        word(m, own == GIRL ? "Ros" : "Nat");
        break;
    case BOX:
        m->kind = UI_NAME_BOX;
        m->question = "Box name?";
        m->max = 8;
        word(m, "FIRE TE");
        break;
    case RIVAL:
        m->kind = UI_NAME_RIVAL;
        m->question = "Your rival's name?";
        m->max = 7;
        m->tab = 1;
        word(m, "Hug");
        break;
    case PORT:
        m->kind = UI_NAME_PORT;
        m->top.title = "NAME";
        m->question = "Your name in online games";
        m->max = 12;
        m->tab = 3;
        word(m, "Player");
        break;
    case QWERTY: case SHIFTED:
        who(m, 533, "Gurdurr", 0);
        m->question = "Gurdurr's nickname?";
        m->tab = 3;
        m->shift = own == SHIFTED;
        word(m, "Girder");
        break;
    case FULL: case DONE:
        who(m, 547, "Whimsicott", 1);
        m->question = own == DONE ? "WINTERMOON was transferred to BOX 1\nin Amanita's PC!" : "Whimsicott's nickname?";
        m->done = own == DONE;
        m->full = 1;
        word(m, "WINTERMOON");
        break;
    case NOTHING:
        who(m, 635, "Hydreigon", 1);
        m->question = "Hydreigon's nickname?";
        break;
    case READY: case READY_QWERTY:
        m->kind = UI_NAME_WORDS;
        m->top.title = "NAME";
        m->question = "What's your message to passersby?";
        m->max = 8;
        m->tab = own == READY ? 0 : 3;
        word(m, "Hel");
        m->n_ready = UI_NAME_READY;
        for (i = 0; i < m->n_ready; i++) {
            m->ready[i].label = ready[i];
            m->ready[i].shown = 1;
            m->ready[i].lit = 0;        /* (the cursor is on a key) */
            m->ready[i].off = ready[i][0] == '\0';
        }
        break;
    case REFUSED:
        who(m, 498, "Tepig", 0);
        m->question = "You can't use that name.\nPlease enter another one, up to ten letters.";
        word(m, "Emb");
        break;
    case WIDE:
        who(m, 593, "Jellicent", 1);
        m->question = "Jellicent's nickname?";
        word(m, "MWMWMWMWM");
        break;
    case GERMAN:
        who(m, 556, "Maracactus", 1);
        m->question = "Welchen Spitznamen soll\nMaracactus bekommen?";
        word(m, "K");
        break;
    default:
        who(m, 498, "Tepig", 0);
        m->question = "Tepig's nickname?";
        m->tab = own == LOWER ? 1 : own == OTHERS ? 2 : 0;
        word(m, "Emb");
        break;
    }
    for (i = 0; i < m->n_tab; i++) {
        m->tabs[i].label = tab[own == GERMAN][i];
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        m->button[i].label = button[own == GERMAN][i];
        m->button[i].shown = !m->done && (i == UI_NAME_BACK ? own == PORT : i != UI_NAME_SHIFT || m->tab == 3);
    }
    if (!m->done) {
        keys(m);
        if (own == ON_TAB) {
            m->cur_tab = cur % 4;
            m->cur_row = 5;
        } else if (own == ON_BUTTON) {
            m->button[UI_NAME_BACK + 2 + cur % 3].lit = 1;
        } else if (own == ON_EMPTY) {
            m->cur_col = 2 * (cur % 13);
            m->cur_row = 3;
        } else {
            m->cur = cur % m->n_key;
            m->cur_col = m->key[m->cur].col;
            m->cur_row = m->key[m->cur].row;
        }
    }
    m->hints.right = "";
    m->hints.n = m->done ? 1 : 5;
    for (i = 0; i < m->hints.n; i++) {
        m->hints.hint[i].key = key[i];
        m->hints.hint[i].what = m->done ? "Next" : what[i];
    }
    if (m->n_ready > 0) {
        m->hints.hint[m->hints.n].key = "X";
        m->hints.hint[m->hints.n++].what = own == READY ? "Message" : "Nachricht";
    }
    t->name(c, m);
    for (i = 0; i < m->n_key; i++) {
        n = sample_spot(s, n, "key", i, &m->key[i].spot);
    }
    for (i = 0; i < m->n_tab && !m->done; i++) {
        n = sample_spot(s, n, "tab", i, &m->tabs[i].spot);
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        if (m->button[i].shown) {
            n = sample_spot(s, n, "button", i, &m->button[i].spot);
        }
    }
    for (i = 0; i < m->n_ready; i++) {
        n = sample_spot(s, n, "ready", i, &m->ready[i].spot);
    }
    return sample_hints(s, n, &m->hints);
}

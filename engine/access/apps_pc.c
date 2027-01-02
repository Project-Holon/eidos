/*
 * engine/access/apps_pc.c -- the PC boxes (engine/ui/recipe_pc.c, pc_box.c).
 *
 * The screen is eidos's own, so its state is asked of it (pc_ui_now) and the
 * Pokemon of the box program.  A focus says who is there and where; with
 * something in the hand it adds what putting it down would do, the game's
 * refusal included, before the player presses.  Every change ends in the
 * screen's own message, which waits its turn.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_mon.h"
#include "spoken.h"
#include "game_text.h"
#include "pc_box.h"
#include "ui_lang.h"

extern u32 POKE_TOOL_GetPartyValue(void *partyMon, u32 paramId, uintptr_t arg) __attribute__((weak));
#include "../ui/core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

#define BANK_BOX    9           /* a/0/0/2: the box names, the menu's words */
#define BANK_PROMPT 10
#define B9_BOX1     6
#define B9_MARKING  76
#define B9_CANCEL   34
#define B10_TITLE0  37          /* DEPOSIT, WITHDRAW, ... by the mode       */
#define B10_JUMP    8
#define B10_PLACE   17
#define P_HP        0xA0u
#define P_MAXHP     0xA1u
#define P_MARKS     0x0Bu

static PcUiNow g_was;
static int g_was_marks;
static char g_carried[64];      /* what the hand held last */
static int g_closed;            /* frames until the place is said again after a menu */
static int g_last_msg;          /* frames since the last message */

static void box_name(int box, char *out, int cap)
{
    u16 u[24];

    out[0] = '\0';
    if (pcbox_box_name(box, u, 24)) {
        (void)ui_utf8(u, 20, out, cap, 0);
    }
    if (out[0] == '\0') {
        snprintf(out, (size_t)cap, "%s", ui_game_line(2, BANK_BOX, (u32)(B9_BOX1 + box)));
    }
}

static void box_part(AccLine *l, int box)
{
    char name[64];

    box_name(box, name, (int)sizeof name);
    acc_part(l, "%s", name);
    acc_part(l, ui_trf("%d of 30 Pokemon"), pcbox_box_count(box));
}

static void slot_part(AccLine *l, const PcUiNow *n, int slot, int more)
{
    const int party = slot >= PCB_SLOT_PARTY0;
    void *m = pcbox_mon(slot, n->box);

    if (n->hand == slot && !n->hand_item && (party || n->hand_box == n->box)) {
        acc_part(l, ui_trf("the place %s came from"), n->hand_name);
    } else if (m == NULL) {
        acc_part(l, "%s", ui_tr("empty"));
    } else {
        app_mon_line(l, m, more);
        if (party && POKE_TOOL_GetPartyValue != NULL && pcbox_party_mon(slot) != NULL) {
            acc_part(l, ui_trf("%d of %d HP"), (int)POKE_TOOL_GetPartyValue(pcbox_party_mon(slot), P_HP, 0),
                     (int)POKE_TOOL_GetPartyValue(pcbox_party_mon(slot), P_MAXHP, 0));
        }
    }
    if (pc_ui_missed(slot, n->box)) {
        acc_part(l, "%s", ui_tr("not in the filter"));
    }
    if (party) {
        acc_part(l, n->mode == PCB_MODE_BATTLE_BOX ? ui_trf("Battle Box %d") : ui_trf("party %d"), slot - PCB_SLOT_PARTY0 + 1);
    } else {
        acc_part(l, ui_trf("row %d column %d"), slot / 6 + 1, slot % 6 + 1);
    }
}

static void focus_part(AccLine *l, const PcUiNow *n, int more)
{
    const int f = n->focus;
    char name[64];

    if (f >= 0 && f < PCB_SLOT_COUNT) {
        slot_part(l, n, f, more);
    } else if (f == PC_UI_BOX_PREV || f == PC_UI_BOX_NEXT) {
        const int boxes = n->boxes > 0 ? n->boxes : 24;

        box_name((n->box + (f == PC_UI_BOX_PREV ? boxes - 1 : 1)) % boxes, name, (int)sizeof name);
        acc_part(l, "%s", f == PC_UI_BOX_PREV ? ui_tr("Previous box") : ui_tr("Next box"));
        acc_part(l, "%s", name);
    } else if (f == PC_UI_BOX_NAME) {
        box_part(l, n->box);
        acc_part(l, "%s", ui_tr("box menu"));
    } else if (f >= PC_UI_BUTTON0 && f < PC_UI_BUTTON0 + 4) {
        void *m = n->sel >= 0 && n->sel < PCB_SLOT_COUNT ? pcbox_mon(n->sel, n->box) : NULL;

        acc_part(l, "%s", n->button);
        if (!n->button_on) {
            acc_part(l, "%s", ui_tr("not available"));
        }
        if (m != NULL) {
            AccLine who;

            acc_line_start(&who);
            app_mon_line(&who, m, 0);
            acc_part(l, ui_trf("for %s"), who.s);
        }
    } else if (f >= PC_UI_STRIP0 && f < PC_UI_STRIP0 + 24) {
        acc_part(l, "%s", ui_tr("Go to box"));
        box_part(l, f - PC_UI_STRIP0);
        if (f - PC_UI_STRIP0 == n->box) {
            acc_part(l, "%s", ui_tr("open now"));
        }
    }
    /* what the hand would do there; over an empty place only a refusal */
    if (n->hand >= 0 && n->carry[0] != '\0' && f >= 0 && f < PCB_SLOT_COUNT && f != n->hand
        && (n->carry_bad || pcbox_mon(f, n->box) != NULL)) {
        acc_part(l, "%s", n->carry);
    }
}

static void found_part(AccLine *l, const PcUiNow *n)
{
    if (n->found >= 0) {
        acc_part(l, ui_trf("%d found"), n->found);
    }
}

/* The filter's page and its lists: a condition and its value, a choice and what it does. */
static void filter_part(AccLine *l, const PcUiNow *n, int whole)
{
    if (whole) {
        acc_part(l, "%s", n->list_title);
    }
    if (n->list_marks == 0) {
        acc_part(l, "%s", strcmp(n->list_label, "-") == 0 ? ui_tr("none") : n->list_label);
    } else {
        int i;

        if (n->open == PC_UI_OPEN_FILTER) {
            acc_part(l, "%s", n->list_label);
        }
        for (i = 0; i < 6; i++) {
            if ((n->list_marks >> i) & 1) {
                acc_part(l, "%s", app_mark_name(i));
            }
        }
    }
    if (n->list_value[0] != '\0') {
        acc_part(l, "%s", strcmp(n->list_value, "-") == 0 ? ui_tr("none") : n->list_value);
    }
    if (n->list_marked) {
        acc_part(l, "%s", ui_tr("on"));
    }
    if (!n->list_enabled) {
        acc_part(l, "%s", ui_tr("not available"));
    }
    acc_position(l, n->cur + 1, n->list_n);
}

static void open_part(AccLine *l, const PcUiNow *n, int whole)
{
    if (n->open == PC_UI_OPEN_FILTER || n->open == PC_UI_OPEN_CHOICE) {
        filter_part(l, n, whole);
        return;
    }
    if (n->open == PC_UI_OPEN_BOXES) {
        if (whole) {
            acc_part(l, "%s", ui_game_line(2, BANK_PROMPT, n->boxes_place ? B10_PLACE : B10_JUMP));
        }
        box_part(l, n->cur);
        if (n->boxes_place && n->carry_bad) {
            acc_part(l, "%s", n->carry);
        }
        acc_position(l, n->cur + 1, n->boxes);
    } else if (n->open == PC_UI_OPEN_LIST) {
        if (whole) {
            acc_part(l, "%s", n->list_title);
        }
        acc_part(l, "%s", n->list_label);
        if (n->list_marked) {
            acc_part(l, "%s", ui_tr("in use"));
        }
        if (!n->list_enabled) {
            acc_part(l, "%s", ui_tr("not available"));
        }
        acc_position(l, n->cur + 1, n->list_n);
    } else if (n->open == PC_UI_OPEN_MARKS) {
        const int bits = (int)pcbox_mon_value(n->list_slot, n->list_box, P_MARKS);

        if (whole) {
            acc_part(l, "%s", ui_game_line(2, BANK_BOX, B9_MARKING));
        }
        if (n->cur < 6) {
            acc_part(l, "%s", app_mark_name(n->cur));
            acc_part(l, "%s", (bits >> n->cur) & 1 ? ui_tr("on") : ui_tr("off"));
        } else {
            acc_part(l, "%s", ui_game_line(2, BANK_BOX, B9_CANCEL));
        }
        acc_position(l, n->cur + 1, 7);
    }
}

static int pc_match(void)
{
    PcUiNow n;

    return pc_ui_now(&n);
}

static void pc_poll(int entering)
{
    PcUiNow n;
    AccLine l;
    int marks = 0, said = 0;

    if (!pc_ui_now(&n)) {
        return;
    }
    if (n.open == PC_UI_OPEN_MARKS) {
        marks = (int)pcbox_mon_value(n.list_slot, n.list_box, P_MARKS);
    }
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("POKEMON STORAGE"));
        if (n.mode >= 0 && n.mode <= 5) {
            acc_part(&l, "%s", ui_game_line(2, BANK_PROMPT, (u32)(B10_TITLE0 + n.mode)));
        }
        if (n.hand >= 0) {
            acc_part(&l, ui_trf("Carrying %s."), n.hand_item ? n.hand_item_name : n.hand_name);
        }
        if (n.open == PC_UI_OPEN_NONE) {
            box_part(&l, n.box);
            focus_part(&l, &n, 0);
        } else {
            open_part(&l, &n, 1);
        }
    } else if (n.open != g_was.open && n.open != PC_UI_OPEN_NONE) {
        open_part(&l, &n, 1);
    } else if (n.open != PC_UI_OPEN_NONE) {
        if (n.open == PC_UI_OPEN_CHOICE && n.list_title != g_was.list_title) {
            open_part(&l, &n, 1);           /* the names under a letter */
        } else if (n.open == PC_UI_OPEN_LIST && (n.list_slot != g_was.list_slot || n.list_n != g_was.list_n)) {
            open_part(&l, &n, 1);           /* one menu opened another */
        } else if (n.cur != g_was.cur || marks != g_was_marks || n.list_marked != g_was.list_marked) {
            open_part(&l, &n, 0);
        }
    } else if (n.hand >= 0 && g_was.hand < 0) {
        acc_part(&l, ui_trf("Carrying %s."), n.hand_item ? n.hand_item_name : n.hand_name);
    } else if (n.box != g_was.box) {
        box_part(&l, n.box);
        if (n.filter) {
            acc_part(&l, ui_trf("%d found"), pc_ui_box_found(n.box));
        }
        focus_part(&l, &n, 0);
    } else if (n.focus != g_was.focus) {
        focus_part(&l, &n, 0);
    } else if (g_was.open != PC_UI_OPEN_NONE) {
        g_closed = 8;           /* a menu closed: its message, or where the player is again */
    } else if (n.hand < 0 && g_was.hand >= 0 && n.messages == g_was.messages) {
        acc_part(&l, ui_trf("%s is put back."), g_carried);
    }
    if (!entering && n.filter != g_was.filter) {
        acc_part(&l, "%s", n.filter ? ui_tr("Filter on") : ui_tr("Filter off"));
        if (n.filter) {
            found_part(&l, &n);
        }
    } else if (!entering && n.found != g_was.found && n.open >= PC_UI_OPEN_FILTER) {
        found_part(&l, &n);
    }
    if (l.n > 0 || n.messages != g_was.messages) {
        g_closed = 0;
    } else if (g_closed > 0 && --g_closed == 0) {
        focus_part(&l, &n, 0);
    }
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
        said = 1;
    }
    g_last_msg += g_last_msg < 1000;
    if (n.messages != g_was.messages && !entering) {
        /* ("X was released." "Bye-bye, X!": the second waits for the first) */
        acc_say(said || g_last_msg < 150 ? ACC_QUEUE : ACC_NOW, n.message);
        g_last_msg = 0;
    }
    if (n.hand >= 0) {
        snprintf(g_carried, sizeof g_carried, "%s", n.hand_item ? n.hand_item_name : n.hand_name);
    }
    g_was = n;
    g_was_marks = marks;
}

/* The panel on the right, then the box. */
static void pc_lines(void)
{
    PcUiNow n;
    AccLine *l = acc_lines_each();

    if (!pc_ui_now(&n) || n.open == PC_UI_OPEN_MARKS) {
        return;
    }
    if (n.open == PC_UI_OPEN_FILTER || n.open == PC_UI_OPEN_CHOICE) {
        filter_part(l, &n, 0);
        found_part(l, &n);
        return;
    }
    if (n.open == PC_UI_OPEN_LIST) {
        acc_part(l, "%s", n.list_label);
        if (n.list_slot >= 0 && n.list_box == n.box) {
            slot_part(l, &n, n.list_slot, 1);
        }
        return;
    }
    if (n.open == PC_UI_OPEN_BOXES) {
        box_part(l, n.cur);
        return;
    }
    if (n.hand >= 0) {
        acc_part(l, ui_trf("Carrying %s."), n.hand_item ? n.hand_item_name : n.hand_name);
    }
    focus_part(l, &n, 1);
    box_part(l, n.box);
}

const AccScreen app_screen_pc = { "pc", pc_match, pc_poll, NULL, pc_lines };

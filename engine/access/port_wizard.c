/*
 * engine/access/port_wizard.c -- the first-run setup window
 * (engine/platform/wizard.c): each screen once, the button that has the
 * focus, the progress by tens, a refusal.
 */
#include <stdio.h>
#include <string.h>

#include "acc_port.h"
#include "ui_lang.h"
#include "wizard.h"

void acc_wizard_seen(const EidosWizardView *v)
{
    static int screen = -1, focus, tens;
    static u32 note, life;
    const int fresh = v->screen != screen || life != acc_life(), pct = v->progress / 10;
    const u32 nh = port_hash(PORT_HASH0, v->note);

    life = acc_life();                  /* turned on again: the screen from its start */
    if (fresh) {
        char body[1024];
        int i;

        snprintf(body, sizeof body, "%s", v->body);
        for (i = 0; body[i] != '\0'; i++) {
            if (body[i] == '>') {
                body[i] = ' ';          /* a path's mark, not a letter */
            }
        }
        acc_sayf(ACC_NOW, "%s%s. %s", screen < 0 ? "eidos first-run setup. " : "", v->heading, body);
        screen = v->screen;
        focus = -1;
        tens = 0;
        note = port_hash(PORT_HASH0, "");
    }
    if (nh != note) {
        note = nh;
        acc_say(ACC_NOW, v->note);
    }
    if (v->focus != focus && v->focus >= 0 && v->focus < v->nbuttons) {
        AccLine l;

        focus = v->focus;
        acc_line_start(&l);
        acc_part(&l, "%s", v->button[focus].label);
        acc_part(&l, "%s", ui_tr("button"));
        acc_position(&l, focus + 1, v->nbuttons);
        acc_line_say(&l, fresh ? ACC_QUEUE : ACC_NOW);
    }
    if ((v->screen == EIDOS_WIZARD_CHECKING || v->screen == EIDOS_WIZARD_WRITING) && pct / 10 != tens) {
        tens = pct / 10;
        acc_sayf(ACC_QUEUE, "%d%%", tens * 10);
    }
}

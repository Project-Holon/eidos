/*
 * engine/access/apps_starter.c -- the choice of the first Pokemon (overlay
 * 223, src/game/ov223/psel.c; engine/ui/recipe_starter.c).
 *
 * The game's own messages ("Choose a Pokemon.", the question) are typed and
 * so are said by message.c.  Here: the ball the cursor is on, with the
 * caption the DS's upper screen shows, and YES and NO.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_mon.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "kit.h"
#include "ui_lang.h"

/* PSEL_Main's states. */
#define PSEL_ST_PROMPT 4          /* the closed gift box under a prompt */
#define PSEL_ST_CHOICE 9          /* PSEL_GRAPHIC_Main */

/* PselWork (ov223/psel_types.h) */
#define PW_TOUCH    0x08u       /* fadeSpeed: 1 while no key was pressed yet: no cursor */
#define PW_SUBSTATE 0x0Cu
#define PW_SELECTED 0x228u      /* 0 to 2, 4 none */
#define PW_MSGBANK  0x234u
#define PW_TASKMENU 0x264u
#define MSG_YES     22

extern void *bw_dsref_ov223_d_021BC710 __attribute__((weak));   /* the three species */
extern u8 APP_TASKMENU_GetCursorPos(const void *menu) __attribute__((weak));

static int g_ball, g_answer, g_wait;

/* The choice's work and its step; PSEL_Main's state 9 runs the choice, 4 the
 * closed gift box. */
static const u8 *starter_work(int *outer)
{
    const void *proc = ui_game_proc();

    if (proc == NULL || rds32(proc, PROC_OVERLAY) != 223 || rd32(proc, PROC_SEQ) < PROC_SEQ_MAIN) {
        return NULL;
    }
    *outer = (int)rd32(proc, PROC_SUBSEQ);
    return (const u8 *)rdp(proc, PROC_WORK);
}

static int starter_match(void)
{
    int outer;

    return starter_work(&outer) != NULL;
}

int app_starter_owns_choice(const void *menu)
{
    int outer;
    const u8 *w = starter_work(&outer);

    /* The game leaves this pointer in the work after closing the task.
     * Ignore the generic reader's recent capture during the return animation. */
    return w != NULL && outer == PSEL_ST_CHOICE && menu != NULL && rdp(w, PW_TASKMENU) == menu;
}

static void ball_part(AccLine *l, const u8 *w, int ball)
{
    char caption[160], types[96];
    int species, t1, t2;

    if (&bw_dsref_ov223_d_021BC710 == NULL || bw_dsref_ov223_d_021BC710 == NULL) {
        acc_part(l, ui_trf("ball %d of 3"), ball + 1);
        return;
    }
    species = (int)rd16(bw_dsref_ov223_d_021BC710, 2u * (u32)ball);
    acc_part(l, "%s", app_species(species));
    /* "The Fire-type Pokemon": the caption's line without the name */
    if (ui_starter_type_line(w, ball, caption, (int)sizeof caption) > 0) {
        acc_part(l, "%s", caption);
    } else {
        ui_species_types(species, &t1, &t2);
        app_types(t1, t2, types, (int)sizeof types);
        acc_part(l, "%s", types);
    }
    acc_part(l, ui_trf("ball %d of 3"), ball + 1);
}

static int starter_ball(const u8 *w, int sub)
{
    const u32 ball = rd32(w, PW_SELECTED);

    return ball <= 2 && (sub != 4 || rd32(w, PW_TOUCH) == 0u) ? (int)ball : -1;
}

static int starter_answer(const u8 *w, int sub)
{
    const void *menu = sub == 11 ? rdp(w, PW_TASKMENU) : NULL;
    const int cursor = menu != NULL && APP_TASKMENU_GetCursorPos != NULL ? APP_TASKMENU_GetCursorPos(menu) : -1;

    return cursor >= 0 && cursor <= 1 ? cursor : -1;
}

static int answer_part(AccLine *l, const u8 *w, int answer)
{
    char label[32];

    if (ui_open_bank_text(rdp(w, PW_MSGBANK), MSG_YES + (u32)answer, label, (int)sizeof label, 0) <= 0) {
        return 0;
    }
    acc_part(l, "%s", label);
    acc_position(l, answer + 1, 2);
    return 1;
}

static void starter_poll(int entering)
{
    int outer = -1, sub, ball, answer = -1;
    const u8 *w = starter_work(&outer);
    AccLine l;

    if (w == NULL) {
        return;
    }
    sub = (int)rd32(w, PW_SUBSTATE);
    acc_line_start(&l);
    if (PSEL_ST_PROMPT >= 0 && outer == PSEL_ST_PROMPT && sub == 4) {
        /* the closed gift box, under the game's own prompt */
        if (entering || !g_wait) {
            /* the professor's letter on the lid (PSEL_ClearWin2: bank 430,
             * line 12), printed at once, so message.c does not hear it */
            AccLine l;

            acc_line_start(&l);
            acc_part(&l, "%s", ui_game_line(3, 430, 12));
            acc_part(&l, "%s", acc_keys(ui_tr("Press {A} to open the gift box.")));
            acc_line_say(&l, entering ? ACC_NOW : ACC_QUEUE);
        }
        g_wait = 1;
        return;
    }
    g_wait = 0;
    if (outer != PSEL_ST_CHOICE || sub < 4 || sub > 11) {
        g_ball = g_answer = -1;
        return;
    }
    ball = starter_ball(w, sub);
    if (sub == 4 && ball < 0 && (entering || g_ball != -2)) {
        g_ball = -2;
        acc_say(ACC_QUEUE, acc_keys(ui_tr("Three Poke Balls. {LEFT} and {RIGHT} choose one, {A} picks it.")));
        return;
    }
    answer = starter_answer(w, sub);
    if (ball >= 0 && sub != 11 && (entering || ball != g_ball)) {
        ball_part(&l, w, ball);
        acc_line_say(&l, ACC_NOW);
    }
    if (ball >= 0) {
        g_ball = ball;
    }
    if (answer >= 0 && (entering || answer != g_answer)) {
        /* after the question, which is being said */
        acc_line_start(&l);
        if (entering && ball >= 0) {
            ball_part(&l, w, ball);
        }
        if (!answer_part(&l, w, answer)) {
            return;
        }
        acc_line_say(&l, entering || g_answer < 0 ? ACC_QUEUE : ACC_NOW);
    }
    g_answer = answer;
}

static void starter_leave(void)
{
    g_ball = g_answer = -1;
    g_wait = 0;
}

static void starter_lines(void)
{
    int outer, sub, answer, ball;
    const u8 *w = starter_work(&outer);

    if (w == NULL || outer != PSEL_ST_CHOICE || (sub = (int)rd32(w, PW_SUBSTATE)) < 4 || sub > 11) {
        return;
    }
    answer = starter_answer(w, sub);
    if (sub == 11) {
        if (answer >= 0) {
            AccLine line;

            acc_line_start(&line);
            if (answer_part(&line, w, answer)) {
                acc_lines_add("%s", line.s);
            }
        }
    } else if ((ball = starter_ball(w, sub)) >= 0) {
        ball_part(acc_lines_each(), w, ball);
    }
}

const AccScreen app_screen_starter = { "starter", starter_match, starter_poll, starter_leave, starter_lines };

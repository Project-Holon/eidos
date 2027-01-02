/*
 * engine/access/acc_port.h -- what the port*.c files share: the screens and
 * notices eidos adds to the game (docs/accessibility.md, "What eidos adds").
 */
#ifndef EIDOS_ACCESS_PORT_H
#define EIDOS_ACCESS_PORT_H

#include "access.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- shared by the port*.c files ----------------------------------- */

extern const AccScreen port_screen_settings;    /* port_settings.c */
extern const AccScreen port_screen_mods;        /* port_title.c    */
extern const AccScreen port_screen_saves;
extern const AccScreen port_screen_dialog;      /* the other version, a newer eidos */
extern const AccScreen port_screen_online;      /* port_online.c   */
extern const AccScreen port_screen_tracker;     /* port_notices.c  */

void port_notices_tick(void);
void port_title_tick(void);
void port_online_tick(void);
/* The keys of the title menu's three windows, "" elsewhere. */
const char *port_title_help(void);
const char *port_settings_help(void);
/* The game speed, the session, the run-status panel, the Tracker's totals: F9. */
void port_notices_status(void);
int  port_online_status(AccLine *l, int whole);

/* The controls of the DS button `button` (eidos_settings_button's index) in
 * words: "key X, or pad Circle"; "None". */
void port_bind_words(int button, char *out, int cap);
/* The key, or on a gamepad the control, of a button by its mask (EIDOS_PAD_*). */
const char *port_key_for(u32 mask, char *out, int cap);
/* A code letter by letter: "7, K, M"; phonetic: "7, Kilo, Mike". */
void port_spell(const char *code, int phonetic, char *out, int cap);
u32  port_hash(u32 h, const char *s);
#define PORT_HASH0 2166136261u
/* A sentence as one piece of a line: without its last full stop. */
void port_text(AccLine *l, const char *s);
/* The settings screen's own question (sui_question_up): `whole` its text and
 * its keys too, else only the answer chosen now. */
void port_say_question(int whole);

#ifdef __cplusplus
}
#endif
#endif

/*
 * engine/access/hooks.h -- the one door between the program and the speech:
 * what the interface, the window, the sound and the wraps round the game's
 * functions tell it (engine/ui/kit.h includes this).
 *
 * No other file calls engine/access, and none calls it but through the three
 * macros below (tools/access_wall.py holds both).  They ask whether speech is
 * on before anything else is done, the arguments included, so with speech off
 * a hook costs that question.  None changes what is drawn, heard or played.
 *
 * Every hook is weak: engine/access is linked into the game's own program
 * (eidos_boot) and nowhere else, so the viewer and the tests run the same
 * with nobody listening.
 */
#ifndef EIDOS_ACCESS_HOOKS_H
#define EIDOS_ACCESS_HOOKS_H

#include <stddef.h>
#include <stdint.h>

/* (The files that define them see them strong, ACC_HOOKS_HERE from CMakeLists.txt: a weak definition is not found by a weak
 * reference in a 32-bit Windows program, and every hook would stay empty there.) */
#if defined(ACC_HOOKS_HERE)
#define ACC_HOOK_WEAK
#elif defined(__GNUC__) || defined(__clang__)
#define ACC_HOOK_WEAK __attribute__((weak))
#else
#define ACC_HOOK_WEAK
#endif

#define ACC_ASK(fn)         ((fn) != NULL && (fn)())
#define ACC_HOOK(fn, ...)   do { if (ACC_ASK(acc_on) && (fn) != NULL) { (fn)(__VA_ARGS__); } } while (0)
/* The few that run with speech off too, and ask themselves: how it is turned
 * on, and how what it held is let go. */
#define ACC_ALWAYS(fn, ...) do { if ((fn) != NULL) { (fn)(__VA_ARGS__); } } while (0)

#ifdef __cplusplus
extern "C" {
#endif

/* ---- questions (speech.c) ------------------------------------------- */

/* Speech is on. */
extern int acc_on(void) ACC_HOOK_WEAK;
/* The settings show the switch: a speech library is there, and the launcher
 * did not say that there is to be no speech. */
extern int acc_offered(void) ACC_HOOK_WEAK;

/* ---- always (access.c) ---------------------------------------------- */

/* engine/boot/frame.c: once a game frame, after the interface drew. */
extern void acc_frame(void) ACC_HOOK_WEAK;
/* A key of the PC's keyboard went down, an SDL scancode and ACC_MOD_*. */
#define ACC_MOD_SHIFT 1u
#define ACC_MOD_CTRL  2u
#define ACC_MOD_ALT   4u
extern void acc_key_event(int scancode, unsigned mods) ACC_HOOK_WEAK;

/* ---- the interface -------------------------------------------------- */

/* apps_words.c: a text, a text of the game's from its bitmap, a row of a list
 * and whether it is lit, in canvas pixels; and 1 while what is drawn is no
 * part of the screen (the hint bar). */
extern void acc_drawn_text(int x, int y, const char *utf8) ACC_HOOK_WEAK;
extern void acc_drawn_bmp(int x, int y, const void *bmp) ACC_HOOK_WEAK;
extern void acc_drawn_row(int x, int y, int w, int h, int lit) ACC_HOOK_WEAK;
extern void acc_drawn_quiet(int on) ACC_HOOK_WEAK;
/* port_title.c: a question over the screen and its answers. */
extern void acc_drawn_dialog(const char *msg, const char *const *choices, int n, int cur) ACC_HOOK_WEAK;

/* ---- the program ----------------------------------------------------- */

/* port_settings.c: Settings refused a button for the speech's commands. */
extern void acc_bind_refused(void) ACC_HOOK_WEAK;
/* port_wizard.c: the first-run setup window, each frame. */
struct EidosWizardView;
extern void acc_wizard_seen(const struct EidosWizardView *v) ACC_HOOK_WEAK;
/* port_online.c: each frame multiplayer holds the game, when acc_frame does
 * not run.  port.c: a line shown while the window waits, said when it changes. */
extern void acc_port_held(void) ACC_HOOK_WEAK;
extern void acc_port_notice(const char *line) ACC_HOOK_WEAK;
/* nav_tone.c: the walk's tones over the sound about to be queued, 16-bit stereo. */
extern void acc_tone_mix(int16_t *buf, uint32_t frames) ACC_HOOK_WEAK;

/* ---- the game (heard.c, engine/platform/text_instant.c) -------------- */

/* message.c: the start of a typed text; a text shown whole, a sign's. */
extern void acc_text_started(void *printer, const void *win, const void *strbuf) ACC_HOOK_WEAK;
extern void acc_text_shown(const void *win, const void *strbuf) ACC_HOOK_WEAK;
/* front_choice.c: a list or a yes/no the game ran this frame; NULL: it was
 * answered. */
enum { ACC_CHOICE_LIST, ACC_CHOICE_MENU, ACC_CHOICE_TASK };   /* BmpMenuList, BmpMenu, TaskMenuWork */
extern void acc_choice_seen(int kind, const void *menu) ACC_HOOK_WEAK;
/* apps_show.c: a line of the news board in a gate; the board is gone. */
extern void acc_board_line(const void *strbuf) ACC_HOOK_WEAK;
extern void acc_board_gone(void) ACC_HOOK_WEAK;
/* apps_words.c: a string printed at (x, y) of a bitmap; the bitmap (or a box
 * of it) emptied; one of the game's single buttons (TaskMenuWin) made, and
 * lit by the keys or no longer, by its window. */
extern void acc_print_heard(const void *bmp, int x, int y, const void *strbuf) ACC_HOOK_WEAK;
extern void acc_print_cleared(const void *bmp) ACC_HOOK_WEAK;
extern void acc_print_box_cleared(const void *bmp, int x, int y, int w, int h) ACC_HOOK_WEAK;
extern void acc_button_made(const void *win) ACC_HOOK_WEAK;
extern void acc_button_lit(const void *win, int on) ACC_HOOK_WEAK;
/* apps_touch.c: a bitmap put on the screen as a sprite, and taken off. */
extern void acc_sprite_made(const void *sprite) ACC_HOOK_WEAK;
extern void acc_sprite_gone(const void *sprite) ACC_HOOK_WEAK;
/* apps_show.c: the game wrote into a small window of the field (FieldMsgWin). */
extern void acc_small_window(const void *win) ACC_HOOK_WEAK;
/* apps_touch.c: a text window made. */
extern void acc_window_made(const void *win) ACC_HOOK_WEAK;
/* The same file: the areas a screen looks for the stylus in, this frame. */
extern void acc_touch_areas(const void *table) ACC_HOOK_WEAK;

#ifdef __cplusplus
}
#endif
#endif

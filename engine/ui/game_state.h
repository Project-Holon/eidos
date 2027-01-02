/*
 * engine/ui/game_state.h -- where the game is: its system, and the program
 * ("proc") on top of a proc system's stack.
 *
 * The interface draws a screen when the game runs that screen's program, so
 * each recipe's match function asks here.  The offsets are the game's own
 * structs (src/game: GameSystem, ProcSys, Proc).
 */

#ifndef EIDOS_ENGINE_UI_GAME_STATE_H
#define EIDOS_ENGINE_UI_GAME_STATE_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GameSystem */
#define GAMESYS_PROCSYS     0x08u
#define GAMESYS_EVENT       0x18u
#define GAMESYS_GAMEDATA    0x1Cu
#define GAMESYS_FIELDMAP    0x20u
/* ProcSys */
#define PROCSYS_CURRENT     0x08u
/* Proc */
#define PROC_DATA           0x00u
#define PROC_OVERLAY        0x04u   /* the overlay it runs in; -1: none of its own */
#define PROC_SEQ            0x08u   /* 2: its main step, 3: its end                */
#define PROC_SUBSEQ         0x0Cu
#define PROC_ARG            0x10u
#define PROC_WORK           0x14u
#define PROC_CHILD          0x1Cu
#define PROC_SEQ_MAIN       2u
#define PROC_SEQ_END        3u

/* The game system (a saved game runs), or NULL: before the title's choice,
 * and in a program built without the game. */
void *ui_game_system(void);
/* Its field map, or NULL while none is up. */
void *ui_game_field(void);
/* The proc system the game starts with (the title screen, its menus), or NULL. */
void *ui_root_procsys(void);

/* The proc on top of a proc system (NULL: of none). */
void *ui_procsys_top(const void *procsys);
/* ... and of the game system's. */
void *ui_game_proc(void);
/* A proc's work when it runs in `overlay` and is past its start, else NULL. */
void *ui_proc_work(const void *proc, int overlay);
/* The work of the proc on top of the game system's stack, the same. */
void *ui_game_app(int overlay);

/* A key press the game acts on.  After a touch the game only brings its key
 * cursor back on the first key (UI_GetInputMode), so the input mode is set
 * to "keys" first, as that key would. */
void ui_game_key(u32 key);

/* A move's accuracy as the game's own pages show it: 0 (they show dashes)
 * for a move that cannot miss, which WAZA_TOOL_GetParam gives as 100. */
int ui_move_accuracy(u32 move);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_UI_GAME_STATE_H */

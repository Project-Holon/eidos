/* games/bw2/online.h -- the network in the Black 2/White 2 program: the relay,
 * a multiplayer game held or left, the scripted sessions of a test. */
#ifndef EIDOS_GAMES_BW2_ONLINE_H
#define EIDOS_GAMES_BW2_ONLINE_H

#include "frame.h"

/* At every start of the game, before it reads a save, once the save folder is known: the relay, the player's name,
 * the sessions' tokens and the external control as the settings have them; and the save slot in force, unless a
 * multiplayer game holds its own file. */
void bw2_online_start(void);

/* Once a frame, before the game's step, on the thread that runs the frames.  It holds the game while a player is
 * missing (sdk/mp.h) and sends it back to the title after a Leave or the end of a session.  1: the game was started
 * again (boot_run_restart), and no frame runs now. */
int bw2_online_frame(const EidosFrameLoop *loop);
/* 1 while a multiplayer game is held, or the window waits for the others' saves: no frame passes then, and the
 * watchdog must not take it for a game that hangs.  Any thread. */
int bw2_online_held(void);

#endif

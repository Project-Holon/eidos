/*
 * sdk/discord_ipc.h -- the player's status in Discord: the connection to the
 * Discord program on this computer (docs/discord-status.md).
 *
 * Discord listens on a named pipe (Windows) or a Unix socket (Linux, macOS)
 * for the games on the same computer, and shows what they tell it on the
 * player's profile.  Nothing goes over the network from here.
 *
 * A thread of its own does all of the talking.  The game hands it the newest
 * status and goes on: no call here opens, writes or waits for the pipe.  The
 * thread looks for Discord now and again, so Discord may be started after the
 * game, closed or restarted.
 *
 * The file is compiled for the computer, not for the wasm32 module: the
 * module's threads take turns on one host thread, and a pipe that waits would
 * stop the game.  The module reaches it through the host's imports
 * (sdk/wasm_host.h, discord_set and the rest).
 */

#ifndef BW_PORT_DISCORD_IPC_H
#define BW_PORT_DISCORD_IPC_H

#ifdef __cplusplus
extern "C" {
#endif

/* The longest activity bw_discord_set takes, in bytes. */
#define BW_DISCORD_ACTIVITY_MAX 2048

/* Whether this program can show a status: a computer Discord's program runs
 * on, and an application id built in (EIDOS_DISCORD_APP_ID) or the test's
 * endpoint (EIDOS_DISCORD_TEST_ENDPOINT).  Without either nothing is ever
 * opened. */
int  bw_discord_available(void);

/* The newest status, as Discord's activity object in JSON.  It takes the place
 * of one that has not gone out.  Starts the thread the first time.  The thread
 * sends a status only when it differs from the last one and keeps to Discord's
 * limit.  "" takes the status away and closes the connection. */
void bw_discord_set(const char *activity);

/* The program's end: the status goes and the thread ends.  It waits for the
 * thread, a quarter of a second at most, so the game in play uses
 * bw_discord_set(""). */
void bw_discord_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_DISCORD_IPC_H */

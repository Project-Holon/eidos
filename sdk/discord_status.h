/*
 * sdk/discord_status.h -- the player's status in Discord: its words, as the
 * activity object Discord takes, and when a change is shown
 * (docs/discord-status.md).
 *
 * Nothing here reads the game (engine/boot/discord.c does) or talks to
 * Discord (sdk/discord_ipc.h does).
 */

#ifndef BW_PORT_DISCORD_STATUS_H
#define BW_PORT_DISCORD_STATUS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A line in bytes with its end.  Discord takes 128 characters. */
#define BW_DISCORD_LINE_MAX 128

/* What shows on the player's profile. */
typedef struct BwDiscordStatus {
    char game;                          /* 'B' or 'W'                           */
    char player;                        /* 'M' Hilbert, 'F' Hilda, 0 none yet   */
    char look[24];                      /* ... in the game's language           */
    char doing[BW_DISCORD_LINE_MAX];    /* the first line: the place, the battle */
    char more[BW_DISCORD_LINE_MAX];     /* the second: badges, co-op            */
} BwDiscordStatus;

/* Adds `part` to a line, after ", " when the line has something.  A part that
 * does not fit is left out whole. */
void bw_discord_line_add(char *line, u32 size, const char *part);

/* The game's text made fit to send: one line, no blanks round it, the game's
 * own PK MN letters written out, its other private characters gone. */
void bw_discord_line_clean(char *line);

/* The status as Discord's activity object; `start` is when the program
 * started, in seconds since 1970.  Returns the length, or 0 when it does not
 * fit. */
u32 bw_discord_status_json(const BwDiscordStatus *s, long long start, char *out, u32 size);

/* A change waits until it has stood for a moment, so a door, a menu opened
 * and closed or a border walked to and fro do not each make one. */
#define BW_DISCORD_SETTLE_MS  1500u
/* While a game starts or ends nothing can be read: the last status stays this
 * long, then the one for an unknown state shows. */
#define BW_DISCORD_LOADING_MS 10000u

typedef struct BwDiscordHold {
    BwDiscordStatus shown, next;
    u64 since;                  /* when `next` was first seen               */
    u64 known;                  /* when the game last said where it was     */
    int any;                    /* `shown` holds something                  */
    int waiting;                /* `next` does                              */
    int known_any;
} BwDiscordHold;

/* The status now (NULL: nothing can be read), and the one for an
 * unknown state.  Returns 1 when `shown` changed. */
int bw_discord_hold(BwDiscordHold *h, const BwDiscordStatus *now, const BwDiscordStatus *unknown, u64 ms);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_DISCORD_STATUS_H */

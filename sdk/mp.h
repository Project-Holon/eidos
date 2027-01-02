/*
 * sdk/mp.h -- multiplayer: the lobby, the start and the pause
 * (docs/multiplayer.md; metaxy docs/SPEC.md, Part B).
 *
 * The relay only forwards (sdk/mod_net.c).  Every multiplayer decision is
 * the host's game's: who is in the lobby, the roster, when the game starts,
 * when it pauses.  The games talk with messages under the port's own key
 * (BW_MOD_NET_PORT_KEY), in the text format docs/multiplayer.md gives.
 *
 * The layer runs on the game's frame: the network's port handler feeds it,
 * and bw_mp_frame runs its timers (the 15-second grace after a drop, the
 * 10 minutes a host has to come back, the rejoin attempts).
 */
#ifndef BW_PORT_MP_H
#define BW_PORT_MP_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The layer's states. */
typedef enum BwMpState {
    BW_MP_OFF = 0,        /* no multiplayer session                          */
    BW_MP_LOBBY,          /* in the lobby, before the start                  */
    BW_MP_PLAYING,        /* the game runs                                   */
    BW_MP_GRACE,          /* a player dropped: the game runs 15 s more       */
    BW_MP_PAUSED,         /* every game is held until the host starts again  */
    BW_MP_HOST_GONE,      /* a joiner: the host is gone, the game is held    */
    BW_MP_RECONNECTING,   /* this game lost the relay and joins again        */
    BW_MP_ENDED           /* the session is over (the reason says why)       */
} BwMpState;

/* The longest name and mod list the layer keeps for a player. */
#define BW_MP_NAME_MAX 64u
#define BW_MP_MODS_MAX 512u
#define BW_MP_PLAYERS_MAX 16u

/* How long the others play on after a player drops, and how long a host
 * has to come back. */
#ifndef BW_MP_GRACE_MS
#define BW_MP_GRACE_MS (15u * 1000u)
#endif
/* How long a joiner's link trade waits for the host to keep its save
 * (bw_mp_link_save_settled; the measure behind it: docs/multiplayer.md,
 * "Saving"). */
#ifndef BW_MP_LINK_SAVE_WAIT_MS
#define BW_MP_LINK_SAVE_WAIT_MS (10u * 1000u)
#endif
#ifndef BW_MP_HOST_WAIT_MS
#define BW_MP_HOST_WAIT_MS (10u * 60u * 1000u)
#endif
/* A game that lost the relay joins the same code again: after a second (a
 * relay that is updated is back in a few), then every 2 seconds for half a
 * minute, then every 5. */
#define BW_MP_REJOIN_FIRST_MS 1000u
#define BW_MP_REJOIN_SOON_MS  2000u
#define BW_MP_REJOIN_SOON_FOR_MS (30u * 1000u)
#ifndef BW_MP_REJOIN_EVERY_MS
#define BW_MP_REJOIN_EVERY_MS (5u * 1000u)
#endif
/* How long a host that is back waits for its players before the game pauses. */
#define BW_MP_REJOIN_GRACE_MS (30u * 1000u)

/* The bytes of a look, as in engine/avatar/avatar.h (this layer builds without the engine). */
#ifndef AVATAR_LOOK_BYTES
#define AVATAR_LOOK_BYTES 6
#endif

/* One player as the lobby shows it. */
typedef struct BwMpPlayer {
    u32  peer;                       /* the relay's peer number (1 the host) */
    char name[BW_MP_NAME_MAX + 1];
    int  connected;
    int  on_roster;                  /* the roster is set at the first start */
    char game;                       /* 'B' or 'W', 0 until the player said  */
    int  mods_ok;                    /* its multiplayer mods match the host's */
    char mods[BW_MP_MODS_MAX + 1];   /* "ns=n;ns=n", or "" for none          */
    char fp[33];                     /* who the player is to this host        */
    int  in_game;                    /* its game runs its multiplayer save    */
    char version[32];                /* its eidos version, "" until it said   */
    u8   look[AVATAR_LOOK_BYTES];    /* its trainer's look (engine/avatar):
                                        body, hair, accent, trousers, skin,
                                        visor and shoes (Black 2, White 2);
                                        all 0 the game's own Hilbert      */
} BwMpPlayer;

/* This game's look changed (engine/avatar calls it): the other players are
 * told, as a rename tells them the name. */
void bw_mp_look_changed(void);

/* This build's eidos version (CMake's EIDOS_VERSION): every player of a
 * game runs the same one (docs/distribution.md). */
const char *bw_mp_version(void);

/* Host a new session (a new code each time); the code goes to `code`. */
int  bw_mp_host(char *code, u32 size);

/* Join the session `code` names. */
int  bw_mp_join(const char *code);

/* Leave the session (the lobby and the game both). */
void bw_mp_leave(void);
/* The multiplayer screen's Leave: in a game in play the game saves to its multiplayer file first, then leaves;
 * otherwise it leaves at once. */
void bw_mp_leave_saving(void);
/* 1 once, when Leave's save is written and the player has left: the port goes back to the title. */
int  bw_mp_take_left_to_title(void);
/* The title chooses the file the next game saves to: a multiplayer game's own while it owns the title (in play,
 * its session live, no Leave), the player's own slot otherwise.  1 when the file changed. */
int  bw_mp_title_file(void);

/* Take over a session the port opened itself (the settings' worker hosts
 * or joins off the frame thread): `host` says which, `code` is its code. */
void bw_mp_attach(int host, const char *code);

/* The first start of the game (the lobby's Start, or the host's start
 * reaching a joiner): 1 once, then 0.  pending only looks. */
int  bw_mp_take_started(void);
int  bw_mp_started_pending(void);

/* This player's new name: the host's own roster line, or a message to the
 * host, which sends the roster again. */
void bw_mp_rename(const char *name);

/* A number that changes whenever the lobby's rows would. */
u32  bw_mp_stamp(void);

/*
 * The host starts the game: from the lobby, or again after a pause.  0 when
 * the game started, -1 when it cannot yet (bw_mp_start_blocker says why).
 */
int  bw_mp_start(void);

/* Why the host cannot start now ("" when it can). */
const char *bw_mp_start_blocker(void);

/* The same as a kind, for a screen that marks its own checks: nobody has
 * joined; a player of the game has not come back; a player's game has not
 * answered yet; another eidos version; a save of the other game (Black,
 * White); other multiplayer mods. */
enum {
    BW_MP_BLOCK_NONE = 0,
    BW_MP_BLOCK_NOBODY,
    BW_MP_BLOCK_WAITING,
    BW_MP_BLOCK_NO_ANSWER,
    BW_MP_BLOCK_VERSION,
    BW_MP_BLOCK_SAVE_GAME,
    BW_MP_BLOCK_OTHER_PAIR,     /* a Black or White player in a Black 2 or White 2 game, or the other way */
    BW_MP_BLOCK_MODS,
    BW_MP_BLOCK_NOT_HOST            /* only the host starts, from the lobby or a pause */
};
int bw_mp_start_blocker_kind(void);

BwMpState bw_mp_state(void);
int  bw_mp_is_host(void);

/* 1 while the game must be held: paused, the host gone, reconnecting. */
int  bw_mp_paused(void);

/* The host: how many players' saves have not come in since the host last
 * saved (each joiner's game saves at its next quiet moment).  The window's
 * close waits for them a little (engine/boot/). */
int  bw_mp_saves_pending(void);

/* The host's game saved: every player's game is asked to save (the frame
 * calls it when the host's save file changes). */
void bw_mp_host_saved(void);

/* A link trade's save is done (ov119 POKETRADE_SAVE_StepWaitSaveDone,
 * stubs/ov/patch_ov119_pokemontrade_save.c): 1 when the trade may go on.
 * A joiner answers 0 until the host has kept its save, for at most
 * BW_MP_LINK_SAVE_WAIT_MS; anywhere else 1 at once. */
int  bw_mp_link_save_settled(void);

/* The shared table (SPEC section 17): numbers every player's mods see,
 * the host's copy the real one.  `ns` is the mod's namespace.  get: 0 set,
 * 1 not set (*out 0), -1 outside a multiplayer game; set: 0 made or sent,
 * -1 outside one.  The _calling forms are the services table's: the
 * namespace is the calling mod's. */
int  bw_mp_shared_get(const char *ns, const char *key, s32 *out);
int  bw_mp_shared_set(const char *ns, const char *key, s32 value);
int  bw_mp_shared_get_calling(const char *key, s32 *out);
int  bw_mp_shared_set_calling(const char *key, s32 value);

/* The host's own changes (no change is lost when two players change a key
 * at the same moment): add adds delta; cas sets value only when the value
 * is expected then.  0 made or sent, -1 outside a multiplayer game. */
int  bw_mp_shared_add(const char *ns, const char *key, s32 delta);
int  bw_mp_shared_cas(const char *ns, const char *key, s32 expected, s32 value);
int  bw_mp_shared_add_calling(const char *key, s32 delta);
int  bw_mp_shared_cas_calling(const char *key, s32 expected, s32 value);

/* The line the "waiting for players" screen shows. */
const char *bw_mp_wait_text(void);

/* The code the session has now: a host whose relay restarted opens a new
 * one and shows it (the players join it again). */
const char *bw_mp_code(void);

/* Why the session ended (BW_MP_ENDED), or why the code changed. */
const char *bw_mp_end_reason(void);

/* Whether the reason is the relay's (it restarted, or cannot be reached). */
int bw_mp_relay_restarted(void);

/* The players, in peer order (the host first). */
u32  bw_mp_player_count(void);
int  bw_mp_player_at(u32 index, BwMpPlayer *out);

/* The timers: once a frame, also while the game is held. */
void bw_mp_frame(void);

/* The same with the time given (tests). */
void bw_mp_frame_at(u64 now_ms);

/* A frame's wait for a held game without a window (16 ms). */
void bw_mp_hold_wait(void);

/* This game's own part: its game ('B' or 'W') and its multiplayer mods
 * ("ns=n;ns=n").  The port sets both before a session; the mods default to
 * the loaded mods that state a `multiplayer` number. */
void bw_mp_set_local(char game, const char *mods);
/* This game's own game: 'B' or 'W' ('B' until the port said). */
char bw_mp_local_game(void);
/* The games by their letters: B Black, W White, E Black 2, D White 2 (the
 * cartridges' own letters for the second pair).  A name for the player, "" for
 * another letter; and whether two of them play one story together: a pair's
 * two versions do, the two pairs have other maps and other saves. */
const char *bw_mp_game_name(char game);
int bw_mp_games_together(char a, char b);

/* The network's port handler (sdk/mod_net.h); bw_mp_host and bw_mp_join
 * install it.  Exposed for the tests. */
void bw_mp_on_net(u32 peer, int kind, const void *buf, u32 size);

/* Forget everything (the port's reset). */
void bw_mp_reset(void);

/*
 * How a joiner's game is started on the save the host sent: the port boots
 * the game again, on the save in force (new_game 0) or on a new game.  The
 * port sets it (engine/boot/).
 */
void bw_mp_set_boot(void (*fn)(int new_game));

/* 1 on a joiner's game in a multiplayer game: its field menu has no Save
 * (only the host saves). */
int  bw_mp_hide_save(void);

/* The port's own check: the next quiet moment saves (as when the host
 * saved), on the host's game too.  A quiet moment is a frame where the
 * field runs and no field event (a menu, a script, a warp) does. */
void bw_mp_request_save_for_test(void);

/* 1 when the player `peer` may be drawn as an avatar: connected now, and
 * not this game's own player.  Exposed for the tests. */
int  bw_mp_peer_visible(u32 peer);

/* The save delta a joiner uploads (tests): see sdk/mp.c. */
int  bw_mp_delta_test(const u8 *base, const u8 *now, u32 size, u32 *dsize, int *bad_ok);

/* The folder of the multiplayer files: <save folder>/multiplayer. */
int  bw_mp_dir(char *out, u32 size);

/* The host's games: each one a folder of <save>/multiplayer/games with
 * its own saves.  The list is newest first; select chooses the game the
 * next host plays, create makes a new one from a name (made a folder name,
 * numbered when taken) and chooses it.  0 or a count on success.  There
 * is no limit on the games: count says how many there are, and list fills
 * up to `max` names. */
#define BW_MP_GAME_NAME_MAX 24
int  bw_mp_game_count(void);
int  bw_mp_game_list(char names[][BW_MP_GAME_NAME_MAX], int max);
int  bw_mp_game_select(const char *name);
int  bw_mp_game_create(const char *name, char *out, u32 size);
/* A kept game goes on from the player's own save (the one on the title's Continue card): a copy of it becomes the
 * game's host.sav.  The player's save is only read; the game's own host.sav is kept beside it, renamed
 * host-before-restore-N.sav; the other players' saves in the game are not touched.  0 done; -1 with `why`
 * (a sentence for the screen) when it was not. */
int  bw_mp_game_restore(const char *name, char *why, u32 size);
const char *bw_mp_game(void);

/* Where a player's game last said it is (the "pos" message every game sends
 * every other): 1, or 0 for this game's own player, one who is not connected
 * and one whose game has not said it yet.  Cells of 16 map units. */
typedef struct BwMpPlace {
    int zone, x, y, z;
    int shown;                       /* drawn on this game's map now */
} BwMpPlace;
int  bw_mp_player_place(u32 peer, BwMpPlace *out);

/* The network calls the layer makes (sdk/mod_net.h by default); the tests
 * put their own in.  NULL puts the default back. */
typedef struct BwMpNet {
    int  (*host)(char *code_out, u32 size);
    int  (*join)(const char *code);
    void (*leave)(void);
    int  (*send)(u32 peer, const void *buf, u32 size);
    int  (*remove)(u32 peer);
    u32  (*self_peer)(void);
    int  (*peer_name)(u32 peer, char *out, u32 size);
    const char *(*own_name)(void);
    const char *(*last_error)(void);
} BwMpNet;

void bw_mp_set_net(const BwMpNet *net);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_MP_H */

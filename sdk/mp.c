/*
 * sdk/mp.c -- multiplayer: the lobby, the start and the pause (mp.h,
 * docs/multiplayer.md).
 *
 * The host's game decides; the joiners' games follow what the host says.
 * The messages are lines of text under the port's key:
 *
 *   joiner -> host   hello <mp version> <game> <mods> <fp> <in game> <eidos version> <look>
 *   joiner -> host   look <look>               (the look changed)
 *   host -> all      roster <state>            followed by one line per
 *                    <peer>\t<connected>\t<on roster>\t<game>\t<mods ok>\t<look>\t<name>
 *   host -> all      start
 *   host -> all      pause
 *
 * <game> is B, W, E or D (mp.h; - before the player said), <mods> is "ns=n;ns=n" or "-".
 * <look> is the trainer's look (engine/avatar): body, hair, accent,
 * trousers and skin as five two-digit hex numbers ("0006090408"), and a
 * sixth for the visor and shoes when a player of Black 2 or White 2 chose one.
 *
 * A joiner's drop during the game gives the others BW_MP_GRACE_MS; the host
 * then pauses every game until it starts again.  The host's drop holds every
 * joiner's game for BW_MP_HOST_WAIT_MS while the host joins again.  A game
 * that loses the relay joins the same code again every BW_MP_REJOIN_EVERY_MS
 * (its token is kept per code, so it is the same peer).
 */

/*
 * The overlay functions this file calls by name, for the overlay
 * link (tools/ovlink.py): each one gets its plain name, a
 * trampoline that calls the overlay resident over the address.
 *
 * symbols:
 *   FIELDMAP_IsReady                     0x02188BE8  thumb  ov021
 *   FIELD_PLAYER_GetFormObjCode          0x021A3190  thumb  ov021
 *   FIELD_PLAYER_GetMmdl                 0x021A3074  thumb  ov021
 *   FIELD_PLAYER_GetObjCodeOfFormCode    0x021A31A4  thumb  ov021
 *   FLDMMDL_GetDrawStatus                0x0216D678  thumb  ov010
 *   FLDMMDL_GetObjCode                   0x0216D598  thumb  ov010
 *   FIELDMAP_GetFieldPlayer              0x02188CB4  thumb  ov021
 *   FIELDMAP_GetZoneId                   0x02188C9C  thumb  ov021
 *   FIELDMAP_IsReady                     0x02188BE8  thumb  ov021
 *   FIELD_PLAYER_GetDirDisp              0x021A3050  thumb  ov021
 *   FIELD_PLAYER_GetFormCode             0x021A3098  thumb  ov021
 *   FIELD_PLAYER_GetFormObjCode          0x021A3190  thumb  ov021
 *   FIELD_PLAYER_GetMmdl                 0x021A3074  thumb  ov021
 *   FIELD_PLAYER_GetObjCodeOfFormCode    0x021A31A4  thumb  ov021
 *   FIELD_PLAYER_GetPos                  0x021A3038  thumb  ov021
 *   FIELD_PLAYER_GetRideEffect           0x021A2F98  thumb  ov021
 *   FIELD_PLAYER_GetSex                  0x021A30B0  thumb  ov021
 *   FIELD_PLAYER_GetStepKind             0x021A3080  thumb  ov021
 *   FLDMMDL_GetDrawStatus                0x0216D678  thumb  ov010
 *   FLDMMDL_GetObjCode                   0x0216D598  thumb  ov010
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mp.h"
#include "follow.h"
#include "mod_loader.h"
#include "mod_net.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "plat_thread.h"
#include "save.h"
#include "save_slots.h"
#include "save_tidy.h"

/* A label built from values in a mod's words (engine/ui/ui_lang.h ui_trf);
 * the English when the interface is not linked in. */
extern const char *ui_trf(const char *fmt) __attribute__((weak, format_arg(1)));
#define TRF(s) (ui_trf != NULL ? ui_trf(s) : (s))

#include <sys/stat.h>

/* engine/avatar/avatar.h: this game's look as bytes (weak: the tests link
 * without the engine; the game's own Hilbert then). */
extern void avatar_look_bytes(u8 out[AVATAR_LOOK_BYTES]) __attribute__((weak));

/* sdk/langmap.c: the running cartridge's code, "IRB?" Black, "IRA?" White, "IRE?" Black 2, "IRD?" White 2
 * (weak: the tests link without it). */
extern const char *bw_lang_gamecode(void) __attribute__((weak));

static void local_look(u8 out[AVATAR_LOOK_BYTES])
{
    memset(out, 0, AVATAR_LOOK_BYTES);
    if (avatar_look_bytes != NULL) {
        avatar_look_bytes(out);
    }
}

/* The look as text: ten hex digits, and two more for the visor and shoes when they are not the game's own (Black 2). */
#define LOOK_TEXT_MAX (2 * AVATAR_LOOK_BYTES + 1)

static void look_text(const u8 l[AVATAR_LOOK_BYTES], char out[LOOK_TEXT_MAX])
{
    int k, n = l[AVATAR_LOOK_BYTES - 1] != 0 ? AVATAR_LOOK_BYTES : AVATAR_LOOK_BYTES - 1;

    for (k = 0; k < n; k++) {
        snprintf(out + 2 * k, 3, "%02x", l[k]);
    }
}

/* Such a text into the bytes: how many digits it has, or 0 (the bytes stay as they were). */
static int look_parse(const char *t, u8 out[AVATAR_LOOK_BYTES])
{
    static const char hex[] = "0123456789abcdef0123456789ABCDEF";
    u8 v[AVATAR_LOOK_BYTES] = { 0 };
    const char *d;
    int k;

    for (k = 0; k < 2 * AVATAR_LOOK_BYTES && t[k] != '\0' && (d = strchr(hex, t[k])) != NULL; k++) {
        v[k / 2] = (u8)(v[k / 2] << 4 | (u8)((d - hex) % 16));
    }
    if (k != 2 * AVATAR_LOOK_BYTES && k != 2 * (AVATAR_LOOK_BYTES - 1)) {
        return 0;
    }
    memcpy(out, v, AVATAR_LOOK_BYTES);
    return k;
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

/* The version of the messages above. */
#define BW_MP_PROTO 1

#ifndef EIDOS_VERSION
#define EIDOS_VERSION "0.0.0+unknown"
#endif

const char *bw_mp_version(void)
{
    return EIDOS_VERSION;
}

/* The longest message the layer sends: the roster of sixteen players. */
#define BW_MP_MSG_MAX 4096u

static const BwMpNet k_net = {
    bw_mod_net_session_host,
    bw_mod_net_session_join,
    bw_mod_net_session_leave,
    bw_mod_net_port_send,
    bw_mod_net_session_remove,
    bw_mod_net_self_peer,
    bw_mod_net_peer_name,
    bw_mod_net_name,
    bw_mod_net_last_error
};

static const BwMpNet *g_net = &k_net;

static struct {
    BwMpState  state;
    int        host;
    int        roster_set;          /* the first start has been */
    char       code[40];
    BwMpPlayer players[BW_MP_PLAYERS_MAX];   /* by peer - 1 */
    char       game;                /* this game's own */
    char       mods[BW_MP_MODS_MAX + 1];
    int        mods_set;
    u64        now_ms;
    u64        grace_until;
    u64        host_gone_until;
    u64        next_rejoin;
    char       blocker[256];
    char       wait[200];
    char       reason[96];
    char       reason_shown[160];   /* the reason in the player's language */
    int        started;            /* the first start, not yet taken */
    char       host_id[33];         /* the host's lasting id (SPEC 12)  */
    char       fp[33];              /* a joiner: who it is to this host */
    int        in_game;             /* a joiner: its game runs the save the host sent */
    u32        last_writes;         /* the save writes already acted on */
    int        save_wanted;         /* a joiner: the host saved; save at the next quiet moment */
    int        saving;              /* a joiner: the game's save runs */
    void      *save_gd;             /* the game data the save runs on */
    int        save_test;           /* the port's own check */
    u8         save_pending[BW_MP_PLAYERS_MAX];  /* the host: saves not in yet, by peer - 1 */
    int        up_due;              /* a joiner: its save changed; the host has not got the change */
    int        up_full;             /* a joiner: the next upload is the whole file */
    u64        up_last_ms;          /* when the last upload started */
    u32        up_crc;              /* a joiner: the sum of the file its last upload carried */
    int        lw_on;               /* a joiner: a link save waits for the host (bw_mp_link_save_settled) */
    int        lw_sent;             /* its upload has left */
    int        lw_kept;             /* the host kept it */
    u64        lw_t0;               /* when the wait began */
} g_mp;

/*
 * What this game sent, by kind, since the last report: a joiner's upload
 * is meant to be a few KB a second (positions, events, and a save's
 * changes), and the report in the log is how that is checked.
 */
static struct {
    u32 pos, evs, save;
    u32 kind_bytes[128];        /* the event bytes, by event kind */
    u64 since_ms;
} g_sent_bytes;
#define BW_MP_REPORT_EVERY_MS (60u * 1000u)

/* ------------------------------------------------------------------ */
/* The saves: files, ids, transfers                                    */
/* ------------------------------------------------------------------ */

#if defined(__GNUC__) || defined(__clang__)
#define BW_MP_WEAK __attribute__((weak))
#else
#define BW_MP_WEAK
#endif

/* The shared table's size (below, "The shared table and the events"). */
#define BW_MP_SHARED_MAX 512u
#define BW_MP_SHARED_KEY 80u

static int  shared_put(const char *key, s32 value);
static int  shared_parse(const char *msg, u32 size, char *key, s32 *value);
static void host_shared_request(const char *msg, u32 size);
static void host_shared_apply(const char *key, s32 value);
static void host_shared_send_all(u32 peer);
static void shared_load(void);
static void forward_event(const void *payload, u32 size);
static void host_on_events(u32 peer, const u8 *buf, u32 size);

/* The event layer (sdk/mod_event.h): this game's events go out, the
 * players' events come in. */
extern void bw_mod_event_set_forward(void (*fn)(const void *payload, u32 size)) BW_MP_WEAK;
extern int  bw_mod_event_remote(u32 player, const void *buf, u32 size) BW_MP_WEAK;

/* The backup chip (sdk/arm7/fs.c): the joiner's game runs on the file the
 * host sent; its writes are uploaded. */
extern void bw_arm7_backup_set_path(const char *path) BW_MP_WEAK;
extern u32  bw_arm7_backup_writes(void) BW_MP_WEAK;
extern int  bw_arm7_backup_dirty(void) BW_MP_WEAK;

/* The game's save, run by the port on a joiner when the host saved
 * (src/game/arm9/game_data.c), and the game data the port has bound. */
extern int GAME_DATA_SaveStart(void *gameData) BW_MP_WEAK;
extern int GAME_DATA_SaveMain(void *gameData) BW_MP_WEAK;

/* The game system (src/game/arm9/gamesystem.c): its global's first word is
 * the running one, and the field and the event are read from it. */
/* A weak definition rather than a weak reference: a build without the
 * game's data binding (no boot) leaves it NULL, and x86-64 PE cannot leave
 * an object reference undefined.  sdk/armdata.c's binding overrides it. */
void *bw_dsref__GameSystemGlobal BW_MP_WEAK = NULL;
extern void *GAMESYSTEM_GetGameData(const void *gameSystem) BW_MP_WEAK;
extern void *GAMESYSTEM_GetEvent(const void *gameSystem) BW_MP_WEAK;
extern void *GAMESYSTEM_GetFieldMap(const void *gameSystem) BW_MP_WEAK;

static void (*g_boot)(int new_game);

/* A transfer's piece: the header line, then up to this many bytes. */
#define BW_MP_PIECE 3840u
/* The pieces sent per frame, so the receiver's queue keeps up. */
#define BW_MP_PIECES_PER_FRAME 6u
#define BW_MP_SENDS_MAX 16u

/* The largest file a save or a transfer of one may be. */
#define BW_MP_SAVE_MAX (8u << 20)

typedef struct BwMpSend {
    u32  peer;
    u8  *buf;
    u32  size;
    u32  off;
    u32  acked;                 /* the bytes the receiver confirmed */
    u64  last_ms;               /* when the receiver last confirmed more */
    u32  dups;                  /* confirmations in a row with no progress */
    u32  crc;
    int  used;
} BwMpSend;

/* The bytes in flight before the receiver's confirmation: a few pieces,
 * so its queue keeps up whatever its frame rate. */
#define BW_MP_WINDOW (4u * BW_MP_PIECE)
/* Time without a confirmation before the unconfirmed pieces go again.  It
 * is time and not frames: the confirmation crosses the internet twice,
 * whatever the frame rate (a headless run has hundreds a second). */
#define BW_MP_RESEND_MS 3000u
/* Confirmations of the same bytes in a row before the sender goes back to
 * them: the relay keeps the order, so the receiver says the same number
 * again only when it dropped a piece. */
#define BW_MP_RESEND_DUPS 3u

typedef struct BwMpRecv {
    u8  *buf;
    u32  total;
    u32  got;
    u32  crc;
} BwMpRecv;

static BwMpSend g_sends[BW_MP_SENDS_MAX];
static BwMpRecv g_recv[BW_MP_PLAYERS_MAX + 1];

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static u64 now_ms(void)
{
    return bw_clock_ns() / 1000000ull;
}

static BwMpPlayer *player(u32 peer)
{
    if (peer == 0 || peer > BW_MP_PLAYERS_MAX) {
        return NULL;
    }
    return &g_mp.players[peer - 1u];
}

static void copy_n(char *dst, size_t size, const char *src, size_t len)
{
    if (size == 0) {
        return;
    }
    if (len >= size) {
        len = size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

/* This game's multiplayer mods: what the port set, or the loaded mods that
 * state a multiplayer number. */
static const char *local_mods(void)
{
    static char list[BW_MP_MODS_MAX + 1];
    u32 i;
    u32 n;
    size_t at = 0;

    if (g_mp.mods_set) {
        return g_mp.mods;
    }
    list[0] = '\0';
    n = bw_mod_loader_count();
    for (i = 0; i < n; i++) {
        int v = bw_mod_loader_multiplayer_at(i);
        const char *ns = bw_mod_loader_namespace_at(i);
        int w;

        if (v <= 0 || ns == NULL) {
            continue;
        }
        w = snprintf(list + at, sizeof(list) - at, "%s%s=%d",
                     at > 0 ? ";" : "", ns, v);
        if (w < 0 || (size_t)w >= sizeof(list) - at) {
            break;
        }
        at += (size_t)w;
    }
    return list;
}

static char local_game(void)
{
    if (g_mp.game != 0) {
        return g_mp.game;               /* (a test's) */
    }
    if (bw_lang_gamecode == NULL || strncmp(bw_lang_gamecode(), "IR", 2) != 0) {
        return 'B';
    }
    switch (bw_lang_gamecode()[2]) {
    case 'A': return 'W';
    case 'E': return 'E';
    case 'D': return 'D';
    default: return 'B';
    }
}

const char *bw_mp_game_name(char game)
{
    switch (game) {
    case 'B': return TRF("Black");
    case 'W': return TRF("White");
    case 'E': return TRF("Black 2");
    case 'D': return TRF("White 2");
    default: return "";
    }
}

int bw_mp_games_together(char a, char b)
{
    return (a == 'E' || a == 'D') == (b == 'E' || b == 'D');
}

/* Whether `mods` names the same multiplayer mods with the same numbers as
 * `want`, in any order.  The first difference goes to `why`. */
static int mods_match(const char *want, const char *have, char *why,
                      size_t why_size)
{
    const char *lists[2];
    int pass;

    lists[0] = want;
    lists[1] = have;
    for (pass = 0; pass < 2; pass++) {
        const char *p = lists[pass];
        const char *other = lists[1 - pass];

        while (p != NULL && *p != '\0') {
            const char *end = strchr(p, ';');
            size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
            const char *eq = memchr(p, '=', len);
            size_t ns_len = eq != NULL ? (size_t)(eq - p) : len;
            const char *q = other;
            int found = 0;
            int same = 0;

            while (q != NULL && *q != '\0') {
                const char *qend = strchr(q, ';');
                size_t qlen = qend != NULL ? (size_t)(qend - q) : strlen(q);
                const char *qeq = memchr(q, '=', qlen);
                size_t qns = qeq != NULL ? (size_t)(qeq - q) : qlen;

                if (qns == ns_len && memcmp(q, p, ns_len) == 0) {
                    found = 1;
                    same = qlen == len && memcmp(q, p, len) == 0;
                    break;
                }
                q = qend != NULL ? qend + 1 : NULL;
            }
            if (!found || !same) {
                if (why != NULL) {
                    char ns[64];

                    snprintf(ns, sizeof(ns), "%.*s", (int)ns_len, p);
                    snprintf(why, why_size,
                             !found ? (pass == 0 ? TRF("mod %s missing")
                                                 : TRF("mod %s not on the host"))
                                    : TRF("mod %s is another multiplayer version"),
                             ns);
                }
                return 0;
            }
            p = end != NULL ? end + 1 : NULL;
        }
    }
    return 1;
}

static const char *state_word(BwMpState s)
{
    switch (s) {
    case BW_MP_LOBBY:   return "lobby";
    case BW_MP_PLAYING: return "playing";
    case BW_MP_GRACE:   return "grace";
    case BW_MP_PAUSED:  return "paused";
    default:            return "lobby";
    }
}

static BwMpState word_state(const char *w, size_t n)
{
    if (n == 7 && memcmp(w, "playing", 7) == 0) {
        return BW_MP_PLAYING;
    }
    if (n == 5 && memcmp(w, "grace", 5) == 0) {
        return BW_MP_GRACE;
    }
    if (n == 6 && memcmp(w, "paused", 6) == 0) {
        return BW_MP_PAUSED;
    }
    return BW_MP_LOBBY;
}

static u32 crc32_of(const u8 *p, u32 n)
{
    u32 c = 0xFFFFFFFFu;
    u32 i;
    int k;

    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

int bw_mp_dir(char *out, u32 size)
{
    const char *dir = bw_save_dir();

    if (dir == NULL || dir[0] == '\0' ||
        snprintf(out, size, "%s/multiplayer", dir) >= (int)size) {
        return -1;
    }
    (void)bw_plat_mkdirs(out);
    return 0;
}

static int mp_path(char *out, u32 size, const char *name)
{
    char dir[400];

    if (bw_mp_dir(dir, sizeof(dir)) != 0 ||
        snprintf(out, size, "%s/%s", dir, name) >= (int)size) {
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The host's games                                                    */
/* ------------------------------------------------------------------ */

/*
 * A host keeps each multiplayer game in a folder of its own,
 * <save>/multiplayer/games/<name>: its own save (host.sav), its players'
 * saves and its own lasting id.  The joiner's own files (secrets.txt and
 * the save it plays) stay in <save>/multiplayer.  The game chosen last is
 * kept through a reset, so it is outside g_mp.
 */
static char g_game[BW_MP_GAME_NAME_MAX];

/* Which file a game saves to is chosen when the game starts and never
 * changes while it runs: a multiplayer game's own file, the player's own
 * slot otherwise.  The title chooses, on the game's own thread
 * (bw_mp_title_file): it is the one place that changes the file.  A
 * multiplayer game's start (host_install, joiner_install, which run on the
 * port's thread) only names its file (coop_file_set); the title loads it.
 * Leaving a session ends the session, not the game's file.
 *
 * Leave pressed in a game in play (bw_mp_leave_saving): the game saves to
 * its multiplayer file first, then the player leaves and the port goes back
 * to the title (bw_mp_take_left_to_title). */
static int g_leave_save, g_left_to_title;
/* A joiner's Leave save is written: it waits for the host's "savekept" (the
 * link trade's wait, bw_mp_link_save_settled) before it leaves, so the host
 * has the joiner's last save. */
static int g_leave_wait;

/* The file a multiplayer game that is starting saves to, and whether the
 * title has still to load it.  Written on the port's thread before
 * g_mp.in_game; the title reads it on the game's thread after it. */
static char g_coop_file[512];
static int g_coop_file_due;

static void coop_file_set(const char *path)
{
    snprintf(g_coop_file, sizeof g_coop_file, "%s", path);
    g_coop_file_due = 1;
    __atomic_thread_fence(__ATOMIC_RELEASE);    /* (seen before g_mp.in_game) */
}

static int games_dir(char *out, u32 size)
{
    char dir[400];

    if (bw_mp_dir(dir, sizeof(dir)) != 0 ||
        snprintf(out, size, "%s/games", dir) >= (int)size) {
        return -1;
    }
    (void)bw_plat_mkdirs(out);
    return 0;
}

/* A file of the chosen game; with no game chosen, the multiplayer folder
 * itself (the layout before the games, and the tests). */
static int game_path(char *out, u32 size, const char *name)
{
    char dir[440];

    if (g_game[0] == '\0') {
        return mp_path(out, size, name);
    }
    if (games_dir(dir, sizeof(dir)) != 0 ||
        snprintf(out, size, "%s/%s", dir, g_game) >= (int)size) {
        return -1;
    }
    (void)bw_plat_mkdirs(out);
    snprintf(dir, sizeof(dir), "%s", out);
    if (snprintf(out, size, "%s/%s", dir, name) >= (int)size) {
        return -1;
    }
    return 0;
}

/* When a game was last played: its save's time, else its folder's. */
static long game_time(const char *dir, const char *name)
{
    char path[520];
    struct stat st;

    snprintf(path, sizeof(path), "%s/%s/host.sav", dir, name);
    if (stat(path, &st) == 0) {
        return (long)st.st_mtime;
    }
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    return stat(path, &st) == 0 ? (long)st.st_mtime : 0;
}

typedef struct GameList {
    char (*names)[BW_MP_GAME_NAME_MAX];
    long *times;                    /* one a name, `max` of them */
    int  n, max;
    const char *dir;
} GameList;

static int game_count_one(void *ctx, const char *name)
{
    GameList *l = (GameList *)ctx;
    char path[520];

    snprintf(path, sizeof(path), "%s/%s", l->dir, name);
    if (bw_plat_path_kind(path) == BW_PATH_DIR && strlen(name) < BW_MP_GAME_NAME_MAX) {
        l->n++;
    }
    return 0;
}

int bw_mp_game_count(void)
{
    char dir[440];
    GameList l;

    if (games_dir(dir, sizeof(dir)) != 0) {
        return 0;
    }
    memset(&l, 0, sizeof(l));
    l.dir = dir;
    (void)bw_plat_list_dir(dir, game_count_one, &l);
    return l.n;
}

static int game_list_one(void *ctx, const char *name)
{
    GameList *l = (GameList *)ctx;
    char path[520];
    long t;
    int i;

    snprintf(path, sizeof(path), "%s/%s", l->dir, name);
    if (bw_plat_path_kind(path) != BW_PATH_DIR ||
        strlen(name) >= BW_MP_GAME_NAME_MAX || l->n >= l->max) {
        return 0;
    }
    /* newest first */
    t = game_time(l->dir, name);
    for (i = l->n; i > 0 && l->times[i - 1] < t; i--) {
        memcpy(l->names[i], l->names[i - 1], BW_MP_GAME_NAME_MAX);
        l->times[i] = l->times[i - 1];
    }
    snprintf(l->names[i], BW_MP_GAME_NAME_MAX, "%s", name);
    l->times[i] = t;
    l->n++;
    return 0;
}

int bw_mp_game_list(char names[][BW_MP_GAME_NAME_MAX], int max)
{
    char dir[440];
    GameList l;

    if (games_dir(dir, sizeof(dir)) != 0) {
        return 0;
    }
    memset(&l, 0, sizeof(l));
    if (max <= 0 || (l.times = (long *)malloc((size_t)max * sizeof *l.times)) == NULL) {
        return 0;
    }
    l.names = names;
    l.max = max;
    l.dir = dir;
    (void)bw_plat_list_dir(dir, game_list_one, &l);
    free(l.times);
    return l.n;
}

int bw_mp_game_select(const char *name)
{
    if (name == NULL || name[0] == '\0' ||
        strlen(name) >= BW_MP_GAME_NAME_MAX) {
        return -1;
    }
    snprintf(g_game, sizeof(g_game), "%s", name);
    g_mp.host_id[0] = '\0';         /* each game has its own */
    fprintf(stderr, "eidos: multiplayer: the host's game is \"%s\"\n", g_game);
    return 0;
}

int bw_mp_game_create(const char *name, char *out, u32 size)
{
    char clean[BW_MP_GAME_NAME_MAX], dir[440], path[520];
    int i, n = 0, k;

    /* a folder name: letters, digits, space, '-' and '_' */
    for (i = 0; name != NULL && name[i] != '\0' && n < BW_MP_GAME_NAME_MAX - 4; i++) {
        char c = name[i];

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_') {
            clean[n++] = c;
        }
    }
    while (n > 0 && clean[n - 1] == ' ') {
        n--;
    }
    clean[n] = '\0';
    if (n == 0 || clean[0] == ' ') {
        snprintf(clean, sizeof(clean), "Game");
        n = 4;
    }
    if (games_dir(dir, sizeof(dir)) != 0) {
        return -1;
    }
    /* a name already taken gets a number */
    for (k = 1; k < 100; k++) {
        char cand[BW_MP_GAME_NAME_MAX];

        if (k == 1) {
            snprintf(cand, sizeof(cand), "%s", clean);
        } else {
            snprintf(cand, sizeof(cand), "%.19s %d", clean, k);
        }
        snprintf(path, sizeof(path), "%s/%s", dir, cand);
        if (bw_plat_path_kind(path) == BW_PATH_NONE) {
            (void)bw_plat_mkdirs(path);
            if (out != NULL && size > 0) {
                snprintf(out, size, "%s", cand);
            }
            fprintf(stderr, "eidos: multiplayer: new game \"%s\"\n", cand);
            return bw_mp_game_select(cand);
        }
    }
    return -1;
}

const char *bw_mp_game(void)
{
    return g_game;
}

static u8 *read_whole(const char *path, u32 *size);

int bw_mp_game_restore(const char *name, char *why, u32 size)
{
    char dir[440], src[512], dst[520], old[540];
    u8 *buf;
    u32 n = 0;
    int k;

    if (why != NULL && size > 0) {
        why[0] = '\0';
    }
    if (name == NULL || name[0] == '\0' || strlen(name) >= BW_MP_GAME_NAME_MAX || games_dir(dir, sizeof(dir)) != 0
        || snprintf(dst, sizeof(dst), "%s/%s", dir, name) >= (int)sizeof(dst)
        || bw_plat_path_kind(dst) != BW_PATH_DIR) {
        if (why != NULL) snprintf(why, size, "%s", "Game not found.");
        return -1;
    }
    /* the save on the title's Continue card: the slot in force, read only */
    if (bw_slots_outside() || !bw_slots_used(bw_slots_current())
        || bw_slots_path(bw_slots_current(), src, sizeof(src)) != 0
        || (buf = read_whole(src, &n)) == NULL) {
        if (why != NULL) snprintf(why, size, "%s", "No save on the Continue card.");
        return -1;
    }
    if (n == 0 || bw_save_bytes_loadable(buf, n) != 1) {
        free(buf);
        if (why != NULL) snprintf(why, size, "%s", "Could not load the Continue card save.");
        return -1;
    }
    snprintf(dst, sizeof(dst), "%s/%s/host.sav", dir, name);
    if (bw_plat_path_kind(dst) == BW_PATH_FILE) {
        /* the game's own save stays, under a free name beside it */
        for (k = 1; k < 1000; k++) {
            snprintf(old, sizeof(old), "%s/%s/host-before-restore-%d.sav", dir, name, k);
            if (bw_plat_path_kind(old) == BW_PATH_NONE) {
                break;
            }
        }
        if (k == 1000 || rename(dst, old) != 0) {
            free(buf);
            if (why != NULL) snprintf(why, size, "%s", "Could not back up the co-op save.");
            return -1;
        }
        fprintf(stderr, "eidos: multiplayer: \"%s\": its save is kept as %s\n", name, old);
    }
    if (bw_save_write_atomic(dst, buf, n) != 0) {
        free(buf);
        if (why != NULL) snprintf(why, size, "%s", "Could not write the save.");
        return -1;
    }
    free(buf);
    fprintf(stderr, "eidos: multiplayer: \"%s\" goes on from %s\n", name, src);
    return 0;
}

static u8 *read_whole(const char *path, u32 *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    u8 *buf;

    *size = 0;
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 ||
        n > (long)BW_MP_SAVE_MAX || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (u8 *)malloc((size_t)n);
    if (buf != NULL && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (buf != NULL) {
        *size = (u32)n;
    }
    return buf;
}

/* 32 hexadecimal digits from the OS random source (the session tokens'). */
static void random_hex(char out[33])
{
    bw_mod_net_random_hex(out);
}

/* The host's lasting id: made once, kept in the multiplayer folder. */
static const char *host_id(void)
{
    char path[512];
    FILE *f;

    if (g_mp.host_id[0] != '\0') {
        return g_mp.host_id;
    }
    if (game_path(path, sizeof(path), "host_id.txt") == 0 &&
        (f = fopen(path, "rb")) != NULL) {
        if (fscanf(f, "%32s", g_mp.host_id) != 1) {
            g_mp.host_id[0] = '\0';
        }
        fclose(f);
    }
    if (strlen(g_mp.host_id) != 32) {
        random_hex(g_mp.host_id);
        if (game_path(path, sizeof(path), "host_id.txt") == 0) {
            (void)bw_save_write_atomic(path, g_mp.host_id, 32);
        }
    }
    return g_mp.host_id;
}

/* What a secret is to the host: a fingerprint, so the host's save never
 * holds the secret itself. */
static void fingerprint(const char *secret, char out[33])
{
    static const char digits[] = "0123456789abcdef";
    u64 a = 0xcbf29ce484222325ull, b = 0x84222325cbf29ce4ull;
    const char *s;
    int i;

    for (s = secret; *s != '\0'; s++) {
        a = (a ^ (u8)*s) * 0x100000001b3ull;
        b = (b ^ (u8)*s) * 0x100000001b3ull;
        b ^= b >> 29;
    }
    for (i = 0; i < 16; i++) {
        out[i] = digits[(a >> (60 - 4 * i)) & 0xFu];
        out[16 + i] = digits[(b >> (60 - 4 * i)) & 0xFu];
    }
    out[32] = '\0';
}

/* A joiner's secret for one host: kept in the multiplayer folder, made the
 * first time that host is met. */
static void joiner_secret(const char *hid, char out[33])
{
    char path[512];
    char line[128];
    FILE *f;

    out[0] = '\0';
    if (mp_path(path, sizeof(path), "secrets.txt") != 0) {
        random_hex(out);
        return;
    }
    if ((f = fopen(path, "rb")) != NULL) {
        while (fgets(line, sizeof(line), f) != NULL) {
            char h[40], s[40];

            if (sscanf(line, "%39s %39s", h, s) == 2 && strcmp(h, hid) == 0 &&
                strlen(s) == 32) {
                memcpy(out, s, 33);
                break;
            }
        }
        fclose(f);
    }
    if (out[0] == '\0') {
        random_hex(out);
        if ((f = fopen(path, "ab")) != NULL) {
            fprintf(f, "%s %s\n", hid, out);
            fclose(f);
        }
    }
}

/* A file to one peer, in pieces, a few per frame (bw_mp_frame). */
/* Whether a file is on its way to the peer. */
static int sending_to(u32 peer)
{
    u32 i;

    for (i = 0; i < BW_MP_SENDS_MAX; i++) {
        if (g_sends[i].used && g_sends[i].peer == peer) {
            return 1;
        }
    }
    return 0;
}

/* One file at a time per peer: its confirmations ("saveack <got>
 * <total>") name no file, so a second one would take the first one's.  A
 * new file for the peer replaces the one on its way. */
static void send_bytes(u32 peer, const u8 *buf, u32 size)
{
    u32 i;

    for (i = 0; i < BW_MP_SENDS_MAX; i++) {
        if (g_sends[i].used && g_sends[i].peer == peer) {
            free(g_sends[i].buf);
            memset(&g_sends[i], 0, sizeof(g_sends[i]));
        }
    }
    if (size == 0) {
        (void)g_net->send(peer, "save 0 0 0\n", 11);
        return;
    }
    for (i = 0; i < BW_MP_SENDS_MAX; i++) {
        if (!g_sends[i].used) {
            g_sends[i].buf = (u8 *)malloc(size);
            if (g_sends[i].buf == NULL) {
                return;
            }
            memcpy(g_sends[i].buf, buf, size);
            g_sends[i].peer = peer;
            g_sends[i].size = size;
            g_sends[i].off = 0;
            g_sends[i].crc = crc32_of(buf, size);
            g_sends[i].used = 1;
            return;
        }
    }
}

static void sends_pump(void)
{
    u32 budget = BW_MP_PIECES_PER_FRAME;
    u32 i;

    for (i = 0; i < BW_MP_SENDS_MAX && budget > 0; i++) {
        BwMpSend *s = &g_sends[i];

        if (s->used && s->off - s->acked >= BW_MP_WINDOW) {
            /* the window is full: wait for the receiver; send the
             * unconfirmed pieces again when nothing comes */
            if (s->last_ms == 0) {
                s->last_ms = g_mp.now_ms;
            }
            if (g_mp.now_ms >= s->last_ms + BW_MP_RESEND_MS) {
                fprintf(stderr, "eidos: multiplayer: no answer for a save "
                        "piece; sending it again from %u\n", (unsigned)s->acked);
                s->off = s->acked;
                s->last_ms = g_mp.now_ms;
            }
            continue;
        }
        while (s->used && budget > 0 && s->off - s->acked < BW_MP_WINDOW &&
               s->off < s->size) {
            u8 msg[BW_MP_PIECE + 64];
            u32 n = s->size - s->off;
            int h;

            if (n > BW_MP_PIECE) {
                n = BW_MP_PIECE;
            }
            h = snprintf((char *)msg, 64, "save %u %u %u\n", (unsigned)s->size,
                         (unsigned)s->off, (unsigned)s->crc);
            memcpy(msg + h, s->buf + s->off, n);
            if (g_net->send(s->peer, msg, (u32)h + n) != 0) {
                break;                  /* tried again next frame */
            }
            g_sent_bytes.save += (u32)h + n;
            s->off += n;
            budget--;
        }
    }
}

/* The receiver confirmed `got` bytes of the save it is getting from us:
 * "saveack <got> <total>".  The whole file confirmed ends the transfer. */
static void on_save_ack(u32 peer, const char *msg, u32 size)
{
    char text[64];
    unsigned got = 0, total = 0, crc = 0;
    int have_crc;
    u32 i;

    copy_n(text, sizeof(text), msg, size);
    have_crc = sscanf(text, "saveack %u %u %u", &got, &total, &crc);
    if (have_crc < 2) {
        return;
    }
    for (i = 0; i < BW_MP_SENDS_MAX; i++) {
        BwMpSend *s = &g_sends[i];

        if (!s->used || s->peer != peer || s->size != total ||
            (have_crc == 3 && s->crc != crc)) {
            continue;           /* another file's confirmation */
        }
        if (got > s->acked) {
            s->acked = got;
            s->last_ms = g_mp.now_ms;
            s->dups = 0;
        } else if (got == s->acked && got < s->off &&
                   ++s->dups >= BW_MP_RESEND_DUPS) {
            /* the receiver dropped a piece: send again from what it has.
             * A confirmation of fewer bytes than were sent is normal: the
             * other pieces are on their way. */
            s->off = got;
            s->dups = 0;
        }
        if (s->acked >= s->size) {
            free(s->buf);
            memset(s, 0, sizeof(*s));
        }
        return;
    }
}

static void sends_clear(void)
{
    u32 i;

    for (i = 0; i < BW_MP_SENDS_MAX; i++) {
        free(g_sends[i].buf);
    }
    memset(g_sends, 0, sizeof(g_sends));
    for (i = 0; i <= BW_MP_PLAYERS_MAX; i++) {
        free(g_recv[i].buf);
    }
    memset(g_recv, 0, sizeof(g_recv));
}

/* A failed write of a joiner's save is tried again after this long: the
 * host asks for the whole file. */
#define BW_MP_STORE_AGAIN_MS 15000u
/* A joiner's save that is there and cannot be read now is tried again. */
#define BW_MP_SEND_AGAIN_MS 1000u

static u64 g_store_again[BW_MP_PLAYERS_MAX];    /* by peer - 1; 0: nothing owed */
static u64 g_send_again[BW_MP_PLAYERS_MAX];

/* The host keeps a joiner's save.  The new one is written whole beside the
 * old ones first; only then the old one goes to .1 (and .1 to .2, .2 to
 * .3).  0 when it is kept, -1 when it is not (a full disk): then the files
 * are as they were. */
static int host_store(const BwMpPlayer *p, const u8 *buf, u32 size)
{
    char path[512], fresh[520], a[520], b[520];
    char name[48];
    int i;

    if (p->fp[0] == '\0') {
        return -1;
    }
    snprintf(name, sizeof(name), "%s.sav", p->fp);
    if (game_path(path, sizeof(path), name) != 0) {
        return -1;
    }
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    if (bw_save_write_atomic(fresh, buf, size) != 0) {
        fprintf(stderr, "eidos: multiplayer: %s's save could not be written\n",
                p->name);
        (void)remove(fresh);
        return -1;
    }
    for (i = 3; i > 0; i--) {
        snprintf(a, sizeof(a), "%s.%d", path, i);
        if (i == 1) {
            snprintf(b, sizeof(b), "%s", path);
        } else {
            snprintf(b, sizeof(b), "%s.%d", path, i - 1);
        }
        (void)remove(a);
        (void)rename(b, a);
    }
    if (bw_plat_replace_file(fresh, path) != 0) {
        /* (`fresh` stays: host_load finds it while `path` is missing) */
        fprintf(stderr, "eidos: multiplayer: %s's save could not be put in place\n",
                p->name);
        return -1;
    }
    {
        /* the game the save belongs to: its letter and a line end.  A file
         * of the letter alone is from 0.3.0 or before, which wrote B for
         * every game */
        char gpath[520];
        const char mark[2] = { p->game, '\n' };

        snprintf(gpath, sizeof(gpath), "%s.game", path);
        (void)bw_save_write_atomic(gpath, mark, sizeof(mark));
    }
    fprintf(stderr, "eidos: multiplayer: %s's save is kept (%u bytes)\n",
            p->name, (unsigned)size);
    return 0;
}

/* The save the host has for a joiner (malloc): 1, 0 when it has none, -1
 * when one is there and cannot be read now (another program holds it).
 * With the save itself missing (a stop in the middle of host_store, a disk
 * that was full under an older version), the newest copy beside it. */
static int host_load(const BwMpPlayer *p, u8 **buf, u32 *size)
{
    static const char *const k_end[] = { "", ".new", ".1", ".2", ".3" };
    char path[512], file[520], name[48];
    int i;

    *buf = NULL;
    *size = 0;
    if (p->fp[0] == '\0') {
        return 0;
    }
    snprintf(name, sizeof(name), "%s.sav", p->fp);
    if (game_path(path, sizeof(path), name) != 0) {
        return 0;
    }
    for (i = 0; i < (int)(sizeof(k_end) / sizeof(k_end[0])); i++) {
        struct stat st;

        snprintf(file, sizeof(file), "%s%s", path, k_end[i]);
        if (bw_plat_path_kind(file) != BW_PATH_FILE) {
            continue;
        }
        *buf = read_whole(file, size);
        if (*buf != NULL) {
            return 1;
        }
        if (stat(file, &st) != 0 || st.st_size > 0) {
            return -1;
        }
    }
    return 0;
}

/* The host sends a joiner its save (or nothing: a new game). */
static void host_send_save(const BwMpPlayer *p)
{
    u8 *buf;
    u32 size;
    int have = host_load(p, &buf, &size);

    if (p->peer >= 1 && p->peer <= BW_MP_PLAYERS_MAX) {
        g_send_again[p->peer - 1] = have < 0 ? g_mp.now_ms + BW_MP_SEND_AGAIN_MS : 0;
    }
    if (have < 0) {
        /* never "a new game" for a save that is there */
        fprintf(stderr, "eidos: multiplayer: %s's save cannot be read now; trying again\n", p->name);
        return;
    }
    fprintf(stderr, "eidos: multiplayer: sending %s their save (%s)\n",
            p->name, size > 0 ? "their last save" : "none yet: a new game");
    send_bytes(p->peer, buf, size);
    free(buf);
}

/* The host, each frame: what a disk refused is tried again. */
static void host_saves_frame(void)
{
    int i;

    for (i = 0; i < (int)BW_MP_PLAYERS_MAX; i++) {
        const BwMpPlayer *p = player((u32)i + 1u);

        if (p == NULL || p->peer != (u32)i + 1u || !p->connected) {
            g_store_again[i] = g_send_again[i] = 0;
            continue;
        }
        if (g_store_again[i] != 0 && g_mp.now_ms >= g_store_again[i]) {
            g_store_again[i] = 0;
            (void)g_net->send(p->peer, "savefull", 8);
        }
        if (g_send_again[i] != 0 && g_mp.now_ms >= g_send_again[i]) {
            host_send_save(p);
        }
    }
}

/* The host's own game in the multiplayer save: host.sav, not one of the
 * single-player slots. */
static void host_install(void)
{
    char path[512];
    FILE *f;
    int have = 0;

    if (game_path(path, sizeof(path), "host.sav") != 0) {
        return;
    }
    if ((f = fopen(path, "rb")) != NULL) {
        have = fseek(f, 0, SEEK_END) == 0 && ftell(f) > 0;
        fclose(f);
    }
    fprintf(stderr, "eidos: multiplayer: the host plays %s\n",
            have ? "its multiplayer save" : "a new game");
    coop_file_set(path);
    g_mp.in_game = 1;
    g_mp.last_writes = bw_arm7_backup_writes != NULL ? bw_arm7_backup_writes() : 0;
    /* the title menu goes straight into it: Continue, or New Game */
    g_mp.started = 1;
}

/* A joiner's game starts on the save the host sent: the file is the
 * backup chip's from now on, and the game boots on it (or on a new game
 * when the host has none for this player yet). */
static void up_base_set(const u8 *buf, u32 size);

/*
 * A save the host does not have yet.  A joiner's game writes its save into
 * session.sav and the host gets it later (an upload every few seconds at
 * most, then the host's write).  A trade with another player commits both
 * games at once (the game's own net save, GFL_NET_SAVE): if this game then
 * closed before the host kept its save, the host would keep this player's
 * old save next to the partner's new one, and the Pokemon that went over
 * would be in neither.  So the joiner notes, in session.unsent, the host's
 * id while a save it wrote is not kept by that host yet ("savekept" from
 * the host clears it), and when it joins that host's game again it keeps
 * its own session.sav and sends it, instead of the host's older copy.
 */
static int unsent_path(char *out, u32 size)
{
    return mp_path(out, size, "session.unsent");
}

/* The note: "<host id> <crc32 of session.sav>", written when the game
 * wrote its save (and again when the host asks for the whole file). */
static void unsent_mark(void)
{
    char path[512], text[64];
    u8 *buf;
    u32 n = 0;
    int k;

    if (g_mp.host_id[0] == '\0' || mp_path(path, sizeof(path), "session.sav") != 0) {
        return;
    }
    buf = read_whole(path, &n);
    if (buf == NULL) {
        return;
    }
    k = snprintf(text, sizeof(text), "%s %08x", g_mp.host_id, (unsigned)crc32_of(buf, n));
    free(buf);
    if (unsent_path(path, sizeof(path)) == 0) {
        (void)bw_save_write_atomic(path, text, (u32)k);
    }
}

static void unsent_clear(void)
{
    char path[512];

    if (unsent_path(path, sizeof(path)) == 0) {
        (void)remove(path);
    }
}

/* 1 when session.sav holds a save this host has not kept: the note names
 * this host and the file is still the one the note was written for (a
 * game of another host since would have replaced it). */
static int unsent_for_this_host(void)
{
    char path[512], text[64], want[64];
    u8 *buf;
    u32 n = 0;

    if (g_mp.host_id[0] == '\0' || unsent_path(path, sizeof(path)) != 0) {
        return 0;
    }
    buf = read_whole(path, &n);
    if (buf == NULL) {
        return 0;
    }
    copy_n(text, sizeof(text), (const char *)buf, n);
    free(buf);
    if (mp_path(path, sizeof(path), "session.sav") != 0 || (buf = read_whole(path, &n)) == NULL) {
        return 0;
    }
    snprintf(want, sizeof(want), "%s %08x", g_mp.host_id, (unsigned)crc32_of(buf, n));
    free(buf);
    return strcmp(text, want) == 0;
}

/* The file a save waits in while the player is in another host's game:
 * "unsent-<host id>.sav".  -1 when the id is not one a host makes (32 hex
 * digits): the name comes from the network. */
static int unsent_aside(char *out, u32 size, const char *id)
{
    char name[64];

    if (strlen(id) != 32 || strspn(id, "0123456789abcdef") != 32) {
        return -1;
    }
    snprintf(name, sizeof(name), "unsent-%s.sav", id);
    return mp_path(out, size, name);
}

/*
 * A joiner has one session.sav for every host.  Before this host's game
 * takes it, a save in it that another host has not kept is put aside under
 * that host's id, and one put aside for this host comes back, with its
 * note.
 */
static void unsent_swap(void)
{
    char path[512], note[512], aside[512], text[64], id[33], want[64];
    u8 *buf;
    u32 n = 0;

    if (mp_path(path, sizeof(path), "session.sav") != 0 || unsent_path(note, sizeof(note)) != 0) {
        return;
    }
    buf = read_whole(note, &n);
    if (buf != NULL) {
        copy_n(text, sizeof(text), (const char *)buf, n);
        free(buf);
        copy_n(id, sizeof(id), text, strcspn(text, " "));
        if (strcmp(id, g_mp.host_id) != 0 && unsent_aside(aside, sizeof(aside), id) == 0
            && (buf = read_whole(path, &n)) != NULL) {
            snprintf(want, sizeof(want), "%s %08x", id, (unsigned)crc32_of(buf, n));
            free(buf);
            if (strcmp(text, want) == 0 && bw_plat_replace_file(path, aside) == 0) {
                fprintf(stderr, "eidos: multiplayer: a save another host has not kept yet is put aside\n");
                unsent_clear();
            }
        }
    }
    if (unsent_aside(aside, sizeof(aside), g_mp.host_id) == 0 && bw_plat_path_kind(aside) == BW_PATH_FILE
        && bw_plat_replace_file(aside, path) == 0) {
        unsent_mark();
    }
}

static void joiner_install(const u8 *buf, u32 size)
{
    char path[512];

    if (mp_path(path, sizeof(path), "session.sav") != 0) {
        return;
    }
    unsent_swap();
    if (unsent_for_this_host()) {
        u32 have = 0;
        u8 *mine = read_whole(path, &have);

        if (mine != NULL && have > 0) {
            /* this game's newer save: it boots on it and the host gets it */
            fprintf(stderr, "eidos: multiplayer: this game has a save the host does not have yet: "
                            "it plays it and sends it to the host\n");
            free(mine);
            coop_file_set(path);
            up_base_set(buf, size);     /* the host's copy: the changes go from it */
            g_mp.up_due = 1;
            g_mp.up_last_ms = 0;
            g_mp.up_full = size == 0;
            g_mp.in_game = 1;
            g_mp.last_writes = bw_arm7_backup_writes != NULL ? bw_arm7_backup_writes() : 0;
            g_mp.started = 1;
            return;
        }
        free(mine);
    }
    fprintf(stderr, "eidos: multiplayer: the host sent %s\n",
            size > 0 ? "this player's save" : "no save: a new game");
    if (size == 0) {
        (void)remove(path);
    } else if (bw_save_write_atomic(path, buf, size) != 0) {
        fprintf(stderr, "eidos: multiplayer: the save could not be written\n");
        return;
    }
    unsent_clear();                     /* the file is the host's copy now */
    coop_file_set(path);
    up_base_set(buf, size);         /* what the host has of this save */
    g_mp.in_game = 1;
    g_mp.last_writes = bw_arm7_backup_writes != NULL ? bw_arm7_backup_writes() : 0;
    g_mp.started = 1;
}

/*
 * A joiner's save goes to the host as what changed.  A save is the whole
 * 512 KB backup image, but a save changes a few blocks of it, so the
 * joiner keeps the image the host has (g_up_base: the one the host sent,
 * then the last one uploaded) and sends the runs of bytes that differ:
 *
 *   "DLT1", total size, base crc, new crc, then runs of
 *   <offset u32> <length u32> <bytes>
 *
 * (little endian) as an ordinary transfer.  The host applies it to its copy
 * of the player's save; when its copy is not the base (a lost transfer, a
 * restored file) it says "savefull" and the joiner sends the whole file.
 */
#define BW_MP_DELTA_MAGIC "DLT1"
#define BW_MP_DELTA_HEAD  16u
/* Equal bytes that end a run (a shorter gap is cheaper sent than skipped). */
#define BW_MP_DELTA_GAP   24u
/* A joiner's changes go to the host at most this often. */
#define BW_MP_UPLOAD_EVERY_MS 5000u

static u8  *g_up_base;
static u32  g_up_base_size;

static void put_u32(u8 *dst, u32 v)
{
    memcpy(dst, &v, sizeof(v));
}

static u32 get_u32(const u8 *src)
{
    u32 v;

    memcpy(&v, src, sizeof(v));
    return v;
}

static void up_base_set(const u8 *buf, u32 size)
{
    free(g_up_base);
    g_up_base = NULL;
    g_up_base_size = 0;
    if (buf != NULL && size > 0) {
        g_up_base = (u8 *)malloc(size);
        if (g_up_base != NULL) {
            memcpy(g_up_base, buf, size);
            g_up_base_size = size;
        }
    }
}

/* The difference between `base` and `now` (the same size) as a delta
 * message; NULL when it would not be smaller than the file.  *out_size is
 * its size. */
static u8 *delta_make(const u8 *base, const u8 *now, u32 size, u32 *out_size)
{
    u8 *out = (u8 *)malloc(size);
    u32 n = BW_MP_DELTA_HEAD;
    u32 i = 0;

    if (out == NULL) {
        return NULL;
    }
    memcpy(out, BW_MP_DELTA_MAGIC, 4);
    put_u32(out + 4, size);
    put_u32(out + 8, crc32_of(base, size));
    put_u32(out + 12, crc32_of(now, size));
    while (i < size) {
        u32 start, end, eq;

        if (base[i] == now[i]) {
            i++;
            continue;
        }
        start = i;
        end = i + 1;
        eq = 0;
        for (i = end; i < size && eq < BW_MP_DELTA_GAP; i++) {
            if (base[i] == now[i]) {
                eq++;
            } else {
                eq = 0;
                end = i + 1;
            }
        }
        if (n + 8u + (end - start) >= size) {
            free(out);
            return NULL;            /* the whole file is cheaper */
        }
        put_u32(out + n, start);
        put_u32(out + n + 4, end - start);
        memcpy(out + n + 8, now + start, end - start);
        n += 8u + (end - start);
        i = end;
    }
    *out_size = n;
    return out;
}

/* A delta applied to `base`: the new file (malloc), or NULL when it does
 * not fit the base or arrives damaged. */
static u8 *delta_apply(const u8 *base, u32 base_size, const u8 *d, u32 dsize)
{
    u8 *out;
    u32 total, at = BW_MP_DELTA_HEAD;

    if (dsize < BW_MP_DELTA_HEAD) {
        return NULL;
    }
    total = get_u32(d + 4);
    if (total != base_size || total == 0 || crc32_of(base, total) != get_u32(d + 8)) {
        return NULL;
    }
    out = (u8 *)malloc(total);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, base, total);
    while (at + 8u <= dsize) {
        u32 off = get_u32(d + at), len = get_u32(d + at + 4);

        if (off > total || len > total - off || len > dsize - at - 8u) {
            free(out);
            return NULL;
        }
        memcpy(out + off, d + at + 8, len);
        at += 8u + len;
    }
    if (at != dsize || crc32_of(out, total) != get_u32(d + 12)) {
        free(out);
        return NULL;
    }
    return out;
}

/* The test's check of the delta: `now` made into a delta of `base`, the
 * delta applied to `base` again.  1 when the file comes back whole, 0 when
 * it does not, -1 when no delta is made (the whole file is cheaper); the
 * delta's size goes to *dsize.  A delta that damaged in one byte must be
 * refused (bad_ok: 1 when it was). */
int bw_mp_delta_test(const u8 *base, const u8 *now, u32 size, u32 *dsize, int *bad_ok)
{
    u8 *d = delta_make(base, now, size, dsize);
    u8 *back;
    int ok;

    if (d == NULL) {
        return -1;
    }
    back = delta_apply(base, size, d, *dsize);
    ok = back != NULL && memcmp(back, now, size) == 0;
    free(back);
    d[*dsize - 1] ^= 0x55;
    back = delta_apply(base, size, d, *dsize);
    *bad_ok = back == NULL;
    free(back);
    free(d);
    return ok;
}

/* A joiner's game wrote its save: the host gets the change soon. */
static void joiner_upload(void)
{
    g_mp.up_due = 1;
    unsent_mark();
}

/* The upload itself (at most every BW_MP_UPLOAD_EVERY_MS, one at a time;
 * `now` skips the wait, when the player leaves). */
static void joiner_upload_send(int now)
{
    char path[512];
    u8 *buf;
    u32 size = 0;

    /* Test switch EIDOS_MP_TEST_NO_UPLOAD=1: this joiner's saves never leave
     * (a game closed after a trade's save, before its upload: the loss case
     * session.unsent covers; docs/test-switches.md) */
    if (getenv("EIDOS_MP_TEST_NO_UPLOAD") != NULL) {
        return;
    }
    if (!g_mp.up_due || (!now && g_mp.now_ms < g_mp.up_last_ms + BW_MP_UPLOAD_EVERY_MS) ||
        sending_to(1) || mp_path(path, sizeof(path), "session.sav") != 0) {
        return;
    }
    g_mp.up_due = 0;
    g_mp.up_last_ms = g_mp.now_ms;
    if (g_mp.lw_on) {
        g_mp.lw_sent = 1;               /* a link save's wait: this upload is the one to keep */
        g_mp.lw_kept = 0;
    }
    buf = read_whole(path, &size);
    if (buf == NULL) {
        return;
    }
    g_mp.up_crc = crc32_of(buf, size);  /* the host's "savekept" names this sum */
    if (!g_mp.up_full && g_up_base != NULL && g_up_base_size == size) {
        u32 dsize = 0;
        u8 *d = delta_make(g_up_base, buf, size, &dsize);

        if (d != NULL) {
            fprintf(stderr, "eidos: multiplayer: sending the host the save's changes (%u of %u bytes)\n",
                    (unsigned)dsize, (unsigned)size);
            send_bytes(1, d, dsize);
            free(d);
            up_base_set(buf, size);
            free(buf);
            return;
        }
    }
    g_mp.up_full = 0;
    fprintf(stderr, "eidos: multiplayer: sending the host the whole save (%u bytes)\n",
            (unsigned)size);
    send_bytes(1, buf, size);
    up_base_set(buf, size);
    free(buf);
}

static void joiner_upload_frame(void)
{
    joiner_upload_send(0);
}

/*
 * A link trade's save (the game's net save, both games at once) is done.
 * On a joiner its save is only safe once the host has kept it: the trade
 * holds its "Stopping communications... Please wait" until the host says
 * "savekept", for at most BW_MP_LINK_SAVE_WAIT_MS.  The upload leaves at
 * once (not after the usual 5 seconds).  At the limit the trade goes on;
 * session.unsent still names the save, and the next join sends it.  The
 * host's own save is on its disk: it never waits.  Docs: multiplayer.md,
 * "Saving".
 */
int bw_mp_link_save_settled(void)
{
    int ok;

    if (g_mp.state == BW_MP_OFF || g_mp.host || !g_mp.in_game) {
        return 1;
    }
    if (!g_mp.lw_on) {
        g_mp.lw_on = 1;
        g_mp.lw_kept = 0;
        g_mp.lw_sent = sending_to(1);   /* (an upload already on its way counts) */
        /* the host has every upload already (no note): only a write not
         * seen yet is left to wait for */
        g_mp.lw_kept = !g_mp.up_due && !g_mp.lw_sent && !unsent_for_this_host();
        g_mp.lw_t0 = g_mp.now_ms;
    }
    if (g_mp.up_due) {
        joiner_upload_send(1);          /* every change of the save, at once */
    }
    /* kept: the host kept the last upload, and the save has nothing newer:
     * no write being made, none not yet seen, none waiting to leave */
    ok = g_mp.lw_kept && !g_mp.up_due && !sending_to(1) &&
         (bw_arm7_backup_dirty == NULL || !bw_arm7_backup_dirty()) &&
         (bw_arm7_backup_writes == NULL || bw_arm7_backup_writes() == g_mp.last_writes);
    if (ok || g_mp.now_ms >= g_mp.lw_t0 + BW_MP_LINK_SAVE_WAIT_MS) {
        fprintf(stderr, "eidos: multiplayer: the link save: %s after %u ms\n",
                ok ? "the host kept it" : "no word from the host, going on (the save stays noted)",
                (unsigned)(g_mp.now_ms - g_mp.lw_t0));
        g_mp.lw_on = 0;
        return 1;
    }
    return 0;
}

/* One piece of a save: "save <total> <offset> <crc>\n<bytes>".  The whole
 * file goes to `done` when its last piece is in and the sum matches. */
static void on_save_piece(u32 peer, const u8 *msg, u32 size,
                          void (*done)(u32 peer, const u8 *buf, u32 size))
{
    const u8 *nl = (const u8 *)memchr(msg, '\n', size);
    unsigned total = 0, off = 0, crc = 0;
    char head[64];
    BwMpRecv *r;
    u32 n;

    if (nl == NULL || peer > BW_MP_PLAYERS_MAX) {
        return;
    }
    copy_n(head, sizeof(head), (const char *)msg, (size_t)(nl - msg));
    if (sscanf(head, "save %u %u %u", &total, &off, &crc) != 3) {
        return;
    }
    if (total == 0) {
        done(peer, NULL, 0);
        return;
    }
    if (total > BW_MP_SAVE_MAX) {
        return;     /* (no save is that large) */
    }
    r = &g_recv[peer];
    if (off != 0 && r->buf != NULL && r->crc != crc) {
        return;     /* a late piece of a file the sender has given up */
    }
    if (off == 0 || r->buf == NULL || r->total != total || r->crc != crc) {
        free(r->buf);
        r->buf = (u8 *)malloc(total);
        r->total = total;
        r->got = 0;
        r->crc = crc;
        if (r->buf == NULL) {
            return;
        }
    }
    n = size - (u32)(nl + 1 - msg);
    if (off == r->got && off + n <= total) {
        memcpy(r->buf + off, nl + 1, n);
        r->got += n;
    }
    {
        /* what has arrived, so the sender sends on (or again) */
        char ack[48];
        int a = snprintf(ack, sizeof(ack), "saveack %u %u %u", (unsigned)r->got,
                         total, crc);

        (void)g_net->send(peer, ack, (u32)a);
    }
    if (r->got == total) {
        if (crc32_of(r->buf, total) == crc) {
            done(peer, r->buf, total);
        } else {
            fprintf(stderr, "eidos: multiplayer: a save arrived damaged\n");
        }
        free(r->buf);
        memset(r, 0, sizeof(*r));
    }
}

/* The host's copy of a player's save (malloc), or NULL. */
static u8 *host_read_save(const BwMpPlayer *p, u32 *size)
{
    char path[512], name[48];

    if (p->fp[0] == '\0') {
        return NULL;
    }
    snprintf(name, sizeof(name), "%s.sav", p->fp);
    if (game_path(path, sizeof(path), name) != 0) {
        return NULL;
    }
    return read_whole(path, size);
}

static void host_got_save(u32 peer, const u8 *buf, u32 size)
{
    BwMpPlayer *p = player(peer);
    u8 *applied = NULL;

    if (p == NULL || p->peer != peer) {
        return;
    }
    /* Test switch EIDOS_MP_TEST_HOST_DROPS=1: this host takes no upload (as
     * a host cut off before a joiner's save arrived; docs/test-switches.md) */
    if (getenv("EIDOS_MP_TEST_HOST_DROPS") != NULL) {
        fprintf(stderr, "eidos: multiplayer: test: %s's save dropped\n", p->name);
        return;
    }
    if (size >= BW_MP_DELTA_HEAD && memcmp(buf, BW_MP_DELTA_MAGIC, 4) == 0) {
        /* the changes since the save the host has */
        u32 bsize = 0;
        u8 *base = host_read_save(p, &bsize);

        if (base != NULL) {
            applied = delta_apply(base, bsize, buf, size);
            free(base);
        }
        if (applied == NULL) {
            fprintf(stderr, "eidos: multiplayer: %s's save changes do not fit; asking for the whole save\n",
                    p->name);
            (void)g_net->send(peer, "savefull", 8);
            return;
        }
        size = get_u32(buf + 4);
        buf = applied;
    }
    if (size > 0) {
        if (host_store(p, buf, size) != 0) {
            g_store_again[peer - 1] = g_mp.now_ms + BW_MP_STORE_AGAIN_MS;
            free(applied);
            return;                 /* (the joiner keeps its own copy) */
        }
        g_store_again[peer - 1] = 0;
        /* the joiner may forget its own copy now (unsent_mark).  The sum
         * of the file kept goes with it: a joiner that saved and sent again
         * in between must not take this answer for its newer upload. */
        {
            char kept[24];
            int k = snprintf(kept, sizeof(kept), "savekept%08x", (unsigned)crc32_of(buf, size));

            (void)g_net->send(peer, kept, (u32)k);
        }
        if (g_mp.save_pending[peer - 1]) {
            g_mp.save_pending[peer - 1] = 0;
            if (bw_mp_saves_pending() == 0) {
                fprintf(stderr, "eidos: multiplayer: every player's save is in\n");
            }
        }
    }
    free(applied);
}

static void joiner_got_save(u32 peer, const u8 *buf, u32 size)
{
    (void)peer;
    if (!g_mp.in_game) {
        joiner_install(buf, size);
    }
}

void bw_mp_set_boot(void (*fn)(int new_game))
{
    g_boot = fn;
}

/* ------------------------------------------------------------------ */
/* The host                                                            */
/* ------------------------------------------------------------------ */

/* Tell every player the roster and the state. */
static void host_broadcast_roster(void)
{
    char msg[BW_MP_MSG_MAX];
    size_t at;
    u32 i;
    int w;

    w = snprintf(msg, sizeof(msg), "roster %s\n", state_word(g_mp.state));
    if (w < 0) {
        return;
    }
    at = (size_t)w;
    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        const BwMpPlayer *p = &g_mp.players[i];

        if (p->peer == 0) {
            continue;
        }
        {
            char lt[LOOK_TEXT_MAX];

            look_text(p->look, lt);
            w = snprintf(msg + at, sizeof(msg) - at, "%u\t%d\t%d\t%c\t%d\t%s\t%s\n",
                         (unsigned)p->peer, p->connected, p->on_roster,
                         p->game != 0 ? p->game : '-', p->mods_ok, lt, p->name);
        }
        if (w < 0 || (size_t)w >= sizeof(msg) - at) {
            break;
        }
        at += (size_t)w;
    }
    (void)g_net->send(0, msg, (u32)at);
}

static void host_send_word(const char *word)
{
    (void)g_net->send(0, word, (u32)strlen(word));
}

/* Whether every player the start needs is there and ready; the reason goes
 * to g_mp.blocker when not. */
static int g_blocker_kind;           /* BW_MP_BLOCK_*: g_mp.blocker's reason */

static int host_ready(void)
{
    u32 i;
    const char *mine = local_mods();
    int someone = 0;

    g_mp.blocker[0] = '\0';
    g_blocker_kind = BW_MP_BLOCK_NONE;
    for (i = 1; i < BW_MP_PLAYERS_MAX; i++) {
        BwMpPlayer *p = &g_mp.players[i];
        char why[96];

        if (p->peer == 0) {
            continue;
        }
        if (g_mp.roster_set && !p->on_roster) {
            continue;
        }
        if (!p->connected) {
            if (g_mp.roster_set) {
                snprintf(g_mp.blocker, sizeof(g_mp.blocker),
                         TRF("waiting for %s"), p->name);
                g_blocker_kind = BW_MP_BLOCK_WAITING;
                return 0;
            }
            continue;
        }
        someone = 1;
        if (p->game == 0) {
            snprintf(g_mp.blocker, sizeof(g_mp.blocker),
                     TRF("no answer from %s"), p->name);
            g_blocker_kind = BW_MP_BLOCK_NO_ANSWER;
            return 0;
        }
        if (strcmp(p->version, EIDOS_VERSION) != 0) {
            /* every player runs the same eidos (docs/distribution.md) */
            snprintf(g_mp.blocker, sizeof(g_mp.blocker),
                     TRF("%s: eidos %s (you %s)"), p->name, p->version, EIDOS_VERSION);
            g_blocker_kind = BW_MP_BLOCK_VERSION;
            return 0;
        }
        if (!bw_mp_games_together(p->game, local_game())) {
            /* Black and White are one story, Black 2 and White 2 another */
            snprintf(g_mp.blocker, sizeof(g_mp.blocker), TRF("%s plays %s, this game is %s"), p->name,
                     bw_mp_game_name(p->game), bw_mp_game_name(local_game()));
            g_blocker_kind = BW_MP_BLOCK_OTHER_PAIR;
            return 0;
        }
        if (p->fp[0] != '\0') {
            /* a save belongs to one game: Black or White */
            char name[48], gpath[512];
            FILE *f;
            int c = 0;

            /* (a file with no line end says nothing: see where it is written) */
            snprintf(name, sizeof(name), "%s.sav.game", p->fp);
            if (game_path(gpath, sizeof(gpath), name) == 0 &&
                (f = fopen(gpath, "rb")) != NULL) {
                c = fgetc(f);
                if (fgetc(f) != '\n') {
                    c = 0;
                }
                fclose(f);
            }
            if (bw_mp_game_name((char)c)[0] != '\0' && c != p->game) {
                snprintf(g_mp.blocker, sizeof(g_mp.blocker),
                         TRF("%s's save is %s"), p->name,
                         bw_mp_game_name((char)c));
                g_blocker_kind = BW_MP_BLOCK_SAVE_GAME;
                return 0;
            }
        }
        if (!mods_match(mine, p->mods, why, sizeof(why))) {
            snprintf(g_mp.blocker, sizeof(g_mp.blocker), "%s: %s", p->name, why);
            g_blocker_kind = BW_MP_BLOCK_MODS;
            return 0;
        }
    }
    if (!someone) {
        snprintf(g_mp.blocker, sizeof(g_mp.blocker), "%s", TRF("nobody has joined"));
        g_blocker_kind = BW_MP_BLOCK_NOBODY;
        return 0;
    }
    return 1;
}

static void host_refresh_mods_ok(void)
{
    u32 i;
    const char *mine = local_mods();

    for (i = 1; i < BW_MP_PLAYERS_MAX; i++) {
        BwMpPlayer *p = &g_mp.players[i];

        if (p->peer != 0) {
            p->mods_ok = p->game != 0 && mods_match(mine, p->mods, NULL, 0);
        }
    }
}

/* The host says who it is: when a player joins, and when a player asks
 * ("who"). */
static void host_send_id(u32 peer)
{
    char msg[48];
    int n = snprintf(msg, sizeof(msg), "hostid %s", host_id());

    (void)g_net->send(peer, msg, (u32)n);
}

static void host_on_join(u32 peer)
{
    BwMpPlayer *p = player(peer);

    if (p == NULL || peer == 1u) {
        return;
    }
    if (g_mp.roster_set && !(p->peer == peer && p->on_roster)) {
        /* After a relay restart the numbers are new: a missing roster
         * player with the same name takes its place under the new number
         * (SPEC section 12's identity replaces the name).  Anyone else is
         * a new player, added to the roster: the game runs, so it gets
         * its save (or a new game) and starts at its hello. */
        char name[BW_MP_NAME_MAX + 1];
        u32 i;

        name[0] = '\0';
        if (g_net->peer_name != NULL) {
            (void)g_net->peer_name(peer, name, (u32)sizeof(name));
        }
        for (i = 1; i < BW_MP_PLAYERS_MAX && name[0] != '\0'; i++) {
            BwMpPlayer *old = &g_mp.players[i];

            if (old != p && old->peer != 0 && old->on_roster &&
                !old->connected && strcmp(old->name, name) == 0 &&
                !p->connected) {
                /* swap: whoever had this slot keeps the other one, and is
                 * found by name in turn when it joins */
                BwMpPlayer tmp = *p;

                *p = *old;
                *old = tmp;
                old->peer = old->peer != 0 ? i + 1u : 0u;
                break;
            }
        }
        if (!(p->peer != 0 && p->on_roster)) {
            memset(p, 0, sizeof(*p));
            p->on_roster = 1;
            fprintf(stderr, "eidos: multiplayer: a new player joins the "
                    "running game as player %u\n", (unsigned)peer);
        }
    }
    p->peer = peer;
    p->connected = 1;
    fprintf(stderr, "eidos: multiplayer: player %u joined\n", (unsigned)peer);
    if (g_net->peer_name == NULL ||
        g_net->peer_name(peer, p->name, (u32)sizeof(p->name)) != 0 ||
        p->name[0] == '\0') {
        snprintf(p->name, sizeof(p->name), TRF("player %u"), (unsigned)peer);
    }
    host_send_id(peer);
    if (g_mp.state == BW_MP_GRACE && host_ready()) {
        /* back within the grace: play goes on */
        g_mp.state = BW_MP_PLAYING;
    }
    host_broadcast_roster();
}

static void host_on_leave(u32 peer)
{
    BwMpPlayer *p = player(peer);

    if (p == NULL || p->peer != peer) {
        return;
    }
    p->connected = 0;
    g_mp.save_pending[peer - 1] = 0;    /* its save cannot come now */
    fprintf(stderr, "eidos: multiplayer: %s left\n", p->name);
    if (!g_mp.roster_set) {
        /* in the first lobby a player who leaves is forgotten */
        memset(p, 0, sizeof(*p));
    } else if (p->on_roster && g_mp.state == BW_MP_PLAYING) {
        g_mp.state = BW_MP_GRACE;
        g_mp.grace_until = g_mp.now_ms + BW_MP_GRACE_MS;
    }
    host_broadcast_roster();
}

static void host_on_message(u32 peer, const char *msg, u32 size)
{
    BwMpPlayer *p = player(peer);
    char text[BW_MP_MODS_MAX + 64];
    char game[8];
    char mods[BW_MP_MODS_MAX + 1];
    int version = 0;

    if (p == NULL || p->peer != peer) {
        return;
    }
    if (size >= 8 && memcmp(msg, "saveack ", 8) == 0) {
        on_save_ack(peer, msg, size);
        return;
    }
    if (size >= 5 && memcmp(msg, "save ", 5) == 0) {
        on_save_piece(peer, (const u8 *)msg, size, host_got_save);
        return;
    }
    if (size > 4 && memcmp(msg, "evs ", 4) == 0) {
        /* a player's events, for the multiplayer mods */
        host_on_events(peer, (const u8 *)msg + 4, size - 4);
        return;
    }
    if (size > 5 && (memcmp(msg, "treq ", 5) == 0 || memcmp(msg, "tadd ", 5) == 0 ||
                     memcmp(msg, "tcas ", 5) == 0)) {
        host_shared_request(msg, size);
        return;
    }
    copy_n(text, sizeof(text), msg, size);
    if (strcmp(text, "who") == 0) {
        host_send_id(peer);
        return;
    }
    if (strncmp(text, "name ", 5) == 0 && text[5] != '\0') {
        copy_n(p->name, sizeof(p->name), text + 5, strlen(text + 5));
        host_broadcast_roster();
        return;
    }
    if (strncmp(text, "look ", 5) == 0) {
        if (look_parse(text + 5, p->look)) {
            host_broadcast_roster();
        }
        return;
    }
    if (strncmp(text, "hello ", 6) == 0 &&
        sscanf(text + 6, "%d %7s %512s", &version, game, mods) == 3) {
        char fp[40];
        int in_game = 0;

        char ver[32];

        if (sscanf(text + 6, "%*d %*7s %*512s %39s %d", fp, &in_game) == 2 &&
            strlen(fp) == 32) {
            copy_n(p->fp, sizeof(p->fp), fp, 32);
            p->in_game = in_game;
        }
        /* its eidos version; a game too old to say it says "?" */
        if (sscanf(text + 6, "%*d %*7s %*512s %*39s %*d %31s", ver) == 1) {
            copy_n(p->version, sizeof(p->version), ver, strlen(ver));
        } else {
            copy_n(p->version, sizeof(p->version), "?", 1);
        }
        {
            char lt[16];

            if (sscanf(text + 6, "%*d %*7s %*512s %*39s %*d %*31s %15s", lt) == 1) {
                (void)look_parse(lt, p->look);
            }
        }
        p->game = bw_mp_game_name(game[0])[0] != '\0' ? game[0] : 'B';
        if (strcmp(mods, "-") == 0) {
            mods[0] = '\0';
        }
        copy_n(p->mods, sizeof(p->mods), mods, strlen(mods));
        host_refresh_mods_ok();
        host_broadcast_roster();
        host_shared_send_all(peer);
        /* a player who comes back while the game runs is told so */
        if ((g_mp.state == BW_MP_PLAYING || g_mp.state == BW_MP_GRACE) &&
            strcmp(p->version, EIDOS_VERSION) != 0) {
            fprintf(stderr, "eidos: multiplayer: %s runs eidos %s, this game "
                    "%s; removed\n", p->name, p->version, EIDOS_VERSION);
            (void)g_net->remove(peer);
            memset(p, 0, sizeof(*p));
            host_broadcast_roster();
            return;
        }
        if ((g_mp.state == BW_MP_PLAYING || g_mp.state == BW_MP_GRACE) &&
            !bw_mp_games_together(p->game, local_game())) {
            fprintf(stderr, "eidos: multiplayer: %s plays %s, this game is %s; removed\n", p->name,
                    bw_mp_game_name(p->game), bw_mp_game_name(local_game()));
            (void)g_net->remove(peer);
            memset(p, 0, sizeof(*p));
            host_broadcast_roster();
            return;
        }
        if ((g_mp.state == BW_MP_PLAYING || g_mp.state == BW_MP_GRACE) &&
            !p->mods_ok) {
            /* a player whose multiplayer mods differ cannot play with
             * this game; the lobby says so before a start, and here the
             * player is removed with the reason in the log */
            fprintf(stderr, "eidos: multiplayer: %s's multiplayer mods "
                    "differ from this game's; removed\n", p->name);
            (void)g_net->remove(peer);
            memset(p, 0, sizeof(*p));          /* off the roster */
            host_broadcast_roster();
            return;
        }
        if (g_mp.state == BW_MP_PLAYING || g_mp.state == BW_MP_GRACE) {
            if (!p->in_game && !sending_to(peer)) {
                /* a hello said again while its save is on its way does
                 * not start the save over */
                host_send_save(p);
            }
            (void)g_net->send(peer, "start", 5);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The joiner                                                          */
/* ------------------------------------------------------------------ */

static void joiner_hello(void)
{
    char msg[BW_MP_MODS_MAX + 128];   /* the mods, the fingerprint, the version and the look */
    const char *mods = local_mods();
    int n;

    if (g_mp.fp[0] == '\0') {
        /* the host has not said who it is yet, or it said so before this
         * game was listening (the join answers before the screen attaches
         * the layer): it is asked again */
        (void)g_net->send(1, "who", 3);
        return;
    }
    {
        u8 look[AVATAR_LOOK_BYTES];
        char lt[LOOK_TEXT_MAX];

        local_look(look);
        look_text(look, lt);
        n = snprintf(msg, sizeof(msg), "hello %d %c %s %s %d %s %s", BW_MP_PROTO,
                     local_game(), mods[0] != '\0' ? mods : "-", g_mp.fp,
                     g_mp.in_game, EIDOS_VERSION, lt);
    }
    if (n > 0) {
        (void)g_net->send(1, msg, (u32)n);
    }
}

static void joiner_on_roster(const char *msg, u32 size)
{
    const char *p = msg;
    const char *end = msg + size;
    const char *nl = memchr(p, '\n', size);
    BwMpState s;

    if (nl == NULL) {
        return;
    }
    s = word_state(p + 7, (size_t)(nl - (p + 7)));
    memset(g_mp.players, 0, sizeof(g_mp.players));
    p = nl + 1;
    while (p < end) {
        const char *le = memchr(p, '\n', (size_t)(end - p));
        char line[160];
        unsigned peer;
        int connected, on_roster, ok;
        char game;
        int name_at = 0;

        if (le == NULL) {
            le = end;
        }
        copy_n(line, sizeof(line), p, (size_t)(le - p));
        if (sscanf(line, "%u\t%d\t%d\t%c\t%d\t%n", &peer, &connected,
                   &on_roster, &game, &ok, &name_at) >= 5 &&
            name_at > 0 && peer >= 1 && peer <= BW_MP_PLAYERS_MAX) {
            BwMpPlayer *pl = &g_mp.players[peer - 1];

            pl->peer = peer;
            pl->connected = connected;
            pl->on_roster = on_roster;
            pl->game = game == '-' ? 0 : game;
            pl->mods_ok = ok;
            /* the look, before the name (a host that sends none: the
             * game's own Hilbert) */
            {
                const char *tab = strchr(line + name_at, '\t');

                if (tab != NULL && look_parse(line + name_at, pl->look) == (int)(tab - (line + name_at))) {
                    name_at += (int)(tab - (line + name_at)) + 1;
                } else {
                    memset(pl->look, 0, sizeof pl->look);
                }
            }
            copy_n(pl->name, sizeof(pl->name), line + name_at,
                   strlen(line + name_at));
        }
        p = le + 1;
    }
    /* the host's word on the state, except that a held game stays held
     * until the host says start */
    if (g_mp.state == BW_MP_LOBBY || s == BW_MP_LOBBY) {
        g_mp.state = s == BW_MP_GRACE ? BW_MP_PLAYING : s;
    }
}

static void joiner_on_message(u32 peer, const char *msg, u32 size)
{
    if (peer != 1u) {
        return;
    }
    if (size >= 8 && memcmp(msg, "saveack ", 8) == 0) {
        on_save_ack(peer, msg, size);
        return;
    }
    if (size >= 5 && memcmp(msg, "save ", 5) == 0) {
        on_save_piece(peer, (const u8 *)msg, size, joiner_got_save);
        return;
    }
    if (size > 7 && memcmp(msg, "hostid ", 7) == 0) {
        char hid[40], secret[33];

        copy_n(hid, sizeof(hid), msg + 7, size - 7);
        copy_n(g_mp.host_id, sizeof(g_mp.host_id), hid, strlen(hid));
        joiner_secret(hid, secret);
        fingerprint(secret, g_mp.fp);
        joiner_hello();
        return;
    }
    if (size >= 7 && memcmp(msg, "roster ", 7) == 0) {
        joiner_on_roster(msg, size);
    } else if (size == 5 && memcmp(msg, "start", 5) == 0) {
        g_mp.state = BW_MP_PLAYING;
    } else if (size == 5 && memcmp(msg, "pause", 5) == 0) {
        g_mp.state = BW_MP_PAUSED;
    } else if (size > 5 && memcmp(msg, "tset ", 5) == 0) {
        char key[BW_MP_SHARED_KEY];
        s32 value;

        if (shared_parse(msg, size, key, &value) == 0) {
            (void)shared_put(key, value);
        }
    } else if (size == 7 && memcmp(msg, "savenow", 7) == 0) {
        g_mp.save_wanted = 1;
    } else if (size == 8 && memcmp(msg, "savefull", 8) == 0) {
        /* the host could not use the changes: the whole file */
        g_mp.up_full = 1;
        g_mp.up_due = 1;
        g_mp.up_last_ms = 0;
        unsent_mark();
    } else if (size == 16 && memcmp(msg, "savekept", 8) == 0) {
        /* the host wrote this player's save ("savekept" and the sum of the
         * file it kept, 8 hex digits): nothing is left to send, unless the
         * game saved again since or the answer is for an older upload */
        char hex[9];

        memcpy(hex, msg + 8, 8);
        hex[8] = '\0';
        if ((u32)strtoul(hex, NULL, 16) == g_mp.up_crc && !g_mp.up_due && !sending_to(1)) {
            unsent_clear();
            if (g_mp.lw_on && g_mp.lw_sent) {
                g_mp.lw_kept = 1;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The shared table and the events (SPEC sections 16 and 17)          */
/* ------------------------------------------------------------------ */

/*
 * The shared table: numbers every player's mods see, keyed by the mod's
 * namespace and its own key ("<namespace>/<key>").  The host's copy is the
 * real one and is kept with its game (shared.txt in the game's folder).  A
 * joiner's change goes to the host as "treq <key> <value>"; the host
 * applies the changes in the order they come and sends every one to
 * everyone as "tset <key> <value>", and a joiner that says hello gets the
 * whole table that way.
 */
typedef struct BwMpShared {
    char key[BW_MP_SHARED_KEY];
    s32  value;
} BwMpShared;

static BwMpShared g_shared[BW_MP_SHARED_MAX];
static u32        g_nshared;

extern const char *bw_mod_savedata_namespace(void) BW_MP_WEAK;

static int shared_find(const char *key)
{
    u32 i;

    for (i = 0; i < g_nshared; i++) {
        if (strcmp(g_shared[i].key, key) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int shared_put(const char *key, s32 value)
{
    int i = shared_find(key);

    if (i < 0) {
        if (g_nshared >= BW_MP_SHARED_MAX) {
            fprintf(stderr, "eidos: multiplayer: the shared table is full "
                    "(%u keys); %s is dropped\n", (unsigned)BW_MP_SHARED_MAX, key);
            return -1;
        }
        i = (int)g_nshared++;
        copy_n(g_shared[i].key, sizeof(g_shared[i].key), key, strlen(key));
    }
    g_shared[i].value = value;
    return 0;
}

/* A key a message can carry: printable, no space, not empty. */
static int shared_key_ok(const char *key)
{
    size_t i, n = strlen(key);

    if (n == 0 || n >= BW_MP_SHARED_KEY) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if ((unsigned char)key[i] <= ' ' || (unsigned char)key[i] >= 0x7F) {
            return 0;
        }
    }
    return 1;
}

static void shared_save(void)
{
    char path[512];
    char *buf;
    size_t at = 0, cap = (size_t)g_nshared * (BW_MP_SHARED_KEY + 16u) + 1u;
    u32 i;

    if (!g_mp.host || game_path(path, sizeof(path), "shared.txt") != 0) {
        return;
    }
    buf = (char *)malloc(cap);
    if (buf == NULL) {
        return;
    }
    for (i = 0; i < g_nshared; i++) {
        at += (size_t)snprintf(buf + at, cap - at, "%s\t%ld\n", g_shared[i].key,
                               (long)g_shared[i].value);
    }
    (void)bw_save_write_atomic(path, buf, (u32)at);
    free(buf);
}

static void shared_load(void)
{
    char path[512], line[160], key[BW_MP_SHARED_KEY];
    long v;
    FILE *f;

    g_nshared = 0;
    if (game_path(path, sizeof(path), "shared.txt") != 0 ||
        (f = fopen(path, "rb")) == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "%79s %ld", key, &v) == 2 && shared_key_ok(key)) {
            (void)shared_put(key, (s32)v);
        }
    }
    fclose(f);
}

/* The host applies a change and sends it to everyone. */
static void host_shared_apply(const char *key, s32 value)
{
    char msg[BW_MP_SHARED_KEY + 32];
    int n;

    if (shared_put(key, value) != 0) {
        return;
    }
    shared_save();
    n = snprintf(msg, sizeof(msg), "tset %s %ld", key, (long)value);
    (void)g_net->send(0, msg, (u32)n);
}

/* The whole table, to a player that said hello. */
static void host_shared_send_all(u32 peer)
{
    char msg[BW_MP_SHARED_KEY + 32];
    u32 i;

    for (i = 0; i < g_nshared; i++) {
        int n = snprintf(msg, sizeof(msg), "tset %s %ld", g_shared[i].key,
                         (long)g_shared[i].value);

        (void)g_net->send(peer, msg, (u32)n);
    }
}

/* The value of a key on the host, 0 when it is not set. */
static s32 shared_value(const char *key)
{
    int i = shared_find(key);

    return i < 0 ? 0 : g_shared[i].value;
}

/* A joiner's change, as the host makes it: "treq <key> <value>",
 * "tadd <key> <delta>", "tcas <key> <expected> <value>". */
static void host_shared_request(const char *msg, u32 size)
{
    char text[BW_MP_SHARED_KEY + 48], key[BW_MP_SHARED_KEY];
    long a, b;

    copy_n(text, sizeof(text), msg, size);
    if (strncmp(text, "tadd ", 5) == 0 &&
        sscanf(text + 5, "%79s %ld", key, &a) == 2 && shared_key_ok(key)) {
        host_shared_apply(key, (s32)((u32)shared_value(key) + (u32)(s32)a));
    } else if (strncmp(text, "tcas ", 5) == 0 &&
               sscanf(text + 5, "%79s %ld %ld", key, &a, &b) == 3 &&
               shared_key_ok(key)) {
        if (shared_value(key) == (s32)a) {
            host_shared_apply(key, (s32)b);
        }
    } else if (strncmp(text, "treq ", 5) == 0 &&
               sscanf(text + 5, "%79s %ld", key, &a) == 2 && shared_key_ok(key)) {
        host_shared_apply(key, (s32)a);
    }
}

/* "treq <key> <value>" (to the host) and "tset <key> <value>" (from it). */
static int shared_parse(const char *msg, u32 size, char *key, s32 *value)
{
    char text[BW_MP_SHARED_KEY + 32];
    long v;

    copy_n(text, sizeof(text), msg, size);
    if (sscanf(text + 5, "%79s %ld", key, &v) != 2 || !shared_key_ok(key)) {
        return -1;
    }
    *value = (s32)v;
    return 0;
}

static int shared_active(void)
{
    return g_mp.state != BW_MP_OFF && g_mp.state != BW_MP_ENDED;
}

static int shared_full_key(const char *ns, const char *key, char *out, u32 size)
{
    if (key == NULL || snprintf(out, size, "%s/%s", ns != NULL ? ns : "",
                                key) >= (int)size) {
        return -1;
    }
    return shared_key_ok(out) ? 0 : -1;
}

int bw_mp_shared_get(const char *ns, const char *key, s32 *out)
{
    char k[BW_MP_SHARED_KEY];
    int i;

    if (out != NULL) {
        *out = 0;
    }
    if (!shared_active() || shared_full_key(ns, key, k, sizeof(k)) != 0) {
        return -1;
    }
    i = shared_find(k);
    if (i < 0) {
        return 1;
    }
    if (out != NULL) {
        *out = g_shared[i].value;
    }
    return 0;
}

int bw_mp_shared_set(const char *ns, const char *key, s32 value)
{
    char k[BW_MP_SHARED_KEY], msg[BW_MP_SHARED_KEY + 32];
    int n;

    if (!shared_active() || shared_full_key(ns, key, k, sizeof(k)) != 0) {
        return -1;
    }
    if (g_mp.host) {
        host_shared_apply(k, value);
        return 0;
    }
    n = snprintf(msg, sizeof(msg), "treq %s %ld", k, (long)value);
    return g_net->send(1, msg, (u32)n) == 0 ? 0 : -1;
}

int bw_mp_shared_add(const char *ns, const char *key, s32 delta)
{
    char k[BW_MP_SHARED_KEY], msg[BW_MP_SHARED_KEY + 32];
    int n;

    if (!shared_active() || shared_full_key(ns, key, k, sizeof(k)) != 0) {
        return -1;
    }
    if (g_mp.host) {
        host_shared_apply(k, (s32)((u32)shared_value(k) + (u32)delta));
        return 0;
    }
    n = snprintf(msg, sizeof(msg), "tadd %s %ld", k, (long)delta);
    return g_net->send(1, msg, (u32)n) == 0 ? 0 : -1;
}

int bw_mp_shared_cas(const char *ns, const char *key, s32 expected, s32 value)
{
    char k[BW_MP_SHARED_KEY], msg[BW_MP_SHARED_KEY + 48];
    int n;

    if (!shared_active() || shared_full_key(ns, key, k, sizeof(k)) != 0) {
        return -1;
    }
    if (g_mp.host) {
        if (shared_value(k) == expected) {
            host_shared_apply(k, value);
        }
        return 0;
    }
    n = snprintf(msg, sizeof(msg), "tcas %s %ld %ld", k, (long)expected, (long)value);
    return g_net->send(1, msg, (u32)n) == 0 ? 0 : -1;
}

int bw_mp_shared_add_calling(const char *key, s32 delta)
{
    return bw_mp_shared_add(bw_mod_savedata_namespace != NULL
                            ? bw_mod_savedata_namespace() : "", key, delta);
}

int bw_mp_shared_cas_calling(const char *key, s32 expected, s32 value)
{
    return bw_mp_shared_cas(bw_mod_savedata_namespace != NULL
                            ? bw_mod_savedata_namespace() : "", key, expected, value);
}

int bw_mp_shared_get_calling(const char *key, s32 *out)
{
    return bw_mp_shared_get(bw_mod_savedata_namespace != NULL
                            ? bw_mod_savedata_namespace() : "", key, out);
}

int bw_mp_shared_set_calling(const char *key, s32 value)
{
    return bw_mp_shared_set(bw_mod_savedata_namespace != NULL
                            ? bw_mod_savedata_namespace() : "", key, value);
}

/*
 * The events: every event a joiner's game fires goes to the host ("ev "
 * and the payload's bytes), where the multiplayer mods' handlers run over
 * it (sdk/mod_event.h, bw_mod_event_remote).
 */
/*
 * The relay takes about 60 messages a second from a player (metaxy
 * SPEC section 6) and drops the rest without a word, and some events fire
 * every frame.  So the events go out together: they wait in one message
 * ("evs " and the payloads one after the other, each starting with its own
 * size) that leaves every BW_MP_EVENTS_EVERY_MS, or when it is full.
 */
#define BW_MP_EVENTS_EVERY_MS 100u
#define BW_MP_EVENTS_BYTES    3800u

static u8  g_evs[BW_MP_EVENTS_BYTES];
static u32 g_evs_len;
static u64 g_evs_sent_ms;
static u32 g_evs_step_at;       /* where the batch's player.step is, 0 none */

/* The event that fires every frame while the player is on the field, and
 * says only where the player is now: a batch keeps the latest one (the
 * positions go out on their own, "pos").  BW_EVENT_PLAYER_STEP. */
#define BW_MP_EVENT_PLAYER_STEP 12u

static void events_flush(void)
{
    if (g_evs_len > 4u) {
        (void)g_net->send(1, g_evs, g_evs_len);
        g_sent_bytes.evs += g_evs_len;
    }
    g_evs_len = 0;
    g_evs_step_at = 0;
    g_evs_sent_ms = g_mp.now_ms;
}

static void forward_event(const void *payload, u32 size)
{
    if (g_mp.host || !g_mp.in_game ||
        (g_mp.state != BW_MP_PLAYING && g_mp.state != BW_MP_GRACE) ||
        size < 8u || size > BW_MP_EVENTS_BYTES - 4u) {
        return;
    }
    {
        u32 kind;

        memcpy(&kind, (const u8 *)payload + 4, sizeof(kind));
        if (kind == BW_MP_EVENT_PLAYER_STEP && g_evs_step_at != 0) {
            /* the batch keeps only the latest, after the events before it */
            u32 old = get_u32(g_evs + g_evs_step_at);

            memmove(g_evs + g_evs_step_at, g_evs + g_evs_step_at + old,
                    g_evs_len - g_evs_step_at - old);
            g_evs_len -= old;
            g_evs_step_at = 0;
            g_sent_bytes.kind_bytes[kind] -= old;
        }
        g_sent_bytes.kind_bytes[kind < 128u ? kind : 127u] += size;
        if (kind == BW_MP_EVENT_PLAYER_STEP && g_evs_len + size <= BW_MP_EVENTS_BYTES) {
            g_evs_step_at = g_evs_len == 0 ? 4u : g_evs_len;
        }
    }
    if (g_evs_len + size > BW_MP_EVENTS_BYTES) {
        events_flush();
    }
    if (g_evs_len == 0) {
        memcpy(g_evs, "evs ", 4);
        g_evs_len = 4;
    }
    memcpy(g_evs + g_evs_len, payload, size);
    g_evs_len += size;
}

/* The events that waited, at most every BW_MP_EVENTS_EVERY_MS. */
static void events_frame(void)
{
    if (g_evs_len > 0 && g_mp.now_ms >= g_evs_sent_ms + BW_MP_EVENTS_EVERY_MS) {
        events_flush();
    }
}

/* The host: the payloads of one "evs " message, each to the mods. */
static void host_on_events(u32 peer, const u8 *buf, u32 size)
{
    u32 at = 0;

    while (bw_mod_event_remote != NULL && at + 8u <= size) {
        u32 n;

        memcpy(&n, buf + at, sizeof(n));          /* the payload's own size */
        if (n < 8u || n > size - at) {
            break;
        }
        (void)bw_mod_event_remote(peer, buf + at, n);
        at += n;
    }
}

/* ------------------------------------------------------------------ */
/* Positions (SPEC section 16)                                         */
/* ------------------------------------------------------------------ */

/*
 * Every player appears on the others' maps.  Each game sends its player's
 * place to everyone else ("pos <zone> <x> <y> <z> <dir> <mode> <sprite>")
 * when it changes, and once in a while when it does not.  Each game shows
 * the players in its own zone as field avatars (sdk/mod_avatar.h).  A map
 * change, a battle or a menu that leaves the field empties the game's
 * entity pool, so the avatars are made again when the field comes back.
 */
typedef struct BwMpPos {
    int  have;
    u16  zone;
    s16  x, y, z;
    u8   dir, mode;
    u16  sprite;
    s8   pose;                  /* a pose's own animation, -1 none */
    u32  avatar;                /* 0: not shown here */
    u32  code;                  /* the object code the avatar was made with */
    u32 companion, picture, wanted_picture;
    BwFollowPlace follower;
} BwMpPos;

/* engine/avatar/avatar.h: the object code that shows a look (weak: the
 * tests link without the engine; the player's sprite then). */
extern u32 avatar_field_code(const u8 look_bytes[AVATAR_LOOK_BYTES]) __attribute__((weak));
extern u32 avatar_field_code_slot(const u8 look_bytes[AVATAR_LOOK_BYTES], int slot) __attribute__((weak));

/* The player's own figures, from the game's table of them (a figure's code
 * by the form the player has; Black 1 to 6, Black 2 0xE7 to 0xF8). */
extern int   FIELD_PLAYER_GetObjCodeOfFormCode(int sex, int form) BW_MP_WEAK;
extern u16   FIELD_PLAYER_GetFormObjCode(int sex, int slot) BW_MP_WEAK;
extern void *FIELD_PLAYER_GetMmdl(void *player) BW_MP_WEAK;
extern u16   FLDMMDL_GetObjCode(void *mmdl) BW_MP_WEAK;

/* The table's columns: walking, bicycle, surfing (and diving), then the poses. */
#define BW_MP_FORM_SLOT_DIVE  3
#define BW_MP_FORM_SLOTS     10

/* The walking hero or heroine of the game that runs. */
static u16 walk_sprite(int heroine)
{
    return FIELD_PLAYER_GetObjCodeOfFormCode != NULL ? (u16)FIELD_PLAYER_GetObjCodeOfFormCode(heroine != 0, 0)
                                                     : (u16)(heroine ? 4u : 1u);
}

/* The column a figure stands in, or BW_MP_FORM_SLOTS: no figure of the player. */
static int form_slot(u16 sprite)
{
    int k;

    for (k = 0; FIELD_PLAYER_GetFormObjCode != NULL && k < 2 * BW_MP_FORM_SLOTS; k++) {
        if (FIELD_PLAYER_GetFormObjCode(k / BW_MP_FORM_SLOTS, k % BW_MP_FORM_SLOTS) == sprite) {
            return k % BW_MP_FORM_SLOTS;
        }
    }
    return BW_MP_FORM_SLOTS;
}

/* The code a player's figure is made with: its look's own for the walking
 * sprites; the others only for a player in the game's own colours. */
static u32 pos_code(u32 i, u16 sprite)
{
    const u8 *own = g_mp.players[i].look;
    int walks = sprite == walk_sprite(0) || sprite == walk_sprite(1);

    if (!walks && form_slot(sprite) >= BW_MP_FORM_SLOTS) {
        return walk_sprite(own[0] != 0);    /* no figure of a player in this game */
    }
    if (!walks && avatar_field_code_slot != NULL) {
        u32 code = avatar_field_code_slot(own, form_slot(sprite));

        if (code != 0) {
            return code;
        }
    }
    if (!walks && avatar_field_code != NULL && (own[1] | own[2] | own[3] | own[4] | own[5]) != 0) {
        return avatar_field_code(own);
    }
    if (avatar_field_code != NULL && walks) {
        u8 look[AVATAR_LOOK_BYTES];

        memcpy(look, g_mp.players[i].look, sizeof look);
        look[0] = (u8)(sprite == walk_sprite(1));   /* the body the game says it has */
        return avatar_field_code(look);
    }
    return sprite;
}

static BwMpPos g_pos[BW_MP_PLAYERS_MAX];        /* by peer - 1 */

static struct {
    int   have;
    u16   zone;
    s16   x, y, z;
    u8    dir, mode;
    u16   sprite;
    s8    pose;                 /* the draw status of a pose (the rod), -1 none */
    BwFollowPlace follower;
    u64   sent_ms;
    int   changed;              /* moved since the place last went out */
    void *field;                /* the field map the avatars were made in */
    void *swept;                /* the field map swept for stale avatars */
    u64   run_until_ms;         /* the player ran until about now */
    u64   cell_ms;              /* when the player last entered a new cell */
    u32   create_hold;          /* frames before an avatar may be made (after a sweep) */
} g_me;

/* The game frees the sprite of a deleted model a frame or two later, so a
 * model made at once with the same sprite would lose it. */
#define BW_MP_SWEEP_HOLD_FRAMES 30u

/* How long a run counts after the player's last running frame (the step
 * kind drops to "none" between two steps of a run). */
#define BW_MP_RUN_HOLD_MS 300u

/* A walk takes about 267 ms a cell and a run about 133 ms: two new cells
 * closer than this are a run, whatever the step kind said. */
#define BW_MP_RUN_CELL_MS 200u

/* The step kind the field player has while it runs
 * (FIELD_PLAYER_GRID_STEP_KIND_RUN). */
#define BW_MP_STEP_KIND_RUN 2u

/* How often an unchanged place is sent again, and how soon a changed one
 * may go after the last (the relay takes about 60 messages a second). */
#define BW_MP_POS_EVERY_MS 2000u
#define BW_MP_POS_MIN_MS   100u

typedef struct BwMpVec { s32 x, y, z; } BwMpVec;

extern void *FIELDMAP_GetFieldPlayer(void *fieldMap) BW_MP_WEAK;
extern u16   FIELDMAP_GetZoneId(void *fieldMap) BW_MP_WEAK;
extern int   FIELDMAP_IsReady(void *fieldMap) BW_MP_WEAK;
extern void  FIELD_PLAYER_GetPos(void *player, BwMpVec *out) BW_MP_WEAK;
extern u16   FIELD_PLAYER_GetDirDisp(void *player) BW_MP_WEAK;
extern u32   FIELD_PLAYER_GetSex(void *player) BW_MP_WEAK;
extern u32   FIELD_PLAYER_GetFormCode(void *player) BW_MP_WEAK;
extern u32   FIELD_PLAYER_GetRideEffect(void *player) BW_MP_WEAK;
extern u32   FIELD_PLAYER_GetStepKind(void *player) BW_MP_WEAK;

extern u32  bw_mod_avatar_create(u32 sprite, s16 x, s16 z, u8 dir) BW_MP_WEAK;
extern void bw_mod_avatar_move(u32 avatar, s16 x, s16 y, s16 z, u8 dir, u8 mode) BW_MP_WEAK;
extern void bw_mod_avatar_delete(u32 avatar) BW_MP_WEAK;
extern void bw_mod_avatar_pose(u32 avatar, int status) BW_MP_WEAK;
extern u16  FLDMMDL_GetDrawStatus(void *mmdl) BW_MP_WEAK;
extern u32  bw_mod_avatar_follower(u32, s16, s16, u8) BW_MP_WEAK;
extern BwFollowPlace bw_follow_place(u16) BW_MP_WEAK;
extern u32  bw_follow_code(u32, u32, u32, int) BW_MP_WEAK;
extern u32  bw_mod_avatar_sweep(void) BW_MP_WEAK;
extern int  bw_mod_avatar_pos(u32 avatar, s16 *x, s16 *y, s16 *z) BW_MP_WEAK;
extern void bw_mod_avatar_set_game_data(void *game_data) BW_MP_WEAK;

/* The link rooms: the Union Room and the Colosseum pair (the game's own
 * test, GAME_BEACON's place of a player there, src/game/arm9/game_beacon.c).
 * There the game draws the other players itself, from the radio
 * (sdk/link.c: the multiplayer game's session is the air), so the avatars
 * would stand twice. */
extern u32 ZONEDATA_IsUnionRoom(u32 id) BW_MP_WEAK;
extern u32 ZONEDATA_IsZone96Pair(u32 id) BW_MP_WEAK;

static int link_room(u16 zone)
{
    return (ZONEDATA_IsUnionRoom != NULL && ZONEDATA_IsUnionRoom(zone) == 1) ||
           (ZONEDATA_IsZone96Pair != NULL && ZONEDATA_IsZone96Pair(zone) == 1);
}

static void *field_running(void);
static void *field_present(void);

static s16 cell_of(s32 v)
{
    return (s16)((v >> 4) / 4096);
}

static void pos_remove(u32 *handle)
{
    if (*handle != 0 && bw_mod_avatar_delete != NULL) {
        bw_mod_avatar_delete(*handle);
    }
    *handle = 0;
}

static void pos_hide(BwMpPos *p)
{
    pos_remove(&p->companion);
    pos_remove(&p->avatar);
}

/* Leave local mod actors in the shared avatar pool alone. */
static void pos_hide_all(void)
{
    u32 i;

    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        pos_hide(&g_pos[i]);
    }
}

/* A player is gone: its avatar goes with it. */
static void pos_forget(u32 peer)
{
    BwMpPos *p;

    if (peer < 1u || peer > BW_MP_PLAYERS_MAX) {
        return;
    }
    p = &g_pos[peer - 1];
    pos_hide(p);
    memset(p, 0, sizeof(*p));
}

static void pos_clear(void)
{
    u32 i;

    for (i = 1; i <= BW_MP_PLAYERS_MAX; i++) {
        pos_forget(i);
    }
    memset(&g_me, 0, sizeof(g_me));
}

/* Another player's place: "pos <zone> <x> <y> <z> <dir> <mode> <sprite> [<pose>]". */
static void on_pos(u32 peer, const char *msg, u32 size)
{
    char text[96];
    unsigned zone, dir, mode, sprite;
    int x, y, z, pose = -1;
    BwMpPos *p;

    if (peer < 1u || peer > BW_MP_PLAYERS_MAX) {
        return;
    }
    copy_n(text, sizeof(text), msg, size);
    /* The optional follower follows the pose, including -1 for no pose.
     * Older games read the trainer and ignore the rest. */
    unsigned species, sex, form, shiny, facing;
    int fx, fz;
    int fields = sscanf(text + 4, "%u %d %d %d %u %u %u %d %u %u %u %u %d %d %u",
                        &zone, &x, &y, &z, &dir, &mode, &sprite, &pose,
                        &species, &sex, &form, &shiny, &fx, &fz, &facing);
    if (fields < 7) {
        return;
    }
    p = &g_pos[peer - 1];
    if (p->have && p->zone != zone) {
        pos_hide(p);
    }
    p->follower = (BwFollowPlace){0};
    p->wanted_picture = 0;
    if (fields == 15 && bw_follow_code != NULL && species > 0 && species <= 0xFFFF && sex <= BW_FOLLOW_ANY &&
        form <= 255 && shiny <= 1 && facing < 4 && fx >= 0 && fx <= 32767 && fz >= 0 && fz <= 32767) {
        p->wanted_picture = bw_follow_code(species, sex, form, (int)shiny);
        p->follower = (BwFollowPlace){(u16)species, (u8)sex, (u8)form, (u8)shiny, (u8)facing, (s16)fx, (s16)fz};
    }
    p->have = 1;
    p->zone = (u16)zone;
    p->x = (s16)x;
    p->y = (s16)y;
    p->z = (s16)z;
    p->dir = (u8)dir;
    p->mode = (u8)mode;
    p->sprite = (u16)sprite;
    p->pose = (s8)pose;
}

/* The figure the player has now: on the bicycle, on the water, a pose with
 * its animation; the walking one stays as it is. */
static void read_figure(void *pl)
{
    void *mmdl = FIELD_PLAYER_GetMmdl != NULL ? FIELD_PLAYER_GetMmdl(pl) : NULL;
    u16 now;
    int slot;

    g_me.pose = -1;
    if (mmdl == NULL || FLDMMDL_GetObjCode == NULL) {
        return;
    }
    now = FLDMMDL_GetObjCode(mmdl);
    slot = form_slot(now);
    if (slot < BW_MP_FORM_SLOTS) {
        g_me.sprite = now;
        if (slot > BW_MP_FORM_SLOT_DIVE && FLDMMDL_GetDrawStatus != NULL) {
            g_me.pose = (s8)FLDMMDL_GetDrawStatus(mmdl);
        }
    }
}

/* This player's own place, read from the field; 0 when there is none. */
static int read_me(void *fm)
{
    void *pl;
    BwMpVec v;
    u32 form;

    if (fm == NULL || FIELDMAP_GetFieldPlayer == NULL ||
        FIELDMAP_GetZoneId == NULL || FIELD_PLAYER_GetPos == NULL) {
        return 0;
    }
    pl = FIELDMAP_GetFieldPlayer(fm);
    if (pl == NULL) {
        return 0;
    }
    memset(&v, 0, sizeof(v));
    FIELD_PLAYER_GetPos(pl, &v);
    if (g_me.have && (cell_of(v.x) != g_me.x || cell_of(v.z) != g_me.z)) {
        if (g_mp.now_ms < g_me.cell_ms + BW_MP_RUN_CELL_MS) {
            g_me.run_until_ms = g_mp.now_ms + BW_MP_RUN_HOLD_MS;
        }
        g_me.cell_ms = g_mp.now_ms;
    }
    g_me.zone = FIELDMAP_GetZoneId(fm);
    g_me.x = cell_of(v.x);
    g_me.y = cell_of(v.y);
    g_me.z = cell_of(v.z);
    g_me.dir = FIELD_PLAYER_GetDirDisp != NULL ? (u8)FIELD_PLAYER_GetDirDisp(pl) : 0;
    form = FIELD_PLAYER_GetFormCode != NULL ? FIELD_PLAYER_GetFormCode(pl) : 0;
    if (FIELD_PLAYER_GetStepKind != NULL &&
        FIELD_PLAYER_GetStepKind(pl) == BW_MP_STEP_KIND_RUN) {
        g_me.run_until_ms = g_mp.now_ms + BW_MP_RUN_HOLD_MS;
    }
    g_me.mode = (form == 2u || form == 3u) ? 3 :           /* surfing, diving */
                (FIELD_PLAYER_GetRideEffect != NULL &&
                 FIELD_PLAYER_GetRideEffect(pl) != 0) ? 2 :
                g_mp.now_ms < g_me.run_until_ms ? 1 : 0;   /* running, walking */
    g_me.sprite = walk_sprite(FIELD_PLAYER_GetSex != NULL && FIELD_PLAYER_GetSex(pl) != 0);
    read_figure(pl);
    return 1;
}

/* The figure shown is the form the player has, not the walking one in its place. */
static int shows_own_form(u32 i, const BwMpPos *p)
{
    return p->code == p->sprite ||
           (avatar_field_code_slot != NULL && p->code == avatar_field_code_slot(g_mp.players[i].look, form_slot(p->sprite)));
}

/*
 * Whether a player's avatar may be shown: the player is connected now.  A
 * place the game remembers from an earlier session (the roster keeps the
 * players of the host's game) is not a player who is here.
 */
static int pos_visible(u32 peer)
{
    const BwMpPlayer *pl = player(peer);

    if (pl == NULL || pl->peer != peer || !pl->connected) {
        return 0;
    }
    return peer != g_net->self_peer();
}

/*
 * The other players' avatars, once a frame.  `quiet` is 1 when the field
 * runs and no field event does: only then is an avatar made (the entity
 * pool may be half built during a warp).  An avatar that exists stays and
 * moves while a menu or a script runs.
 */
static void pos_show_others(int quiet)
{
    u32 i;

    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        BwMpPos *p = &g_pos[i];

        if (p->avatar != 0 && bw_mod_avatar_pos != NULL) {
            s16 ax, ay, az;

            if (bw_mod_avatar_pos(p->avatar, &ax, &ay, &az) != 0) {
                p->avatar = 0;      /* the game emptied the pool under it */
            }
        }
        if (!p->have || !pos_visible((u32)(i + 1u)) || p->zone != g_me.zone || link_room(g_me.zone)) {
            pos_hide(p);
            continue;
        }
        /* a look changed: the figure is made again with its code */
        if (p->avatar != 0 && quiet && p->code != pos_code(i, p->sprite) && bw_mod_avatar_delete != NULL) {
            bw_mod_avatar_delete(p->avatar);
            p->avatar = 0;
        }
        if (p->avatar == 0 && quiet && bw_mod_avatar_create != NULL) {
            p->code = pos_code(i, p->sprite);
            p->avatar = bw_mod_avatar_create(p->code, p->x, p->z, p->dir);
            fprintf(stderr, "eidos: multiplayer: player %u shown here (avatar %u)\n", (unsigned)(i + 1), (unsigned)p->avatar);
        }
        if (p->avatar != 0 && bw_mod_avatar_move != NULL) {
            bw_mod_avatar_move(p->avatar, p->x, p->y, p->z, p->dir, p->mode);
        }
        if (p->avatar != 0 && bw_mod_avatar_pose != NULL) {
            bw_mod_avatar_pose(p->avatar, shows_own_form(i, p) ? p->pose : -1);
        }
    }
    /* Give trainers first use of the field's free records. */
    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        BwMpPos *p = &g_pos[i];
        const BwFollowPlace *f = &p->follower;
        s16 x, y, z;

        if (!p->avatar || !p->wanted_picture) {
            pos_remove(&p->companion);
            continue;
        }
        if (p->companion && bw_mod_avatar_pos && bw_mod_avatar_pos(p->companion, &x, &y, &z) != 0) {
            p->companion = 0;
        }
        if (quiet && bw_mod_avatar_follower != NULL) {
            u32 picture = p->wanted_picture;

            if (picture != p->picture) {
                pos_remove(&p->companion);
                p->picture = picture;
            }
            if (!p->companion) {
                p->companion = bw_mod_avatar_follower(picture, f->x, f->z, f->dir);
            }
        }
        if (p->companion && bw_mod_avatar_move != NULL) {
            bw_mod_avatar_move(p->companion, f->x, p->y, f->z, f->dir, p->mode);
        }
    }
}

static void read_follower(void)
{
    BwFollowPlace f = bw_follow_place != NULL ? bw_follow_place(g_me.zone) : (BwFollowPlace){0};
    const BwFollowPlace *old = &g_me.follower;

    if (f.species != old->species || f.sex != old->sex || f.form != old->form ||
        f.shiny != old->shiny || f.dir != old->dir || f.x != old->x || f.z != old->z) {
        g_me.follower = f;
        g_me.changed = 1;
    }
}

static void pos_send(void)
{
    char msg[96];
    int n = snprintf(msg, sizeof(msg), "pos %u %d %d %d %u %u %u", (unsigned)g_me.zone, g_me.x, g_me.y, g_me.z,
                     (unsigned)g_me.dir, (unsigned)g_me.mode, (unsigned)g_me.sprite);

    const BwFollowPlace *f = &g_me.follower;
    if (f->species) {
        n += snprintf(msg + n, sizeof(msg) - (size_t)n, " %d %u %u %u %u %d %d %u",
                      g_me.pose, f->species, f->sex, f->form, f->shiny, f->x, f->z, f->dir);
    } else if (g_me.pose >= 0) {
        n += snprintf(msg + n, sizeof(msg) - (size_t)n, " %d", g_me.pose);
    }
    (void)g_net->send(0, msg, (u32)n);
    g_sent_bytes.pos += (u32)n;
    g_me.sent_ms = g_mp.now_ms;
    g_me.have = 1;
    g_me.changed = 0;
}

/* Once a frame while a multiplayer game runs: this player's place goes
 * out, and the others in this zone are shown. */
static void pos_frame(void)
{
    void *fm = field_running();         /* the field, no event running */
    void *any = field_present();        /* the field, also in a menu */
    u16 zone = g_me.zone;
    s16 x = g_me.x, y = g_me.y, z = g_me.z;
    u8 dir = g_me.dir, mode = g_me.mode;
    u16 sprite = g_me.sprite;
    s8 pose = g_me.pose;

    if (any != g_me.field) {
        /* the field came, went or was made again: its pool is new (a menu
         * or a script leaves the field where it is; a battle does not) */
        pos_hide_all();
        g_me.field = any;
        if (any == NULL) {
            g_me.swept = NULL;          /* a new field may get the old address */
        }
    }
    if (fm != NULL && fm != g_me.swept) {
        /* a save brings the avatars it held back as records nobody owns */
        if (bw_mod_avatar_sweep != NULL) {
            u32 gone = bw_mod_avatar_sweep();

            if (gone > 0) {
                g_me.create_hold = BW_MP_SWEEP_HOLD_FRAMES;
                fprintf(stderr, "eidos: multiplayer: removed %u stale avatar(s) the save held\n", (unsigned)gone);
            }
        }
        g_me.swept = fm;
    }
    if (fm == NULL || !read_me(fm)) {
        /* An event runs (the rod, a script): the place stays, the figure goes out when it changes. */
        if (fm == NULL && any != NULL && any == g_me.swept && g_me.have && FIELDMAP_GetFieldPlayer != NULL &&
            FIELDMAP_IsReady != NULL && FIELDMAP_IsReady(any) == 1 &&
            FIELDMAP_GetFieldPlayer(any) != NULL) {
            read_figure(FIELDMAP_GetFieldPlayer(any));
            read_follower();
            if ((g_me.changed || sprite != g_me.sprite || pose != g_me.pose) && g_mp.now_ms >= g_me.sent_ms + BW_MP_POS_MIN_MS) {
                pos_send();
            } else {
                g_me.sprite = sprite;       /* (not out yet) */
                g_me.pose = pose;
            }
        }
        if (any != NULL) {
            pos_show_others(0);
        }
        return;
    }
    if (g_me.have && zone != g_me.zone) {
        pos_hide_all();              /* another zone: other people */
    }
    read_follower();
    if (!g_me.have || zone != g_me.zone || x != g_me.x || y != g_me.y ||
        z != g_me.z || dir != g_me.dir || mode != g_me.mode || sprite != g_me.sprite || pose != g_me.pose) {
        g_me.changed = 1;
    }
    if (!g_me.have ||
        (g_me.changed && g_mp.now_ms >= g_me.sent_ms + BW_MP_POS_MIN_MS) ||
        g_mp.now_ms >= g_me.sent_ms + BW_MP_POS_EVERY_MS) {
        pos_send();
    }
    if (g_me.create_hold > 0) {
        g_me.create_hold--;
    }
    pos_show_others(g_me.create_hold == 0);
}

int bw_mp_peer_visible(u32 peer)
{
    return pos_visible(peer);
}

int bw_mp_player_place(u32 peer, BwMpPlace *out)
{
    const BwMpPos *p;

    if (peer < 1u || peer > BW_MP_PLAYERS_MAX || g_mp.state == BW_MP_OFF || g_mp.state == BW_MP_ENDED || !g_pos[peer - 1u].have
        || !pos_visible(peer)) {
        return 0;
    }
    p = &g_pos[peer - 1u];
    out->zone = p->zone;
    out->x = p->x;
    out->y = p->y;
    out->z = p->z;
    out->shown = p->avatar != 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The network's events                                                */
/* ------------------------------------------------------------------ */

void bw_mp_on_net(u32 peer, int kind, const void *buf, u32 size)
{
    if (g_mp.state == BW_MP_OFF || g_mp.state == BW_MP_ENDED) {
        return;
    }
    if (kind == BW_MOD_NET_PORT_ENDED) {
        char why[64];

        copy_n(why, sizeof(why), (const char *)buf, size);
        if (strcmp(why, "lost") == 0 && g_mp.state != BW_MP_LOBBY) {
            /* the relay is gone for this game: join the same code again */
            g_mp.state = BW_MP_RECONNECTING;
            g_mp.next_rejoin = g_mp.now_ms + BW_MP_REJOIN_EVERY_MS;
            g_mp.host_gone_until = g_mp.now_ms + BW_MP_HOST_WAIT_MS;
            return;
        }
        g_mp.state = BW_MP_ENDED;
        copy_n(g_mp.reason, sizeof(g_mp.reason), why, strlen(why));
        pos_clear();
        return;
    }
    if (kind == (int)BW_SESSION_LEAVE) {
        pos_forget(peer);
    }
    if (kind == (int)BW_SESSION_MESSAGE && size > 4 && memcmp(buf, "pos ", 4) == 0) {
        /* a player's place, from any player */
        on_pos(peer, (const char *)buf, size);
        return;
    }
    if (g_mp.host) {
        if (kind == (int)BW_SESSION_JOIN) {
            host_on_join(peer);
        } else if (kind == (int)BW_SESSION_LEAVE) {
            host_on_leave(peer);
        } else if (kind == (int)BW_SESSION_MESSAGE) {
            host_on_message(peer, (const char *)buf, size);
        }
        return;
    }
    if (kind == (int)BW_SESSION_LEAVE && peer == 1u) {
        /* the host is gone: hold the game while it comes back */
        if (g_mp.state != BW_MP_LOBBY) {
            g_mp.state = BW_MP_HOST_GONE;
            g_mp.host_gone_until = g_mp.now_ms + BW_MP_HOST_WAIT_MS;
        }
        if (g_mp.players[0].peer == 1u) {
            g_mp.players[0].connected = 0;
        }
        return;
    }
    if (kind == (int)BW_SESSION_JOIN && peer == 1u) {
        /* the host is back: say hello again; its roster says the rest */
        joiner_hello();
        return;
    }
    if (kind == (int)BW_SESSION_MESSAGE) {
        joiner_on_message(peer, (const char *)buf, size);
    }
}

/* ------------------------------------------------------------------ */
/* The calls                                                           */
/* ------------------------------------------------------------------ */

static void begin(int host, const char *code)
{
    sends_clear();
    up_base_set(NULL, 0);
    pos_clear();
    char game = g_mp.game;
    char mods[BW_MP_MODS_MAX + 1];
    int mods_set = g_mp.mods_set;

    memcpy(mods, g_mp.mods, sizeof(mods));
    memset(&g_mp, 0, sizeof(g_mp));
    g_mp.game = game;
    memcpy(g_mp.mods, mods, sizeof(mods));
    g_mp.mods_set = mods_set;
    g_mp.host = host;
    g_mp.state = BW_MP_LOBBY;
    g_mp.now_ms = now_ms();
    copy_n(g_mp.code, sizeof(g_mp.code), code, strlen(code));
    /* the host's table is its game's; a joiner gets the host's */
    if (host) {
        shared_load();
    } else {
        g_nshared = 0;
    }
    if (bw_mod_event_set_forward != NULL) {
        bw_mod_event_set_forward(forward_event);
    }
}

void bw_mp_attach(int host, const char *code)
{
    bw_mod_net_set_port_handler(bw_mp_on_net);
    begin(host != 0, code != NULL ? code : "");
    if (host) {
        const char *me = g_net->own_name != NULL ? g_net->own_name() : "host";

        g_mp.players[0].peer = 1u;
        g_mp.players[0].connected = 1;
        g_mp.players[0].game = local_game();
        g_mp.players[0].mods_ok = 1;
        local_look(g_mp.players[0].look);
        copy_n(g_mp.players[0].name, sizeof(g_mp.players[0].name), me,
               strlen(me));
    } else {
        joiner_hello();
    }
}

int bw_mp_host(char *code, u32 size)
{
    char got[40];
    int rc;

    bw_mod_net_set_port_handler(bw_mp_on_net);
    rc = g_net->host(got, sizeof(got));
    if (rc != 0) {
        return rc;
    }
    begin(1, got);
    g_mp.players[0].peer = 1u;
    g_mp.players[0].connected = 1;
    g_mp.players[0].game = local_game();
    g_mp.players[0].mods_ok = 1;
    local_look(g_mp.players[0].look);
    {
        const char *me = g_net->own_name != NULL ? g_net->own_name() : "host";

        copy_n(g_mp.players[0].name, sizeof(g_mp.players[0].name), me,
               strlen(me));
    }
    if (code != NULL && size > 0) {
        copy_n(code, size, got, strlen(got));
    }
    return 0;
}

int bw_mp_join(const char *code)
{
    int rc;

    if (code == NULL) {
        return -1;
    }
    bw_mod_net_set_port_handler(bw_mp_on_net);
    rc = g_net->join(code);
    if (rc != 0) {
        return rc;
    }
    begin(0, code);
    joiner_hello();
    return 0;
}

/* The multiplayer screen's Leave: in a game in play the game saves first
 * (to the multiplayer file) and then leaves; elsewhere it leaves at once. */
void bw_mp_leave_saving(void)
{
    if (!g_mp.in_game) {
        bw_mp_leave();
        return;
    }
    if (g_leave_save) {
        return;                         /* (already on its way) */
    }
    fprintf(stderr, "eidos: multiplayer: Leave: the game saves first, then the title\n");
    g_leave_save = 1;
    g_mp.save_wanted = 1;
}

/* 1 once, when Leave's save is written and the player has left: the port
 * goes back to the title. */
int bw_mp_take_left_to_title(void)
{
    int r = g_left_to_title;

    g_left_to_title = 0;
    return r;
}

/* A multiplayer game is the one the title starts: it is in play, its
 * session lives, and the player has not pressed Leave. */
static int coop_owns_title(void)
{
    return g_mp.in_game && g_mp.state != BW_MP_OFF && g_mp.state != BW_MP_ENDED && !g_leave_save && !g_leave_wait;
}

/* The title chooses the file the next game saves to: a multiplayer game's
 * own while it owns the title, the player's own slot otherwise.  A
 * multiplayer game whose session is over (Leave, or the relay gone for good)
 * ends here.  1 when the file changed (the title lists its rows again). */
int bw_mp_title_file(void)
{
    int owns = coop_owns_title();

    __atomic_thread_fence(__ATOMIC_ACQUIRE);    /* (the file named before g_mp.in_game) */
    if (owns) {
        if (!g_coop_file_due) {
            return 0;                   /* (its file is the game's already) */
        }
        g_coop_file_due = 0;
        fprintf(stderr, "eidos: multiplayer: the title starts on the multiplayer game's own save\n");
        (void)bw_slots_load_file(g_coop_file);
        g_mp.last_writes = bw_arm7_backup_writes != NULL ? bw_arm7_backup_writes() : 0;
        return 1;
    }
    g_coop_file_due = 0;
    if (g_mp.in_game || g_leave_save || g_leave_wait) {
        g_leave_save = 0;
        g_leave_wait = 0;
        bw_mp_leave();
    }
    if (!bw_slots_outside()) {
        return 0;
    }
    fprintf(stderr, "eidos: multiplayer: the title starts on the player's own save\n");
    bw_slots_own();
    return 1;
}

void bw_mp_leave(void)
{
    if (g_mp.in_game && !g_mp.host) {
        joiner_upload_send(1);          /* the save's last change, not lost */
    }
    g_mp.in_game = 0;
    g_net->leave();
    g_mp.state = BW_MP_OFF;
    snprintf(g_mp.reason, sizeof(g_mp.reason), "left");
}

int bw_mp_take_started(void)
{
    int s = g_mp.started;

    g_mp.started = 0;
    return s;
}

int bw_mp_started_pending(void)
{
    return g_mp.started;
}

/* For the title menu: the game it starts is a multiplayer game's, on that
 * game's own file (New Game takes no slot of the player's). */
int bw_mp_take_started_peek(void)
{
    return coop_owns_title();
}

void bw_mp_rename(const char *name)
{
    char msg[BW_MP_NAME_MAX + 8];
    int n;

    if (name == NULL || name[0] == '\0' || g_mp.state == BW_MP_OFF) {
        return;
    }
    if (g_mp.host) {
        copy_n(g_mp.players[0].name, sizeof(g_mp.players[0].name), name,
               strlen(name));
        host_broadcast_roster();
        return;
    }
    n = snprintf(msg, sizeof(msg), "name %s", name);
    if (n > 0) {
        (void)g_net->send(1, msg, (u32)n);
    }
}

void bw_mp_look_changed(void)
{
    u8 look[AVATAR_LOOK_BYTES];
    char msg[24];
    int n;

    if (g_mp.state == BW_MP_OFF) {
        return;
    }
    local_look(look);
    if (g_mp.host) {
        memcpy(g_mp.players[0].look, look, sizeof look);
        host_broadcast_roster();
        return;
    }
    {
        char lt[LOOK_TEXT_MAX];

        look_text(look, lt);
        n = snprintf(msg, sizeof(msg), "look %s", lt);
    }
    if (n > 0) {
        (void)g_net->send(1, msg, (u32)n);
    }
}

int bw_mp_hide_save(void)
{
    return !g_mp.host && g_mp.in_game && g_mp.state != BW_MP_OFF;
}

/* The game data when the field runs and no field event does (the game's
 * own save runs inside the save menu's event, so nothing else runs then
 * either), else NULL. */
static void *field_quiet_game_data(void)
{
    void *gs;

    if (bw_dsref__GameSystemGlobal == NULL ||
        GAMESYSTEM_GetGameData == NULL ||
        GAMESYSTEM_GetEvent == NULL || GAMESYSTEM_GetFieldMap == NULL) {
        return NULL;
    }
    gs = *(void **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || GAMESYSTEM_GetFieldMap(gs) == NULL ||
        GAMESYSTEM_GetEvent(gs) != NULL) {
        return NULL;
    }
    return GAMESYSTEM_GetGameData(gs);
}

/* The field, when it runs and no field event does (a warp, a menu, a
 * script, a battle's start); NULL otherwise.  The avatars' game data is
 * bound here too. */
static void *field_running(void)
{
    void *gd = field_quiet_game_data();
    void *gs;

    if (gd == NULL) {
        return NULL;
    }
    if (bw_mod_avatar_set_game_data != NULL) {
        bw_mod_avatar_set_game_data(gd);
    }
    gs = *(void **)bw_dsref__GameSystemGlobal;
    return GAMESYSTEM_GetFieldMap(gs);
}

/* The field map while the field exists, whether or not a field event (a
 * menu, a script) runs on it; NULL in a battle, a warp or off the field. */
static void *field_present(void)
{
    void *gs;

    if (bw_dsref__GameSystemGlobal == NULL ||
        GAMESYSTEM_GetFieldMap == NULL) {
        return NULL;
    }
    gs = *(void **)bw_dsref__GameSystemGlobal;
    return gs == NULL ? NULL : GAMESYSTEM_GetFieldMap(gs);
}

/* A joiner's game saves at the first quiet moment after the host saved. */
static void field_quiet_save(void)
{
    void *gd;

    if (!g_mp.save_wanted || g_mp.saving ||
        (g_mp.host && !g_mp.save_test && !g_leave_save) || GAME_DATA_SaveStart == NULL) {
        return;
    }
    gd = field_quiet_game_data();
    if (gd == NULL) {
        return;
    }
    fprintf(stderr, "eidos: multiplayer: saving this game (%s)\n", g_leave_save ? "leaving" : "the host saved");
    g_mp.save_wanted = 0;
    g_mp.saving = 1;
    g_mp.save_gd = gd;
    (void)GAME_DATA_SaveStart(gd);
}

void bw_mp_request_save_for_test(void)
{
    g_mp.save_wanted = 1;
    g_mp.save_test = 1;
}

const char *bw_mp_code(void)
{
    return g_mp.code;
}

/* The relay no longer knows the code: it restarted, and it keeps nothing.
 * The host opens a new session and keeps its lobby: the players join the
 * new code, and each one takes its place on the roster again by its name
 * (the identity of SPEC section 12 replaces the name).  A joiner cannot
 * learn the new code by itself: its session ends with the reason, and the
 * player joins the code the host gives them. */
static void relay_restarted(void)
{
    char code[40];
    u32 i;

    if (!g_mp.host) {
        g_mp.state = BW_MP_ENDED;
        snprintf(g_mp.reason, sizeof(g_mp.reason),
                 "the relay restarted: ask the host for the new code");
        return;
    }
    if (g_net->host(code, sizeof(code)) != 0) {
        return;                         /* tried again at the next attempt */
    }
    copy_n(g_mp.code, sizeof(g_mp.code), code, strlen(code));
    for (i = 1; i < BW_MP_PLAYERS_MAX; i++) {
        g_mp.players[i].connected = 0;
    }
    g_mp.state = g_mp.roster_set ? BW_MP_PAUSED : BW_MP_LOBBY;
    snprintf(g_mp.reason, sizeof(g_mp.reason),
             "the relay restarted: the new code is %s", code);
    fprintf(stderr, "eidos: %s\n", g_mp.reason);
}

u32 bw_mp_stamp(void)
{
    u32 h = 2166136261u;
    u32 i;

    h = (h ^ (u32)g_mp.state) * 16777619u;
    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        const BwMpPlayer *p = &g_mp.players[i];
        u32 v = p->peer | ((u32)p->connected << 8) | ((u32)p->on_roster << 9) |
                ((u32)p->mods_ok << 10) | ((u32)(unsigned char)p->game << 16);

        h = (h ^ v) * 16777619u;
    }
    return h;
}

int bw_mp_start(void)
{
    u32 i;

    if (!g_mp.host || (g_mp.state != BW_MP_LOBBY && g_mp.state != BW_MP_PAUSED)) {
        snprintf(g_mp.blocker, sizeof(g_mp.blocker), "%s",
                 TRF("only the host starts, from the lobby or a pause"));
        g_blocker_kind = BW_MP_BLOCK_NOT_HOST;
        return -1;
    }
    if (!host_ready()) {
        return -1;
    }
    if (!g_mp.roster_set) {
        /* the first start sets the roster: the players here now */
        for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
            if (g_mp.players[i].peer != 0 && g_mp.players[i].connected) {
                g_mp.players[i].on_roster = 1;
            }
        }
        g_mp.roster_set = 1;
    }
    g_mp.state = BW_MP_PLAYING;
    host_broadcast_roster();
    for (i = 1; i < BW_MP_PLAYERS_MAX; i++) {
        BwMpPlayer *p = &g_mp.players[i];

        if (p->peer != 0 && p->on_roster && p->connected && !p->in_game) {
            host_send_save(p);
            p->in_game = 1;
        }
    }
    host_send_word("start");
    if (!g_mp.in_game) {
        host_install();
    }
    return 0;
}

const char *bw_mp_start_blocker(void)
{
    if (g_mp.host && (g_mp.state == BW_MP_LOBBY || g_mp.state == BW_MP_PAUSED)) {
        (void)host_ready();
    }
    return g_mp.blocker;
}

int bw_mp_start_blocker_kind(void)
{
    (void)bw_mp_start_blocker();        /* (the reason as it stands now) */
    return g_mp.blocker[0] != '\0' ? g_blocker_kind : BW_MP_BLOCK_NONE;
}

BwMpState bw_mp_state(void)
{
    return g_mp.state;
}

int bw_mp_is_host(void)
{
    return g_mp.state != BW_MP_OFF && g_mp.host;
}

int bw_mp_saves_pending(void)
{
    u32 i;
    int n = 0;

    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        n += g_mp.save_pending[i] != 0;
    }
    return g_mp.host ? n : 0;
}

int bw_mp_paused(void)
{
    return g_mp.state == BW_MP_PAUSED || g_mp.state == BW_MP_HOST_GONE ||
           g_mp.state == BW_MP_RECONNECTING;
}

const char *bw_mp_wait_text(void)
{
    char names[sizeof(g_mp.wait)];
    u32 i;
    size_t at = 0;

    switch (g_mp.state) {
    case BW_MP_HOST_GONE:
        snprintf(g_mp.wait, sizeof(g_mp.wait), "%s",
                 TRF("Waiting for the host to come back"));
        return g_mp.wait;
    case BW_MP_RECONNECTING:
        snprintf(g_mp.wait, sizeof(g_mp.wait), "%s",
                 TRF("Connection lost. Joining again..."));
        return g_mp.wait;
    case BW_MP_PAUSED:
        break;
    default:
        g_mp.wait[0] = '\0';
        return g_mp.wait;
    }
    names[0] = '\0';
    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        const BwMpPlayer *p = &g_mp.players[i];
        int w;

        if (p->peer == 0 || !p->on_roster || p->connected) {
            continue;
        }
        w = snprintf(names + at, sizeof(names) - at, "%s%s", at > 0 ? " " : "", p->name);
        if (w < 0 || (size_t)w >= sizeof(names) - at) {
            break;
        }
        at += (size_t)w;
    }
    if (g_mp.host && host_ready()) {
        snprintf(g_mp.wait, sizeof(g_mp.wait), "%s",
                 TRF("Everyone is back. Press START to play."));
    } else if (!g_mp.host && at == 0) {
        snprintf(g_mp.wait, sizeof(g_mp.wait), "%s",
                 TRF("Waiting for the host to start"));
    } else {
        snprintf(g_mp.wait, sizeof(g_mp.wait), TRF("Waiting for players: %s"), names);
    }
    return g_mp.wait;
}

const char *bw_mp_end_reason(void)
{
    /* the reason with the code in it is translated as a template; the
     * others are whole labels the interface translates when it draws them */
    if (strncmp(g_mp.reason, "the relay restarted: the new code is ", 37) == 0) {
        snprintf(g_mp.reason_shown, sizeof(g_mp.reason_shown),
                 TRF("the relay restarted: the new code is %s"), g_mp.code);
        return g_mp.reason_shown;
    }
    return g_mp.reason;
}

int bw_mp_relay_restarted(void)
{
    return strncmp(g_mp.reason, "the relay", 9) == 0;
}

u32 bw_mp_player_count(void)
{
    u32 i;
    u32 n = 0;

    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        if (g_mp.players[i].peer != 0) {
            n++;
        }
    }
    return n;
}

int bw_mp_player_at(u32 index, BwMpPlayer *out)
{
    u32 i;
    u32 seen = 0;

    for (i = 0; i < BW_MP_PLAYERS_MAX; i++) {
        if (g_mp.players[i].peer == 0) {
            continue;
        }
        if (seen == index) {
            if (out != NULL) {
                *out = g_mp.players[i];
            }
            return 0;
        }
        seen++;
    }
    return -1;
}

/* The host saved: every player's game saves now. */
void bw_mp_host_saved(void)
{
    u32 i;

    if (!g_mp.host) {
        return;
    }
    for (i = 1; i < BW_MP_PLAYERS_MAX; i++) {
        const BwMpPlayer *p = &g_mp.players[i];

        g_mp.save_pending[i] = p->peer != 0 && p->connected &&
                               (p->on_roster || p->in_game);
    }
    fprintf(stderr, "eidos: multiplayer: the host saved; every "
            "player's game saves too (%d to come)\n", bw_mp_saves_pending());
    host_send_word("savenow");
}

/*
 * Test switch EIDOS_DEBUG_AVATAR="<look> <dx> <dz>[;...]": other players'
 * figures beside this player, once the field has run 90 quiet frames, each
 * in a look (hex digits as a session sends them: body, hair, accent,
 * trousers, skin, and the visor), dx and dz cells away.  For the captures of the looks in
 * the field without a second game (docs/test-switches.md).
 */
static void debug_avatar(void)
{
    static int done, quiet;
    const char *s = getenv("EIDOS_DEBUG_AVATAR");
    void *fm;

    if (done || s == NULL || s[0] == '\0' || bw_mod_avatar_create == NULL) {
        return;
    }
    fm = field_running();
    if (fm == NULL) {
        quiet = 0;
        return;
    }
    if (++quiet < 90 || !read_me(fm)) {
        return;
    }
    done = 1;
    while (*s != '\0') {
        char lt[16];
        int dx = 0, dz = 0, used = 0;
        u8 look[AVATAR_LOOK_BYTES];

        memset(look, 0, sizeof look);
        if (sscanf(s, " %15s %d %d%n", lt, &dx, &dz, &used) < 3 || !look_parse(lt, look)) {
            fprintf(stderr, "eidos: EIDOS_DEBUG_AVATAR: '%s' is not '<look> <dx> <dz>'\n", s);
            return;
        }
        {
            u32 code = avatar_field_code != NULL ? avatar_field_code(look) : walk_sprite(look[0]);

            if (getenv("EIDOS_DEBUG_AVATAR_CODE") != NULL) {
                code = (u32)strtoul(getenv("EIDOS_DEBUG_AVATAR_CODE"), NULL, 0);   /* a code of the test's own */
            }
            u32 a = bw_mod_avatar_create(code, (s16)(g_me.x + dx), (s16)(g_me.z + dz), g_me.dir);

            /* on the player's own floor, as a session's place does */
            if (a != 0 && bw_mod_avatar_move != NULL) {
                bw_mod_avatar_move(a, (s16)(g_me.x + dx), g_me.y, (s16)(g_me.z + dz), g_me.dir, 0);
            }

            fprintf(stderr, "eidos: EIDOS_DEBUG_AVATAR: look %s at %+d %+d: code 0x%X, avatar %u\n", lt, dx, dz,
                    (unsigned)code, (unsigned)a);
        }
        s += used;
        while (*s == ';' || *s == ' ') {
            s++;
        }
    }
}

void bw_mp_frame_at(u64 t)
{
    g_mp.now_ms = t;
    debug_avatar();
    sends_pump();
    if (g_mp.in_game && !g_mp.saving && bw_arm7_backup_writes != NULL &&
        bw_arm7_backup_writes() != g_mp.last_writes &&
        (bw_arm7_backup_dirty == NULL || !bw_arm7_backup_dirty())) {
        g_mp.last_writes = bw_arm7_backup_writes();
        if (g_mp.host) {
            bw_mp_host_saved();
        } else {
            fprintf(stderr, "eidos: multiplayer: this game saved; the save "
                    "goes to the host\n");
            joiner_upload();
        }
    }
    if (!g_mp.host) {
        joiner_upload_frame();
    }
    if (g_sent_bytes.since_ms == 0) {
        g_sent_bytes.since_ms = t;
    } else if (t >= g_sent_bytes.since_ms + BW_MP_REPORT_EVERY_MS) {
        if (g_sent_bytes.pos + g_sent_bytes.evs + g_sent_bytes.save > 0) {
            fprintf(stderr, "eidos: multiplayer: sent in %u s: positions %u, events %u, saves %u bytes\n",
                    (unsigned)((t - g_sent_bytes.since_ms) / 1000u),
                    (unsigned)g_sent_bytes.pos, (unsigned)g_sent_bytes.evs,
                    (unsigned)g_sent_bytes.save);
            if (g_sent_bytes.evs > 0) {
                u32 k, best = 0;

                for (k = 1; k < 128u; k++) {
                    if (g_sent_bytes.kind_bytes[k] > g_sent_bytes.kind_bytes[best]) {
                        best = k;
                    }
                }
                fprintf(stderr, "eidos: multiplayer: the busiest event is kind %u (%u bytes)\n",
                        (unsigned)best, (unsigned)g_sent_bytes.kind_bytes[best]);
            }
        }
        memset(&g_sent_bytes, 0, sizeof(g_sent_bytes));
        g_sent_bytes.since_ms = t;
    }
    field_quiet_save();
    if (g_mp.host) {
        host_saves_frame();
    }
    if (g_mp.in_game && (g_mp.state == BW_MP_PLAYING || g_mp.state == BW_MP_GRACE)) {
        pos_frame();
        events_frame();
    }
    if (g_mp.saving && GAME_DATA_SaveMain != NULL) {
        int r = GAME_DATA_SaveMain(g_mp.save_gd);

        if (r == 2 || r == 3) {
            g_mp.saving = 0;
            fprintf(stderr, "eidos: multiplayer: the save %s\n",
                    r == 2 ? "is written" : "failed");
            if (g_leave_save) {
                /* Leave's save is done.  A joiner first waits for the host
                 * to keep it (below).  Then the player leaves and the port
                 * goes back to the title, which starts on the player's own
                 * save.  When the save failed the player leaves and stays in
                 * the game, which still saves to its own file. */
                g_leave_save = 0;
                if (r == 2 && !g_mp.host) {
                    g_leave_wait = 1;
                    return;
                }
                bw_mp_leave();
                g_left_to_title = r == 2;
                return;
            }
        }
    }
    if (g_leave_wait && bw_mp_link_save_settled()) {
        /* the host kept the joiner's last save, or gave no answer in time:
         * then the save stays noted and goes to the host at the next join */
        g_leave_wait = 0;
        bw_mp_leave();
        g_left_to_title = 1;
        return;
    }
    switch (g_mp.state) {
    case BW_MP_GRACE:
        if (g_mp.host && t >= g_mp.grace_until) {
            g_mp.state = BW_MP_PAUSED;
            host_broadcast_roster();
            host_send_word("pause");
        }
        break;
    case BW_MP_HOST_GONE:
        if (t >= g_mp.host_gone_until) {
            g_mp.state = BW_MP_ENDED;
            snprintf(g_mp.reason, sizeof(g_mp.reason), "the host did not come back");
            g_net->leave();
        }
        break;
    case BW_MP_RECONNECTING:
        if (t >= g_mp.host_gone_until) {
            g_mp.state = BW_MP_ENDED;
            snprintf(g_mp.reason, sizeof(g_mp.reason), "the relay could not be reached");
        } else if (t >= g_mp.next_rejoin) {
            g_mp.next_rejoin = t + BW_MP_REJOIN_EVERY_MS;
            if (g_net->join(g_mp.code) != 0) {
                const char *why = g_net->last_error != NULL
                                  ? g_net->last_error() : "";

                if (strcmp(why, "unknown-code") == 0) {
                    relay_restarted();
                }
            } else {
                if (g_mp.host) {
                    /* the host is back: every game waits for its start */
                    g_mp.state = BW_MP_PAUSED;
                    host_broadcast_roster();
                    host_send_word("pause");
                } else {
                    g_mp.state = BW_MP_PAUSED;
                    joiner_hello();
                }
            }
        }
        break;
    default:
        break;
    }
}

void bw_mp_hold_wait(void)
{
#ifdef _WIN32
    Sleep(16);
#elif defined(__wasm__)
    /* the other fibers run meanwhile (a libc sleep would stop them all) */
    bw_thread_sleep_ns(16000000ull);
#else
    struct timespec ts;

    ts.tv_sec = 0;
    ts.tv_nsec = 16L * 1000000L;
    (void)nanosleep(&ts, NULL);
#endif
}

void bw_mp_frame(void)
{
    if (g_mp.state == BW_MP_OFF) {
        debug_avatar();             /* a test's figures, also outside a session */
    }
    if (g_mp.state != BW_MP_OFF || g_mp.save_test) {
        bw_mp_frame_at(now_ms());
    }
}

char bw_mp_local_game(void)
{
    return local_game();
}

void bw_mp_set_local(char game, const char *mods)
{
    g_mp.game = game;
    if (mods != NULL) {
        copy_n(g_mp.mods, sizeof(g_mp.mods), mods, strlen(mods));
        g_mp.mods_set = 1;
    } else {
        g_mp.mods_set = 0;
    }
}

void bw_mp_reset(void)
{
    sends_clear();
    up_base_set(NULL, 0);
    memset(&g_sent_bytes, 0, sizeof(g_sent_bytes));
    memset(&g_mp, 0, sizeof(g_mp));
    g_net = &k_net;
}

void bw_mp_set_net(const BwMpNet *net)
{
    g_net = net != NULL ? net : &k_net;
}

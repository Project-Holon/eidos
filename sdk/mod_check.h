/*
 * sdk/mod_check.h -- what a mod is in each of the four games: loaded or not
 * and why, what the game reads of it, and what is left out or does not fit
 * (sdk/mod_check.c).
 *
 * One look at a mod's folder for one game gives one list.  The log at the
 * start, the mods the list shows and the port does not load (sdk/mod_menu.h) and the
 * command `--check-mod` all read that list, so they cannot say different
 * things.  The command is described in docs/mod-interface.md.
 */
#ifndef BW_PORT_MOD_CHECK_H
#define BW_PORT_MOD_CHECK_H

#include <stddef.h>
#include <stdio.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The number at the top of the command's JSON.  It goes up when a field
 * changes its meaning or goes away, not when one is added. */
#define BW_MOD_CHECK_FORMAT 1

/* The kinds of a line.  Their words (bw_mod_check_code) are in the JSON and
 * stay the same from release to release (docs/mod-interface.md). */
typedef enum BwModCheckCode {
    /* why a game does not load the mod */
    BW_MOD_CHECK_OTHER_GAME = 0,
    BW_MOD_CHECK_UNKNOWN_GAME,
    BW_MOD_CHECK_NEEDS_EIDOS,
    BW_MOD_CHECK_NEEDS_ROM,
    BW_MOD_CHECK_WRONG_API,
    BW_MOD_CHECK_UNREADABLE,        /* (a file of the mod too) */
    /* what is wrong with a part of it */
    BW_MOD_CHECK_GAMES_LINE,
    BW_MOD_CHECK_COUNTERPART,
    BW_MOD_CHECK_NO_ARCHIVE,
    BW_MOD_CHECK_GAP,
    BW_MOD_CHECK_NUMBER_TAKEN,
    BW_MOD_CHECK_NOT_SUPPORTED,
    BW_MOD_CHECK_MISSING_FILE,
    BW_MOD_CHECK_BORROW_LINE,
    /* only to know */
    BW_MOD_CHECK_LEFT_OUT,
    BW_MOD_CHECK_UNKNOWN_TABLE,
    /* why Black 2 or White 2 does not load it: not all of it works there */
    BW_MOD_CHECK_IN_PART,
    BW_MOD_CHECK_CODES
} BwModCheckCode;

/* The parts of a mod. */
#define BW_MOD_PART_RULES  1u
#define BW_MOD_PART_TABLES 2u
#define BW_MOD_PART_CODE   4u
#define BW_MOD_PART_WORDS  8u       /* the interface's words (`ui_text`) */
#define BW_MOD_PART_FILES  16u      /* the game's files */

typedef struct BwModCheckLine {
    BwModCheckCode code;
    int   note;             /* 1: nothing is wrong, 0: a problem */
    u32   part;             /* BW_MOD_PART_*, 0 for none */
    char  path[192];        /* in the package: "games/bw2/a/0/2/4" */
    long  number;           /* the member's or the row's number, -1 for none */
    u32   count;            /* how many files or rows the line is about */
    char  text[512];        /* one plain sentence */
} BwModCheckLine;

typedef struct BwModCheckRead {
    char path[192];
    u32  count;             /* files in it, 1 for a file */
} BwModCheckRead;

typedef struct BwModCheck {
    int  game;              /* BW_MOD_GAME_* */
    int  loads;
    int  named;             /* the manifest names this game */
    int  compared;          /* the game's own files were there to compare with */
    BwModCheckCode why;     /* when it does not load */
    char reason[256];
    u32  parts;             /* BW_MOD_PART_*: what does not work in Black 2 or White 2 (0 in Black and White) */
    BwModCheckLine *lines;
    u32  line_count, line_cap;
    BwModCheckRead *reads;
    u32  read_count, read_cap;
} BwModCheck;

/* The word of a kind: "missing-counterpart". */
const char *bw_mod_check_code(BwModCheckCode code);
/* A game's name for a sentence ("Black 2") and for the JSON ("black2"). */
const char *bw_mod_check_game(int game);
const char *bw_mod_check_game_key(int game);

/* Look at the mod in the folder `root` for one game (one BW_MOD_GAME_* bit).
 * `data` is that game's NitroFS folder (the one with a/0/0/2), NULL when it
 * is not there: nothing is compared then.  bw_mod_check_free releases it. */
void bw_mod_check_run(BwModCheck *c, const char *root, int game, const char *data);
void bw_mod_check_free(BwModCheck *c);
u32  bw_mod_check_problems(const BwModCheck *c);

/* The log's lines of a mod that is in force in the loaded game: one a kind,
 * nothing for a mod with nothing left out. */
void bw_mod_check_say(const char *root, const char *label);

/* The log's line of a mod that is switched on and that the loaded game does
 * not take, with the reason. */
void bw_mod_check_say_not_loaded(const char *root, const char *label);

/* The BW_MOD_PART_* bits of the mod in `root` that do not work in the loaded
 * game, with a sentence for the log in `reason` (`size` 0: none).  Not 0: the
 * mod is not loaded.  Always 0 in Black and White. */
u32  bw_mod_check_parts(const char *root, char *reason, size_t size);

/* The table files eidos reads (eidos/tables): the i-th's name, NULL past the
 * last, and whether Black 2 and White 2 read it. */
const char *bw_mod_check_table(u32 i, int *in_bw2);

/* `--check-mod`: the four games, and the text or the JSON of the result.
 * 0 when nothing is wrong, else 1. */
typedef struct BwModCheckAll {
    BwModCheck of[4];       /* Black, White, Black 2, White 2 */
} BwModCheckAll;
int  bw_mod_check_all(BwModCheckAll *all, const char *root, const char *const data[4]);
void bw_mod_check_all_free(BwModCheckAll *all);
void bw_mod_check_text(const BwModCheckAll *all, const char *path, FILE *out);
void bw_mod_check_json(const BwModCheckAll *all, const char *path, FILE *out);

#ifdef __cplusplus
}
#endif
#endif

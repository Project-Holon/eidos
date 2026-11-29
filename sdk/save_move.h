/*
 * sdk/save_move.h -- a save brought into the saves folder from a file, and a
 * save taken out to one (the standalone game's SAVES window,
 * engine/ui/recipe_title.c; docs/distribution.md, "A standalone game").
 *
 * Import adds the file as a new save of the player's own (sdk/save_slots.h:
 * the next free slot).  It never replaces, writes over or removes a save:
 * the file is read once into memory and checked whole before the first
 * byte is written, every file is written under a temporary name and moved
 * to its own name only when that name is free (bw_plat_move_new), and the
 * folder is held against the tidy step of another start for the time
 * (bw_plat_lock_folder).  A file that is no save of this game is refused
 * and nothing is written.
 *
 * Export hands out a copy of the save shown on the Continue card.
 *
 * A save's per-mod files (sdk/mod_savedata.c: mods/<namespace>/<the save's
 * name>.bin, docs/mod-state.md) travel with it.  The form is one file: a
 * save with no such files goes out as its plain .sav, which every emulator
 * and save tool reads; a save with them goes out as a .zip laid out as a
 * saves folder holding that one save:
 *
 *     pokeblack.sav                   the save, byte for byte
 *     mods/<namespace>/pokeblack.bin  each per-mod file, byte for byte
 *
 * so the zip unpacked into an empty saves folder is slot 1 with its files.
 * One file because a phone's dialog hands over one document, and because a
 * per-mod file's name follows the slot (it is renamed on the way in).
 * Import takes either: a plain save file, or a zip with exactly one .sav at
 * its root and that save's per-mod files under mods/.
 *
 * Systems with no file dialog (the consoles) use two folders the player
 * reaches on the memory card (install/picker.h, BW_PICK_FOLDER): import
 * takes every file of the import folder and moves each one it added into
 * the folder's imported/ folder; export writes into the export folder
 * under a free name.  The window names both folders.
 */
#ifndef BW_PORT_SAVE_MOVE_H
#define BW_PORT_SAVE_MOVE_H

#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The answers of the calls below. */
enum {
    BW_SAVEMOVE_OK = 0,
    BW_SAVEMOVE_NOT_SAVE,       /* the file holds no save the game loads       */
    BW_SAVEMOVE_OTHER_GAME,     /* a save of the other version of the game     */
    BW_SAVEMOVE_READ,           /* the file could not be read                  */
    BW_SAVEMOVE_WRITE,          /* a file could not be written: nothing was added */
    BW_SAVEMOVE_TAKEN,          /* the place chosen for an export holds a file */
    BW_SAVEMOVE_BUSY,           /* the folder is held, or a new game is not saved yet */
    BW_SAVEMOVE_NONE            /* there is no save to export, or no file to import */
};

/* The dialog's answers, install/picker.h's numbers (BW_PICK_OK and on): the
 * file layer is built without that folder. */
enum {
    BW_SAVEPICK_OK = 0,         /* `out` holds the file chosen                  */
    BW_SAVEPICK_CANCELLED,      /* the player closed the dialog                 */
    BW_SAVEPICK_UNAVAILABLE,    /* no dialog: `out` says why                    */
    BW_SAVEPICK_FOLDER,         /* no dialog on this system: `out` is the folder */
    BW_SAVEPICK_DONE            /* the system took the file itself (a phone)    */
};
/* What is asked of the system (install/picker.h, BW_PICK_SAVE_*). */
enum {
    BW_SAVEPICK_ASK_IMPORT = 0,
    BW_SAVEPICK_ASK_EXPORT,
    BW_SAVEPICK_ASK_FOLDERS
};

/* The largest file import reads: a save file (512 KB, with a trailer some
 * emulators add) or a zip with per-mod files. */
#define BW_SAVEMOVE_FILE_MAX (32u * 1024u * 1024u)

/* The window is offered (a standalone game, demo/eidos_boot.c). */
void bw_saves_set_offered(int on);
int  bw_saves_offered(void);

/*
 * Import the file at `path` as a new save (on the game's thread: the game's
 * own loader judges the save first).  `slot` (may be NULL) gets the new
 * slot.  `note` gets one line for the player.  The new save becomes the
 * one shown on the Continue card.
 */
int bw_saves_import_file(const char *path, int *slot, char *note, size_t note_size);

/*
 * Import every file of the folder `dir` (the consoles' route), each as a
 * new save; each file added moves to `dir`/imported/.  `added` (may be
 * NULL) gets how many.  The last one added is shown on the Continue card.
 */
int bw_saves_import_folder(const char *dir, int *added, char *note, size_t note_size);

/*
 * The file to hand out for the save of slot `slot`: `src` gets its path (the
 * slot's own file, or a zip written beside the saves for the time of the
 * export: `*staged` is then 1 and bw_saves_export_done removes it), `name`
 * a file name to offer, made from `player` (the save's player name, UTF-8;
 * only letters, digits, space, dot, dash and underscore are kept).
 */
int  bw_saves_export_prepare(int slot, const char *player, char *src, size_t src_size, char *name,
                             size_t name_size, int *staged);
/* Copy `src` to `dest`, a new file: BW_SAVEMOVE_TAKEN when one is there. */
int  bw_saves_export_copy(const char *src, const char *dest);
/* Copy `src` into the folder `dir` as `name`, or "<stem> (2)<ext>" and on
 * when that is taken; `out` gets the path written. */
int  bw_saves_export_to_folder(const char *src, const char *dir, const char *name, char *out, size_t out_size);
void bw_saves_export_done(const char *src, int staged);

/*
 * The test switches (docs/test-switches.md) in the place of the system's
 * dialog: EIDOS_SAVE_IMPORT_FILE and EIDOS_SAVE_EXPORT_FILE answer it with a
 * file ("-": the player closed it), EIDOS_SAVE_FOLDERS=<dir> makes the run a
 * system with no dialog whose folders are <dir>/import and <dir>/export.
 * A hidden run (EIDOS_WINDOW_HIDDEN) never opens a dialog.  The answers
 * are install/picker.h's.  `src` and `name`: the export's file and the name
 * offered for it.
 */
int bw_saves_pick_import(char *out, size_t n);
/* 1 on a system with no dialog: the two folders it uses (the window names
 * them before anything is pressed). */
int bw_saves_folders(char *import_dir, char *export_dir, size_t n);
int bw_saves_pick_export(const char *src, const char *name, char *out, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_SAVE_MOVE_H */

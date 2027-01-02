/*
 * sdk/vfs_sdat.h -- the sound archive append merge.
 *
 * Why this exists.  The game's sound archive is one 51 MB file.  Every count
 * in it is read from the file and no code table depends on those counts, so
 * new sequences, banks and wave archives are a data problem: they can be
 * appended.  Without a merge a mod would have to ship the whole archive and
 * would conflict with every other sound mod.  With it a mod ships small
 * files and a text declaration, and the loader builds one archive that holds
 * every original byte plus the additions of every mod.
 *
 * The mod side.  A mod holds a DIRECTORY at the archive's path.  In it:
 *
 *   sdat.txt   the declaration (grammar below)
 *   *.sseq *.sbnk *.swar   the files the declaration names
 *
 * Declaration grammar, one entry per line, `#` at a line start or after
 * white space begins a comment (so `bank=#12` is a reference, not a comment,
 * and so is `#12` as the <original> of a replace line):
 *
 *   wavarc <name> = <file>
 *   bank   <name> = <file> wavarc=<ref>[,<ref>...]            1 to 4 refs
 *   seq    <name> = <file> bank=<ref> volume=<0-127> cpr=<0-127>
 *                          ppr=<0-127> player=<0-7>
 *   replace wavarc|bank|seq <original> = <file>
 *   replace wave <original wavarc>:<index> = <file.swav>
 *
 * volume, cpr, ppr and player are optional (defaults 127, 64, 64, 0).  A <ref>
 * names an entry of the same mod (`name`), an entry of another mod
 * (`mod:name`), an original entry by its name in the archive's SYMB block, or
 * an original or merged entry by number (`#<id>`).
 *
 * A `replace` line puts a mod's file in the place of one of the game's own
 * entries, <original>: its name in the archive's SYMB block, or `#<id>` below
 * the original count.  The id, the name and the record's other values stay,
 * so everything that plays the entry plays the new file.  `replace wave`
 * swaps one wave of a wave archive, and the loader builds that archive again
 * from the player's own.  Whole files are taken first, in load order, then
 * single waves on top of them, in load order: the later line wins, with a
 * line in the log.  A replace line with a fault (no such entry, no such
 * wave, a file that is not of the kind) is one line in the log and left out,
 * the rest of the merge stands.  So is one that makes a cry the game cannot
 * hold (BW_SDATM_CRY_BYTES), and the cry stays what it was before the line.
 *
 * Some of the game's entries share one file (32 files are the file of more
 * than one record).  A replaced entry therefore gets a record of its own
 * with a new file id, and the other entries keep the game's file.
 *
 * The merge.  The output keeps every original byte of the archive and
 * appends, in this order: the new file data, a copy of the INFO block with
 * grown record tables, a grown FAT, a copy of the SYMB block with grown name
 * tables.  Old record tables stay in place as dead space; the new tables
 * point at the same old records.  Only the 0x40-byte header (file size and
 * the block offsets and sizes) and the 8 table offsets and the size field
 * at the head of INFO and SYMB differ from the original.  A replaced entry's
 * slot in the new INFO table points at its new record.  The original FILE
 * block keeps its own size field; the appended files sit after it and are
 * reached through FAT, which is the only thing the sound code reads.
 *
 * Numbering.  New ids start at the original counts and follow the mod load
 * order, then declaration order inside a mod and kind.  With mods A then B,
 * A's first sequence is 2076.  Ids are assigned at load and are not stable
 * when the mod list changes, so mods should name sounds, not number them.
 *
 * Naming.  A new entry's SYMB name is `<modkey>:<name>`.  The mod key is the
 * mod's name (the manifest's `name`, else its folder's) with every character
 * other than a letter, a digit, `_`, `-` and `.` made `_`, at most 63 of them:
 * a mod named "Fairy Type" files its sounds as `Fairy_Type:<name>`.
 * bw_sdat_lookup finds an id from a qualified name in a merged image, and
 * makes the part before the last `:` a key first, so `Fairy Type:zap` finds
 * it too.  When two mods have one key, the later one in load order files its
 * sounds under `<key>_2` (then `_3`), with a line in the log.  In sdat.txt a
 * reference to another mod's entry is split at spaces, so it uses the key.
 *
 * Players.  A sequence plays out of its player's heap (players 1 to 5, the
 * sound effects).  A player whose heap is too small for a mod's sequence on
 * it gets a larger record in the merged PLAYER table, and so does one whose
 * own sequence needs more with a replaced file; the sound heap grows by what
 * the merge adds to it (bw_sdat_sound_heap_extra, sdk/snd_se.c).
 */

#ifndef BW_PORT_VFS_SDAT_H
#define BW_PORT_VFS_SDAT_H

#include <stddef.h>

#include "game_numbers.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Record kinds.  The values are the archive's own table order, the same as
 * BwSdatKind in engine/audio/audio.h. */
typedef enum {
    BW_SDATM_SEQ    = 0,
    BW_SDATM_BANK   = 2,
    BW_SDATM_WAVARC = 3
} BwSdatMKind;

#define BW_SDATM_NAME_MAX 64
#define BW_SDATM_FILE_MAX 128
#define BW_SDATM_REFS_MAX 4
#define BW_SDATM_REF_MAX  160   /* "mod:name" or "#id" */

/* The game's cries are the wave archives 1 to 650, by species and Shaymin's
 * Sky Forme.  A cry is one file read into a buffer of 0x5C30 bytes, the size
 * of the largest (arm9 pm_voice.c, PM_VOICE_BUFFER_SIZE; PM_VOICE_LoadWave
 * does not look at the size). */
#define BW_SDATM_CRY_LAST  GAME_CRY_ARCHIVES
#define BW_SDATM_CRY_BYTES 0x5C30u

/* One parsed declaration line. */
typedef struct {
    BwSdatMKind kind;
    char        name[BW_SDATM_NAME_MAX];
    char        file[BW_SDATM_FILE_MAX];
    /* bank: the wave archive refs.  seq: refs[0] is the bank ref. */
    char        refs[BW_SDATM_REFS_MAX][BW_SDATM_REF_MAX];
    u32         nrefs;
    u32         volume;
    u32         cpr;
    u32         ppr;
    u32         player;
    /* a replace line: refs[0] is the original entry, name is empty */
    int         replace;
    int         one_wave;       /* `replace wave`: only this wave of it */
    u32         wave_index;
    int         line;           /* in the sdat.txt, for the log */
} BwSdatEntry;

/* One parsed sdat.txt.  Free with bw_sdat_decl_free. */
typedef struct {
    BwSdatEntry *entries;
    u32          count;
} BwSdatDecl;

/* A file named by a declaration, with its bytes (borrowed). */
typedef struct {
    const char *name;
    const u8   *data;
    u32         size;
} BwSdatFile;

/* One mod's additions: its name, its parsed declaration and its files. */
typedef struct {
    const char       *mod_name;
    const BwSdatDecl *decl;
    const BwSdatFile *files;
    u32               file_count;
} BwSdatAdd;

/*
 * Parse the text of a sdat.txt.  Returns 0, or -1 with a one-line reason in
 * `err` (when err is not NULL).  Checks the grammar, the value ranges and
 * duplicate names; it does not resolve references.
 */
int  bw_sdat_parse_decl(const char *text, BwSdatDecl *out, char *err, size_t err_size);
void bw_sdat_decl_free(BwSdatDecl *decl);

/*
 * Merge `count` mods' additions into the archive image `base`.  On success
 * returns 0 and stores a malloc'ed image in *out (release with free) and its
 * size in *out_size.  With count 0 the output is a plain copy.  On failure
 * returns -1, sets *out to NULL and prints the reason to stderr.  Fails
 * without output on: a malformed base, an unresolved reference, a missing or
 * wrongly typed file, a file over 16 MB, or a full table (ids above 65535
 * for banks and wave archives, which the 16-bit record fields cannot hold).
 * A replace line with a fault never fails the merge: it is left out.
 */
int bw_vfs_sdat_merge(const u8 *base, u32 base_size, const BwSdatAdd *adds,
                      u32 count, u8 **out, u32 *out_size);

/*
 * Find the id of the entry named `qualified_name` in a (merged) image: for an
 * added entry that is `<modname>:<name>`, for an original one its plain SYMB
 * name.  Returns 0 and stores the id, or -1 when absent.
 */
int bw_sdat_lookup(const u8 *sdat, u32 size, BwSdatMKind kind,
                   const char *qualified_name, u32 *id);

/*
 * The names of one kind of an archive file, without the rest of it: the name
 * block and the count the INFO block gives.  The file can be a mod's, so
 * every offset, size and count is checked against the file.  Returns 0, or
 * -1 for a file that is no archive or names none of the kind.  Free with
 * bw_sdat_names_free.
 */
typedef struct {
    u8 *symb;       /* the whole SYMB block */
    u32 size;
    u32 table;      /* the kind's name table in it */
    u32 count;
} BwSdatNames;

int  bw_sdat_names_read(const char *path, BwSdatMKind kind, BwSdatNames *out);
int  bw_sdat_names_find(const BwSdatNames *names, const char *name, u32 *id);
void bw_sdat_names_free(BwSdatNames *names);

/* A mod's key in sound names (above, "Naming"), into `out`. */
void bw_sdat_mod_key(const char *mod_name, char *out, size_t size);

/*
 * The bytes the last merge with additions adds to the game's sound heap
 * (0x95AD0 bytes, arm9 GFL_USE_InitSound): the grown INFO and FAT blocks,
 * the raised player heaps, a mod's music past the game's largest on its
 * player and what the replaced files need more than the game's.  0 before a merge and after a merge with nothing to add.
 */
u32 bw_sdat_sound_heap_extra(void);

/* The same for a mod's whole archive `mod` in the place of the game's `game`, which no merge looks at. */
u32 bw_sdat_whole_extra(const u8 *game, u32 game_size, const u8 *mod, u32 mod_size);

#ifdef __cplusplus
}
#endif

#endif

/*
 * engine/ui/game_text.h -- the game's text as UTF-8, for the interface's font.
 *
 * The game's strings are 16-bit characters.  0xFFFF ends one, 0xFFFE breaks
 * its line, 0xF000 starts a tag: its kind, its count of arguments, the
 * arguments (src/game/arm9/printsys.c).  They come from the message banks
 * of the text archives (read through the file layer, so a mod's text
 * shows), from string buffers, and from names inside records.
 */

#ifndef EIDOS_ENGINE_UI_GAME_TEXT_H
#define EIDOS_ENGINE_UI_GAME_TEXT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_TEXT_LINES 1u        /* a line break stays '\n' (else a space)    */
#define UI_TEXT_LAST_PAGE 2u    /* only what stands after the last pause that starts a new page */

/* What the tags of a text stand for.  A tag with nothing here is left out. */
typedef struct UiTextTags {
    const char *const *slots;   /* the word set: a word or number tag's slot */
    int nslots;
    const char *name;           /* by the tag's kind: the player's name,     */
    const char *pokemon;        /* a Pokemon's,                              */
    const char *item;           /* an item's                                 */
    const char *any;            /* every tag                                 */
} UiTextTags;

/* Adds a character to `out` at `at`; returns the new length. */
int ui_utf8_put(char *out, int at, int cap, u32 c);

/* `n` characters (or up to the end mark) as UTF-8; returns the length. */
int ui_utf8(const u16 *u, int n, char *out, int cap, unsigned flags);
int ui_utf8_tags(const u16 *u, int n, char *out, int cap, unsigned flags, const UiTextTags *tags);

/* A string buffer's text (STRBUF, arm9/strbuf.c); 0 and "" without one. */
int ui_strbuf_utf8(const void *strbuf, char *out, int cap, unsigned flags);
/* The same in pieces: a new one after each line break and after each gap the
 * text keeps free (a picture word's place).  Returns how many. */
typedef struct UiTextPiece {
    char s[64];
    int line;                   /* 0: the first                                */
    int gap;                    /* dots left free before it                    */
} UiTextPiece;
int ui_strbuf_pieces(const void *strbuf, UiTextPiece *out, int max);
/* The page of it that the game's printer (a TextPrinter, or NULL) shows now;
 * the last one once it is done. */
int ui_strbuf_page(const void *strbuf, const void *printer, char *out, int cap, unsigned flags);

/* String `index` of a message bank the game has open (MSGDATA). */
int ui_open_bank_text(void *bank, u32 index, char *out, int cap, unsigned flags);

/* String `index` of message bank `member` in the text archive a/0/0/<arc>
 * (2: the menus' texts, 3: the story's), in the game's language; returns
 * its length, 0 and "" when it cannot be read. */
int ui_bank_text(int arc, int member, u32 index, char *out, int cap, unsigned flags, const UiTextTags *tags);

/* The same, kept: the pointer stays good until another game's data is read
 * or the language changes.  The second puts the text on one line. */
const char *ui_game_text(int arc, int member, u32 index);
const char *ui_game_line(int arc, int member, u32 index);
#define ui_item_name(id) ui_game_line(2, 54, (u32)(id))     /* FILE_UTIL_ReadString    */
#define ui_item_desc(id) ui_game_line(2, 53, (u32)(id))     /* FILE_UTIL_ReadStringAlt */
/* ... with its word tags filled from `slots`, into `out`. */
void ui_game_text_fill(int arc, int member, u32 index, const char *const *slots, int nslots, char *out, int max);

/* An item's name as the game's Bag and Shops write it: a TM or HM with its
 * move ("TM35 Flamethrower").  Writes into `out` and returns it. */
const char *ui_item_full_name(u32 id, char *out, int cap);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_UI_GAME_TEXT_H */

/*
 * sdk/starter_caption.h -- the starter screen's caption with the type of the
 * Pokemon that is really there (overlay 223, src/game/ov223/psel.c).
 *
 * The game's three captions ("The Water-type Pokemon" and the name) have the
 * type of the game's own starter written into the text (story text bank 430,
 * lines 16 to 18).  With another Pokemon in its place, or another type, the
 * line was wrong.  Here the type's word is changed for the Pokemon's first
 * type, both words from the cartridge's own list of types (bank 199), so
 * every language and a type a mod adds work the same way.
 *
 * A mod's own line wins: it is changed only while it still says the type of
 * the game's own starter for that ball, and the Pokemon has another.
 */
#ifndef BW_STARTER_CAPTION_H
#define BW_STARTER_CAPTION_H

#include "types.h"

struct Strbuf;
struct MsgBank;

/* Line `line` of the scene's bank for `species`, tags and all, in a new
 * string from `heap`; the caller deletes it. */
struct Strbuf *bw_starter_caption(struct MsgBank *bank, u32 line, u32 species, u32 heap);

/* The words alone: `was` in `text` (cap units, 0xFFFF ends each) changed for
 * `now`.  1 when it was there and the new text fits, else the text stays. */
int bw_starter_swap_type(u16 *text, u32 cap, const u16 *was, const u16 *now);

#endif

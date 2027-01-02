/*
 * sdk/text_fit.h -- a mod's text line that passes its window's right edge is
 * drawn a little tighter (sdk/text_fit.c).
 */

#ifndef BW_TEXT_FIT_H
#define BW_TEXT_FIT_H

#include "types.h"

/* The pen's step for a character, in pixels. */
typedef u32 (*TextFitStep)(void *font, u16 code);

/* A mod's `.msg` lines went into a text archive (sdk/vfs_narc.c).  Until then
 * nothing is measured and every line is the game's own. */
void bw_text_fit_enable(void);

/*
 * The pixels (0 or 1) to take off the step of the character at `line`, with
 * the pen at `pen` in a bitmap `width` pixels wide.  It looks only at the rest
 * of the line, so it gives the same line however many characters are printed a
 * frame.  0 when the line fits, or when 1 px a character is not enough.
 */
u32 bw_text_fit_squeeze(const u16 *line, s32 pen, s32 width, TextFitStep step, void *font);

#endif

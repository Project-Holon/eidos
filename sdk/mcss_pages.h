/* sdk/mcss_pages.h -- battle sheets of more than one page in the game (sdk/mcss_pages.c). */

#ifndef EIDOS_MCSS_PAGES_H
#define EIDOS_MCSS_PAGES_H

/* Before the game draws the sprites of the MCSS system `sys` (MCSS_Draw). */
void bw_mcss_pages_draw(void *sys);

/* Whether the sprite `work` has a long sheet: its texture memory then holds one
 * page of it, and the rectangles of its cell file are within that page. */
int bw_mcss_pages_has(const void *work);

/* The machine is reset: no sprite is left (sdk/port_reset.c, weak there). */
void bw_mcss_pages_reset(void);

#endif

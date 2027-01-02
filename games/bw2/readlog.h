#ifndef EIDOS_GAMES_BW2_READLOG_H
#define EIDOS_GAMES_BW2_READLOG_H

/* Report each word of `path` (layout/open_pointers.tsv) the game reads.
 * After the reset and the commit of main RAM, before the game runs.
 * Returns -1 when the file does not open or the platform has no way. */
int bw_readlog_start(const char *path);

#endif

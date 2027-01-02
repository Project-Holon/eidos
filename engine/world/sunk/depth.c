/*
 * engine/world/sunk/depth.c -- how far forward the parts of a Pokemon's picture lie, for the line at which the ground they
 * stand in meets them (sunk.h).
 *
 * battle_depth.tsv has a row for each picture that is known: species, form, side, a sum over the cell header it was made
 * for, then the cells of its sheet (8x8 texels each) row by row: 0 to 9 and a to v, two texels a step, c the depth at
 * which the surface has its plain height, . for a cell with nothing in it.  The Unova rows come from the height maps
 * of the sprites' shading, those before by hand (docs/sunk-sprites.md).  Another picture (a mod's) has another header:
 * it gets none.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sunk.h"

static const char k_table[] =
#include "battle_depth_tsv.inc"
    ;

static unsigned header_sum(const unsigned char *p)
{
    unsigned n, i, h = 0x811C9DC5u;

    memcpy(&n, p, 4);
    if (n == 0 || n > 256u) {
        return 0;
    }
    for (i = 0; i < 12u + 48u * n; i++) {
        h = (h ^ p[i]) * 0x01000193u;
    }
    return h;
}

int sunk_deep(int species, int form, int back, const void *header, unsigned char cell[SUNK_CELLS])
{
    const unsigned sum = header != NULL ? header_sum((const unsigned char *)header) : 0;
    const char *p = k_table;
    char row[24];
    size_t n;
    int at, line;

    if (sum == 0 || species <= 0) {
        return 0;
    }
    n = (size_t)snprintf(row, sizeof row, "%d\t%d\t%s\t", species, form, back ? "back" : "front");
    while (p != NULL && strncmp(p, row, n) != 0) {
        p = strchr(p, '\n');
        p = p != NULL && p[1] != '\0' ? p + 1 : NULL;
    }
    if (p == NULL || strtoul(p + n, NULL, 16) != sum || (p = strchr(p + n, '\t')) == NULL) {
        return 0;
    }
    memset(cell, 0, SUNK_CELLS);
    for (p++, at = 0, line = 0; *p != '\0' && *p != '\n'; p++) {
        if (*p == '/') {
            at = 32 * ++line;
        } else if (at < SUNK_CELLS) {
            cell[at++] = (unsigned char)(*p == '.' ? 0 : *p <= '9' ? *p - '0' + 1 : *p - 'a' + 11);
        }
    }
    return 1;
}

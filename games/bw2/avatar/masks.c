/*
 * games/bw2/avatar/masks.c -- which dots of Nate's and Rosa's pictures belong
 * to which part of a look (engine/avatar/avatar.h).
 *
 * Unlike Black's masks, which rules make from the picture, these are lists
 * made by hand, frame by frame (masks.inc).  A list holds only part numbers,
 * one for each coloured dot of its picture in reading order, packed as runs:
 * three bits the part (0 nobody's, else the part + 1), five bits the length
 * less one.  It has no places, no colours and no shades, so without the
 * picture, which the player's own cartridge gives, nothing can be drawn from
 * it.
 *
 * A picture is found by the size its coloured dots take, their count and a
 * check number over them, wherever they lie in it (an interface page draws the
 * walking figure in a picture of another size).  One that is not in the list
 * (another cartridge's, a mod's) has no mask: it keeps the game's colours
 * whole.
 */
#include <string.h>

#include "avatar.h"
#include "avatar_int.h"

typedef struct Picture {
    u32 check;
    u16 w, h;                   /* what its coloured dots take                */
    u16 dots;                   /* its coloured dots, as many as the list has */
    u32 first;                  /* its first run in k_runs                    */
} Picture;

#include "masks.inc"

void avatar_mask(int set, const u8 *idx, int w, int h, int frames, u8 *mask)
{
    u32 check = 0x811C9DC5u, dots = 0, k;
    const Picture *p = NULL;
    const u8 *run;
    int i, x, y, x0 = w, y0 = h, x1 = 0, y1 = 0, left = 0, part = 0;

    (void)set;
    (void)frames;
    memset(mask, 0, (size_t)(w * h));
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if ((idx[y * w + x] & 15u) != 0) {
                dots++;
                x0 = x < x0 ? x : x0;
                x1 = x >= x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y + 1;
            }
        }
    }
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            check = (check ^ (idx[y * w + x] & 15u)) * 0x01000193u;
        }
    }
    for (k = 0; k < sizeof k_pictures / sizeof k_pictures[0]; k++) {
        const Picture *q = &k_pictures[k];

        if (q->check == check && q->w == x1 - x0 && q->h == y1 - y0 && q->dots == dots) {
            p = q;
            break;
        }
    }
    if (p == NULL) {
        return;
    }
    run = &k_runs[p->first];
    for (i = 0; i < w * h; i++) {
        if ((idx[i] & 15u) == 0) {
            continue;
        }
        if (left == 0) {
            part = *run >> 5;
            left = (*run & 31) + 1;
            run++;
        }
        mask[i] = (u8)part;
        left--;
    }
}

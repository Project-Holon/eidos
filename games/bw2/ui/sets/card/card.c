/*
 * games/bw2/ui/sets/card/card.c -- what this game's Trainer Card (ov186) has
 * that Black's has not: more rows on its back, and Leaders shown with their
 * battle pictures.
 */

#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "game_mem.h"
#include "game_text.h"
#include "menus/card_page.h"

/* TrainerCardWork.param and TrainerCardParam.ownProfile (ov012/trcard_sys.c) */
#define WORK_PARAM  0x30u
#define PARAM_OWN   0x00u

/* TrainerCardProfile (ov012/field_event_types.h) */
#define TC_WITH      0x68u      /* bits 0 to 4: the rows Black has too        */
#define TC_FEELINGS  0x5Cu
#define TC_POWERS    0x5Eu
#define TC_MUSICALS  0x60u
#define TC_TRANSFER  0x62u
#define TC_TEST      0x64u
#define TC_FUNFEST   0x684u
#define TC_MOVIES    0x688u
#define TC_CUSTOMERS 0x68Au
#define TC_PWT       0x68Cu
#define TC_WITH_NEW  0x690u     /* bits 0 to 3: Funfest, movies, World Tournament, Join Avenue */
#define TC_AVENUE    0x696u
#define AVENUE_CHARS 20

/* The labels (bank 0x17B) */
enum { L_FEELINGS = 17, L_POWERS, L_MUSICALS, L_TRANSFER, L_TEST, L_FUNFEST, L_MOVIES, L_PWT, L_CUSTOMERS };

static int row(BackRow *rows, int n, const char *label, u32 value)
{
    rows[n].label = label;
    snprintf(rows[n].value, sizeof rows[n].value, "%u", value);
    return n + 1;
}

/* In the order of VIEWER_TEXT_DrawRow.  The new rows are the player's own, whosever card it is. */
int card_rows_later(const CardInfo *ci, BackRow *rows, int n)
{
    static char avenue[64];
    const void *p = ci->prof, *own = rdp(rdp(ci->work, WORK_PARAM), PARAM_OWN);
    const u32 with = rd32(p, TC_WITH), with_new = rd32(own, TC_WITH_NEW);

    if (with & 1u) {
        n = row(rows, n, card_label(L_FEELINGS, ""), rd16(p, TC_FEELINGS));
    }
    if (with & 2u) {
        n = row(rows, n, card_label(L_POWERS, ""), rd16(p, TC_POWERS));
    }
    if (with_new & 1u) {
        n = row(rows, n, card_label(L_FUNFEST, ""), rd32(own, TC_FUNFEST));
    }
    if (with_new & 2u) {
        n = row(rows, n, card_label(L_MOVIES, ""), rd16(own, TC_MOVIES));
    }
    if (with & 4u) {
        n = row(rows, n, card_label(L_MUSICALS, ""), rd16(p, TC_MUSICALS));
    }
    if (with_new & 4u) {
        n = row(rows, n, card_label(L_PWT, ""), rd32(own, TC_PWT));
    }
    if (with_new & 8u) {
        /* two lines on the card: the words, then the avenue's name with the number */
        rows[n].label = card_label(L_CUSTOMERS, "");
        rows[n++].value[0] = '\0';
        (void)ui_utf8((const u16 *)((const u8 *)own + TC_AVENUE), AVENUE_CHARS, avenue, (int)sizeof avenue, 0);
        n = row(rows, n, avenue, rd16(own, TC_CUSTOMERS));
    }
    if (with & 8u) {
        n = row(rows, n, card_label(L_TRANSFER, ""), rd16(p, TC_TRANSFER));
    }
    if (with & 16u) {
        n = row(rows, n, card_label(L_TEST, ""), rd16(p, TC_TEST));
    }
    return n;
}

/* gViewerLeaderTrainerTypes: Cheren, Roxie, Burgh, Elesa, Clay, Skyla, Drayden, Marlon */
static const u8 k_leader[8] = { 115, 116, 113, 112, 117, 114, 118, 119 };

/* The Leaders of the Badges' page, whole. */
const UiImage *card_leader_figure(int badge)
{
    return badge >= 0 && badge < 8 ? ui_trainer_front(k_leader[badge]) : NULL;
}

/* The player of a card of this game: the first two Trainers' pictures. */
const UiImage *card_player_figure(const CardInfo *ci)
{
    const u8 *p = (const u8 *)ci->prof;

    return p[0] >= 22u ? ui_trainer_front((u16)(p[4] >> 1 & 1u)) : NULL;
}

#define FACE 48

/* The part of the picture with the head: from the highest row that is not
 * empty, round the middle of the rows under it. */
void card_leaders(u32 member, UiImage faces[8])
{
    int i, x, y;

    (void)member;
    for (i = 0; i < 8; i++) {
        const UiImage *im = ui_trainer_front(k_leader[i]);
        int top = -1, left = 9999, right = -1;
        u8 *px;

        if (im == NULL || im->rgba == NULL || im->w < FACE || im->h < FACE) {
            continue;
        }
        for (y = 0; y < im->h && (top < 0 || y < top + FACE / 3); y++) {
            for (x = 0; x < im->w; x++) {
                if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4 + 3] != 0) {
                    top = top < 0 ? y : top;
                    left = x < left ? x : left;
                    right = x > right ? x : right;
                }
            }
        }
        px = (u8 *)calloc(FACE * FACE, 4);
        if (px == NULL || top < 0) {
            free(px);
            continue;
        }
        left = (left + right) / 2 - FACE / 2;
        for (y = 0; y < FACE && top + y < im->h; y++) {
            for (x = 0; x < FACE; x++) {
                if (left + x >= 0 && left + x < im->w) {
                    memcpy(px + (y * FACE + x) * 4, im->rgba + ((size_t)(top + y) * (size_t)im->w + (size_t)(left + x)) * 4, 4);
                }
            }
        }
        faces[i].w = faces[i].h = FACE;
        faces[i].rgba = px;
    }
}

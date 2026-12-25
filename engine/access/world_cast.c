/*
 * engine/access/world_cast.c -- the names of the people of the story.
 *
 * They have their name from the start, whether or not the game has told it yet:
 * "man" would tell nobody who is meant, where a picture does.
 *
 * Who it is, is the picture's number: each of these is one person's own.  A few
 * share a picture with others; those rows name the figure of one zone.  The name
 * is the game's own text, from its Trainers' names or from the "NAME:" before a
 * line of theirs, so it is right in every language and with a mod.  Three stand
 * nowhere but inside sentences; those are words of ours.
 */
#include <stdio.h>
#include <string.h>

#include "game_text.h"
#include "ui_lang.h"
#include "world_map.h"

#define ADDED 251               /* the number scripts give a figure they put there themselves */

typedef struct Cast {
    u16 look;
    s16 zone, figure;           /* one figure of a zone alone; -1: everywhere  */
    u16 trainer;                /* its name is this Trainer's; 0: ..           */
    s16 from, line;             /* .. it stands before the colon of this line of that zone's messages */
    u8 title;                   /* with the class: "Elite Four Shauntal"       */
    const char *word;           /* or this, where the game has the name in sentences only */
} Cast;

static const Cast k_cast[] = {
    /* the Gym Leaders */
    { 85, -1, -1, 12, 0, 0, 0, NULL },          /* Striaton: Cilan, Cress, Chili */
    { 178, -1, -1, 13, 0, 0, 0, NULL },
    { 179, -1, -1, 11, 0, 0, 0, NULL },
    { 86, -1, -1, 21, 0, 0, 0, NULL },          /* Nacrene: Lenora */
    { 87, -1, -1, 22, 0, 0, 0, NULL },          /* Castelia: Burgh */
    { 88, -1, -1, 23, 0, 0, 0, NULL },          /* Nimbasa: Elesa */
    { 89, -1, -1, 24, 0, 0, 0, NULL },          /* Driftveil: Clay */
    { 90, -1, -1, 25, 0, 0, 0, NULL },          /* Mistralton: Skyla */
    { 91, -1, -1, 131, 0, 0, 0, NULL },         /* Icirrus: Brycen */
    { 180, -1, -1, 133, 0, 0, 0, NULL },        /* Opelucid: Drayden, Iris */
    { 92, -1, -1, 132, 0, 0, 0, NULL },
    /* the League: Alder, Shauntal, Grimsley, Marshal, Caitlin; Cynthia */
    { 97, -1, -1, 407, 0, 0, 0, NULL },
    { 93, -1, -1, 228, 0, 0, 1, NULL },
    { 94, -1, -1, 230, 0, 0, 1, NULL },
    { 95, -1, -1, 229, 0, 0, 1, NULL },
    { 96, -1, -1, 231, 0, 0, 1, NULL },
    { 215, -1, -1, 567, 0, 0, 0, NULL },
    /* the Battle Subway: Ingo, Emmet.  The last car's script (zone 75) picks the figure by the
     * Trainer's number, 306 to 313, and message bank 11 has the names of those */
    { 207, -1, -1, 406, 0, 0, 1, NULL },
    { 107, -1, -1, 614, 0, 0, 1, NULL },
    /* Team Plasma: N, Ghetsis, the other Sages (Gorm, Bronius, Zinzolin, Giallo, Ryoku, Rood) */
    { 103, -1, -1, 64, 0, 0, 0, NULL },
    { 100, -1, -1, 232, 0, 0, 0, NULL },
    { 190, -1, -1, 0, 155, 22, 0, NULL },
    { 188, -1, -1, 0, 56, 2, 0, NULL },
    { 192, -1, -1, 0, 193, 0, 0, NULL },
    { 101, -1, -1, 0, 212, 3, 0, NULL },
    { 189, -1, -1, 0, 161, 0, 0, NULL },
    { 191, -1, -1, 0, 387, 0, 0, NULL },
    { 182, -1, -1, 0, 0, 0, 0, "Shadow Triad" },
    { 102, -1, -1, 0, 0, 0, 0, "Anthea" },
    { 193, -1, -1, 0, 0, 0, 0, "Concordia" },
    /* the others */
    { 104, -1, -1, 0, 107, 7, 0, NULL },        /* the professor's father */
    { 106, -1, -1, 0, 390, 28, 0, NULL },       /* Looker */
    { 74, 6, 9, 0, 9, 0, 0, NULL },             /* Fennel: her picture is every scientist's */
    { 74, 9, 3, 0, 9, 0, 0, NULL },
    { 74, 10, 0, 0, 9, 0, 0, NULL },
    { 74, 152, ADDED, 0, 9, 0, 0, NULL },
    { 16, 10, 1, 0, 10, 26, 0, NULL },          /* and her sister, Amanita */
    { 73, 17, 2, 0, 17, 19, 0, NULL },          /* Hawes, of the museum in Nacrene */
    { 73, 19, ADDED, 0, 17, 19, 0, NULL },
    { 24, 392, 0, 0, 62, 19, 0, NULL },         /* Bianca's parents: "Bianca's Dad" */
    { 24, 62, 12, 0, 62, 19, 0, NULL },
    { 26, 392, 1, 0, 392, 7, 0, NULL },
    { 25, 394, 0, 0, 394, 2, 0, NULL },         /* Cheren's */
    { 27, 394, 1, 0, 394, 3, 0, NULL },
    { 28, 62, 10, 0, 62, 2, 0, NULL },          /* the Day-Care Man, whom Team Plasma bothers in Nimbasa City */
    { 0xFFFF, 96, 28, 506, 0, 0, 0, NULL },     /* Charles, in Driftveil City */
};

int wn_character(int zone, int figure, unsigned look, char *out, int cap)
{
    unsigned i;

    for (i = 0; i < sizeof k_cast / sizeof k_cast[0]; i++) {
        const Cast *c = &k_cast[i];

        if ((c->look != look && c->look != 0xFFFFu) || (c->zone >= 0 && (c->zone != zone || c->figure != figure))) {
            continue;
        }
        if (c->word != NULL) {
            snprintf(out, (size_t)cap, "%s", ui_tr(c->word));
        } else if (c->title != 0u) {
            wn_trainer_name(c->trainer, out, cap);
        } else if (c->trainer != 0u) {
            const char *s = ui_game_line(2, 190, c->trainer);

            snprintf(out, (size_t)cap, "%s", s != NULL ? s : "");
        } else {
            return wp_speaker(c->from, (u32)c->line, out, cap);
        }
        return out[0] != '\0';
    }
    return 0;
}

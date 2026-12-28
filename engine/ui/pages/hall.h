/*
 * engine/ui/pages/hall.h -- the PC's Hall of Fame record as a page a theme
 * draws (theme_pages.h): the teams that won, and one Pokemon of a team.
 */
#ifndef EIDOS_UI_PAGES_HALL_H
#define EIDOS_UI_PAGES_HALL_H

enum { UI_HALL_TEAM, UI_HALL_ONE };
#define UI_HALL_MONS 6

typedef struct UiHallMon {
    UiPageMon mon;              /* name: the species'                          */
    const char *nick;           /* "NAME: Reshiram"                            */
    const char *trainer;        /* "OT/Hilbert"                                */
    const char *own_name;       /* the name alone                              */
    const char *ot;
    const char *move[4];        /* "": none                                    */
    int type;                   /* its first type, the second one's of a Normal type that has one */
    int angle;                  /* its place on the DS's ellipse, in degrees: 90 in front; it turns when another one is chosen */
    int dark;                   /* of 16: how far the DS dims it while another one is looked at */
    UiSpot spot;                /* out: a press looks at it                    */
    UiSpot row;                 /* out: its line in a list, the same           */
} UiHallMon;

typedef struct UiHallPage {
    UiPageIn in;
    UiPageTop top;              /* title: "HALL OF FAME"                       */
    int step;                   /* UI_HALL_*                                   */
    u32 step_age;
    int n;
    UiHallMon mon[UI_HALL_MONS];
    int cur;                    /* the one in front                            */
    const char *what;           /* "COMPLETED FIRST ADVENTURE:", "HALL OF FAME No. 5" */
    const char *date;
    const char *record;         /* "RECORD 1"                                  */
    const char *number;         /* "No.1", "2/5" with more than one record     */
    int records, at;            /* how many there are, and which one this is   */
    UiSpot prev, next;          /* out: another record                         */
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiHallPage;

#endif /* EIDOS_UI_PAGES_HALL_H */

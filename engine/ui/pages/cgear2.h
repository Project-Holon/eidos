/*
 * engine/ui/pages/cgear2.h -- the second games' C-Gear: the page where the
 * player gives its rings their colours and moves its buttons.  Black and
 * White's own is UiCgearCustom (cgear.h).
 */
#ifndef EIDOS_UI_PAGES_CGEAR2_H
#define EIDOS_UI_PAGES_CGEAR2_H

#define UI_GEAR2_ROWS 7         /* five rings, the edge, the buttons' shape    */
#define UI_GEAR2_CHOICES 6      /* six colours, five shapes                    */
#define UI_GEAR2_BUTTONS 3

typedef struct UiGear2Row {
    const char *label;          /* "Ring 1", "Edge", "Buttons"                 */
    int n;                      /* its choices                                 */
    int set;                    /* the one it has                              */
    u32 rgb[UI_GEAR2_CHOICES];  /* a colour's; not used by a row of pictures   */
    const UiImage *picture[UI_GEAR2_CHOICES];   /* a shape; NULL: a colour     */
    UiSpot spot;                /* out: the row                                */
    UiSpot choice[UI_GEAR2_CHOICES];            /* out                         */
} UiGear2Row;

typedef struct UiGear2Page {
    UiPageIn in;
    UiPageTop top;              /* title: "CUSTOMIZE", right: "C-Gear"         */
    const UiImage *gear;        /* the C-Gear as it is set now, buttons and all, 256 x 192; NULL: not there yet */
    int button_x[UI_GEAR2_BUTTONS], button_y[UI_GEAR2_BUTTONS];     /* a button's middle on it */
    int held;                   /* the button that is being moved, or -1       */
    UiGear2Row row[UI_GEAR2_ROWS];
    int cur;                    /* the row the keys are on, or -1              */
    u32 cur_age;
    UiSpot gear_spot;           /* out: where the whole picture lies (it may run past the canvas) */
    UiSpot button_spot[UI_GEAR2_BUTTONS];       /* out                         */
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
    int across;                 /* out: the rows stand side by side, their choices under each other: LEFT and RIGHT
                                 * go through the rows, UP and DOWN change the chosen one */
} UiGear2Page;

#endif

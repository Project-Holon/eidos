/*
 * engine/ui/title/way.h -- the way between the title and its menu, in a game
 * where both are one scene (games/bw2/ui/sets/title/title.c).
 */
#ifndef EIDOS_UI_TITLE_WAY_H
#define EIDOS_UI_TITLE_WAY_H

typedef struct TitleWay {
    int keep;           /* the live world is kept for `hold`            */
    int hold;           /* the kept picture stands over the world       */
    int bright;         /* the game's fades are not shown               */
    float foot;         /* the title's words and bar: 0 they stand, 1 they are gone */
    float come;         /* the menu's page: 0 it is away, 1 it stands   */
    int back;           /* the title is where it goes                   */
} TitleWay;

/* 0: there is none now, both stand as they are. */
extern int eidos_title_way(TitleWay *w) __attribute__((weak));

#endif /* EIDOS_UI_TITLE_WAY_H */

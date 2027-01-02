/*
 * engine/ui/pages/badges.h -- the Badges as a page: each with its Gym Leader
 * and what the Leader says.  The Trainer Card's front leads here.  Black and
 * White let the player rub a Badge until it shines.
 */
#ifndef EIDOS_UI_PAGES_BADGES_H
#define EIDOS_UI_PAGES_BADGES_H

#define UI_BADGES 8
#define UI_BADGE_SPARKS 5

typedef struct UiBadge {
    int won;
    const UiImage *badge;       /* its whole picture; a theme darkens one that is not won */
    const char *name;           /* "Toxic Badge", "" until it is won           */
    const char *date;           /* "Received: 12/26/2026", "": the save has none */
    const char *does;           /* "Traded Pokemon up to Lv. 30 will obey you." */
    const UiImage *leader;      /* the Leader's whole figure as the battle has it, or NULL */
    const char *leader_name;    /* "Roxie", "" until it is won                 */
    const char *leader_place;   /* "Virbank City Gym Leader"                   */
    const char *leader_words;   /* one or two lines, '\n' between              */
    int polish;                 /* 0 to UI_BADGE_SPARKS, UI_NO_VALUE: this game's Badges are not rubbed */
    const char *polish_words;   /* "It has grown dull.", or ""                 */
    UiSpot spot;                /* out                                         */
    UiSpot leader_spot;         /* out: only the chosen one's                  */
} UiBadge;

typedef struct UiBadgesPage {
    UiPageIn in;
    UiPageTop top;              /* title: "BADGES"; right: "2/8"               */
    UiBadge badge[UI_BADGES];
    int cur;                    /* always one of them, won or not              */
    int before;                 /* the one that was chosen before, or -1       */
    u32 cur_age;                /* frames since the choice changed: the chosen one's field grows */
    int speaks;                 /* 1: the Leader's words stand in place of the Badge's */
    u32 speak_age;
    const char *unknown;        /* "-----", for one that is not won            */
    const UiImage *player;      /* the card's figure of the player, or NULL    */
    const char *player_name, *player_class;     /* "Rosa", "Pokemon Trainer"   */
    UiPageButton card, badges, back;            /* the ways along the page: shown 0 where a theme or the game has none */
    UiPageHints hints;
} UiBadgesPage;

#endif

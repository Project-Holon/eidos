/*
 * engine/ui/title/light_page.h -- the page after the style chooser on a
 * first start: the shadow style on three cards, and the Glow switch.
 *
 * Each card shows the same place at the same moment in its own shadow style,
 * the sun going over it, and then a battle there; the switch has a Pokemon
 * that carries a flame, at night.  The game's own renderer draws all of it on
 * a thread beside the game (engine/world/card.h, world_light_run) while the
 * page is open, and nothing of it is kept.
 */
#ifndef EIDOS_UI_TITLE_LIGHT_PAGE_H
#define EIDOS_UI_TITLE_LIGHT_PAGE_H

#include "../ui.h"
#include "../../world/card.h"

/* What a game shows there.  A game that says nothing has no such page. */
typedef struct UiLightFight {
    int zone, facing;                   /* the middle of a tile, on ground no Pokemon sinks in; one with a flame: a place that is dark at night */
    float x, z, sun;                    /* sun: the hour (0 with a flame: night) */
    u16 own, foe;                       /* one with a flame: foe alone */
    u16 tick;                           /* the moment of foe's idle animation, game frames (some are lit for a moment only) */
} UiLightFight;

typedef struct UiLightSample {
    int zone;
    float px, pz, other_x, other_z;     /* the player's place and another person's, map units */
    UiLightFight fight[WORLD_FIGHTS], lamp[WORLD_LAMPS];
    int facing, other_dir;              /* the player's: degrees, 0 north, 90 west; the other's: 0 down, 1 up, 2 left, 3 right */
    int season, girl;                   /* girl: the player is; the other person is not */
    float from, to;                     /* the sun's hours */
    float tall;                         /* the part of the field's picture that is shown, up and down */
    int (*run)(WorldLight *k);          /* world_light_run and _free, named here so that the program holds them */
    void (*drop)(WorldLight *k);
} UiLightSample;

extern const UiLightSample *eidos_ui_game_light_sample(void) __attribute__((weak));

/* 1: the page is up from now on.  0: this program or this renderer has no such shadows, or the
 * console's GPU is too slow for them (eidos_settings_light_shadows), and it is not asked. */
int  light_page_begin(void);
int  light_page_up(void);
/* Gives everything back; nothing is chosen. */
void light_page_close(void);

enum { LIGHT_PAGE_UP, LIGHT_PAGE_BACK, LIGHT_PAGE_DONE };
/* A frame of it, `k` the keys pressed.  DONE: the choices are in the settings. */
int  light_page_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, u32 k, int ready);

/* For the screen reader: the style chosen now (0 to 2), and its name; Glow: 0, 1, or -1, there is no switch. */
int  light_page_now(const char **name, int *glow);

#endif /* EIDOS_UI_TITLE_LIGHT_PAGE_H */

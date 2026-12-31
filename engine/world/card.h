/*
 * engine/world/card.h -- two small pictures of one place, made once on a
 * thread beside the game: the field as the player sees it there, and a wild
 * battle there on its command menu.  They are the ground of the style
 * chooser's pages (engine/ui/title/style_cards.c).  Everything in them is
 * made from the player's own game: the map's models, the figures.
 */
#ifndef EIDOS_ENGINE_WORLD_CARD_H
#define EIDOS_ENGINE_WORLD_CARD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WorldCardFigure {
    unsigned char *rgba;        /* NULL: it is not drawn                       */
    int w, h;
    int species, back, female;  /* a Pokemon in the battle: the light falls on it there (sdk/battle_shade.c); 0: it does not */
} WorldCardFigure;

typedef struct WorldCard {
    unsigned zone;
    float px, pz;               /* the player's place, map units               */
    int facing;                 /* degrees: 0 north, 90 west (BmapSpot.pf)     */
    int season, hour;
    float sun;                  /* the sun's own hour; 0: with the map's, half past `hour` */
    int shadows;                /* 0: in the player's style; 1 + one of EIDOS_OPT_SHADOWS */
    int glow;                   /* 0: as the player has it; 1 + one of EIDOS_OPT_GLOW */
    int w, h;                   /* a picture's size                            */
    int side;                   /* the field's goes on this far past both sides */
    WorldCardFigure hero, own, foe;     /* in the field; in the battle          */
    int want_blurred;           /* `blurred` too                               */
    volatile int stop;          /* set: it ends as soon as it can              */
    unsigned char *field;       /* out: (w + 2 * side) x h, RGBA               */
    unsigned char *blurred;     /* out: the field as it is behind a window that
                                   covers it (EidosUiView.blur), its size      */
    unsigned char *battle;      /* out: w x h, RGBA                            */
} WorldCard;

/* The pictures of the shadow page (engine/ui/title/light_page.c): one place with the sun going over it, again and again,
 * and a battle there, each in the three styles of EIDOS_OPT_SHADOWS; and a Pokemon that carries a flame, at night, with
 * EIDOS_OPT_GLOW at 0 and at 2.  All from `out` on, and `taken` and `again`, under bw_shared_lock. */
#define WORLD_LOOKS 3
#define WORLD_KEPT  3
typedef struct WorldLight {
    unsigned zone;
    float px, pz, other_x, other_z;     /* the player's place and the other person's */
    unsigned fight_zone;                /* ... and where a battle starts: the middle of a tile, as the game's do */
    float fight_x, fight_z;
    int fight_facing, season;           /* (the player's there) */
    unsigned lamp_zone;                 /* ... and where the one with the flame stands at night, best a dark place */
    float lamp_x, lamp_z;
    int lamp_facing;
    float from, to;                     /* the hours the sun goes, in `steps` pictures */
    int steps;
    float tall;                         /* the part of the field's picture that is shown, up and down (1: all of it) */
    int w, h, glow_w, glow_h;
    WorldCardFigure hero, other, own, foe, lamp;
    volatile int stop;
    /* out */
    unsigned char *field[WORLD_KEPT][WORLD_LOOKS];      /* the nth three (from 1) at n % WORLD_KEPT */
    int made, taken;                    /* how many threes; the last one the page took: one more is made then */
    int step;                           /* which one of the sun's way the newest is, from 0 */
    int again;                          /* set at the last step: from the morning on */
    unsigned char *battle[WORLD_LOOKS], *glow[2];
    int battles, glows;                 /* 1: they are there, -1: they cannot be made */
} WorldLight;

/* Works until k->stop.  0, or -1: nothing could be made. */
int world_light_run(WorldLight *k);
void world_light_free(WorldLight *k);

/* 0 when both are there.  Uses the map's builder: one map at a time (sdk/battle_view.h, bw_battle_beside). */
int world_card_draw(WorldCard *k);
/* A picture's row and the size of a figure's dot there, for the player in the field picture (its middle is there). */
void world_card_hero(const WorldCard *k, float *row, float *dot);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_WORLD_CARD_H */

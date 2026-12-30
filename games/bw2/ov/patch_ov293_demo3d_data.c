/*
 * patches: src/game/ov293/demo3d_data.c DEMO3D_DATA_GetPair
 *
 * Before a 3D demo reads its models, the one-screen interface makes the ones
 * that a wide picture needs (games/bw2/world/flight_wide.c, film_wide.c).  The choice of
 * the models is the game's own.
 */

typedef unsigned char u8;

struct Demo3dDataPair;
typedef struct Group { const struct Demo3dDataPair *pairs; unsigned count; } Group;
typedef struct Selector { const Group *groups; unsigned short count, selector; } Selector;

enum { CFG_ID = 0, CFG_TIME = 8, CFG_10 = 10, CFG_SEASON = 13 };

extern void bw2_flight_wide(unsigned demo, unsigned season);
extern void bw2_film_wide(unsigned demo);

void *DEMO3D_DATA_GetPair(char *p, u8 *q)
{
    const Selector *sel = (const Selector *)p;
    int x = 0;

    bw2_flight_wide(*(const unsigned *)(q + CFG_ID), q[CFG_SEASON]);
    bw2_film_wide(*(const unsigned *)(q + CFG_ID));
    switch (sel->selector) {
    case 1:
        x = q[CFG_10];
        break;
    case 2:
        x = q[CFG_TIME];
        break;
    case 3:
        x = q[CFG_SEASON];
        break;
    }
    if (x >= sel->count) {
        x = 0;
    }
    return (void *)(sel->groups + x);
}

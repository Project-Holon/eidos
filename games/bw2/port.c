/*
 * games/bw2/port.c -- what the port does differently for Black 2/White 2.
 *
 * Black's program has a mod layer, language layouts and an interface of its
 * own over the game.  Black 2's has the machine and the game only.  This
 * file holds the parts of the port that had to be given another answer:
 *
 *   - the game's own globals (sdk/game_globals.c keeps some of Black's in
 *     host objects; here they all stay in the game's memory);
 *   - the questions sdk/ asks the mod layer and the language layouts,
 *     answered with "none";
 *   - two answers the port gives the game, with their reasons.
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "armdata.h"
#include "dsmem.h"
#include "mod_slot.h"
#include "os.h"
#include "port.h"

/* ---- the machine -------------------------------------------------------- */

/* The ARM9 program's data goes to its own addresses; no object of the game
 * lives anywhere else but those sdk/ registers itself. */
void bw_game_globals_register(void)
{
    bw_data_reset_load();
    bw_data_reset_bind();
}

/* ---- the port's answers to the game -------------------------------------- */

/* arm9/app_env.c asks the console whether its wireless is on.  The port has
 * none but the one a Link session or a multiplayer game brings (sdk/link.h;
 * stubs/game_app_env.c gives Black the same answer, and says what the game
 * does without it).  EIDOS_DEBUG_WIRELESS=1 answers yes, to see the
 * question of the C-Gear's power (a test switch: there is still no radio). */
int APP_ENV_IsWirelessAvailable(void);
extern int bw_link_wireless_on(void);
extern void bw_arm7_wm_needed(void);

int APP_ENV_IsWirelessAvailable(void)
{
    const char *e = getenv("EIDOS_DEBUG_WIRELESS");

    if (e != NULL && e[0] == '1') {
        fprintf(stderr, "eidos: EIDOS_DEBUG_WIRELESS: the game is told that wireless is on\n");
    } else if (!bw_link_wireless_on()) {
        return 0;
    }
    bw_arm7_wm_needed();                /* the radio stays there when the session goes */
    return 1;
}

/* arm9/crt0.c is left out whole (the port starts the game itself); this empty
 * function of it is called to keep a symbol in the DS link. */
void OSi_ReferSymbol(const void *symbol);

void OSi_ReferSymbol(const void *symbol)
{
    (void)symbol;
}

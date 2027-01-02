/*
 * games/bw2/ui/sets/input/ready_names.c -- the three ready names of the
 * name entry (ov280 namein_graphic.c, hasPresets: a text for the people one
 * passes by).  The game has a small button for each on its lower screen:
 * the player's greeting, their thanks and the name of their C-Gear.  A touch
 * on one puts it in the field.
 */
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "name.h"
#include "theme_pages.h"

#define NW_ACTORS   0x004       /* NameinGraphicWork.actors                    */
#define NW_PRESETS  0x2E8       /* hasPresets                                  */
#define ARG_MISC    0x28        /* NameInArgs: MISC_GetBlock's, the C-Gear's   */
#define ARG_CGEAR   0x30
#define FIRST_ACTOR 0x15        /* NAMEIN_GRAPHIC_UpdatePresetButtons          */

#define WEAK __attribute__((weak))
struct Pos { s16 x, y; };          /* ClactVec2 */
extern void *ov280_NAMEIN_GRAPHIC_GetActor(unsigned char *actors, int index) WEAK;
extern void CLACT_GetActorSurfacePos(void *actor, struct Pos *out, u16 space) WEAK;
extern const u16 *MISC_GetGreetMessage(void *misc) WEAK;
extern const u16 *MISC_GetThanksMessage(void *misc) WEAK;
extern const u16 *CGEAR_NAME_SAVE_Get(void *name) WEAK;

int namein_ready(const NameState *s, char word[][UI_NAME_READY_MAX])
{
    void *misc, *gear;
    const u16 *text[UI_NAME_READY] = { NULL, NULL, NULL };
    int i;

    if (rd32(s->w, NW_PRESETS) == 0 || ov280_NAMEIN_GRAPHIC_GetActor == NULL || CLACT_GetActorSurfacePos == NULL
        || MISC_GetGreetMessage == NULL || MISC_GetThanksMessage == NULL || CGEAR_NAME_SAVE_Get == NULL) {
        return 0;
    }
    misc = rdp_ds(s->args, ARG_MISC);
    gear = rdp_ds(s->args, ARG_CGEAR);
    if (misc != NULL) {
        text[0] = MISC_GetGreetMessage(misc);
        text[1] = MISC_GetThanksMessage(misc);
    }
    if (gear != NULL) {
        text[2] = CGEAR_NAME_SAVE_Get(gear);
    }
    for (i = 0; i < UI_NAME_READY; i++) {
        word[i][0] = '\0';
        if (text[i] != NULL) {
            (void)ui_utf8(text[i], 8, word[i], UI_NAME_READY_MAX, 0);
        }
    }
    return UI_NAME_READY;
}

int namein_ready_spot(const NameState *s, int i, int *x, int *y)
{
    void *const actor = ov280_NAMEIN_GRAPHIC_GetActor((unsigned char *)s->w + NW_ACTORS, FIRST_ACTOR + i);
    struct Pos at = { 0, 0 };

    if (actor == NULL) {
        return 0;
    }
    CLACT_GetActorSurfacePos(actor, &at, 0);
    *x = at.x;
    *y = at.y;
    return 1;
}

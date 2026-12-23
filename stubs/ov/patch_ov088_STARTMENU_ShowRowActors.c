/*
 * function: STARTMENU_ShowRowActors
 * region:   ov088
 * patches: src/game/ov088/startmenu.c STARTMENU_ShowRowActors
 *
 * port hook "title_settings" (docs/hooks.md): row kind 5 is the port's
 * SETTINGS row, so the sprite of the game's Nintendo WFC Settings row stays
 * off when the rows show again after a window over them closes.
 */
extern int bw_mod_title_settings_on(void);
extern unsigned char MISC_GetSlotState(void *, unsigned);
extern void CLACT_SetActorDrawEnable(void *, int);

void STARTMENU_ShowRowActors(char *p, int flag)
{
    unsigned i;
    void **actors = (void **)(p + 0x1c);

    if (flag == 0) {
        for (i = 0; i <= 5; i++)
            CLACT_SetActorDrawEnable(actors[i], flag);
        return;
    }
    CLACT_SetActorDrawEnable(actors[0], 1);
    for (i = 0; i < 8; i++) {
        unsigned char row = (p + i)[0x120];

        if (row == 8)
            return;
        if (row == 3) {
            if (MISC_GetSlotState(*(void **)(p + 8), 1) == 1)
                CLACT_SetActorDrawEnable(actors[2], 1);
        } else if (row == 4) {
            if (MISC_GetSlotState(*(void **)(p + 8), 2) == 1)
                CLACT_SetActorDrawEnable(actors[3], 1);
        } else if (row == 7) {
            if (MISC_GetSlotState(*(void **)(p + 8), 3) == 1)
                CLACT_SetActorDrawEnable(actors[4], 1);
        } else if (row == 5) {
            if (!bw_mod_title_settings_on())
                CLACT_SetActorDrawEnable(actors[5], 1);
        }
    }
}

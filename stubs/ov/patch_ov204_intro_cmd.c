/*
 * patches: src/game/ov204/intro_cmd.c INTRO_CMD_GetScenarioRow
 * keeps declarations
 *
 * port hook "mp_intro" (sdk/mp_trainer.h, docs/multiplayer.md): the
 * professor's scenes without the two questions, in a game of the
 * Multiplayer screen.  The intro runs twice (the title's new-game proc,
 * stubs/ov/patch_ov088_STARTMENU_NewGameIntroMain.c): phase 1 before the name entry and
 * phase 7 after it.  Its scenes are rows of commands (IntroCommand, 24
 * bytes) in the overlay's scenario tables; a row of tag 1 goes on in
 * another scenario, a row of tag 0x34 ends the proc.
 *
 *   phase 1  scenario 1, 3, then 4: Minccino fades, the professor steps
 *            back, line 10 ("Could you tell me about yourself?"), the
 *            professor fades; 5: the 3D boy and girl and the question
 *            (lines 11 to 13, the yes/no); 6: line 16 (the name), the save
 *            paused, the fade out.
 *   phase 7  scenario 7: the friends' actors and the player's, the
 *            professor, the save resumed, the fade in, the name in the word
 *            set, then line 17 or 18 ("Your name is X?") and the yes/no; 9:
 *            line 21 ("So your name's X"), then line 22 on (the friends,
 *            the player, the end of the intro).
 *
 * With the hook, scenario 4 keeps its first four rows (the fade, the step
 * back) and goes on at scenario 6's third row (the save paused, the fade
 * out), and scenario 7 keeps its first six rows, sets the retry flag to 0
 * as scenario 9's first row does, and goes on at scenario 9's line 22.  The
 * rows are copied from the game's own tables when the intro runs, so the
 * scenes, the lines and the timings stay the cartridge's.  Lines 10 to 21
 * never show.  The two places the scenes go on at are scenarios of the
 * port's own numbers (11 and 12), past the game's 0 to 10.
 *
 * Without the hook this is the game's own function.
 *
 * symbols:
 *   gIntroScenarioTables 0x021C0AB8 data a4
 */

typedef unsigned int u32;

/* sdk/mp_trainer.h, spelled out (docs/hooks.md). */
extern int bw_mp_trainer_intro_skips(void);
extern void bw_mp_trainer_scene_seen(u32 scenario);

/* src/game/ov204/intro_types.h */
typedef struct IntroCommand {
    u32 tag;
    u32 data[4];
    u32 tail;                       /* bit 0: the next row starts with this one */
} IntroCommand;

extern IntroCommand *const gIntroScenarioTables[];

/* the command tags of gIntroCmdCommandTable this file writes */
#define INTRO_TAG_SET_SCENARIO 1u

/* the port's own scenario numbers: where the shortened scenes go on */
#define SCENARIO_AFTER_QUESTION 11u     /* scenario 6 from its third row  */
#define SCENARIO_AFTER_NAME     12u     /* scenario 9 from line 22 (row 2) */

static IntroCommand g_scene4[5];        /* scenario 4: rows 0..3, then on   */
static IntroCommand g_scene7[8];        /* scenario 7: rows 0..5, 9's row 0, then on */

static void go_on(IntroCommand *row, u32 scenario)
{
    row->tag = INTRO_TAG_SET_SCENARIO;
    row->data[0] = scenario;
    row->data[1] = 0;
    row->data[2] = 0;
    row->data[3] = 0;
    row->tail = 0;
}

static IntroCommand *game_row(u32 n)
{
    return gIntroScenarioTables[n];
}

IntroCommand *INTRO_CMD_GetScenarioRow(u32 n)
{
    int i;

    bw_mp_trainer_scene_seen(n);
    if (!bw_mp_trainer_intro_skips())
        return game_row(n);
    switch (n) {
    case 4:
        for (i = 0; i < 4; i++)
            g_scene4[i] = game_row(4)[i];
        go_on(&g_scene4[4], SCENARIO_AFTER_QUESTION);
        return g_scene4;
    case 7:
        for (i = 0; i < 6; i++)
            g_scene7[i] = game_row(7)[i];
        g_scene7[6] = game_row(9)[0];       /* the retry flag back to 0 */
        go_on(&g_scene7[7], SCENARIO_AFTER_NAME);
        return g_scene7;
    case SCENARIO_AFTER_QUESTION:
        return game_row(6) + 2;
    case SCENARIO_AFTER_NAME:
        return game_row(9) + 2;
    default:
        return game_row(n);
    }
}

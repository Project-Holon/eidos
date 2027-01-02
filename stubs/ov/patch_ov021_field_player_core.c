/*
 * patches: src/game/ov021/field_player_core.c FIELD_PLAYER_CORE_UpdateStepPhase
 * keeps declarations
 *
 * The player's step phase, from which the field's event check knows that a
 * step has ended.  The function is the game's; a test can make one step's end
 * go missing or be seen twice (sdk/rate_log.c, EIDOS_RATE_FAULT=miss, double),
 * to prove that a comparison of two runs sees it, or start on the bicycle or
 * on the water (EIDOS_RATE_FORM).
 *
 * symbols:
 *   FIELD_PLAYER_CORE_StartFormChange  0x021A3CB0  thumb  ov021
 *   FIELD_PLAYER_CORE_StepFormChange  0x021A3CC0  thumb  ov021
 *   FLDMMDL_CheckPossibleAcmd  0x0216D3CC  thumb  ov010
 *   FLDMMDL_CheckEndAcmd  0x0216D454  thumb  ov010
 */

struct Mmdl;

/* the head of the game's record (src/game/ov021/field_player_types.h) */
typedef struct FieldPlayerCore {
    void *head[4];
    unsigned int stepPhase;             /* 0x10: 0 none, 1 and 2 first and second half step, 3 end */
    unsigned int stepKind;              /* 0x14: 0 none, 1 walk, 2 run */
    unsigned int sex;
    struct Mmdl *mmdl;                  /* 0x1C */
} FieldPlayerCore;

extern int FLDMMDL_CheckPossibleAcmd(struct Mmdl *mmdl);
extern int FLDMMDL_CheckEndAcmd(struct Mmdl *mmdl);

extern void FIELD_PLAYER_CORE_StartFormChange(FieldPlayerCore *core, unsigned int mask);
extern int FIELD_PLAYER_CORE_StepFormChange(FieldPlayerCore *core);

extern unsigned int eidos_rate_form(void);
extern unsigned int eidos_rate_step_fault(unsigned int oldPhase, unsigned int phase);

void FIELD_PLAYER_CORE_UpdateStepPhase(FieldPlayerCore *core)
{
    struct Mmdl *mmdl = core->mmdl;
    unsigned int oldPhase = core->stepPhase, phase = 0;
    static int changing;
    const unsigned int form = eidos_rate_form();

    if (form != 0) {
        FIELD_PLAYER_CORE_StartFormChange(core, form);
        changing = 1;
    }
    if (changing) {
        changing = FIELD_PLAYER_CORE_StepFormChange(core) == 0;
    }

    if (FLDMMDL_CheckPossibleAcmd(mmdl) == 0) {
        if (core->stepKind == 1) {
            phase = oldPhase == 0 || oldPhase == 3 ? 1 : 2;
        } else if (core->stepKind == 2) {
            phase = 2;
        }
    } else if (FLDMMDL_CheckEndAcmd(mmdl) == 1) {
        if ((core->stepKind == 1 || core->stepKind == 2) && oldPhase != 0) {
            phase = oldPhase == 3 ? 0 : 3;
        }
    }
    core->stepPhase = eidos_rate_step_fault(oldPhase, phase);
}

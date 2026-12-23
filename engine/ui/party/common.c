/*
 * engine/ui/party/common.c -- the Pokemon as the screens show them, and the list of
 * the party's screens.
 */

#include "party.h"

extern void *POKEPARTY_GetMember(void *party, u32 pos) BW_WEAK;
extern u32   POKEPARTY_GetCount(const void *party) BW_WEAK;

static int game_ready(void)
{
    return sizeof(void *) == 4 &&
           ui_game_system() != NULL &&
           POKE_TOOL_GetPartyValue != NULL && POKEPARTY_GetMember != NULL &&
           POKEPARTY_GetCount != NULL;
}

/* ------------------------------------------------------------------ */
/* Reading structs by DS offset                                        */
/* ------------------------------------------------------------------ */

/*
 * The proc on top of the in-game stack (docs/unified-view-recipes.md, 0.2):
 * _GameSystemGlobal.gameSystem (+0), its procSys (+0x08), its current (+0x08).
 * Proc: overlayId 0x04, seq 0x08, procWork 0x10, work 0x14.
 */
static const void *top_proc(void)
{
    return game_ready() ? ui_game_proc() : NULL;
}
#define BTL_RETURN_OVERLAY 92
#define GURU2_OVERLAY   137
#define BOX2_OVERLAY    170
#define SC_PROCSYS      0x11C

const void *party_evo_scene(void)
{
    const void *p = top_proc();

    /* after a battle the scene runs on the proc system of the battle's
     * return step (ov092 EventBattleReturnWork.procSys, +0x40) */
    if (p != NULL && rds32(p, 0x04) == BTL_RETURN_OVERLAY && rdp(p, 0x14) != NULL) {
        const void *ps = rdp(rdp(p, 0x14), 0x40);

        p = ps != NULL ? rdp(ps, 0x08) : NULL;
    }
    if (p == NULL || rds32(p, 0x04) != EVO_OVERLAY || rds32(p, 0x08) < 2) {
        return NULL;
    }
    return rdp(p, 0x14);
}

/* The work area of the proc when it runs the overlay, else NULL.  The
 * evolution scene runs the summary (to forget a move) on a proc system of
 * its own (Scene.proc), so a proc there counts as on top too. */
const void *party_app_work(int overlay, const void **proc_out, const void **arg_out)
{
    const void *p = top_proc();
    const void *sc = party_evo_scene();
    int loaded = 0;

    if (sc != NULL && overlay != EVO_OVERLAY) {
        const void *ps = rdp(sc, SC_PROCSYS);

        p = ps != NULL ? rdp(ps, 0x08) : NULL;
        /* the scene loads the summary's overlay itself and pushes the
         * proc with no overlay (-1) */
        loaded = p != NULL && rds32(p, 0x04) == -1 && bw_overlay_is_loaded(overlay);
    }
    /* the Spin Trade (overlay 137) runs the party list and the summary on
     * a proc system of its own (Guru2Entry.procHandle, +0x20) */
    if (p != NULL && rds32(p, 0x04) == GURU2_OVERLAY && overlay != GURU2_OVERLAY && rdp(p, 0x14) != NULL) {
        const void *ps = rdp(rdp(p, 0x14), 0x20);

        p = ps != NULL ? rdp(ps, 0x08) : NULL;
    }
    /* the PC boxes run the summary on a proc system of their own (BoxTask.procSys, +0x04) */
    if (p != NULL && rds32(p, 0x04) == BOX2_OVERLAY && rdp(p, 0x14) != NULL) {
        const void *ps = rdp(rdp(p, 0x14), 0x04);

        p = ps != NULL ? rdp(ps, 0x08) : NULL;
    }
    if (p == NULL || (rds32(p, 0x04) != overlay && !loaded) || rds32(p, 0x08) < 2) {
        return NULL;
    }
    if (proc_out != NULL) {
        *proc_out = p;
    }
    if (arg_out != NULL) {
        *arg_out = rdp(p, 0x10);
    }
    return rdp(p, 0x14);
}
#define BANK_ITEM_DESC   53

void party_modal_rect(const EidosUiCtx *c, int *x, int *y, int *w, int *h)
{
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - cw / 10, mh = ch - ui_bar_h(c) - 12;

    if (mw > 460) mw = 460;
    if (mw < 280) mw = cw - 8;
    if (mh > 216) mh = 216;
    if (mh < 150) mh = ch - ui_bar_h(c) - 4;
    *w = mw;
    *h = mh;
    *x = (cw - mw) / 2;
    *y = (ch - ui_bar_h(c) - mh) / 2;
}

/* A click (press and release) outside the modal, above the footer. */
int party_click_outside(const EidosUiCtx *c, int x, int y, int w, int h)
{
    int cw = c->canvas->w, ch = c->canvas->h - ui_bar_h(c);
    EidosUiRect r[4];
    int i, hit = 0;

    r[0].x = 0;     r[0].y = 0;     r[0].w = cw;          r[0].h = y;
    r[1].x = 0;     r[1].y = y + h; r[1].w = cw;          r[1].h = ch - (y + h);
    r[2].x = 0;     r[2].y = y;     r[2].w = x;           r[2].h = h;
    r[3].x = x + w; r[3].y = y;     r[3].w = cw - (x + w); r[3].h = h;
    for (i = 0; i < 4; i++) {
        if (r[i].w > 0 && r[i].h > 0 && (eidos_ui_hit(r[i]) & EIDOS_UI_CLICK)) {
            hit = 1;
        }
    }
    return hit;
}
#define PL_MSGWIN      0x150
#define PP_ISEGG       0x0C
/* PlistMessage */
#define MS_KIND        0x00
#define MS_STREAM      0x0C
#define MS_STREAMTEXT  0x10

/* ------------------------------------------------------------------ */

const EidosUiRecipe *const ui_recipes_party[] = { &party_recipe_summary, &party_recipe_list, &party_recipe_evolution };
const u32 ui_recipes_party_count = 3;

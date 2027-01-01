/*
 * engine/ui/field/lower.c -- the C-Gear's apps: the lower screen over the field.
 */

#include "field.h"

/* The Tag Log's page (engine/ui/menus/): 1 when it drew it. */
int eidos_ui_taglog(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *work);
extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));

extern int ov012_UNION_MAIN_IsIdle(void *gameSystem) WEAK;

/* ------------------------------------------------------------------ */
/* The field's other lower screens                                     */
/* ------------------------------------------------------------------ */

/*
 * field-lower: the field runs and its lower screen is neither the C-Gear,
 * the no-gear panel nor the menu (the Union Room, the Entralink's map,
 * dowsing and the rest the game puts there).  The world fills the window
 * and the game's lower screen is a sheet over it (field_lower_sheet), the
 * pointer as the stylus; a right click is B.  The save report (mode 7) has
 * its own recipe.
 */
static int lower_match(void)
{
    FieldNow f;

    if (!field_now(&f) || f.main_state != 1) {
        return 0;
    }
    if (f.mode == 0 || f.mode == 1 || f.mode == 5 || f.mode == 7 || f.mode == 8) {
        return 0;
    }
    field_logf_scene("field-lower");
    {
        u8 *l, *w;

        if (ui_textbox_field_active(f.fm) || (f.mode == 9 && !field_power_want()) || field_choices_now(&f, &l, &w)) {
            /* with room for the lower screen's sheet (the bar, 192 rows, a margin): at the plain
             * DS scale a 1440 or 1600 row window left 205 or 199 rows and the scene fell back
             * to the two screens (the Dowsing Machine finding an item, #33) */
            eidos_ui_want_ds_scale_rows(216);
        }
    }
    return 1;
}

/* Another game's own lower screens (games/bw2/ui/tournament.c): 1 when it is shown, or needs no showing. */
int field_lower_own(EidosUiCtx *c, const FieldNow *f)
{
    (void)c;
    (void)f;
    return 0;
}

static void lower_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    FieldNow f;
    int own;

    /* the field as everywhere else: the world, the top bar, the stick, the
     * game's text; then the lower screen's own card over it */
    g_field_card.w = 0;
    {
        FieldNow now;

        /* the Tag Log's page will be up: the bar without its buttons */
        g_field_bar_bare = !plain_field() && field_now(&now) && now.main_state == 1 && now.mode == 4 && now.panel != NULL;
    }
    field_run(c, view, in);
    g_field_bar_bare = 0;
    if (view->mode != EIDOS_VIEW_WORLD || !field_now(&f) || f.main_state != 1) {
        return;
    }
    /* the Union Room and the Entralink: their own cards; the other lower
     * screens: the game's screen as a sheet */
    {
        u8 *l, *w;

        if (f.mode == 2 && field_choices_now(&f, &l, &w)) {
            /* a list is open (the talk menu, a YES / NO): the card would
             * cover it (field_run drew the list) */
            return;
        }
        if (f.mode == 2 && (g_field_text_up || (ov012_UNION_MAIN_IsIdle != NULL && bw_overlay_is_loaded(12)
                                           && ov012_UNION_MAIN_IsIdle(f.gs) == 0))) {
            /* a talk runs (a request, with the battle's rule card the game
             * draws on its screen): the card steps aside until it ends */
            return;
        }
    }
    if (f.mode == 6 && GAMESYSTEM_GetEvent != NULL && GAMESYSTEM_GetEvent(f.gs) != NULL) {
        /* the Dowsing Machine while the game runs an event (a talk, a
         * cutscene, a found item's message): the card steps aside until
         * the player walks again, as the Union Room's does during a talk.
         * On the DS it is on the other screen; here it lay over the scene
         * (#50: a cutscene played under it) */
        return;
    }
    own = plain_field() ? 0 : (f.mode == 2 && field_union_card(c, in, &f)) || (f.mode == 3 && field_entralink_card(c, in, f.panel))
          || (f.mode == 9 && field_power_card(c, &f)) || (f.mode == 6 && field_dowsing_card(c, in, f.panel))
          || (f.mode == 4 && eidos_ui_taglog(c, view, in, f.panel));
    own = own || field_lower_own(c, &f);
    if (own && f.mode == 9) {
        /* the game's banner on the top screen points at the lower one */
        view->hide_2d = 1;
        if (field_power_want()) {
            view->no_fade = 1;      /* the game darkens its upper screen for it (FIELD_SUBSCREEN_LoadBackdrop): not the page */
        }
    }
    if (own && f.mode == 6 && g_field_text_up) {
        /* a message while the Dowsing Machine is out (the item it found):
         * over the card, not under it (#43).  A list is the field's own to
         * answer, once a frame, so only a plain message is drawn again */
        u8 *l, *w;

        if (!field_choices_now(&f, &l, &w)) {
            (void)field_text(c, &f);
            if (UI_THEME_PAGE(field_talk)) {
                field_talk_page(c, in, 1);
                field_note_page(c, in, field_talk_top(c));
            }
        }
    }
    if (!own && field_lower_sheet(c, in, c->canvas->w, c->canvas->h, 16) < 0) {
        view->mode = EIDOS_VIEW_FALLBACK;
    }
}

const EidosUiRecipe field_recipe_lower = {
    "field-lower", lower_match, lower_run, lower_reset, 0
};

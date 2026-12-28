/*
 * games/bw2/ui/unbound.c -- what stands in for the interface's parts that do
 * not read this game yet (docs/bw2.md lists them), and the place of the texts.
 *
 * Each answer is the one the shared code has for "not here": the caller then
 * shows the game's own screen.
 */

#include "field/field.h"

#include "avatar.h"
#include "egg_repair.h"
#include "game_addr.h"

#define GAME_TYPES        17u
#define ICON_PALETTE_ROWS 756u      /* _IconPaletteTable: a byte for each icon */

/* A function of cuts.tsv was called: said once each. */
void ui_not_bound(const char *what)
{
    static const char *said[32];
    u32 i;

    for (i = 0; i < 32u && said[i] != NULL; i++) {
        if (strcmp(said[i], what) == 0) {
            return;
        }
    }
    if (i < 32u) {
        said[i] = what;
        fprintf(stderr, "eidos: interface: %s is not made for this game yet\n", what);
    }
}

/* ---- texts (engine/ui/game_text.c, tools/uitext.py) ----------------------
 * OWN_BANK(n): bank n of this game itself, for a line Black does not have. */

#include "own_text.h"

extern const struct { u16 arc, bank, line, count, to_arc, to_bank, to_line; } ui_text_places[];
extern const u32 ui_text_place_count;

int ui_text_place(int *arc, int *member, u32 *index);

int ui_text_place(int *arc, int *member, u32 *index)
{
    u32 lo = 0, hi = ui_text_place_count;
    static u32 said[64];
    static u32 n_said;
    u32 i, key;

    if (*member & OWN_BANK(0)) {
        *member &= ~OWN_BANK(0);
        return 1;
    }
    /* the last row that starts at or before the line */
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2u;
        const int a = ui_text_places[mid].arc - *arc, b = ui_text_places[mid].bank - *member;

        if (a < 0 || (a == 0 && (b < 0 || (b == 0 && ui_text_places[mid].line <= *index)))) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    if (lo > 0) {
        const u32 r = lo - 1u;

        if (ui_text_places[r].arc == *arc && ui_text_places[r].bank == *member
            && (ui_text_places[r].count == 0xFFFFu || *index - ui_text_places[r].line < ui_text_places[r].count)) {
            *index = ui_text_places[r].to_line + (*index - ui_text_places[r].line);
            *arc = ui_text_places[r].to_arc;
            *member = ui_text_places[r].to_bank;
            return 1;
        }
    }
    key = ((u32)*arc << 28) | ((u32)*member << 16) | (*index & 0xFFFFu);
    for (i = 0; i < n_said && said[i] != key; i++) {
    }
    if (i == n_said && n_said < 64u) {
        said[n_said++] = key;
        fprintf(stderr, "eidos: interface: text %d:%d:%u of Black has no place in this game\n", *arc, *member,
                (unsigned)*index);
    }
    return 0;
}

/* ---- the field's lower screens: the sheet shows the game's own ----------- */

int field_dowsing_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work) { (void)c; (void)in; (void)work; return 0; }
int field_power_card(EidosUiCtx *c, const FieldNow *f) { (void)c; (void)f; return 0; }
int field_union_card(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f) { (void)c; (void)in; (void)f; return 0; }
int field_entralink_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work) { (void)c; (void)in; (void)work; return 0; }
int eidos_ui_taglog(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *work);
int eidos_ui_taglog(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *work)
{
    (void)c; (void)view; (void)in; (void)work;
    return 0;
}

/* ---- parts of pages that are not here ------------------------------------ */

void eidos_ui_dowsing_card_draw(EidosUiCtx *c, const u8 *pic) { (void)c; (void)pic; }

int bw_egg_menu_now(u16 *species);
int bw_egg_menu_now(u16 *species) { (void)species; return 0; }      /* sdk/egg_menu.c: the Bad Eggs of Black's saves */
int bw_zero_egg_read(const u8 *record, BwZeroEgg *out) { (void)record; (void)out; return 0; }   /* sdk/egg_repair.c */
int bw_egg_repair_fits(const void *record, u16 *species, int cap) { (void)record; (void)species; (void)cap; return 0; }
int bw_egg_repair_as(void *record, int party, u16 species) { (void)record; (void)party; (void)species; return 0; }

/* The PC boxes tell mods of a move (sdk/mod_event.c); this game has no mods yet.  0: nobody refuses it. */
int bw_mod_event_box_deposit(void *party, u32 party_pos, u32 box, u32 slot)
{
    (void)party; (void)party_pos; (void)box; (void)slot;
    return 0;
}
int bw_mod_event_box_withdraw(void *box_save, u32 box, u32 slot) { (void)box_save; (void)box; (void)slot; return 0; }
int bw_mod_event_box_release(void *box_save, void *party, u32 box, u32 slot)
{
    (void)box_save; (void)party; (void)box; (void)slot;
    return 0;
}
void bw_mod_event_push(unsigned int region, unsigned int addr) { (void)region; (void)addr; }
void bw_mod_event_pop(void) { }

/* ---- the player's own colours: Black's pictures (engine/avatar/) --------- */

void avatar_look_now(AvatarLook *out) { memset(out, 0, sizeof *out); }
u32 avatar_version(void) { return 0; }
int avatar_recolor(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look, u8 *rgba)
{
    (void)idx; (void)w; (void)h; (void)pal; (void)c0_clear; (void)look; (void)rgba;
    return 0;
}

/* ---- what Black's limits and added content answer (sdk/) ----------------- */

int bw_type_ui_color(u32 type, u32 *rgb) { (void)type; (void)rgb; return 0; }           /* no added types */
u32 bw_type_count(void) { return GAME_TYPES; }
u32 bw_move_anim_request(u32 move) { return move; }                                     /* no added moves */
const u16 *bw_item_icon_table(void) { return (const u16 *)(uintptr_t)GA_ITEM_GFX_MEMBER; }
const u8 *bw_icon_palette_table(u32 *rows)
{
    if (rows != NULL) {
        *rows = ICON_PALETTE_ROWS;
    }
    return (const u8 *)(uintptr_t)GA_ICON_PALETTE;
}
int bw_setup_home(char *out, size_t n) { (void)out; (void)n; return -1; }   /* the settings lie with the saves (window.c) */

/* ---- a battle on the real map: this game has none yet, so nothing asks for its weather ---- */

void ui_weather_layer(EidosUiCtx *c, int x, int y, int w, int h, unsigned frame60)
{
    (void)c, (void)x, (void)y, (void)w, (void)h, (void)frame60;
    ui_not_bound("the weather over a battle on the real map");
}

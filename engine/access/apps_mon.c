/*
 * engine/access/apps_mon.c -- see apps_mon.h.
 */
#include <stdio.h>
#include <string.h>

#include "apps_mon.h"
#include "game_text.h"
#include "kit.h"
#include "ui_lang.h"

extern u32 POKE_TOOL_GetBoxValue(void *boxMon, u32 paramId, uintptr_t arg) __attribute__((weak));
extern u32 POKE_TOOL_IsBoxShiny(void *boxMon) __attribute__((weak));

/* POKE_TOOL_GetBoxValue's parameters */
#define P_SPECIES 0x05u
#define P_FORM    0x6Fu
#define P_ITEM    0x06u
#define P_ABILITY 0x0Au
#define P_MARKS   0x0Bu
#define P_MOVE0   0x36u
#define P_EGG     0x4Cu
#define P_GENDER  0x6Eu
#define P_NICK    0x74u
#define P_LEVEL   0x9Eu
#define P_TYPE1   0xAEu
#define P_TYPE2   0xAFu

/* The menus' texts (a/0/0/2) */
#define BANK_SPECIES 70
#define BANK_ABILITY 182
#define BANK_MOVE    203

void app_types(int t1, int t2, char *out, int cap)
{
    char a[48], b[48];

    a[0] = b[0] = out[0] = '\0';
    if (t1 == UI_TYPE_UNKNOWN || ui_type_game_name(t1, a, (int)sizeof a) <= 0) {
        return;
    }
    if (t2 != t1 && t2 != UI_TYPE_UNKNOWN && ui_type_game_name(t2, b, (int)sizeof b) > 0) {
        snprintf(out, (size_t)cap, ui_trf("%s and %s type"), a, b);
    } else {
        snprintf(out, (size_t)cap, ui_trf("%s type"), a);
    }
}

const char *app_species(int species)
{
    return species > 0 ? ui_game_line(2, BANK_SPECIES, (u32)species) : "";
}

const char *app_mark_name(int i)
{
    static const char *const nm[6] = { "Circle", "Triangle", "Square", "Heart", "Star", "Diamond" };

    return i >= 0 && i < 6 ? ui_tr(nm[i]) : "";
}

/* Its marks by name, "" for none. */
static void marks_text(int bits, char *out, int cap)
{
    int i, at = 0;

    out[0] = '\0';
    for (i = 0; i < 6; i++) {
        if ((bits >> i) & 1) {
            const int n = snprintf(out + at, (size_t)(cap - at), "%s%s", at > 0 ? " " : "", app_mark_name(i));

            at = n > 0 && at + n < cap ? at + n : cap - 1;
        }
    }
}

void app_mon_types(AccLine *l, void *m)
{
    char text[96];

    if (m != NULL && POKE_TOOL_GetBoxValue != NULL && POKE_TOOL_GetBoxValue(m, P_EGG, 0) == 0) {
        app_types((int)POKE_TOOL_GetBoxValue(m, P_TYPE1, 0), (int)POKE_TOOL_GetBoxValue(m, P_TYPE2, 0), text, (int)sizeof text);
        acc_part(l, "%s", text);
    }
}

void app_mon_line(AccLine *l, void *m, int more)
{
    char nick[48], text[96];
    u16 name[16];
    int species, item, i;

    if (m == NULL || POKE_TOOL_GetBoxValue == NULL) {
        return;
    }
    if (POKE_TOOL_GetBoxValue(m, P_EGG, 0) != 0) {
        acc_part(l, "%s", ui_tr("Egg"));
        return;
    }
    species = (int)POKE_TOOL_GetBoxValue(m, P_SPECIES, 0);
    memset(name, 0xFF, sizeof name);
    (void)POKE_TOOL_GetBoxValue(m, P_NICK, (uintptr_t)name);
    (void)ui_utf8(name, 11, nick, (int)sizeof nick, 0);
    acc_part(l, "%s", nick);
    acc_kind(l, nick, species, (int)POKE_TOOL_GetBoxValue(m, P_FORM, 0));
    if (POKE_TOOL_IsBoxShiny != NULL && POKE_TOOL_IsBoxShiny(m) != 0) {
        acc_part(l, "%s", ui_tr("shiny"));
    }
    acc_part(l, ui_trf("level %d"), (int)POKE_TOOL_GetBoxValue(m, P_LEVEL, 0));
    acc_part(l, "%s", acc_gender((int)POKE_TOOL_GetBoxValue(m, P_GENDER, 0)));
    item = (int)POKE_TOOL_GetBoxValue(m, P_ITEM, 0);
    if (item > 0) {
        acc_part(l, ui_trf("holding %s"), ui_item_name(item));
    }
    if (!more) {
        return;
    }
    if (item == 0) {
        acc_part(l, "%s", ui_tr("no item"));
    }
    app_mon_types(l, m);
    acc_part(l, ui_trf("ability %s"), ui_game_line(2, BANK_ABILITY, POKE_TOOL_GetBoxValue(m, P_ABILITY, 0)));
    for (i = 0; i < 4; i++) {
        const u32 move = POKE_TOOL_GetBoxValue(m, P_MOVE0 + (u32)i, 0);

        if (move != 0) {
            acc_part(l, i == 0 ? ui_trf("moves %s") : "%s", ui_game_line(2, BANK_MOVE, move));
        }
    }
    marks_text((int)POKE_TOOL_GetBoxValue(m, P_MARKS, 0), text, (int)sizeof text);
    if (text[0] != '\0') {
        acc_part(l, ui_trf("marked %s"), text);
    }
}

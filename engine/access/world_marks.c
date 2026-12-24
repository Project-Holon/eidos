/*
 * engine/access/world_marks.c -- the marks over people's heads: "!", "?", a
 * note, three dots.  They are effects of the field (FLDEFF_GYOE, ov021/
 * fldeff_gyoe.c): a movement of a scene puts one up, and a trainer who has
 * seen the player.  Their pictures are members 50 to 53 of a/0/7/5, in this order.
 *
 * The fish that bites has one too; that is told in apps_show.c.
 */
#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "ui_lang.h"
#include "world_int.h"
#include "world_map.h"

/* FieldEffectSys, FieldEffectObjMgr, FieldEffectObj (ov021/field_effect_types.h) */
#define ES_MANAGER 0x20u
#define EM_COUNT   0x00u
#define EM_OBJECTS 0x08u
#define EO_SIZE    0xD4u
#define EO_ACTIVE  0x00u
#define EO_WORK    0x18u
#define EO_DRAW    0xC8u
/* FldeffGyoeTaskWork */
#define GW_TYPE    0x00u
#define GW_MMDL    0x0Cu
#define GW_STATE   0x1Cu            /* 0 hops up, 1 waits, 2 is over */
#define GW_TIMER   0x20u
#define SLOTS      64

extern void *ov021_FIELDMAP_GetEffect(void *fieldMap) __attribute__((weak));
extern void ov021_FLDEFF_GYOE_DrawTask(void *task, void *work) __attribute__((weak));

static u32 g_was[SLOTS];            /* how far the mark in this slot had come, + 1; 0 none */

/* Whose head: the name in the list, "" for somebody who is not in it. */
static void whose(const u8 *m, char *out, int cap)
{
    const u32 key = wt_figure_key(m);
    int i;

    out[0] = '\0';
    if (m == wt_me) {
        snprintf(out, (size_t)cap, "%s", ui_tr("you"));
        return;
    }
    for (i = 0; i < wt_nthing; i++) {
        const AccThing *t = &wt_thing[i];

        /* another player's figure is in the list under the player's name */
        if (t->key == key || (t->player == ACC_PLAYER_HERE && t->at.x == rds16(m, MM_NOWX) && t->at.z == rds16(m, MM_NOWX + 4u))) {
            snprintf(out, (size_t)cap, "%s", acc_world_unseen(t) ? "" : t->name);     /* (nobody sees whose it is in the dark) */
            return;
        }
    }
}

int acc_world_mark(char *who, int cap, int *mark)
{
    void *field = ui_game_field();
    const u8 *sys = field != NULL && ov021_FIELDMAP_GetEffect != NULL ? (const u8 *)ov021_FIELDMAP_GetEffect(field) : NULL;
    const u8 *manager = sys != NULL ? rdp(sys, ES_MANAGER) : NULL;
    const u8 *obj = manager != NULL ? rdp(manager, EM_OBJECTS) : NULL;
    const u32 n = obj != NULL ? rd32(manager, EM_COUNT) : 0u;
    u32 i;

    if (obj == NULL || ov021_FLDEFF_GYOE_DrawTask == NULL || !wt_refresh()) {
        memset(g_was, 0, sizeof g_was);
        return 0;
    }
    for (i = 0; i < n && i < SLOTS; i++) {
        const u8 *o = obj + i * EO_SIZE, *w = o + EO_WORK;
        const u8 *m = rdp(w, GW_MMDL);
        const u32 was = g_was[i];

        if (rd32(o, EO_ACTIVE) == 0u || (uintptr_t)rd32(o, EO_DRAW) != (uintptr_t)ov021_FLDEFF_GYOE_DrawTask || m == NULL) {
            g_was[i] = 0;
            continue;
        }
        g_was[i] = rd32(w, GW_STATE) * 1000u + rd32(w, GW_TIMER) + 1u;
        if ((was == 0u || g_was[i] < was) && rd32(w, GW_TYPE) < ACC_MARKS) {
            whose(m, who, cap);
            *mark = (int)rd32(w, GW_TYPE);
            return 1;
        }
    }
    return 0;
}

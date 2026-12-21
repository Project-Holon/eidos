/*
 * engine/ui/battle/modal.c -- the frame the Bag and the party list share.
 */

#include "battle.h"

Modal bt_modal_rect(const EidosUiCtx *c, int pw, int minw, int maxw, int ph, int minh,
                        int maxh)
{
    Modal m;
    int cw = c->canvas->w, ch = c->canvas->h;

    m.w = ui_clamp(cw * pw / 100, minw, maxw);
    m.h = ui_clamp(ch * ph / 100, minh, maxh);
    if (m.w > cw - 8) m.w = cw - 8;
    if (m.h > ch - ui_bar_h(c) - 8) m.h = ch - ui_bar_h(c) - 8;
    m.x = (cw - m.w) / 2;
    m.y = (ch - ui_bar_h(c) - m.h) / 2;
    return m;
}

void bt_modal_frame(EidosUiCtx *c, const Modal *m, const char *title, const char *sub,
                        const char *right, u32 accent, u32 fill, u32 edge)
{
    {
        const UiWindowLook look = { UI_CUT_DEF, 8, fill, edge, 245, NULL };

        /* (forget-a-move has a name of its own: a style may give it its own colours) */
        const char *app = strcmp(title, ui_tr("BAG")) == 0 ? "battle-bag"
                          : sub != NULL && strcmp(sub, ui_tr("FORGET A MOVE")) == 0 ? "battle-forget" : "battle-party";

        (void)ui_box(c, app, m->x, m->y, m->w, m->h, &look);
    }
    ui_header(c, m->x + 3, m->y + 3, m->w - 6, title, sub, right, accent);
}

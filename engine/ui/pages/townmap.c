/*
 * engine/ui/pages/townmap.c -- the map of the Town Map page at any size
 * (pages/townmap.h): the picture and the marks on it, for every theme.
 */
#include <string.h>

#include "../theme.h"
#include "../theme_pages.h"

/* A map pixel's left end in dots from the view's corner. */
static int dots_of(int map, int view, int zoom, int dots)
{
    const long long v = ((long long)map * 256 - view) * zoom * dots;

    return (int)(v >= 0 ? v / 65536 : -((-v + 65535) / 65536));
}

void ui_townmap_at(const UiTownMapPage *m, int x, int y, int dots, int map_x, int map_y, int *px, int *py)
{
    const int half = m->zoom * dots / 512;

    *px = x + dots_of(map_x, m->view_x, m->zoom, dots) + half;
    *py = y + dots_of(map_y, m->view_y, m->zoom, dots) + half;
}

/* A picture with its corner at map pixel (mx, my), a map pixel as wide as the zoom makes it. */
static void grown(EidosUiCtx *c, const UiTownMapPage *m, const UiImage *im, int x, int y, int dots, int mx, int my)
{
    const int k = m->zoom * dots;
    int i, j;

    if (k % 256 == 0) {
        ui_image(c, x + dots_of(mx, m->view_x, m->zoom, dots), y + dots_of(my, m->view_y, m->zoom, dots), im, k / 256);
        return;
    }
    /* on the way in or out a pixel is some dots and a part of one: each takes the dots its two ends round to */
    for (j = 0; j < im->h; j++) {
        const int y0 = dots_of(my + j, m->view_y, m->zoom, dots), y1 = dots_of(my + j + 1, m->view_y, m->zoom, dots);

        if (y + y1 <= c->clip.y - c->oy || y + y0 >= c->clip.y + c->clip.h - c->oy) {
            continue;
        }
        for (i = 0; i < im->w; i++) {
            const u8 *p = im->rgba + ((size_t)j * (size_t)im->w + (size_t)i) * 4u;

            if (p[3] != 0) {
                const int x0 = dots_of(mx + i, m->view_x, m->zoom, dots), x1 = dots_of(mx + i + 1, m->view_x, m->zoom, dots);

                ui_fill(c, x + x0, y + y0, x1 - x0, y1 - y0, UI_RAW((u32)p[0] << 16 | (u32)p[1] << 8 | p[2]), 255);
            }
        }
    }
}

void ui_townmap_draw(EidosUiCtx *c, const UiTownMapPage *m, int x, int y, int dots, EidosUiRect box)
{
    EidosUiRect saved;
    int i;

    ui_push(c, 0, 0, &saved);
    ui_clip(c, box.x, box.y, box.w, box.h);
    if (m->picture != NULL && m->picture->rgba != NULL) {
        grown(c, m, m->picture, x, y, dots, 0, 0);
    }
    for (i = 0; i < m->n_mark; i++) {
        const UiTownMapMark *k = &m->mark[i];

        if (k->im == NULL || k->im->rgba == NULL) {
            continue;
        }
        if (k->grows) {
            grown(c, m, k->im, x, y, dots, k->x + k->ox, k->y + k->oy);
        } else {
            ui_image(c, x + dots_of(k->x, m->view_x, m->zoom, dots) + k->ox * dots,
                     y + dots_of(k->y, m->view_y, m->zoom, dots) + k->oy * dots, k->im, dots);
        }
    }
    ui_pop(c, 0, 0, &saved);
}

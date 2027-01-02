/*
 * engine/boot/gimmick_icon.c -- the battle gimmick's button on the two DS screens.
 */

#include "boot.h"

/*
 * The battle gimmick's control in the two-screen layouts (docs/battle-
 * gimmicks.md).  The one-screen layout's control is the interface's.  Here
 * the game draws its own move menu on the lower screen, so the port adds the
 * control to it: the gimmick's icon (engine/ui/gimmick_icons.c, 32 x 32 DS
 * pixels) below the moves at the left, where the menu has nothing (a
 * triple battle has its Shift button there and a rotation battle its
 * rotate buttons: the icon takes another free place then).  Grey while
 * off, in its colours while on.  R or a stylus tap on
 * the icon switches it.  R is kept from the game while the control is up.
 */

BootGimmickIcon g_boot_dsgim;

void boot_ds_gimmick_step(void)
{
    BwInputState st;
    u32 kind = 0, r;
    int on = 0, rot = 0, press = 0;

    if (!eidos_ui_ds_gimmick(0, &kind, &on, &rot)) {
        if (g_boot_dsgim.up) {
            bw_input_set_host_mask(0);
        }
        g_boot_dsgim.up = 0;
        g_boot_dsgim.have_save = 0;
        g_boot_dsgim.prev_r = 0;
        g_boot_dsgim.prev_touch = 0;
        return;
    }
    /* below the moves at the left; a triple's Shift button is there, so the middle of the row; a rotation's
     * two rotate buttons fill the row, so the free place right of the party's balls */
    g_boot_dsgim.x = rot == 3 ? 146 : rot == 2 ? 112 : 12;
    g_boot_dsgim.y = rot == 3 ? 127 : rot == 2 ? 156 : 154;
    bw_input_set_host_mask(BW_KEY_R);
    r = bw_input_player_buttons() & BW_KEY_R;
    bw_input_current(&st);
    if (g_boot_dsgim.up) {
        /* (a press that began before the menu came is not the control's) */
        if (r != 0 && g_boot_dsgim.prev_r == 0) {
            press = 1;
        }
        if (st.touch && !g_boot_dsgim.prev_touch && st.touch_x >= g_boot_dsgim.x - 4 && st.touch_x < g_boot_dsgim.x + DSGIM_SIZE + 4
            && st.touch_y >= g_boot_dsgim.y - 4 && st.touch_y < g_boot_dsgim.y + DSGIM_SIZE + 4) {
            press = 1;
        }
    }
    g_boot_dsgim.prev_r = r;
    g_boot_dsgim.prev_touch = st.touch;
    if (press) {
        (void)eidos_ui_ds_gimmick(1, &kind, &on, &rot);
    }
    g_boot_dsgim.up = 1;
    g_boot_dsgim.kind = kind;
    g_boot_dsgim.on = on;
}

/* The control's icon on the lower screen's picture, before it is shown (boot_render's end). */
void boot_ds_gimmick_paint(BootRun *run)
{
    const UiImage *im;
    u32 sn, x, y, i, j, side;
    size_t stride;
    u8 *at;

    if (!g_boot_dsgim.up || run->hi_n == 0u || run->hi_bottom == NULL) {
        return;
    }
    im = ui_gimmick_icon(g_boot_dsgim.kind, g_boot_dsgim.on);
    if (im == NULL || im->w != DSGIM_SIZE || im->h != DSGIM_SIZE) {
        return;
    }
    if ((run->stale & 2u) != 0u) {
        boot_screen_make(1);        /* the CPU's picture of the lower screen, where the GPU composes it or nothing changed */
    }
    sn = run->hi_sn[1];
    side = DSGIM_SIZE * sn;
    stride = (size_t)256 * sn * 4;
    at = run->hi_bottom + (size_t)g_boot_dsgim.y * sn * stride + (size_t)g_boot_dsgim.x * sn * 4;
    if (g_boot_dsgim.save == NULL || g_boot_dsgim.save_sn != sn) {
        u8 *p = (u8 *)realloc(g_boot_dsgim.save, (size_t)side * side * 4);

        if (p == NULL) {
            return;
        }
        g_boot_dsgim.save = p;
        g_boot_dsgim.save_sn = sn;
        g_boot_dsgim.have_save = 0;
    }
    if ((run->stale & 2u) != 0u && g_boot_dsgim.have_save) {
        /* the picture is the last one, with the icon as it was: what was under it comes back first */
        for (j = 0; j < side; j++) {
            memcpy(at + j * stride, g_boot_dsgim.save + (size_t)j * side * 4, (size_t)side * 4);
        }
    } else {
        for (j = 0; j < side; j++) {
            memcpy(g_boot_dsgim.save + (size_t)j * side * 4, at + j * stride, (size_t)side * 4);
        }
        g_boot_dsgim.have_save = 1;
    }
    for (y = 0; y < DSGIM_SIZE; y++) {
        for (x = 0; x < DSGIM_SIZE; x++) {
            const u8 *s = im->rgba + ((size_t)y * DSGIM_SIZE + x) * 4;

            if (s[3] == 0) {
                continue;
            }
            for (j = 0; j < sn; j++) {
                u8 *d = at + ((size_t)y * sn + j) * stride + (size_t)x * sn * 4;

                for (i = 0; i < sn; i++) {
                    d[i * 4 + 0] = s[0];
                    d[i * 4 + 1] = s[1];
                    d[i * 4 + 2] = s[2];
                    d[i * 4 + 3] = 255;
                }
            }
        }
    }
    run->stale &= ~2u;      /* shown this frame */
}

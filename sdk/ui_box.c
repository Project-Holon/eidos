/*
 * sdk/ui_box.c -- the PC boxes' proc, as the game's code reaches the port's
 * box program (#78).
 *
 * stubs/ov/patch_ov170_box2_main.c runs the box program
 * (engine/ui/pc_box.c) in place of the game's box application in the
 * one-screen layout.  An overlay's code links to the port through names the
 * overlay link knows (tools/ovlink.py scans the sdk), so the patch calls
 * these, which hand over to the interface's side when it is built in.
 */

#include "port.h"

extern int eidos_ui_enabled(void) __attribute__((weak));
extern int pcbox_init(void *proc, void *param, void **work_out) __attribute__((weak));
extern int pcbox_main(void *work) __attribute__((weak));
extern int pcbox_exit(void *proc, void *work) __attribute__((weak));
extern int pcbox_owns(const void *work) __attribute__((weak));

/* The box opens in the one-screen layout: the port's program runs it. */
int bw_ui_box_takes_over(void)
{
    return eidos_ui_enabled != NULL && pcbox_init != NULL && eidos_ui_enabled();
}

int bw_ui_box_init(void *proc, void *param)
{
    void *work = NULL;

    return pcbox_init != NULL ? pcbox_init(proc, param, &work) : 1;
}

int bw_ui_box_owns(const void *work)
{
    return pcbox_owns != NULL && pcbox_owns(work);
}

int bw_ui_box_main(void *work)
{
    return pcbox_main != NULL ? pcbox_main(work) : 1;
}

int bw_ui_box_exit(void *proc, void *work)
{
    return pcbox_exit != NULL ? pcbox_exit(proc, work) : 1;
}

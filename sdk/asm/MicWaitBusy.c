/*
 * sdk/asm/MicWaitBusy.c -- MicWaitBusy at 0x0208B798.
 *
 * Replaces the asm function of src/game/arm9/mic.c:
 *
 *     ldr   ip, =0x02152FE4      ; mic_bss.micWork.lock
 *   1:
 *     ldr   r0, [ip]
 *     cmp   r0, #1
 *     beq   1b
 *     bx    lr
 *
 * It waits for the ARM7's answer to a microphone command: the callback, an
 * interrupt, clears the lock word.  Here interrupts are let through on each
 * turn, as the loop's own instructions let them through on the DS.
 */

#include "asmsdk.h"
#include "../dsmem.h"

extern u32 OS_DisableInterrupts(void);
extern u32 OS_RestoreInterrupts(u32 state);

void MicWaitBusy(void)
{
    const volatile u32 *lock = (const volatile u32 *)bw_ds_ptr(0x02152FE4u);

    while (*lock == 1u) {
        (void)OS_RestoreInterrupts(OS_DisableInterrupts());
    }
}

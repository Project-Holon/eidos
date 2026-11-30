/*
 * sdk/key_repeat.c -- how soon a held key starts to repeat in the game's lists.
 *
 * The game's key repeat is two numbers (src/game/arm9/key.c): the frames before a
 * held key repeats for the first time (15 by default, KEY_Create) and the frames
 * between its repeats after that (8).  Two screens set their own while they run
 * and put the old ones back when they close: the Bag (ov070 itemmenu.c,
 * KEY_SetRepeatSpeed(3, 6)) and the PC Box (ov170 box2_seq.c,
 * KEY_SetRepeatSpeed(6, 6)).  There the first repeat comes after 6 frames, a
 * tenth of a second.
 *
 * A press on a keyboard or a controller often lasts that long.  Measured in the
 * Bag: a key held 6 frames moves one row, 8 frames two, 10 frames three.  It is
 * the game's own tuning and the port ran it as the DS does, but players met it
 * as "every press counts twice" (#55, #50).
 *
 * So a screen's first repeat never comes sooner than the game's default 15
 * frames.  How fast the key repeats after that stays the screen's own: holding a
 * direction scrolls the Bag as fast as before.  The hook `key_repeat_wait`
 * (docs/hooks.md) switches it off: the game's own numbers then.
 *
 * The link wraps the game's KEY_SetRepeatSpeed (CMakeLists.txt), which only those
 * screens call.
 */

#include "mod_hooks.h"

#define KEY_REPEAT_WAIT_DEFAULT 15      /* KEY_Create's repeatWait */

void __real_KEY_SetRepeatSpeed(int speed, int wait);
void __wrap_KEY_SetRepeatSpeed(int speed, int wait);

void __wrap_KEY_SetRepeatSpeed(int speed, int wait)
{
    if (wait < KEY_REPEAT_WAIT_DEFAULT && bw_hook_enabled("key_repeat_wait")) {
        wait = KEY_REPEAT_WAIT_DEFAULT;
    }
    __real_KEY_SetRepeatSpeed(speed, wait);
}

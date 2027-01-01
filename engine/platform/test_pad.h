/*
 * engine/platform/test_pad.h -- the gamepad of a test's script (its `pad`
 * steps, docs/test-switches.md), for the program that has SDL itself:
 * host/sdl.c, and platform.c where the engine is built without a host.
 */
#ifndef EIDOS_TEST_PAD_H
#define EIDOS_TEST_PAD_H

#include <stdio.h>
#include <string.h>

/* SDL makes the pad up, so its presses are SDL's own events, as a real
 * pad's are: add TYPE, down BUTTON, up BUTTON, axis AXIS VALUE, gone. */
static int test_pad_step(const char *step)
{
    static const struct { const char *name; Uint16 vendor, product; } k[] = {
        { "xbox", 0x045e, 0x0b12 }, { "xbox360", 0x045e, 0x028e }, { "ps4", 0x054c, 0x09cc },
        { "ps5", 0x054c, 0x0df2 }, { "switch", 0x057e, 0x2009 },
        { "deck", 0x28de, 0x11ff },             /* what Steam Input shows a game on a Steam Deck */
        { "raw", 0x1234, 0x5678 },              /* a controller SDL has no mapping for: a joystick, no gamepad */
    };
    static SDL_JoystickID id;
    static SDL_Joystick *stick;
    char cmd[16] = "", what[24] = "";
    int value = 0;
    size_t i;

    if (sscanf(step, "%15s %23s %d", cmd, what, &value) < 1) {
        return -1;
    }
    if (strcmp(cmd, "add") == 0) {
        SDL_VirtualJoystickDesc d;

        for (i = 0; i < SDL_arraysize(k) && strcmp(k[i].name, what) != 0; i++) {
        }
        if (stick != NULL || i == SDL_arraysize(k)) {
            return -1;
        }
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");    /* the test's window is hidden */
        SDL_INIT_INTERFACE(&d);
        d.type = strcmp(what, "raw") == 0 ? SDL_JOYSTICK_TYPE_UNKNOWN : SDL_JOYSTICK_TYPE_GAMEPAD;
        d.vendor_id = k[i].vendor;
        d.product_id = k[i].product;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
        d.name = "eidos test pad";
        id = SDL_AttachVirtualJoystick(&d);
        stick = id != 0 ? SDL_OpenJoystick(id) : NULL;
        fprintf(stderr, "eidos: test pad %s, type %s%s\n", what, SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(id)),
                 stick != NULL ? "" : ": not made");
        if (stick != NULL) {                    /* the triggers rest at the far end of their axis */
            SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
            SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        }
        return stick != NULL ? 0 : -1;
    }
    if (stick == NULL) {
        return -1;
    }
    if (strcmp(cmd, "gone") == 0) {
        SDL_CloseJoystick(stick);
        stick = NULL;
        return SDL_DetachVirtualJoystick(id) ? 0 : -1;
    }
    if (strcmp(cmd, "axis") == 0) {
        const SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(what);

        return a != SDL_GAMEPAD_AXIS_INVALID && SDL_SetJoystickVirtualAxis(stick, a, (Sint16)value) ? 0 : -1;
    }
    if (strcmp(cmd, "down") == 0 || strcmp(cmd, "up") == 0) {
        const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(what);

        return b != SDL_GAMEPAD_BUTTON_INVALID && SDL_SetJoystickVirtualButton(stick, b, cmd[0] == 'd') ? 0 : -1;
    }
    return -1;
}

#endif /* EIDOS_TEST_PAD_H */

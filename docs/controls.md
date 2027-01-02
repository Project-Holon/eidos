# Controls: keys, pads, mouse, touch

How a player's input reaches the game, and how each way of playing is
supported at the same time. [input.md](input.md) has the lower half: the
registers and the touch panel the game reads.

## From a key to the game

```
keyboard  gamepads  mouse  fingers        engine/platform/platform.c
        \     |      |    /
   settings' bindings  |                  engine/platform/settings.c
          \            |
        DS buttons   pointer
             |         |
             |    the interface           engine/ui/core/input.c
             |    (one-screen layout)
             |         |  taps, presses
             v         v
        sdk/input.c: the DS's button word, stylus and lid
             |
        KEYINPUT, the ARM7's touch panel: what the game reads
```

In the two-screen layouts the pointer is the stylus on the lower screen. In
the one-screen layout it belongs to the interface first
([one-screen-ui.md](one-screen-ui.md)), which gives the game a tap, a press
or nothing.

## The devices

**Keyboard.** The default keys are in the [README](../README.md#default-controls).
Escape, F12 (a screenshot) and Alt + Return (full screen) belong to the window
and cannot be bound.

**Gamepads.** Up to eight, through SDL's controller database, plugged in or
out at any time. Buttons go by place, not by letter: the right one is A on
every pad. The left stick is the D-pad.

**Mouse.** Everything that can be chosen takes a click. The right button is
B, the wheel scrolls a list, a drag moves a Pokemon in the PC. In the field a
press on the world is a stick: hold and pull to walk, further to run, a short
click is A.

**Touch.** A finger is a pointer that points at nothing once it lifts, so
nothing stays lit. A drag scrolls a list. In the field the left half of the
window is the stick (pull to walk, further to run) and the right half is the
buttons: a tap is A, a held finger is B. Two fingers do both at once: the
platform follows the walking finger, and the other one is the pointer
(`eidos_platform_touch_world_stick`, `engine/ui/field/stick.c`). A tap on the
left half that does not move is A too. Where a wrong tap costs something (a
Shop's list, the target in a Double Battle) the first tap selects and the
second takes it.

Phones also have an on-screen controller (`engine/ui/touchpad.c`): a stick,
A B X Y, L and R, START and SELECT. It is turned on at the right end of the
hint bar, for battles and for the rest separately. Several fingers work at
once. While it is on, the halves of the field do nothing.

A phone also shows the fast-forward badge as a button, in the field and in
battles (`engine/ui/core/notices.c`). Its tap reaches no scene, it ends a fast
forward that a pad started, and it is not there in a multiplayer game. `Touch
bar size` in `Settings > Controls` makes the top and bottom bars taller.

**Typing.** Where a name is entered, the keyboard's letters are text and only
the arrows move (`eidos_ui_want_text`).

## Several devices at once

- While a pad is in use the keyboard is not read, and is again as soon as the
  pad rests (`PAD_OWNS_MS`, 400 ms). Steam and remapping tools send a pad's
  press as a key too, and the game saw it twice.
- The highlight follows the device used last. With the keys, the cursor of
  the keys shows; with the mouse, what is under it (`eidos_ui_keys_lit`,
  `eidos_ui_hover_live`).
- The hints at the bottom show the buttons of the pad in use, the keys with a
  keyboard, and the DS's letters with touch (`engine/ui/padglyph.c`: Xbox,
  PlayStation, Switch, GameCube, Steam Deck). `Settings > Controls` can fix
  one look. Every hint is also a button.

## Binding

`Settings > Controls` binds each DS button and fast forward, with several
keys and several pad buttons for each. A control does one thing: bound again,
it moves. The screen is the same from the title menu and from the field menu.

## The settings

One table in `engine/platform/settings.c` has every option: its group, name,
range, default and the function that applies it. The settings screen
(`settings_ui/`, the model) and the two ways it is drawn (the DS's own Options
look, `mod_options_proc.c`, and the one-screen one,
`engine/ui/recipe_settings.c`) read that table, so a new option is one row.

A change applies at once. Leaving the screen saves it to the profile's
`settings.ini`; a command-line option counts for one run and is not saved.
The tabs are Display, Layout, Controls, Sound, Extras, Game (the game's own
options) and, from the title menu, Mods and Network. A mod can ask for a tab
of its own.

## Adding a control

1. Give it a bit and a name beside the others in `sdk/input.h` if the game
   reads it, or in `platform.h` if only eidos does (fast forward is the
   example).
2. Give it default keys and a pad button in `platform.c`'s tables.
3. It appears in `Settings > Controls` by itself. Draw its hint with
   `ui_hints`, so the key shown is always the one bound.
4. Give it a way to be used by touch: a hint is enough.

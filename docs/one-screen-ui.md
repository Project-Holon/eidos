# The one-screen interface

In the one-screen layout the window shows one picture: the game's world,
widened to the window's shape, with the interface of both DS screens redrawn
over it. `engine/ui` is that layer. The two-screen layouts (above each other,
side by side) do not use it: they show the DS's own pictures.

The layer never replaces the game's logic. It reads what the game has in
memory, draws it, and turns a click or a key into the touch or the button the
game expects. A screen nobody drew yet falls back to the two DS screens side
by side, so the game is always playable.

## The path of a frame

`eidos_ui_frame` (`engine/ui/core/frame.c`) runs once a frame, after the
game's:

1. it reads the pointer, the fingers and the keys (`core/input.c`);
2. it asks each **recipe** whether its screen is up (`match`), in the order of
   `recipes.c`, and takes the first that says yes;
3. the recipe's `run` fills the **view** (what stands under the interface: the
   world, blurred or not, which DS layers are hidden) and draws the interface
   into the **canvas**;
4. the changes between screens are blended (`core/motion.c`), and what lies
   over every screen is added (`core/notices.c`, `popup.c`, `touchpad.c`);
5. the platform draws the view, then the canvas.

`ui.h` is the contract and says what each field of the view does.

A recipe draws everything every frame and asks `eidos_ui_hit` for each
button's state while it draws it. Nothing is kept between frames but where
the button went down, so a click never lands on a row that moved.

## The canvas

The canvas is the window divided by a whole number, so one canvas pixel is
one pixel of DS art. The number is the one nearest to the window's height
divided by 360 (`eidos_ui_scale`): 640 x 360 at 720p, at 1080p and at 1440p.
Other windows give between 270 and about 500 rows, and a narrow one (a tablet
held upright) about 360 columns. A layout must fit 480 x 270 and may use more
room. 4:3 and 5:4 windows can leave 427 columns or fewer: a page that needs
more asks for them in its match (`eidos_ui_want_fit`), and its canvas takes the
next smaller scale until it fits.

## The files

| File or folder | What |
|---|---|
| `ui.h`, `core/` | the frame, the pointer and keys, the blends, the scripted player and the debug switches |
| `recipes.c` | the recipes' order: the port's own screens, the apps, the battle, the field last |
| `title/` | the title screen, its menu, the saves, the mod manager, the style chooser, the version switch |
| `field/` | the walk, the C-Gear bar, the X menu, the cards, the stick |
| `battle/` | the plates, the messages, the action, move and target menus, the battle's Bag and party |
| `party/` | the party list, the summary and its pages, forgetting a move, evolution |
| `menus/` | one file for each smaller screen: Options, Save, trainer card, town map, trades, Hall of Fame and so on |
| `recipe_*.c` | the larger single screens: Bag, Pokedex, PC, shop, name entry, Mystery Gift, the Musical, settings, multiplayer, keyboard |
| `textbox.c`, `choice_list.c` | the game's text windows and choice lists in the interface's style |
| `kit.c`, `kit.h` | the pieces every screen is made of: panels, rows, tabs, hints, scroll bars |
| `theme.c`, `theme_*.c` | the three styles ([ui-themes.md](ui-themes.md)) |
| `assets*.c` | fonts, icons and sprites from the player's game data |
| `game_state.c` | which program the game runs now |
| `game_mem.h` | reading a game record at a byte offset |
| `game_text.c` | the game's text as UTF-8 |
| `key_move.h` | the arrow keys over boxes a style places freely |
| `padglyph.c` | the gamepad's buttons in the hints |
| `ui_lang.c`, `ui_lang.tsv` | the interface's own words in the game's five languages |
| `tracker.c` | the field's Tracker, which mods fill |

`ui-kit.md` lists the pieces and their sizes.

## Reading the game

A recipe finds its screen through the game's process stack
(`ui_game_app(overlay)`), never by looking at a picture. It reads the
screen's record by named offsets:

```c
/* ShopTask (ov021/scrcmd_proc_fld_types.h) */
#define T_STATE 0x00u
state = rd8(task, T_STATE);
```

The offsets are the DS's layout. `tools/game_offsets.tsv` says which member
each one is, and the test `check_game_layout` compares them with aletheia's
source. A fixed address has a name in `sdk/game_addr.h` and is checked the
same way. An offset used once, with the member named beside it, stays in
place.

[unified-view-recipes.md](unified-view-recipes.md) holds the survey behind
the recipes: for each screen, how to tell it is up and what its record holds.

## Acting on the game

- `eidos_ui_tap(x, y, frames)`: a touch at a place of the DS's lower screen.
- `eidos_ui_press(keys, frames)`: a button.
- `eidos_ui_take_keys(mask)`: the game does not get these keys while the
  recipe asks; `eidos_ui_keys_pressed` still says they were pressed. For a
  screen laid out differently from the DS's.
- `eidos_ui_game_call(fn, arg)`: a game function that must run on the game's
  thread.

## Adding a screen

1. Find the program and its overlay in aletheia, and what its record holds.
2. Write a recipe: `match` by the program, `run` with the kit's pieces. Put it
   in the folder of its area and in its group; `recipes.c` only lists groups.
3. Name its offsets and add them to `tools/game_offsets.tsv`.
4. Draw through the kit and the theme's layout, not with colours of your own,
   so all three styles work.
5. Put new words in `ui_lang.tsv`, with all five languages.
6. Run it in the three styles at 1280 x 720, 1920 x 1080 and 1600 x 900, with
   keys, a pad, the mouse and touch ([test-switches.md](test-switches.md),
   `EIDOS_UI_SCRIPT`).

A function longer than about 200 lines is cut into its steps: what it reads,
the keys, each part it draws. The steps share one record of the frame.

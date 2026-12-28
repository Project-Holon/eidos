# Interface themes

The one-screen interface has themes. A theme is code: it draws the kit's
pieces and it places the parts of each screen. A theme has no image files.

Three themes are built in. The player chooses one in Settings (Layout,
"Interface style") or in the game's options (DISPLAY, "STYLE"). The setting is
`ui_theme` in `settings.ini`. `EIDOS_UI_THEME=<id>` overrides it for a test.

| Id | Name | Idea |
|---|---|---|
| `kosmos` | Kosmos | The default. Dark windows over the world, cyan accents. |
| `plasma` | Plasma | A modern take on Black and White. A band along the bottom holds the prompt and the actions as leaning chips. Each screen has a ground in its own hue. |
| `harmonia` | Harmonia | The closest to the DS. Each screen takes the forms and colours of its own DS screen, laid out for one wide screen. |

## How a theme works

`engine/ui/theme.h` has one table of functions, `UiThemeOps`. A slot that is
`NULL` uses Kosmos's code. A theme fills the slots it wants.

There are four kinds of slot.

1. **Colours and text.** `color` maps every colour the screens draw with.
   `text` sets a letter's colour from the colour that is under it.
2. **Kit pieces.** One slot for each piece in `engine/ui/kit.h` (panel, header,
   row, tab, key cap, scroll bar, dialog, party row and so on). A screen calls
   `ui_panel(...)`; the theme's `panel` draws it.
3. **Screen layouts.** A screen fills a layout structure with Kosmos's places.
   Then the theme moves them. The screen draws and tests clicks at the places
   in the structure, so the mouse and touch follow the theme.
4. **Screen grounds.** `app_frame` draws the ground and the window of a screen
   that keeps Kosmos's arrangement.

### Screen layouts

| Screen | Structure | Slots |
|---|---|---|
| Battle | `UiBattleLayout` | `battle_layout`, `battle_backdrop`, `battle_box`, `battle_command`, `battle_move`, `battle_move_info`, `battle_balls`, `battle_ability` |
| X menu | `UiFieldMenuLayout` | `field_menu_layout`, `field_menu_backdrop`, `field_menu_button` |
| Title menu | `UiTitleMenuLayout` | `title_menu_layout`, `title_menu_backdrop`, `title_menu_row` |
| Party | `UiPartyLayout`, `UiPartyMon` | `party_layout`, `party_backdrop`, `party_plate`, `party_detail`, `party_prompt`, `party_menu_entry` |
| Bag | `UiBagLayout` | `bag_layout`, `bag_backdrop`, `bag_pocket`, `bag_row`, `bag_detail_frame` |
| Field bars | none | `strip`, `clock_tab` |
| Text boxes | none | `textbox`, `choice_row` |

A layout can change how the keys move. The title menu has `stacked` (one
column) and `across` (rows side by side). The party has `column` (up and down
go through the six in order) and `menu_across` (left and right move in the
menu). The X menu moves to the nearest button in the direction of the arrow.

### Screen grounds

A screen draws its window with `ui_window(c, "<id>", &x, &y, &w, &h, look)`.
When the theme's `app_frame` returns 1, the theme drew the ground and the
window, and it can move the frame. When it returns 0, `ui_window` draws
Kosmos's window in `look`.

`ui_box(c, "<id>", x, y, w, h, look)` does the same for a box inside a screen,
whose place stays. `ui_part` and `ui_part_at` ask the theme only: the screen
draws nothing or its own piece when they return 0.

A `UiWindowLook` holds the cut corners, the fill, the edge and the alpha. The
looks have names in `engine/ui/theme.c` (`ui_look_shop`, `ui_look_dex` and so
on). `NULL` means `ui_look_window`, the look of most menus. A screen has no
colours of its own for a window. A look that depends on a state, such as a
chosen row, is filled in at the call.

The ids are: `summary`, `summary-card`, `pc`, `pc-box`,
`pc-cell`, `dex`, `options`, `save`, `card`, `shop`, `settings`, `namein`,
`xtrans`, `mystery`, `relearn`, `wireless`, `entree`, `survey`, `battle-bag`,
`battle-party`.

Some ids are for one part of a screen: `pc-box`, `pc-cell` and `pc-detail`
(the PC's box, one cell, the pane for the Pokemon under the cursor),
`dex-row`, `dex-row-sel`, `dex-row-hot` and `dex-panel` (a Pokedex row and the
species pane), `summary-card` (the Pokemon's card).

### Arrangements

These fields of `UiThemeOps` draw nothing. They tell a screen how to arrange
itself. A theme that leaves one out gets Kosmos's arrangement.

| Field | Meaning |
|---|---|
| `options_arrangement` | 1: the DS's order (help, rows, pages at the foot). 2: the help is a pane at the right. |
| `card_picture_left` | 1: the Trainer Card's picture is at the left. |
| `summary_card_right` | 1: in a wide frame, the Pokemon's card is at the right. |
| `bag_pocket_page` | The battle Bag's pocket page: 1 Harmonia's, 2 Plasma's. |
| `dex_screen` | The Pokedex is a device of two screens. The function gives the place of screen 1 (the entry) or 2 (the list). |
| `dex_device` | Draws that device. |
| `dex_counts` | The theme shows the Pokedex's seen and owned counts on its device. |

Two groups of functions replace a whole piece of a screen. A theme fills all
of a group or none of it: `cgear_sheet`, `cgear_row_rect` and `cgear_row` (the
C-Gear's rows under its button), and the five `starter_` functions (the choice
of the starter).

A theme must answer every id it does not draw with 0. The PC changes its
own layout when a theme has `app_frame`: the party is a tray of icon cells and
the pane is wide.

## Pages a theme draws whole

A theme that needs more than its own pieces draws a whole page. It sets
`UiThemeOps.pages` to a table of functions (`engine/ui/theme_pages.h`), one for
each page: `hints`, `field_bar`, `field_menu`, `field_talk`, `field_list`,
`save`, `options`, `party`, `summary`, `bag` and `shop`. A page left `NULL` is
drawn in the arrangement above.

The recipe reads the game into the page's model and keeps the keys and the
pointer. The drawing gets the model and nothing else. It writes back where each
thing stands (`UiSpot`), and the recipe tests the pointer against that. A spot's
sides can lean, so a slanted button is hit where it is seen.

- Texts can be long, a party has 0 to 6 Pokemon, and a value the game does not
  show is `UI_NO_VALUE`. A drawing must hold for all of them.
- `seen` is the number of rows the drawing shows at once, and `across` how many
  goods of a shop stand side by side. The recipe scrolls and moves by them.
- A page over the world sets `blur` and `sharp` in the view. It then opens and
  closes as a modal does, and the world behind it stays as it is.
- Fields marked `out` are the theme's answers, read by the recipe in the next
  frame. They choose how a page works: `UiFieldBar.stays` (the top bar stands
  through talks and scenes), `UiSummaryPage.apart` (INFO and SKILLS are two tabs),
  `UiBagPage.seen` (rows in view), `UiBagPage.middle` (the chosen row stands still
  and the list runs through it), `UiShopPage.across` (goods side by side),
  `UiShopPage.room_end` and `panel` (the world moves beside the page),
  `UiCardPage.picks_badge` (LEFT and RIGHT go through the Badges). A page that
  leaves one at 0 works as it did before the field was there.
- A page with much of its own has its header in `engine/ui/pages/`: `badges.h`,
  `card.h`, `cgear.h`, `dex.h`, `habitat.h`, `medals.h`, `moves.h`, `name.h`, `note.h`,
  `opening.h`, `pc.h`, `settings.h`, `title.h`, `townmap.h`; `say.h` is what is said on a page.
- `engine/ui/fine.h` draws at the window's own pixels. What stands still goes into a
  kept part (`fx_part_begin`) and is drawn again only when its key changes. A page
  that waits for a key can draw the parts of the next choice ahead, one a frame,
  between `fx_spare_begin` and `fx_spare_end`; a frame in which the page had a part
  of its own to draw is left out.
- `EIDOS_UI_PAGES=0` turns the whole pages off.

## The two Black and White themes

Plasma and Harmonia share code:

| File | Contents |
|---|---|
| `engine/ui/theme_bw.h`, `theme_bw.c` | Shapes with smooth slanted edges (`rx_slab`), text helpers, the battle's HP plates, the party balls, the per-frame modes. |
| `engine/ui/theme_bw_kit.c` | The kit pieces for both themes. `style()` is 0 for Plasma and 1 for Harmonia. |
| `engine/ui/theme_plasma.c` | Plasma's layouts and grounds. |
| `engine/ui/theme_harmonia.c` | Harmonia's layouts and grounds. |

Four modes hold for one frame. A screen's ground turns a mode on. The mode
ends at the bottom bar and at the start of the next frame.

| Mode | Function | Effect |
|---|---|---|
| Paper | `rx_paper(1)` | Harmonia's summary, PC and save. The surfaces are the DS's light grey boxes, the chosen one is cyan, the letters are ink. |
| Tone | `rx_tone(pal)` | Harmonia's other screens. The parts take the six colours of the screen's DS palette. The chosen part is bright with a white line. |
| Cool | `rx_cool(1)` | Plasma's title menu. The accent is blue, not gold. |
| Accent | `rx_accent(rgb)` | The screen's own accent. In Plasma, each screen's accents take the hue of its ground (gold stays in the battle and the party). In Harmonia, the Pokedex and the Trainer Card take their DS accent (lime, grey). |

The gamepad's button pictures follow the theme too (`engine/ui/padglyph.c`):
Kosmos shows each controller's own colours, Plasma shows white buttons with
ink marks, Harmonia shows the DS's blue-grey buttons with white marks.

## Adding a theme

1. Make a `UiThemeOps` table with an `id` and a `name`.
2. Fill `color` and `text` first. Most pieces go through `panel`, so `panel`
   comes next.
3. Add layouts for the screens that need their own arrangement.
4. Register the table with `ui_theme_add`.

A mod can add a theme the same way.

## Tests

`EIDOS_UI_THEME=<id>` with the switches in `docs/test-switches.md` opens each
screen in a scripted run. The canvas is the window divided by the whole scale
nearest to its height / 360 (`eidos_ui_scale`), and never has fewer than 270
rows: 640x360 at 1280x720, 1920x1080 and 2560x1440 (scales 2, 3 and 4), but
533x300 at 1600x900 and 480x270 at 960x540. Check a theme at the three first
sizes and at 1600x900: a layout must fit 480x270.

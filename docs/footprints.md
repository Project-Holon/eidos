# footprints.txt

The marks that the Pokémon behind the player leaves on sand, snow, mud and puddles. The file stands next to `followers.txt`
(`eidos/tables/footprints.txt`, and `games/bw2/eidos/tables/footprints.txt` for Black 2 and White 2) and does nothing
while no mod turns following on. Without the file every species has the marks calculated below.

```
footprints = on
all = strength=20
6 = walks
25 = two_feet width=5 cadence=6
25 form 1 = none
129 = hop stride=20
506 = four_feet order=1/2/3/4 cadence=2.5
95 = slither wave=2 wavelength=24
7 = steps pattern=-3:0/3:0/-/-3:0+3:0
```

`footprints` is `on` or `off`. Left of the `=` stands `all`, a species' number, or a species and `form <n>`. The order is: the
calculated marks, then the `all` lines, the species' lines, the form's lines. Of two lines of one kind the later one, and the
later mod, is put over the other, so a line only has to name what it changes. Shiny and female Pokémon have the marks of
their species and form. A line with a mistake in it (a number out of range, say) is left out as a whole and the log says why.
A setting whose name this eidos does not know is only passed over, with a warning: the rest of the line counts.

Lengths are map units: a tile is 16, the player's own print is 3 wide and 6 long. Times are frames of the field, 30 a second.
The player walks a tile in 8 frames and runs one in 4.

## The style

It comes first, and only when it is to be another one than the calculated.

| Word | What it leaves |
|---|---|
| `none`, `flies` | nothing |
| `walks` | what its body form does, for one that is in the air by the rule below |
| `steps` | prints, with the number of feet it has |
| `two_feet`, `four_feet`, `many_feet` | `steps` with `feet` 2, 4 and 6 |
| `slither` | one winding trail |
| `drag` | one wide trail |
| `roll` | a round groove |
| `hop` | one dent where it lands |

A style brings its own sizes, so settings of an earlier line for `size`, `width`, `length`, `stride`, `wave` and `wavelength`
are calculated again after it.

## The settings

| Setting | Values | |
|---|---|---|
| `feet` | 1 to 12 | How many it has. |
| `order` | see below | Which feet come down together, and which after each other. |
| `cadence` | 1 to 120 | Frames from one landing to the next: the delay between two turns of `order`. |
| `stride` | 0 to 64 | Units from one landing to the next, at any speed. Over 0 it takes the place of `cadence`. |
| `legs` | `steps`, `game` | `steps`: the sprite's legs change with each landing. `game`: every 10 frames, as the game does it. |
| `size` | 1 to 16 | Length of a print, width of a trail or of a dent. |
| `width` | 0 to 32 | From the left feet to the right ones. |
| `length` | 0 to 48 | From the hindmost feet to the foremost. |
| `turn` | -180 to 180 | Degrees that the toes point outwards. |
| `side`, `ahead` | -32 to 32 | Moves all of it to the Pokémon's right, and forwards. |
| `corner` | 0 to 8 | How round `slither`, `drag` and `roll` turn: the radius. 0 is a sharp corner, 8 the widest curve. |
| `wave` | 0 to 8 | How far a `slither` goes to each side. |
| `wavelength` | 4 to 64 | How long one wave of it is. |
| `strength` | 1 to 31 | How dark. 31 is as the player's own. |
| `stay`, `fade` | 0 to 600 | Frames that a mark stays whole, and that it takes to go. |
| `ground` | `sand`, `snow`, `mud`, `puddle`, `all` | Where, with commas between. |
| `print` | a species' number, `oval`, a `.png` | Whose footprint. A picture is 16 x 16, toes up, and every pixel that is not see-through is pressed. |
| `pattern` | see below | Each foot by itself. |

`order` names the feet by their numbers: 1 is front left, 2 front right, 3 and 4 the pair behind them, 5 and 6 the next.
`+` stands between feet that come down together, `/` between turns, `-` is a turn without a foot. 16 turns at most.

| `order` | Four feet |
|---|---|
| `pairs` | the calculated one: across, 2 with 3, then 1 with 4 |
| `1/2/3/4` | one after the other |
| `3/1/4/2` | one after the other, as a cat walks |
| `1+2/3+4` | the front ones, then the back ones |
| `1+3/2+4` | the left ones, then the right ones |
| `1+2+3+4` | all at once |
| `3/4/-/1/2/-` | with a pause |

A turn whose feet a Pokémon has not is left out, so `all = order=1/2/3/4` gives one with two feet `1/2`. A foot that no turn
names leaves no print. Every turn takes `cadence` frames: `1/2/3/4` with `cadence=2.5` goes round as fast as `pairs` with 5.
The sprite's legs change twice in a round. Of `order` and `pattern` the later one counts.

`pattern` gives the landings one after the other with `/` between them, and begins again after the last one (16 at most). A
landing is its feet with `+` between them (12 at most), a foot is `side:ahead` or `side:ahead:turn` from the Pokémon's middle,
and `-` is a landing without a foot. Over a pattern `order`, `feet`, `width`, `length` and `turn` do nothing. `-3:0/3:0` is left,
right. `-3:-5+3:5/3:-5+-3:5` is a trot. `-3:0+3:0` jumps with both feet.

## The calculated marks

**In the air**, so `none`: its walking picture shows it flying (the rule and the `flies` and `walks` of `followers.txt`), or
one of its types is Flying, or one of its three abilities is Levitate.

**Print**: file `n + 5` of `a/1/6/7`, the 16 x 16 pixels of its tiles 4 and 5 over 0 and 1. All clear: it has none.

**Style**: by the body form of the Pokédex search, the byte of species n in file 2 of `a/0/9/8`.

| Form | Body | With a print | Without |
|---|---|---|---|
| 0 | a head or a ball | `two_feet` | `roll` |
| 1, 5, 9, 10, 11 | two legs | `two_feet` | `none` |
| 2 | a fish | `two_feet` | `hop` |
| 3 | an insect or a crab | `many_feet` | `many_feet` with ovals |
| 4 | four legs | `four_feet` | `four_feet` with ovals |
| 6, 8, 13 | several bodies, on a base, a head with arms | `two_feet` | `drag` |
| 7 | many legs or arms | `many_feet` | `drag` |
| 12 | a snake or a caterpillar | `many_feet` | `slither` |

By number, before the table: 382 and 489 `none`. 86, 87, 131, 363, 364, 365 and 618 `drag`. 74 and 102 `roll`.

**From the walking picture** (frames: 0 and 1 from behind, 2 and 3 from the front, 4 and 5 to the left; one pixel is 0.875 units):

- `foot`: in frames 2 and 3, take the lowest row with a pixel in either of them. In each frame the middle of that row's pixels
  (of the row above when it has none there) is where its foot is, counted from the middle of the frame. When the two are on
  different sides and at least 2 pixels apart, `foot` is half their distance. Otherwise `foot` is `wide / 4`, 1.3 to 8.
- `wide`: how wide the lowest 5 rows of frame 2 are. `deep`: the lowest 4 rows of frame 4.

**Sizes** (`a..b`: kept between them):

| | |
|---|---|
| `width` | `2 * foot` |
| `length` | `0.55 * deep` with more than two feet, else 0 |
| `size` of `steps` | 2 feet `0.8 * width` 3..5.5, 3 or 4 feet `0.6 * width` 2.5..4.5, more `0.5 * width` 2..3.5 |
| `size` of `slither`, of `drag` and `roll`, of `hop` | `0.2 * wide` 2..3.5, `0.4 * wide` 2..7, `0.44 * wide` 2.5..7 |
| `wave`, `wavelength` | `0.13 * wide` 1..2.25, 16 |
| `stride` | 16 for `hop`, else 0 |
| the rest | `order` pairs, `cadence` 5, `legs` steps, `corner` 8, `strength` 31, `stay` 16, `fade` 16, `turn`, `side` and `ahead` 0, `ground` all |

The code is `sdk/marks.c`.

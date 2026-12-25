# The access sweep

Can a player who sees nothing get everywhere? A test goes to every exit, person,
item and sign the list offers, in every zone, and writes down what came of it.
Run it again after a change to the navigation, the world or their words.

| Way | What it does |
|---|---|
| `auto` | the auto-walk |
| `hand` | a pretended player who knows nothing but the spoken lines: "6 right, through tall grass" is six steps to the right on the real buttons, then the next line, until "Arrived". In every third zone the thing is found and asked for on a gamepad, with the left trigger held |
| `run` | the same with B held, by one who counts badly and runs past corners |
| `ear` | nothing is chosen: walks against walls, doors, ledges, water, grass, people and things, and listens for the tone or word of each, once, and for silence on open ground |
| `moves` | `auto` and `hand` with a party that knows Surf, Waterfall and Cut: where the way ends at water it presses A, and the way must go on by itself |
| `play` | a Gym's puzzle from its door on, with no fresh start in between |
| `use` | walks there and presses A: does the thing answer? |

From a zone's first entrance everything is done in every way, from the others
less (`left_out` in `engine/access/test/nav_sweep.c`).

## Running it

```
tools/access_sweep.py --runner RUN.sh --save MY.sav --out runs/white --rtc "2026-12-05 14:00:00"
tools/access_sweep.py --runner RUN.sh --save MY.sav --out runs/some --zones 6,28-34 --ways hand,run
tools/access_sweep.py --table runs/white runs/some
```

- `RUN.sh` starts the game hidden and silent, on a copy of the save; the head of
  the tool says what it is called with.
- `--rtc` sets the clock and so the season: January spring, February summer,
  March autumn, April winter, and round again.
- `--set NAME=VALUE` goes to the runner. A strong party ends the story's battles:
  `EIDOS_DEBUG_PARTY=493:100,493:100 EIDOS_DEBUG_PARTY_OWN=1 EIDOS_DEBUG_MOVES=449,53,58,85`.
  For `moves` it must know 57, 127 and 15.
- `runs/white/results.txt` has a line for each walk, `fails.txt` the lines spoken
  before each failure, `--table` the table by zone.
- `heard.txt` has every line spoken on the walks, once. The tool cuts them at the commas
  and fails on a word that its list (`WORDS`) does not have, as the pretended player
  would not know what to do with it: `words.txt` says which and where. A new word in
  the speech needs an entry there.

## Reading it

| Result | Meaning |
|---|---|
| ok | the player stands where the thing is used from, looks at it, and heard so |
| FAIL | not so, or nothing more was said, or it never ended |
| closed | "No way there"; its reason is in the line. **Not a pass:** read them, a false one is the worst fault there is |
| behind somebody | a person stands on the only way, and the line named them |
| a scene took over | the story began on the way |
| led | to a Gym's Leader: as far as the next thing to do, which this player does not know how to do. The whole way is not walked here |

A result other than ok or FAIL can hide a fault. "Behind somebody" and "a scene"
each did so once while this was made.

`play` pulls levers and presses switches, but it does not think: it tries what
is in reach, the least used first.

Story events are left out: going there would play the story on.

Its limits: no wild Pokemon and no trainers' battles; the player is put into each
zone, also where the story does not let them yet; one save has one state of the
story. It hears what would be spoken, not how it sounds.

## Results, 24 December 2026

Passed of tried, without a trainer's battle, in all zones but 289-316 (the
variants for several players):

| Save, season | Zones | `auto` | `hand` | `run` | `ear` |
|---|---|---|---|---|---|
| White, 8 badges, winter | 368 | 6000 of 6000 | 8828 of 8828 | 6017 of 6017 | 5705 of 5705 |
| Black, 2 badges, spring | 371 | 5633 of 5634 | 8464 of 8464 | 5809 of 5809 | 5663 of 5663 |
| Black, Route 1, winter | 371 | 5595 of 5595 | 8320 of 8320 | 5696 of 5696 | 5695 of 5695 |

"Tried" leaves these out:

| Save | closed (`auto`, `hand`, `run`) | behind somebody | a scene took over |
|---|---|---|---|
| White, 8 badges | 647, 1141, 635 | 16, 22, 18 | 43, 3, 4 |
| Black, 2 badges | 681, 1253, 672 | 51, 89, 58 | 265, 82, 55 |
| Black, Route 1 | 666, 1158, 653 | 121, 164, 125 | 188, 83, 51 |

What closes them, by the reason that was spoken (`auto`, `hand`, `run`):

| Reason | White, 8 badges | Black, 2 badges | Black, Route 1 |
|---|---|---|---|
| Surf | 381, 682, 369 | 376, 689, 362 | 367, 658, 356 |
| a boulder and Strength | 98, 167, 95 | 101, 170, 93 | 98, 168, 91 |
| Waterfall | 28, 63, 28 | 28, 63, 28 | 28, 63, 28 |
| Cut | 11, 24, 11 | 5, 18, 6 | 5, 18, 6 |
| not in this season | 31, 51, 30 | 49, 84, 55 | 30, 51, 30 |
| a Gym's or the League's machine | 28, 36, 30 | 23, 31, 25 | 23, 31, 25 |
| a thing or an item in the way | 11, 31, 12 | 19, 86, 20 | 29, 44, 30 |
| the game opens it later, or who is there is away | 16, 17, 17 | 19, 21, 21 | 17, 18, 18 |
| none | 42, 70, 43 | 60, 91, 62 | 68, 107, 69 |

(In each pass one line of the weather came after the reason and stands for it.)

The party of these passes knows none of the moves. Without a reason in words are 56
things in White and 87 and 92 in Black: behind counters and fences, single patches of
ground or water nobody gets to, and on the Black saves what the story has not opened yet:
Dragonspiral Tower, N's Castle, the gates before Victory Road.

There are more tried and more closed than on 23 December, because patches of wild
Pokemon were missing from the list after a border was crossed; that is mended.

The one miss is the game's: a little girl who walks about stood on the only tile before
the door of the Driftveil Market. The walk waited four seconds, then said "Stopped, little
girl is in the way"; asked again, it goes in. She came back in two of three repeats, as a
game started alike runs alike.

Faults these passes found, mended since: "Nothing here" in the middle of a list when
something went between two presses, and a stall of up to 0.88 s in one frame in Victory
Road (now 0.12). The tables are from the build with the second mended; the first came
after them, with zones 96, 195, 205 and 214 run once more.

Each pass is one command: the save, `--rtc` "2026-12-05 14:00:00" for winter or
"2027-05-05 14:00:00" for spring, and the strong party above.

`play`, White, 22 and 23 December: the Leader is reached in all eight Gyms
(Driftveil in two parts, the hall and the mine; in Nacrene two bookshelves
answer "No way there"). 23 and 24 December, White, by the spoken lines and by auto-walk: from the door to
the Leader and out again in all eight. `moves`:
221 of 221 and 368 of 368 (an earlier build of the same day).

Not run: the corridors behind the Musical, the underground, the Entralink, the
wagons of the Battle Subway, the bike. `use` only in eight zones. The sweep
does not push boulders: all 26 were pushed by hand on the spoken lines in a run of
their own, in Black and in White (23 December).

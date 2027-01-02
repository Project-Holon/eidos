# Playing with a screen reader

eidos can speak: menus, battles, messages, and what is around you on the map.
You can have a list of the exits, people, items and signs near you, directions
to each, or an automatic walk there. It plays like the game everybody plays.

## Turning speech on

Speech works on Windows and Linux with nothing else to download. It goes through
[Prism](https://github.com/ethindp/prism), a free library that talks to the screen
reader you already use. It is made by other people and comes with eidos.

There is no speech on Android, iOS, Switch, PS Vita and PS4. On macOS it was not
tried, and Prism does not come with eidos there: "Your own Prism file", below.

**With the launcher**, start your screen reader before the launcher, then open
Settings. The first section is Accessibility, with one switch, "Speak the game
through my screen reader". The section is there only while a screen reader runs, or
once the switch has been used. It counts for all profiles, and needs an eidos newer
than 0.3.0. If the section is missing, turn speech on in the game: Settings >
Accessibility.

**Without the launcher**, eidos looks for a running screen reader as it starts, and
speaks if there is one. If it stays silent, start it with `--speech on`, or use the
launcher.

Start your screen reader first, then eidos. The first thing you hear is the
setup window or the title.

- On Windows, when Prism finds no screen reader it can talk to, it speaks with
  Windows' own voice.
- On Linux Prism speaks through Orca or Speech Dispatcher.

In the game, all of it is in Settings > Accessibility, the last tab: speech on or off,
footsteps, wall and door sounds, the progress bars, and the button that holds the commands on a gamepad. The
launcher's switch decides again at the next start.

Progress bars, as when you save, can be speech, beeps that rise, both, or off. The
first-run setup window always speaks.

## Your own Prism file

You need this only for another version of Prism, on macOS, or for an eidos you built
yourself. Take version 0.17 or newer from
[Prism's releases](https://github.com/ethindp/prism/releases). The file is
`prism.dll` (64-bit), `libprism.so` (x86-64) or `libprism.dylib`.

- With the launcher, put it in the eidos folder, the one with `versions` and
  `profiles` in it. An update does not remove it.
- Without the launcher, put it beside the eidos program.
- Or set the environment variable `EIDOS_PRISM` to the file's full path.

On macOS eidos cannot tell whether VoiceOver runs: turn speech on in the launcher or
start eidos with `--speech on`. eidos looks for the file once, when it starts.

## Keys that work everywhere

| Key | What it does |
|---|---|
| Period, Comma | the next line of what the screen shows, the line before |
| T | the last line again; in a talk the whole message |
| F7 | command keys off, and on again |
| F9 | game speed, multiplayer, and a mod's status lines |
| F10 | a mod's Tracker, when it has one |

While you type a name, letters are letters.

The game's own buttons are on these keys, unless you change them in Settings >
Controls: A is X, B is Z, X is S, Y is A, L is Q, R is E, START is Enter, SELECT
is the right Shift, and the arrows. Use the left Shift for the keys on this page.

## On a gamepad

Everything is on the gamepad too. Hold the left trigger (LT, L2 or ZL) and press
another button:

| Hold the left trigger, then | What it does |
|---|---|
| START | the commands of the screen you are on, by the names on your gamepad |
| SELECT | the last line again; in a talk the whole message |
| B | stop speaking |
| R | game speed, multiplayer, and a mod's status lines |
| up, down, left, right, A, the left and the upper button | what the screen has: the tables below |

- With speech on the left trigger is for the commands alone. The game's L is the left
  shoulder button.
- The right stick needs no trigger. It reads text and stats: see the next part. The list
  of things on the map is on the trigger and the D-pad.
- The left stick's click says your money, in the menus and in shops.
- "The left button" is the left one of the four on the right side: X on an Xbox gamepad,
  Square on a PlayStation one, Y on a Switch one. "The upper button" is Y, Triangle or X.
- A and B are where your gamepad has them: on an Xbox or PlayStation gamepad A is
  the lower button. START is Menu or Options, SELECT is View, Share or Create. On
  a Switch gamepad they are Plus and Minus.
- Another button in the trigger's place: Settings > Accessibility > Speech commands.
  Delete on the keyboard, while it waits for the button, brings the trigger back, and so does
  Restore defaults on that page.
- A gamepad without a left trigger, or with something else on it: hold L instead. L on its
  own then reaches the game when you let it go.
- The wrong button confirms? Settings > Controls > Restore defaults.
- On a Steam Deck, use Steam's Gamepad layout. If you hear LT where your Deck says
  L2, choose Steam Deck in Settings > Controls > Button icons.
- Typing a name, turning speech on or off, and going back to the title have no command on the
  gamepad. F7 turns the gamepad's commands off along with the keys.

**A controller the game does not know.** Most work at once. If one does not, you hear its
name. Hold any of its buttons for two seconds. You are then asked for each control:
"Now A", "Now B". Press it. For what your controller does not have, wait eight seconds.
eidos remembers it. This works only while speech is on.

## Reading a line at a time

Every screen that shows more than the item you are on can be read in pieces: a
Pokemon's summary, a move in battle, the Pokedex, the Trainer Card, a mail, a talk.

| Right stick | Keyboard | What it does |
|---|---|---|
| down | Period | the next line |
| up | Comma | the line before |
| right, left | Shift Period, Shift Comma | the next section, the section before, where there are some |

- "Attack 143, 3 of 28": first what it says, then its place. At the end you hear the
  last line again.
- Another page, item or Pokemon starts from the top.
- In a summary right and left go from the stats to the Ability and from move to move.
  In a battle they go from the move to your side and the foe's.
- No right stick? Hold the left trigger and use the D-pad. In a battle up and down are the HP
  of both sides instead.

## On the map

| Keyboard | With the left trigger held | What it does |
|---|---|---|
| J, L | left, right | the thing before, the next thing |
| Shift J, Shift L | up, down | the kind of thing: everything, doors, connections, people, items, signs and things, wild Pokemon, obstacles, ground, story |
| K | A | directions to it. Press again to stop ongoing guidance or to reread in On demand mode. |
| Shift K | the left button (Xbox X, Square, Switch Y) | walk there; any key or button stops |
| P | the upper button (Xbox Y, Triangle, Switch X) | where you are, the season, the clock, outdoors "evening" or the like, the weather, and what is ahead |
| N | R, then B | in a gate: the news board, a line for each press |
| G, Shift G | R, then right, left | the parts of the C-Gear, one by one |
| Control G | and A | opens the part you are on |
| F10 | R, then the left button | a mod's Tracker |
| F9 | R, then the upper button | game speed and status. Before you have the C-Gear, R alone does it |

After R, L stays held: let it go, and the buttons are the map's again.

- "Youngster, person, 5 up, 1 left, 2 of 6" is five steps up and one left.
- Going through the list starts nothing: it tells where each thing lies. K or Shift K
  starts. When you choose another thing, the directions to the old one end, and K leads to
  the new one at once.
- Directions come a stretch at a time, such as "6 steps right, through tall grass".
  Navigation detail under Accessibility defaults to Brief. Starting guidance for
  an item the scanner just named goes straight to the route. Detailed also says
  the destination and total length. At the end, you hear "Arrived", with a facing
  direction if you need to turn and extra instructions if the route requires an action.
  Navigation guidance also has a Full route option. It reads the known stretches
  together instead of repeating them at each turn. After an obstacle or a
  required action, the next known segment is read when the route picks up again.
  If the route changes, the new directions are read. On demand reads the known
  route each time you press K, from where you are standing. It stops after the
  readout, so you can ask for updated directions as you walk. Shift K still
  starts auto-walk.
  Navigation directions defaults to up, down, left, and right. Cardinal uses
  north, south, west, and east on ordinary grid maps, including for the
  scanner, facing, and Dowsing Machine. Curved streets, bridges, and other
  rail sections keep the control directions because the controls turn with the
  path there. Hide unreachable targets is off by default. When enabled, the
  scanner skips targets it can rule out on the current floor after checking
  around temporary blockers and possible entrances. Targets with uncertain
  routes, including exits and story targets, stay in the list.
- Story has what the story waits for on this map, right now: a place to step on
  ("story event"), or somebody to talk to ("story event, Fennel"). Shift J from
  Everything goes straight to it. No such section: nothing waits here, look
  elsewhere. "No way there now" tells what has to be out of the way first.
- Hidden items are in the list only while the Dowsing Machine runs, first under
  Items: "hidden item, up and right". It shows the side, never how far, so that is
  all you hear. Follow the rods, which tell each turn, or press Shift K to be walked
  after them. "Arrived, hidden item": take it.
- Doors lead into, out of and through a building: a house, a Pokemon Center, a
  Gym, a tower. Connections lead from one area to another: a route, a street, a
  forest, a bridge, a gate, a cave and its floors.
- Stop in the middle of a stretch, and you hear what is left of it.
- Somebody walks up and down? "Woman walks about here, wait": stand still until
  you hear "Arrived".
- The walk stops facing the thing. Pressing A is up to you.
- "Water is in the way, Surf": with a Pokemon that knows the move you are led to
  the shore. Press A there and say yes, and the directions or the walk go on. The
  same with Waterfall, and with Cut and a small tree.
- "A boulder has to be pushed, Strength": you are led to the side it is pushed from.
  Press A there and say yes, and you hear "push left, 2 steps", then the next push or
  the way on. The walk does the pushing itself once you have said yes. "From the other
  side" means just that: you cannot do it from here. If you have pushed a boulder where it
  cannot go in any more, you are told: leave the place, come back, and it is where it was.
- A dark cave shows only what is right beside you, so the list has no more than that,
  and directions and the walk say "Too dark. Use Flash." Use Flash from the party
  menu, or feel your way by hand: walls, tones and "where am I" work as always.
- "Dark water" in Undella Bay is where you can dive: press A on it. Press A where you
  landed to come up again.
- "Down, you slide" on Victory Road: push down at the edge.
- "No way there" tells what is in the way, or "not in this season". Without a
  reason it is behind a counter or a fence, or the story has not opened it.
- Short tones tell what is beside you: a low knock is a wall, a rising tone a
  door, a falling one a ledge. Settings > Accessibility > Wall and door sounds, off,
  changes them to words.
- Every step has a sound of its own by the ground: a dull tap on a floor or a path,
  a rustle in grass, a longer and darker one in dark grass, a splash on water, a crunch
  in sand, a click on ice. Settings > Accessibility > Footsteps turns them off.
- Shaking grass and the like is told once, with a quick high trill, and stands
  first in the list of wild Pokemon.
- Names are the game's: "Pokemon Center", "Bianca's House". A house without a
  sign is "house".
- The people of the story are called by their name from the start, also before the
  game has introduced them. Everybody else is told by looks or by trade: "nurse".
- Trainers have the way they face behind their place: "Hiker, 4 down, faces left". Some
  turn about, so ask again. One who has seen you: "Hiker, exclamation mark".
- Marks over people's heads in a scene are told too: "Bianca, question mark".

### Gyms and other puzzles

Every switch, curtain, lift lever, cannon, cart and moving bridge is in the list
under Signs and things, with its state: "floor switch, not pressed", once you can
get to it from where you are. When something opens or moves you hear it, with its
direction, also when it is not in the list. The puzzle is yours to solve; when no way is open, the
game says what kind of thing to look for.

**Or be led to the Leader.** The Gym's Leader is always in the list, under People:
"Leader Clay". Choose them and press K for directions or Shift K to walk, as with
anything else. You are then taken through the puzzle a step at a time: "next: lift
lever, down, 11 steps, 2 up". It does not matter what you tried before. Choose
anything else, and nothing of the puzzle is told.

- **No door out?** On the Royal Unova, in the Battle Subway and in the Pokemon League the
  entry "way out" under Doors tells when the game lets you go.
- **Out again:** choose the way out under Doors, "Nimbasa City" for example, and you are
  led through the machines to the door in the same way.
- The walk steps onto switches and gets into carts and cannons by itself. At a lever,
  a book or a person it stops and tells you to press A, and goes on when that is done.
- Questions are yours to answer, and trainers on the way want their battle.
- With directions, in a roller coaster: "hold Down until you are out".

- **Curtains with pictures**: the list has the curtain ahead of you and the three
  switches before it. The next curtain comes once you have walked through.
- **Bookshelves in rows**: the list has the row you are in or come to next, numbered
  from left to right: "row 1, bookshelf 3 of 4". One you have read says "read", until
  you find the next note: a book can say something new then.
- **Roller coasters and cannons**: walk to one, then keep pushing toward it.
  A cart must be there: "the cart is here". Once it moves, hold Down to get out at the next stop.
- **Honey walls** that say "push through": keep holding the direction.
- **Lift levers** are pulled with A, standing below them.
- **Dragons**: an arrow is a jump onto a paw. The dragon then turns its neck, and
  the list says where it leads.

## In menus

| Key | With the left trigger held | Where | What it does |
|---|---|---|---|
| Shift M | the left button; or the left stick's click alone | the X menu, what it opens, shops | your money |
| Shift T, twice | none | the X menu | back to the title. What you did not save is lost |
| L, R (the game's buttons) | | Town Map, Fly | the place before, the next place |
| Shift J, Shift L | up, down | Fly | the towns you can fly to, one by one |
| K | A | Fly | flies there |

A screen says its title and what you are on. All else is in its lines: your money in the
X menu, the party and the shops, the free places of a pocket in the Bag, and everything
about a Pokemon in the PC or the Pokedex.

Hints name your own keys, or the buttons printed on your gamepad, whichever you
used last.

- **Launch C-Gear communications?** This question comes before the map once you
  have the C-Gear. Without a wireless link (a multiplayer game) choose NO, then
  YES. With YES an error follows, "Wireless communications are turned OFF". The
  C-Gear stays off either way, and nothing is lost.
- **Mail** is read a line at a time. **The easy chat** (words from the game's lists) can be
  searched by letters: SELECT.
- **The Vs. Recorder** (a key item): the game made it for the stylus alone. The arrows go
  from button to button, A presses it, B goes back.
- **Fishing**: "The line is out", then press A at "A bite!".
- **Desks in a Pokemon Center**: each receptionist has the name of her desk.
- **The Union Room** (a multiplayer game): other players are in the list of things. In a trade L and R go
  from the party to the boxes; START when your offer is complete.
- **The Musical's show**: L and R use the two props, once each.
- **The staff roll** is read as it comes. The game's X button stops the reading.

On the title menu SELECT opens the styles. They only change how the game looks.

## Playing together

Several players, each at their own computer, in one world. Everybody needs the same version
of eidos: the same download, not only the same number. If somebody has another one, the
host hears who and which. A player who joins a game that already runs with another
version, or with other multiplayer mods, is sent away and hears that.

- **Host**: MULTIPLAYER on the title menu, Co-op Adventure, New game, and a name for it. The
  lobby says the join code letter by letter and then in words (Tango, Echo). T says it
  again, F9 does so anywhere, and Copy puts it on the clipboard. Start stands below; it says who
  or what it waits for.
- **Join**: MULTIPLAYER, Join, type the code, Enter. Then the host starts.
- You hear who joins, leaves and comes back.
- **On the map** the others come first under People: "Alex, player, 5 up, 2 left". K tells the
  way. Shift K walks to them and then stays with them, until you press a key. You hear when they
  come to where you are or go somewhere else.
- Somebody in another place is in the list with that place, "in Castelia City". When a
  door or a way out near you leads there, K and Shift K take you to it.
- You walk through each other, and A does nothing on them. To trade or to fight, both go to the
  receptionist of the Union Room in a Pokemon Center.
- Only the host saves. The others' games save with it.
- **Somebody drops out**: after 15 seconds the game stops for everybody, and you hear for
  whom it waits. T and F9 still work. When they are back, the host presses START.
- To leave a game that runs, close eidos.

## In a battle

Each turn starts with your Pokemon, then the foe's, then the menu. A foe's HP is
a percentage, as its bar shows no number. In a triple battle SELECT changes places
with the one in the middle, for a Pokemon at the side.

| Key | With the left trigger held | What it does |
|---|---|---|
| H | up | your side: HP, condition, the way to the next level, your team |
| Shift H | down | the foe's side |

What a move, an item or a Pokemon does is in the lines: right stick down, or Period.

- Behind a Pokemon's name you hear what its picture shows, the first time and on H: the
  species, if the name is a nickname, its form, and "shiny". "Sparky, Pikachu, shiny, level
  12". The party list says it too.
- H and Shift H end with the weather, if the battle's picture shows it: "rain".

## Settings that help

When Settings opens, speech names the current tab and the buttons for switching tabs.
With the default keyboard controls, press E for the next tab or Q for the previous tab.
On a gamepad, use the right or left shoulder button. The hint uses your current bindings.

- **Instant text** (Extras): a page is there at once, so game and speech keep in
  step.
- **Map transitions** (Extras), Fast or Seamless: less waiting at doors.
- **Fast-forward**: Tab.
- **Master volume** (Sound): the game quieter than the speech.
- **Screen layout** (Layout), One: speech is made for it.

## What does not work yet

- Directions and the walk go on through the floors of a cave or a building and
  the streets of a city, and end at its edge. From there choose the next exit.
- What lies in the next street or on another floor stands at the end of its kind:
  "Castelia Gate, to Route 4, through Castelia Street".
- Mystery Gift, the online screens, the Entree and the Survey Radar
  are read by the words on them, with no position in a list.
- A scene without words says only "Scene". What it shows is not described.
- Drawing in the Union Room, the Entralink's map and calling friends on the
  Xtransceiver need a mouse or a touch screen.
- Which screens speak: [accessibility-screens.md](accessibility-screens.md).
- Speech's own words in French, German, Italian and Spanish were translated by
  machine. Corrections are welcome.
- Playing together was tried with up to four games on one computer. Over the internet it was
  not.

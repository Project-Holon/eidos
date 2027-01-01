# Multiplayer

How eidos plays one game across several computers. The design is agreed
with kenon and lives in metaxy's `docs/SPEC.md`: Part A is the relay, Part B
is the game's side. This page is the game's side as it is built. The work
goes in the order of SPEC section 18; each part below says whether it is
built.

The relay (metaxy) only forwards messages. Every decision is the host's
game's, as in a Minecraft world opened to LAN.

## The layers

| Layer | File | What it does |
|---|---|---|
| The relay client | `sdk/mod_net.c` | the connection, the frames of `eidos-net/1`, the mods' messages |
| Multiplayer | `sdk/mp.c` | the lobby, the start, the grace after a drop, the pause |
| The held game | `engine/boot/hold.c`, `boot_mp_hold` | holds the game's thread and draws the waiting screen |
| The lobby screen | `engine/platform/settings_ui/multiplayer.c` | Host, Join, the players, your name, Start |

## The port's messages

The games talk with `D` frames under the key `eidos:port`. No mod can
have that key: a mod's key is its namespace, and a namespace has no `:`.
`bw_mod_net_port_send` sends under it, and the handler that
`bw_mod_net_set_port_handler` sets gets the messages. That handler also
gets every join and leave (before the mods do), and the end of the session
with its reason (`lost`, or the relay's error such as `removed`).

The messages are lines of text:

| Message | From | Meaning |
|---|---|---|
| `hello <v> <game> <mods>` | a joiner, to the host | it is in: the version of these messages (1), its game (`B` or `W`), its multiplayer mods (`ns=n;ns=n`, or `-`) |
| `roster <state>` + one line per player | the host, to everyone | the lobby: `<peer>\t<connected>\t<on roster>\t<game>\t<mods ok>\t<name>`; state is `lobby`, `playing`, `grace` or `paused` |
| `start` | the host, to everyone | the game runs |
| `pause` | the host, to everyone | every game is held until the next `start` |

A joiner says `hello` when it joins, when it joins again after a drop, and
when the host comes back. The host sends the roster after every change, and
`start` to a player who comes back while the game runs.

## The Multiplayer screen (built)

- The title menu's MULTIPLAYER line opens it: Your name, Host and Join.
- Your name, the join code and the name of a new game are typed on the
  game's own keyboard (the name entry screen, overlay 194). The name uses
  the player's kind (up to 7 letters, the game's own question); the code
  and the game name use the plain kind with the port's own question.
- Host lists the host's games, newest first, and New game. New game asks
  for a name first, then hosts. Join asks for the code at once and joins
  when it is typed.
- A joiner that missed the host's `hostid` (it came before the screen
  attached the layer) asks again with `who`.
- A value too long for its row moves along while the row is selected.
- In a multiplayer New Game, the professor's name entry opens with the
  player's multiplayer name typed in; the player can still change it.
  That is the two-screen layout's intro; the one-screen layout's is below.

## The intro (built)

In the one-screen layout, a new game of the Multiplayer screen (a co-op
game, a mode such as the randomizer, a save under Your games: the games
where the avatar shows the player's own look) skips the professor's two
questions. The player's multiplayer name is the trainer's name and the
avatar's body (Hilbert or Hilda) is the trainer, as if the player had
answered. The professor's lines that ask or repeat the answers (from
"Could you tell me about yourself?" to "So your name's X") are left out;
the rest of the intro is the game's own. Without a multiplayer name the
game asks as usual.

- `stubs/ov/patch_ov088_STARTMENU_NewGameIntroMain.c` (the new-game proc) decides when
  the intro starts and skips the name entry; `stubs/ov/patch_ov204_intro_cmd.c`
  shortens the professor's scenes from the game's own scenario rows;
  `sdk/mp_trainer.c` holds the decision. The hook is `mp_intro`
  (`EIDOS_HOOKS_OFF=mp_intro` keeps the game's intro).
- The intro's picture of the player (a/1/7/0, the standing Hilbert or
  Hilda, shown beside Cheren and Bianca) is the avatar's body in the
  avatar's colours. The game's 2D pictures of the player take the look
  too: the battle front's 2D picture in the Hall of Fame, the intro's and
  the Trainer Card's. A card of another player of the multiplayer game (a
  Union Room greeting) shows that player's look, any other trainer's card
  the game's colours; the Wi-Fi Club's screens show friends and keep the
  game's colours
  (engine/avatar/avatar.c, "The player's 2D pictures"; drawn in
  engine/g2d/hwcompose.c and, for the one-screen card, in
  engine/ui/menus/card.c). The intro's and the card's pictures are
  redrawn art: their masks are the front's where the art is the same and
  the front's rules with the card's own hand-made cuts elsewhere
  (engine/avatar/avatar_mask.c).
- In Black 2 and White 2 the player is Nate or Rosa, and a look has a fifth
  choice, the visor and the shoes (Outfit is Nate's jacket and Rosa's
  sleeves).  Which dot of a picture belongs to which part stands in lists we
  made by hand, frame by frame: every field form, the battle's backs and
  fronts (games/bw2/avatar/).  A list holds part numbers only and is found by
  a check number over the picture's dots, so a picture it was not made for
  keeps the game's colours.  The World Tournament's screen and its table
  show the player too, in the look.
- A picture of a hero that stands for somebody else is not in the player's
  look: the battle's front (the player is seen from the back there) and any
  picture of the body the player does not have.  It has the game's colours,
  or, while the console is linked with a player of the session, that
  player's look (engine/avatar/avatar.c, look_of_scene).  Not told apart: a
  walking figure of the player's own body that the game itself makes for
  another player, in the Colosseum and in the Battle Subway with a friend.

## The lobby and the start (built)

- The lobby lists the players: here or missing, the game, and whether the
  multiplayer mods match the host's.
- The host starts the game when every player is here, every player's game
  has said hello, and every player's multiplayer mods match the host's.
  The lobby says what it waits for ("waiting for Cheren", "Cheren: mod soul
  is another multiplayer version").
- The first start sets the roster: the players here then. A player who
  joins later is added to it: at its hello it gets its save (or a new
  game) and the start, as a player who comes back does. A newcomer whose
  multiplayer mods differ from the host's is removed (`Q`), with the
  reason in the host's log.

## Multiplayer mods

A mod that plays a part in multiplayer states a compatibility number in its
manifest:

```
multiplayer = 3
```

A number from 1. Only the number has to match between the players, so a
mod may update freely as long as its multiplayer messages do not change.
Mods without the key do not count for the lobby's check. Rules mods cannot
use multiplayer for now (SPEC section 17).

## Drops and the pause (built)

- A player drops while the game runs: the others play on for 15 seconds
  (`BW_MP_GRACE_MS`). A player back within that time changes nothing.
- After the grace the host pauses every game. The game's own thread is
  held in its frame hook, so nothing of the game runs; the network, the
  timers and the window go on. The screens show the last frame, darkened,
  with the line "Waiting for players: <names>".
- When everyone is back, the host's screen says "Everyone is back. Press
  START to play." The host's START (or the lobby's Start game row) starts
  every game again.
- The host drops: every joiner's game is held ("Waiting for the host to
  come back") for up to 10 minutes (`BW_MP_HOST_WAIT_MS`). The host's game
  joins its own code again as peer 1 with its kept token and pauses every
  game until it starts again. A host that does not come back ends the
  session, and each joiner's game goes back to the title.
- A game that loses the relay joins the same code again every 5 seconds
  (`BW_MP_REJOIN_EVERY_MS`), held meanwhile. Its token is kept per code
  (`net_tokens.txt` in the save folder), so it is the same peer, even after
  a restart of the game.

- The relay restarts (it keeps nothing, so the code is gone): the host's
  game sees `unknown-code` when it joins again, opens a new session at
  once, and shows "the relay restarted: the new code is XYZ" on its held
  screen. Its lobby stays: a player who joins the new code takes its
  roster place again by its name, until the identity of step 4 replaces
  the name. A joiner cannot learn the new code by itself: its session ends
  with "the relay restarted: ask the host for the new code", its game goes
  back to the title, and the player joins the new code.
- The timers are `#ifndef` in `sdk/mp.h`, so a test build can shorten them.

## The saves (built, first part)

- The host keeps each game in a folder of its own,
  `<save folder>/multiplayer/games/<name>`: its own save (`host.sav`),
  one save per joiner named by the joiner's fingerprint (the last three
  versions stay as `.1` to `.3`), and its own lasting id.
- The hello ends with the player's eidos version
  (`hello <v> <game> <mods> <fingerprint> <in game> <eidos version>`); the
  lobby will not start while a player runs another version.
- Who a joiner is: each of the host's games has a lasting id
  (`host_id.txt`) and the host sends it
  (`hostid <id>`) when a player joins. The joiner keeps one random secret
  per host id (`secrets.txt`) and says hello with its fingerprint, never
  the secret itself: `hello <v> <game> <mods> <fingerprint> <in game>`.
- The start: the host's game goes into its own save (the title menu's
  Continue, or New Game without a save). Each joiner gets its save from the
  host, in pieces (`save <total> <offset> <crc32>` and up to 3840 bytes, six
  pieces a frame), or `save 0 0 0` when the host has none for it yet; the
  joiner's game then boots on it (or on a new game). The joiner keeps no
  save of its own: the file is `multiplayer/session.sav`, and the joiner's
  own save is the chip's file again at the title after it leaves (below,
  "Saving").
- When a joiner's game writes its save, the host gets the change, which it
  keeps as that player's save. The joiner keeps the image the host has (the
  one it was sent, then the last one it uploaded) and sends the runs of
  bytes that differ (`DLT1`, the size, the checksum of the base, the
  checksum of the new image, then runs of offset, length and bytes), as an
  ordinary transfer: about a kilobyte instead of the 512 KB image. When the
  host's copy is not the base, it answers `savefull` and the joiner sends
  the whole file. Uploads leave at most every 5 seconds.
- The port's reset keeps the session while a multiplayer game runs.
- The rule for a save the host has not confirmed. The joiner owns no save:
  the host's copy is the truth, and on every join the joiner plays what the
  host sends. There is one case only where the joiner's file wins: a save its
  game wrote that the host never confirmed. When the host has written an
  upload it says `savekept` with the checksum of the file it kept, and the
  joiner takes that answer only for the upload it sent last (an answer for an
  older upload changes nothing). Until then the joiner keeps a note
  (`multiplayer/session.unsent`: the host's id and the checksum of
  `session.sav`) that its `session.sav` holds a save that host does not have.
  When it joins that host's game again, the note names that host and the file
  still has that checksum, it plays its own `session.sav` and sends it,
  instead of the host's older copy. Anything else clears the note and the
  host's copy is played: another host, a changed file, a `savekept`, or any
  save the host sends and the joiner installs. A trade between two players
  saves both games at once (the game's own link save), so without the note a
  game closed before its upload arrived would leave the traded Pokemon in
  neither save.

## Saving (built)

- Only the host saves. A joiner's field menu has no Save (the label stays,
  the button does nothing). When the host's game writes its save, the host
  sends `savenow`; each joiner's game runs the game's own save at its next
  quiet moment (the first frame where the field runs and no field event
  does) and the file goes to the host.
- The host's own game in a multiplayer game is the game folder's
  `host.sav`, not one of the single-player slots.
- Which file a game saves to is chosen only at the title, and it never
  changes while a game runs. While a multiplayer game owns the title (it is
  in play, its session lives, and nobody pressed Leave), the title starts
  on that game's file (`host.sav`, or a joiner's `session.sav`); otherwise
  on the player's own slot. A multiplayer start only names its file; the
  title loads it, on the game's own thread. Code: `bw_mp_title_file` in
  `sdk/mp.c`, called by both title menus.
- Leave on the Multiplayer screen during a game: the game saves to its
  multiplayer file at its next quiet moment (a joiner then waits for the
  host's `savekept`, as a link trade does), the player leaves, and the
  port goes back to the title, which starts on the player's own save. If
  that save fails the player leaves and stays in the game, which still
  saves to the multiplayer file. Before this, Leave switched the file at
  once, and the game still running wrote its multiplayer progress into the
  player's single-player slot. Code: `bw_mp_leave_saving` in `sdk/mp.c`.
  Leave asks first, with Stay chosen, and says what it means for this
  player: the host ends the game for everyone, a joiner can come back with
  the same code. A session that ends takes the question with it. Code:
  `QUESTION_LEAVE_HOST` and `QUESTION_LEAVE_JOINER` in
  `engine/platform/settings_ui/move.c`.
- Restore From Your Save (a card on the Multiplayer screen): a copy of the
  save on the title's Continue card becomes a chosen game's `host.sav`, then
  that game is hosted. The player's save is only read; the game's own
  `host.sav` is kept beside it as `host-before-restore-<n>.sav`; the
  joiners' saves in the game stay. A file that is not a save the game loads
  is refused and nothing is written. Code: `bw_mp_game_restore` in
  `sdk/mp.c`, test `test_restore` in `tests/test_mp.c`.
- A link trade saves both games at once (the game's own net save). On a
  joiner the trade then keeps "Stopping communications... Please wait" up
  until the host says `savekept`, so the player cannot close the game
  before its save is safe. The upload leaves at once, not after the usual
  5 seconds. The wait ends after 10 seconds at most
  (`BW_MP_LINK_SAVE_WAIT_MS`): the trade goes on, `session.unsent` still
  names the save, and the next join sends it. Why 10 seconds: on a local
  test relay the trade's change (about 35 KB of the 512 KB file) was kept
  117 to 135 ms after the save (measured in hidden test games, which ran
  at about 84 frames a second, so a little slower at the game's 60). The
  slowest case is the whole file, when the host asks for it: 137 pieces of
  3840 bytes, estimated (not measured) at about 2.3 seconds at the relay's
  60 frames a second per player. 10 seconds leaves that room about 4 times
  over for a slow line. The host has nothing to wait for: its save is on its own
  disk when the game's save ends. A link battle writes no save, so it has
  no wait. Code: `stubs/ov/patch_ov119_pokemontrade_save.c`,
  `bw_mp_link_save_settled` in `sdk/mp.c`.
- The host counts the saves to come after it saves; a joiner that leaves
  is not waited for. Closing the host's window while saves are to come
  keeps the window, darkened ("Saving everyone's games"), until they are
  in, for up to 30 seconds.
- One file at a time goes to a peer; a new one replaces the one on its
  way, and a hello said again while a save is on its way does not start
  it over. The confirmation names the file by its checksum
  (`saveack <got> <total> <crc32>`), and the receiver drops a late piece
  of a file the sender gave up, so a replaced file never mixes with the
  new one.
- The pause screen shows the game's code again.
- A save belongs to one game: the host keeps `<fingerprint>.sav.game`
  (`B` or `W` and a line end), and the lobby will not start while a player
  plays the other game than their save's. A file without the line end is from
  0.3.0 or before, which wrote `B` for every game, and is not looked at.

## Save slots (built)

- Up to 8 single-player saves: slot 1 is `pokeblack.sav`, slots 2 to 8
  are `slots/save<n>.sav`; `slot.txt` holds the slot in force.
- The Continue card shows `< 2/3 >`; left and right switch the save.
- New Game takes a free slot, with no warning. With all 8 used, the
  Continue card asks "Replace 3/8?": left and right choose the save, A
  takes it (then the game's own warning), B gives up.
- The title menu's MULTIPLAYER line (in the Mic Test's place, third)
  opens Host / Join.

## Positions (built)

- Each game sends its player's place to every other player
  (`pos <zone> <x> <y> <z> <dir> <mode> <sprite>`) when it changes, and
  every 2 seconds when it does not.
- The sprite can be followed by a pose. A visible walking Pokémon adds
  `<pose> <species> <sex> <form> <shiny> <x> <z> <dir>` after the sprite,
  with pose -1 when the trainer has no pose. Older games ignore the fields
  after the pose. A packet without a follower clears the previous one.
  Each game uses its own followers.txt and shows only pictures it has.
- Each game shows the players in its own zone as field avatars
  (sdk/mod_avatar.h): the hero or the heroine. Only a player who is
  connected now is shown; the roster of the host's game keeps players who
  left, and their last place is not drawn. A player who leaves takes its
  avatar with it.
- An avatar moves at the speed of the other player's mode (walking, running,
  cycling, surfing; the mode is read from the player's step kind, form and
  ride). More than a cell behind, it speeds up in proportion to the lag;
  more than two cells behind, it is put on the real place. It faces the
  other player's real facing.
- A map change or a battle empties the game's entity pool; the avatars are
  made again when the field is back. A menu or a script on the field leaves
  the avatars where they are, and they stay drawn.
- The game saves its whole entity pool, the avatars with it, and brings it
  back at a load. `bw_mod_avatar_sweep` deletes these stale avatars (the
  hero's or heroine's sprite, no event, no hit checks, an object id outside
  the port's range) when a field first runs.
- Fast forward (Tab) is off while a session is open (host or joiner).

## Events and the shared table (built)

- Every event a joiner's game fires, after its own handlers and when it
  was not refused, goes to the host. The events wait and leave together,
  at most ten times a second, in one `evs ` message: the payloads one
  after the other, each starting with its size. The relay takes about 60
  messages a second from a player and drops the rest, and some events
  fire every frame. The host runs the multiplayer mods' handlers over
  each one (`bw_mod_event_remote`); `event_player` names the player.
- A changed place goes out at most ten times a second.
- The `player.step` event fires every frame on the field and says only
  where the player is; a batch keeps the latest one, so it costs about 20
  bytes ten times a second. Every minute the log says how many bytes the
  game sent as positions, events and saves, and the busiest event kind.
- The shared table: `tset <key> <value>` from the host to everyone;
  `treq <key> <value>`, `tadd <key> <delta>` and
  `tcas <key> <expected> <value>` from a joiner to the host, which makes
  each change itself in the order they come. A joiner's hello gets the
  whole table. The host keeps it in its game's folder (`shared.txt`).
- Both are mod interface version 5 (`docs/mod-services.md`, "Multiplayer").

## TLS (built)

- A relay address written `tls://name` (Settings, Network, Relay address)
  is reached over TLS 1.2 or 1.3; the protocol is the same one. The port
  is the relay's TLS port (443 on a public relay; `tls://name:443` names
  it in the address).
- The library is Mbed TLS 3.6 (`tools/fetch_mbedtls.py` fetches 3.6.7 and
  checks its SHA-256 into the user's cache; CMake builds it when it is
  there). Without it a `tls://` relay is refused with a message.
- The relay's certificate is checked against Let's Encrypt's ISRG Root X1
  and X2 (`sdk/tls_roots.c`) and the relay's name. `EIDOS_TLS_CA=<pem
  file>` adds one more root, for a relay with a certificate of its own.
- A refused certificate or a failed handshake is logged with Mbed TLS's
  own reason.
- Checked with metaxy serving TLS on a local port with a test CA: both
  games went into the game, the joiner's save reached the host, and
  without the test CA the certificate was refused.

## Not built yet

Nothing of SPEC section 18 is left. Later: mod downloads from the host,
spectators, and rules mods in multiplayer.

The mods' own session events for the lobby, the start and the pause need
new event kinds and a `session_start` service: they come with the next mod
interface version.

## Tests

A two-game check without typing: `EIDOS_MP_TEST=host:<file>` makes a game
host at frame 300, write its code to the file and start as soon as the
lobby is ready; `EIDOS_MP_TEST=join:<file>` makes another join with that
code. Run both headless against a relay (each with its own `BW_SAVE_DIR`
and `EIDOS_SETTINGS`, and START pressed to reach the title menu): both
games go into the game when the host starts. A game run with `BW_SAVE_DIR` and no
`EIDOS_SETTINGS` keeps its settings in that folder (`settings.ini`), so a
second game on one computer has its own name and window. With
`EIDOS_SAVE_TEST_AT=<frame>` the host's game saves at its first quiet
moment after that frame, as if the player had saved, so the joiners' saves
follow it. The relay's refusals carry a text after the reason word; the
screen shows it on the help line.


`tests/test_mp.c` drives the layer as the host's game and as a joiner's,
with a network of its own: the lobby's checks, the roster, a stranger
removed, a drop within and past the grace, the pause and the restart, the
host's own reconnect, the host gone and its timeout, and a removed joiner.

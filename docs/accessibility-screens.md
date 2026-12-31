# Every screen, and what speaks there

The map of what is left for players who cannot see the screen, one-screen layout.
How the speech works: [accessibility.md](accessibility.md).

The first column is the overlay of the game (aletheia, `src/game/ov000` to `ov231`;
237 numbers in all). "Met": in the story, in ordinary **play** beside it, **after** the
story, **online** (another player or Nintendo's servers, so mostly not to be met), or
**never** in this port. "Keys": whether every control can be reached with the keyboard or
a pad. "Run" means that a scripted run said it; everything else was read in the code only.
Nobody's ears have checked this page.

In this page "run with two games" means two copies on one computer, joined over a relay
that runs on it (`docs/multiplayer.md`), so without the internet's delays.

"By its prints" is the reader for screens nobody wrote one for: it says each text the
game prints and the button the keys are on, never a picture.

## The game's programs

| Overlay | Screen | Met | Keys | Speech |
|---|---|---|---|---|
| 0, 123 | Game Sync, its menu on the C-Gear's ONLINE page | online | yes, but not the Wi-Fi settings (not in the port) | by its words; not run |
| 1, 120 | GTS negotiation, its lists and messages | online | not checked | by its prints; not run |
| 2, 199, 175, 177 | Wi-Fi random battles: the event, the match screens | online | not checked | by its prints; not run |
| 3, 5, 7, 9, 10, 14, 15, 21, 66, 84-87, 89, 108, 113, 114, 125, 126, 130, 138-167, 169, 189-193, 200-202, 226, 229-236 | No screen: the walk's code, link and Wi-Fi libraries, sealed code, empty overlays | - | - | - |
| 4, 135 | Global Trade Station | online | not checked | by its prints; not run |
| 6, 99, 127-129, 134 | Wi-Fi Club: the room with its people | online | not checked | by its prints; not run |
| 8, 97, 188, 213, 214 | A battle video: kept, chosen, its versus screen | after the Battle Subway, online | yes | versus: by its words; the rest by its prints; not run |
| 11, 18, 122 | Entralink: another world's visitors, the C-Gear's WIRELESS page | play, online | the page yes; the map card (mode 3) shows and hides by SELECT, its places need a pointer | the page, the talk on arriving and the line of the map card, run with two games. Neither game ever found the other's world there ("Not connected to any other worlds yet"), so a visit is not run |
| 12, 19, 22, 31 | Union Room: the room, its card of chat and five buttons | online | yes (SELECT gives the card the keys) | run with up to four games: the others by name, talking, the six choices, Trainer Cards; single and double battles and a Multi Battle of four, from the questions and the places on the floor to the end; some turns of a rotation battle. Triple battles not run |
| 13, 172 | Xtransceiver with friends | online | the list of people needs a pointer | by its words; not run: eidos has no link for it yet (`docs/link-play.md`) |
| 16, 17 | The DS's own Wi-Fi settings and its error page | never: the port does not have them | - | - |
| 20 | The season's sign, map changes | story | none needed | the season, run |
| 23 | Union Room: the drawing board | online | B leaves (until 0.3.0 no key did); drawing needs a pointer | says that it is a drawing board and how to leave, both questions, run with two games |
| 24-28 | Weather on the walk | story | none needed | told as it starts and ends, and by P; sandstorm and snow run |
| 29, 30 | The C-Gear's sheet on the walk | story | G keys; on a pad hold the left trigger, press R, then left and right, A opens it | its parts, On or Off, run |
| 32, 216 | Tag Log and a passer-by's profile | play, needs others near | yes | by its words, run on an empty log; a profile not run |
| 33 | Dowsing Machine | play | yes | where the rods point, run |
| 34, 205, 228 | Saving; the save after the credits | story | yes | yes, run; the bar in percent |
| 35 | The question whether to switch the C-Gear off or on | play | yes | by its words, run |
| 36 | The day's trainers on the Royal Unova | play | none needed | the people are in the list of things |
| 37-47, 49-62, 64, 65 | Devices and scenery of Gyms, caves, bridges and towns | story | walked | no screen; the walk's readers |
| 48 | The electric news board in every gate | story | none needed | told on entering; N, or on a pad the left trigger, R and then B, reads all lines, run |
| 63 | Sliding down a slope of sand on a curved way | story | none needed | the walk's own words |
| 67 | Parts screens share (touch bar, yes and no) | - | - | - |
| 68 | The game's own Options | never: the menu opens the port's settings | yes | the settings' reader |
| 69 | A list of Battle Subway records | never: nothing in the game's code opens it | - | - |
| 70 | Bag | story | yes | yes, run |
| 71 | Entree: Pass Powers, missions, status | play | yes, first screen, powers and status; missions by the game's own keys | by its words; not run |
| 72 | Town Map, Fly | story | yes, L and R go from place to place | yes, run |
| 73, 75-81 | How a battle opens: wipes, flashes, a Gym Leader's name across the screen | story | none needed | none: under two seconds; the battle's first message names the trainer |
| 74, 82 | Cut-ins on the walk: a badge, a field move, a key item | story | none needed | the game's message that goes with it |
| 83 | A Pass Power starts or ends | play | yes | the game's message; not run |
| 88 | Title menu, a new game's questions | story | yes | yes, run |
| 90, 91, 178 | Party list; the lists for the Union Room and link battles | story, online | yes | yes, run; the entry list of a link battle too |
| 92, 207 | After a battle: the new Pokedex page, the nickname | story | yes | yes, run |
| 93-96 | Battle | story | yes; a triple battle's Shift is SELECT now | yes, run |
| 98, 227 | Catching a Pokemon found in the Dream World | play, needs Game Sync: never now | the battle's | by its prints; not run |
| 100-106, 117 | Infrared: battle, trade, Feeling Check, its test, results, ranking | never: the port has no infrared | - | - |
| 107 | Transfer from a DS game card (the Poke Transfer) | never: needs a second DS | - | - |
| 109 | A still picture nothing opens | never | - | - |
| 110 | Easy chat: a word, two words, a sentence from the game's lists | play: Castelia City, a house in Icirrus City, mail, Union Room | yes, search by letters too (SELECT) | yes, run |
| 111 | Trainer Card | story | yes | yes, run |
| 112, 132 | The Musical's show, the photo after it | play | yes; L and R use the props, which the DS takes by touch only | the talk, the lists, the props and their keys, the photo's question, run from the desk to the comments |
| 115, 116 | The login of every Wi-Fi feature; Battle Subway over Wi-Fi | online | yes | by its words; run as far as the error of a missing server, the question to try again and back |
| 119, 118 | Union Room trade and its film | online | yes; the four feelings need a pointer | the box, the Pokemon and its place, both offers, the lists, the film's words: a whole trade run with two games |
| 121 | Mystery Gift, the album | play, online | yes | by its words, run: the menu, the empty album, INFO, and receiving a gift from a stand-in on the same computer |
| 124 | The C-Gear's help | play | yes | yes, run |
| 131 | Pokemon summary | story | yes | yes, run |
| 133 | The Musical's dress-up | play | yes | yes, run |
| 136 | Mail: reading, writing; the PC's mailbox | play | yes | yes, run, with an easy chat inside the mail |
| 137 | Spin Trade | online | yes | by its words, run with two games: the group, choosing the Egg, what came; of the spinning itself nothing is said |
| 168 | Microphone test on the title menu | never: the port has Multiplayer in its place | - | - |
| 170 | PC boxes | story | yes | yes, run |
| 171 | Hall of Fame on the PC | after the story | yes | the team, its date and each Pokemon with its moves (`hall_ui_now`), run in Black 2 |
| 173 | Move relearner, tutors | play | yes | yes, run |
| 174 | Xtransceiver calls of the story | story | yes | who speaks and the words, run |
| 176 | Battle Competition on the title menu | online | yes | by its words; not run |
| 179 | Opening movie | story | START skips it | its name and the key, run |
| 180, 182 | Hall of Fame, The End | story | yes | yes, run from the Champion's last Pokemon to the title and Continue |
| 181 | Staff roll | story | none needed | the names in groups as they come; X stops and starts it, run |
| 183-187 | Vs. Recorder: battle records, videos, a Musical's picture, Random Matchup | after the Battle Subway, the item's pages offline too | yes: arrows and A, B goes back (the game itself takes the stylus alone) | its words and buttons, run: the menus, the records of the Single Train, an empty list of videos, a video kept from the Subway; the Random Matchup pages not run |
| 194 | Name entry | story | yes | yes, run |
| 195 | Evolution | story | yes | yes, run |
| 197, 198, 196 | The battle's Bag and party | story | yes | yes, run |
| 203 | Films: the Royal Unova, the ferris wheel, bridges, the castle rising | story, play | none needed | "Scene" as it starts, run; the wheel's talk too |
| 204 | The professor's opening | story | yes | yes, run |
| 206, 208, 209, 211, 212 | Pokedex: list, entry, area, cry, forms | story | yes | yes, run |
| 210 | Pokedex search | after the National Pokedex | yes | rows, values, lists; body shapes in our words, run |
| 215 | An Egg hatches | play | yes | yes, run |
| 217 | Survey Radar: the surveys, their questions, the results | play | yes | by its words, run: the list, a question, starting a survey, the report. "Select a Survey, not available" until a second survey is open: the game says nothing there |
| 218 | Choosing a country for Geonet's Unity Tower | online | yes | its lists, run |
| 219 | Geonet's globe | play, in every Pokemon Center | its lists by the keys; the globe turns by the D-pad, its points are found by eye | its lists, run |
| 220, 221, 222 | Diplomas: records of battles, the Unova and the National Pokedex | after the story | yes | by its prints, run (Unova) |
| 223 | The first Pokemon | story | yes | yes, run |
| 224 | Battle Subway map on a wall | play | yes | says that it is a picture, run |
| 225 | The game's manual on the PC | play | yes | by its prints and the button the keys are on, run |

## The interface's own screens

Scenes of `engine/ui` with no overlay of their own, or on top of the game's.

| Scene | Met | Keys | Speech |
|---|---|---|---|
| `boot`, `title`, `title_menu` with styles, saves, mods, other version | story | yes | yes, run; the version switch both ways |
| `settings`, `multiplayer`, `port keyboard`, the setup window | play, online | yes | yes, run: a game hosted, joined and started; the setup window with a wrong and a right file |
| The other players on the map; the held game | online | yes | their names, places and news; who the game waits for, the code, a new code, run with up to four games. The one-screen lobby has no Leave |
| `field` | story | yes: the C-Gear's sheet by G, or L with SELECT and START | yes, run |
| `field-menu`, `bag`, `shop`, `party list`, `pokemon summary` | story | yes | yes, run |
| `field-lower`: Union Room, Entralink, Tag Log, Dowsing Machine, C-Gear power | play, online | the Entralink's map needs a pointer | see 11, 12, 32, 33, 35 |
| `battle_*`: action, move, target, choice, bag, party, plain | story | yes | yes, run |
| `whiteout` | story | yes | the words on the black screen, run |
| `lower-only`, `fallback`: any screen without a recipe | play | the game's own keys | by its prints |
| The game's error screens: a link that broke, and a stop for good | rare | A goes on; nothing after a stop for good | the message, "go on", or that the game has stopped, run. Until 0.3.0 both froze the game without a picture |
| The Tracker of a mod | play | F10 | yes |

## Silent, or not to be reached by keys

| What | Why |
|---|---|
| Drawing in the Union Room | it is a drawing; the board says so and how to leave |
| Places on the Entralink's map | only with other players in it; not tried |
| The four feelings in a link trade | small pictures to touch; the trade needs none of them |
| The list of people in a friend call (Xtransceiver) | the same |
| What a film, a cut-in or the backdrop shows | no words exist for it; "Scene" says that the game goes on |
| Male and female, and the second of two compared, on the Pokedex's forms page | the names of forms are said; the page prints nothing for a gender |
| The Battle Subway's map | a picture of coloured lines |
| Wi-Fi, GTS, Game Sync, Wi-Fi Club, battle videos | by their prints if a server answers; never seen here |

## The two-screen layouts

Most readers take their state from the game's records and work there too. Run
2026-12-22: the X menu, the party and its menu, the Bag, saving, messages, lists,
battles, the Pokedex, the Trainer Card, the easy chat, the settings; random play, 14 and 10
hours of game time, one under the other and side by side, without a crash.

By their prints only, so with no cursor: the PC boxes, the Survey Radar
(silent until it has something to print), the Entree, the wireless and online pages.
No reader at all: the Musical's dress-up and the C-Gear's parts. The dress-up takes the
stylus alone there, so no key leaves it. Play in One.

## Small things that have been run

The desks of a Pokemon Center (each named now: Union Room, Wi-Fi Club, Global Terminal)
with their errors; Buy, Sell and a full place in the Bag; the Battle Point shop; Day Care,
both ways; ribbons; Ether, Full Heal, Max Revive, Rare Candy and an item with no effect; an
evolution outside battle with its move; an HM move that stays; Struggle; choosing the next
Pokemon in a double battle; a full party and full boxes at a catch; an Egg and the Bad Egg's
RESTORE pages in the party; a Repel that wears off; fishing; Surf; registered items; a save that
cannot be written, and one that is damaged, too short or empty; the Elite Four, the Champion and
the ending; seven wins in the Battle Subway, its rest and its video; a Battle Institute round; a
trainer on the Royal Unova; the ferris wheel; names with accents and signs.

Poison does no harm on the walk in these games, so there is nothing to say there.
Not run: Pass Powers, a roaming Pokemon, a triple battle over the link.

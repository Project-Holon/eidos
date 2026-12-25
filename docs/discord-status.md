# The player's status in Discord

On a computer, eidos can show on the player's Discord profile which game is
played and where: the version, the place, the badges, the battle, a co-op
game. Discord calls this Rich Presence.

| Part | File |
|---|---|
| Reads the game, four times a second | `engine/boot/discord.c` |
| The words as JSON, and when a change shows | `sdk/discord_status.c` |
| The connection, on a thread of its own | `sdk/discord_ipc.c` |

## What it shows

Three lines: the game (`Pokémon Black`), what the player does, and the badges
with the co-op game.

| The game | First line | Second line |
|---|---|---|
| title screen, its menus | On the title screen | |
| the professor's questions | Starting a new game | |
| the Multiplayer lobby | In a co-op lobby | Waiting for players, or 3 players |
| walking about, the menus | the place, as the game names it | 3 badges |
| a battle | Wild battle: Patrat | Route 4, 3 badges |
| a screen in `k_apps` | Trading Pokémon | Nimbasa City, 3 badges |
| a place with no name | Exploring Unova | 3 badges |

A battle's words come from its setup: Trainer, Double, Triple, Rotation, Gym,
Elite Four and Champion battle, each with the foe's name. A battle with
another player is only `Link battle`. The words are in the game's language
(`engine/ui/ui_lang.tsv`), and a mod's `ui_text` file can replace them.

Never in it: a room's code, an address, another player's name.

A change shows once it has stood for 1.5 seconds. While a game starts or ends
the last words stay. After 10 seconds with nothing to read they are the title
screen's.

## The connection

Discord's program listens on a named pipe (Windows) or a Unix socket (Linux,
macOS). No library is used and nothing goes over the network from eidos. The
thread looks for Discord every 15 seconds and sends at most one status in 5
seconds, always the newest. The game thread only copies the text.

The 64-bit build's threads take turns on one thread of the system, so there
`sdk/discord_ipc.c` is compiled into the host, and the module calls it through
`sdk/wasm_host.h`. On phones and consoles the calls do nothing.

## The setting

`Settings > Network > Discord status`: Off, On, or On with the player's name
(`discord_status` in settings.ini).

## The application

Discord shows a status under an application, whose number is
`EIDOS_DISCORD_APP_ID` (CMake; `--discord-app-id` for `tools/build64.py`).
Without a number nothing is opened and the setting is not shown. The releases
get ours from `.github/workflows/release.yml`; it is public, not a secret. The
application holds four pictures: `black`, `white`, `hilbert` and `hilda`.

A test names its own endpoint in `EIDOS_DISCORD_TEST_ENDPOINT`
([test-switches.md](test-switches.md)).

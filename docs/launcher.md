# The launcher

The launcher is a separate app in `launcher/`. It keeps profiles, installs
eidos versions, manages mods and starts the game. The plan is in
`docs/distribution.md`.

Stack: Tauri 2, Svelte 5, TypeScript and Rust, as in kenon. The look and the
shared Rust code come from morphe (tag `v0.1.0`).

## Pages

- Games: the chosen game with its logo, title scene, last save, badges and
  party, its profiles, and Play. The Style switch is Remaster (one screen) or
  Classic (the DS layout), kept per profile. From two games on, a row of cards
  below changes the game. Without a ROM the page asks for one. The controls
  keep their place when the profile or the game changes: rows without content
  stay reserved.
- Three windows on Games belong to the chosen profile
  (`src/pages/ProfileWindow.svelte`). Each game has a profile of its own name
  that cannot be renamed or deleted.
  - Saves: the list, import, export, and Edit save when the save editor is on.
  - Mods: that profile's mods. Switch one on or off, remove it, or add one
    from a `.bw` file or a folder.
  - Options: name, version, game data folder, a desktop shortcut, copy and
    delete.
- Mods: the list to install from. "Install to" picks the profile
  (`src/lib/ProfilePick.svelte`). A mod for another game or a later eidos says
  so and has no Install. A mod with a `help.md` has a Help button. The index
  address is set in Advanced.
- Settings: ROMs (each checked against the known dumps), theme, save editor,
  speech in the game (below), launcher updates, and the way to Versions,
  Help and Advanced.
- Versions: lists the releases of the eidos repository, installs the file for
  this system, checks its SHA-256 against the release's `SHA256SUMS`, and
  unpacks it. Installed versions can be removed when no profile uses them.
  The list is kept in `launcher/releases-cache.json` with its ETag, so a
  refresh asks GitHub "changed since?" and a "not modified" answer does not
  count against GitHub's 60 requests an hour. When the API refuses (403) or
  cannot be reached, the releases feed (`releases.atom`, not rate limited)
  gives the tags, and the saved list fills in what it knows
  (`src-tauri/src/remote.rs`).
- Help: short answers about ROMs, saves, profiles, playing, mods and a game
  that does not start.
- Advanced: the releases repository, the mods index address, a GitHub token
  (only for a private repository) and a local build folder.

## Pictures

No picture of a game ships with the launcher. All come from the player's own
ROM and are kept in the eidos folder:

- the logo, badges, party and trainers are read from the ROM
  (morphe's `nds` crate, `sequel.rs` for Black 2 and White 2),
- the title scene is a picture of the running title screen: `titleart.rs`
  starts the installed eidos once, hidden, and keeps
  `launcher/title/<game code>.png`. It needs eidos 0.3.1 or later or a Local
  build. Until there is one, the legendary's battle sprite stands in.

## The games

`game.rs` and `src/lib/games.ts` hold the same table of the four games. Black
and White share the program `eidos`. Black 2 and White 2 have programs of
their own in the same version folder, `eidos_black2` and `eidos_white2`; a
version without them says it does not include the game. They keep their game
data in a folder of their own (`<data folder>/extract-<game code>`), play in
English only, and have no invite links or mods list yet.

## Save editor

`src-tauri/src/save_edit.rs` reads and writes the save (`save_layout.rs` says
where each game keeps what), `gamedata.rs` reads the names, pictures and
limits from the profile's ROM and enabled mods, and `src/pages/Editor.svelte`
shows them: Trainer, Pokémon (party and Boxes), Bag and Pokédex. Data the save
cannot hold (added species, added TMs) is in the mods' own files beside it,
and those are edited too.

A profile's editor opens the saves its game loads: Black's and White's in both
of those, Black 2's in Black 2 and White 2's in White 2. In those two:

- The form of Kyurem does what the DNA Splicers do. White Kyurem needs a
  Reshiram in a Box and Black Kyurem a Zekrom: it leaves the Box, and comes
  back into one when Kyurem changes back. Kyurem's own moves and the DNA
  Splicers in the Bag change with it. One Kyurem can be fused, and a fused one
  cannot be removed.
- Keldeo's Resolute Form needs the move Secret Sword: without it the game
  takes the form away.
- An item kept in the Free Space is listed in its own pocket and stays in the
  Free Space.

For every game:

- Edits stay in memory until Save. The launcher refuses to open or write a
  save while a game it started runs with that profile. It does not know of a
  game started another way.
- The first Save after opening copies the save and the mods' files of that
  slot to `saves/backups/<date time> <slot>/`.
- The new files are written beside the old ones, read back, and only then
  put in their place. If that fails, the old files go back.
- A save the game would not accept is refused: a value out of range, a party
  with only Eggs, or a file that changed since it was opened.

## Controller and keyboard

The launcher works without a mouse (#31). A game controller is read in Rust
(`src-tauri/src/pad.rs`, gilrs) on the desktop systems, because a web
view's own gamepad support differs from one system to the next; its presses
reach the page as `pad` events. The page moves its focus with them, and with
the keyboard (`src/lib/padnav.ts`):

| Action | Controller | Keyboard |
| --- | --- | --- |
| Move to the nearest control | D-pad, left stick | Arrow keys |
| Press it (a list opens) | A (bottom button), Start | Enter, Space |
| Close the dialog, else go to Games | B (right button), Back | Escape |
| Page before, page after | LB, RB | |

The directions repeat while held. Only the window in front acts on the pad:
once the game starts, the pad is the game's. While a pad is in use the
keyboard's arrows, Enter and Escape wait (400 ms after the pad's last
press), as in the game (docs/input.md, "One device at a time").

## Folders

The launcher uses the folders in `docs/distribution.md`:
`%APPDATA%\eidos` on Windows, `~/.local/share/eidos` on Linux,
`~/Library/Application Support/eidos` on macOS.

```
versions/<id>/                 an installed eidos
profiles/<name>/profile.json   {"version": "latest" | "local" | "<id>", "data_root": "<folder>"}
profiles/<name>/mods/          enabled mods
profiles/<name>/mods-disabled/ switched-off mods (eidos never sees them)
profiles/<name>/saves/
launcher/settings.json         repository, token, index address, local build
launcher/title/<code>.png      the title scene of a game the player has
```

## Starting the game

Play runs the version's program in its own folder with:

```
--profile-dir <profile folder>
```

Remaster adds `--layout one` after the arguments above and before a join
link, Classic adds nothing. A version supports Remaster when it is at least
`ONE_SCREEN_MIN_VERSION` in `launcher/src/lib/backend.ts` (0.1.6), or is a
Local build.

Black 2 and White 2 are started with

```
--profile-dir <profile folder> --data-root <data folder> --layout one|vertical --window on
```

and `--rom <file>` only while the data folder holds no game data, because the
program checks a ROM it is given from end to end, seconds at each start
(`launch.rs`, `sequel_args`).

`eidos-launcher --play "<profile>"` starts a profile without showing the
launcher. Create shortcut puts that on the desktop (`shortcut.rs`). When the
launcher runs already, the second start hands its request to it.

A profile with a game data folder adds `--data-root <folder>` after it
(Options sets it; empty means eidos uses its default place).
Change in Options moves the game data of a profile (its folder,
or the game's default place) to a new empty folder. On one volume it is a
rename. Otherwise the launcher copies into `<folder>.moving`, compares every
byte, renames it into place, sets the profile and only then deletes the old
folder. Any failure leaves the old data and the setting as they were.
A join adds the invite link last. Nothing else. eidos opens its window,
makes its game data from the ROM on its first run and keeps it in its own folder.
The launcher writes the ROM it chose into the game's `config.txt` (`rom.rs`, `remember`).

A version that knows it (`speech.rs`, `FIRST`, and every Local build) also gets
`--speech on` or `--speech off`, before the invite link.

The program looked for in a version folder (or one folder below it):
`eidos.exe`, `eidos`, `eidos.AppImage`, `eidos_boot.exe`, `eidos_boot`.

The release file names are `eidos-standalone-<version>-windows.zip`,
`eidos-standalone-<version>-macos.zip` and
`eidos-standalone-<version>-linux-x86_64.AppImage`, with a `SHA256SUMS`
file (up to 0.2.6: `eidos-<version>-windows.zip` and so on). The launcher
finds them by the patterns `eidos-*-windows.zip`, `eidos-*-macos.zip` and
`eidos-*-linux-x86_64.AppImage`, first match in name order, so no file of
the launcher itself may fit one of them: the launcher's files are
`eidos-setup-windows.exe`, `eidos-macos.dmg` and
`eidos-linux-x86_64.AppImage`.

## Speech in the game

This switch is the wall between those who use speech and everybody else: off, the
game is started with `--speech off` and is the same as without the speech
([accessibility.md](accessibility.md), "The wall"). In the launcher itself only
this row and what a screen reader alone hears are new; the focus is moved for
a screen reader only when the switch is on or one runs (`speech_wanted`).

The Launcher panel of Settings has one switch, "In-game speech", for all profiles
(`speech` in `launcher/settings.json`, off for a new
player). The row is shown only while a screen reader runs, or once the switch was
used (`shown` in `get_speech`). Once the player has used it, on or off is told to the game at every start, so
what lies beside the program, or a profile's own setting, does not decide it
([accessibility.md](accessibility.md)). Before that the game is started without a word
of it, as by a launcher that knows no speech. `FIRST` in `speech.rs` is the first
released version that takes the option: set it to the release this goes into, an older
one refuses to start with it.

With the switch on, the game gets the place of the speech library, Prism, in
`EIDOS_PRISM`. The first of these is taken (`src-tauri/src/speech.rs`): the file
the player's own `EIDOS_PRISM` names; `prism.dll`, `libprism.so` or
`libprism.dylib` in the eidos folder; in its `launcher` folder; beside the
launcher (beside its AppImage); beside the game. No update touches the eidos
folder. The Windows and Linux releases bring Prism themselves
([accessibility.md](accessibility.md), "Prism in the releases"); inside an AppImage only the game
finds it, so the launcher goes by the version there. When there is none, as on
macOS or with a program built from source, a line under the switch names the file
and the folder.

The Games page has one line that leads to the switch. It shows only when a screen
reader runs, the switch is off, and the line was not dismissed
(`speech_hint_done`):

- Linux: `org.a11y.Status ScreenReaderEnabled` on the session bus. at-spi2-core
  2.62 has that no more, and a reader the desktop did not start never set it. Then
  it asks the accessibility registry whether one program listens both to the text
  caret and to state changes everywhere, as a screen reader does. A screen
  magnifier that follows the caret would count too.
- Windows: `SPI_GETSCREENREADER`. Written, not run.
- macOS: never. The switch is there all the same.

## Local build

Set a folder that holds `eidos.exe` or `eidos_boot.exe` in Settings. It
appears as the version "Local build". Latest means the local build when no
version is installed.

## Invite links

The installer registers `eidos://`. A second click reaches the running
launcher. For `eidos://join/<code>` the launcher asks which profile to use,
then starts it with:

```
--profile-dir <profile folder> eidos://join/<code>
```

eidos opens Multiplayer and joins. The code is checked first: letters,
digits, `-` and `_`, 64 characters at most.

TODO: "Get and join". It would read the host's version and mods from the
invite and install what is missing. It needs that data in the invite and the
mods index. Until then the launcher joins with the profile as it is.

## Updates

The launcher updates itself (`src/lib/updater.svelte.ts`, the Tauri updater
plugin). On each start it reads
`https://github.com/Project-Holon/eidos/releases/latest/download/latest.json`,
which every release carries (`tools/launcher_update_json.py`, written by the
release workflow). When that version is newer it downloads the installer the
file names, checks its signature against the public key in
`src-tauri/tauri.conf.json`, installs it and starts again.

Every step can fail; a failure is one line on the screen and the launcher
goes on as it is:

- the check gives up after 10 seconds (no network, GitHub down);
- a download or an installer that fails leaves the installed launcher as it
  was, and a version that failed twice is not tried on start for a day
  (Settings, Check now, still tries it);
- Settings can switch the update on start off.

The release workflow signs the installer with the `TAURI_SIGNING_PRIVATE_KEY`
repository secret (and `TAURI_SIGNING_PRIVATE_KEY_PASSWORD`, empty for a key
without a password). Without it the installer is built unsigned and the
release has no `latest.json`, so launchers stay on their version. The
private key is not in the repository; a release signed with another key is
refused by every installed launcher, so the key must be kept.

## Design preview

`npm run dev` outside Tauri draws the pages over sample data
(`src/lib/mock.ts`); open `http://localhost:1430/?page=versions` (or `games`,
`mods`, `settings`). The built app does not contain the sample.

## Build and run

```
cd launcher
npm install
npm run tauri dev          # run
npm run tauri build        # installer
npm run check              # Svelte and TypeScript checks
cd src-tauri && cargo test # Rust tests
```

Installers: NSIS per user (no administrator rights) on Windows, AppImage on
Linux, an app bundle on macOS. morphe is a private repository, so Cargo uses
the system git (`src-tauri/.cargo/config.toml`).

The icon is eidos's own (`assets/icon.png`), converted with `tauri icon`.

# Legal notice

## License

eidos is licensed under the GNU General Public License, version 3 (`LICENSE`),
with the two additional permissions below.

Versions before 0.3.1 were released under the MIT License and stay under it.
The code from those versions keeps its MIT notice, `LICENSE-MIT`, here and in
the downloads.

The files a mod is built with are still under the MIT License: `sdk/api/`,
`sdk/mod_api.h` and `sdk/mod_state.h`.

## Additional permissions

These are additional permissions under section 7 of the GNU General Public
License, version 3. They cover eidos's own code, not the parts that belong to
other projects.

1. **Mods.** You may combine eidos with mods that use it only through its mod
   API, and share the result. Such a mod may be under any license. Changes to
   eidos itself are not mods.
2. **The game's code.** You may combine eidos with the decompiled game code
   from aletheia, and share the result. The license does not have to cover
   that code. This permission gives no rights to it.

## The game's code

The decompiled source of the game is not in this repository. The build takes
it from aletheia (https://github.com/Project-Holon/aletheia), so a release
contains the game's program in compiled form.

The files `stubs/**/patch_*.c` are changed versions of single game functions
and follow the originals. The license covers this project's changes in them,
not the game's code.

## Black 2 and White 2

The code of Black 2 and White 2 comes from epigonoi
(https://github.com/Project-Holon/epigonoi), at the commit that
`cmake/epigonoi_pin.cmake` of this version names. The work of its contributors
is under the GNU General Public License, version 3.

Some of its functions are adapted from pokebw2
(https://github.com/fuddlesworth/pokebw2), by its contributors, under the GNU
General Public License, version 3. Its symbol list, struct layouts and some
names are used too, and part of those names come from swan
(https://github.com/ds-pokemon-hacking/swan), under the same license.
`layout/pokebw2.tsv` in epigonoi lists the functions, and `CREDITS.md` there
names every source.

The license text is in `LICENSE`. The source of a release is this repository at
the release's tag, with epigonoi and aletheia at the commits it names.

## Parts from other projects

`sdk/tls_mozilla_roots.c` holds Mozilla's list of trusted
root certificates, as curl publishes it (https://curl.se/ca/cacert.pem), under
the Mozilla Public License 2.0 (https://mozilla.org/MPL/2.0/). Downloads check
servers against it. `tools/ca_roots.py` makes the file from a newer list.

The Windows and Linux downloads also hold one library of another project,
unchanged: Prism (https://github.com/ethindp/prism), which passes text to a
screen reader. It is under the Mozilla Public License 2.0. Its licence, the
licences of the parts inside it and the place of its source code are in the
`licenses` folder of the download.

The game's own online code uses the GameSpy library, and aletheia's source
for it follows the source GameSpy's owner published
(https://github.com/nitrocaster/GameSpy) in places. That source is under the
BSD 3-Clause license. Its notice is in `GAMESPY-LICENSE.txt`, here and in the
downloads.

## Game data

This repository and its releases contain no game data: no ROM image, no
extracted archive and no converted asset. The player supplies their own legally
obtained copy of the game, and the program reads the data from it.

## Trademarks

Pokémon and Nintendo DS are trademarks of Nintendo. The game's code, design
and assets are the property of Nintendo, Creatures Inc. and GAME FREAK inc.
This project is not affiliated with or endorsed by them.

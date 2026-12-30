#!/bin/bash
# host/ps4/package.sh <eidos.elf> <out dir> -- the package to install, <out dir>/Eidos-PS4-v<version>.pkg.
# No game data goes in it.  The environment: OO_PS4_TOOLCHAIN (OpenOrbis's tools and the modules every package has) and
# PS4_LIBSSL, a folder with OpenSSL 1.1's libraries, which PkgTool loads (tools/fetch_ps4.py has both).
set -euo pipefail
: "${OO_PS4_TOOLCHAIN:?OO_PS4_TOOLCHAIN: the folder of the OpenOrbis toolchain}"
ELF=$(realpath "$1")
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
T=$OO_PS4_TOOLCHAIN/bin/linux
MODULES=$OO_PS4_TOOLCHAIN/src/modules
# (the elf's name says the game: each has a title of its own on the console.
# Black 2's and White 2's ids and names are placeholders, nothing was published with them)
case $(basename "$ELF" .elf) in
    eidos_black2) ID=EIDP00006; TITLE="Eidos Black 2"; FILE=Eidos-Black2-PS4 ;;
    eidos_white2) ID=EIDP00007; TITLE="Eidos White 2"; FILE=Eidos-White2-PS4 ;;
    *) ID=EIDP00005; TITLE=Eidos; FILE=Eidos-PS4 ;;
esac
CONTENT=IV0000-${ID}_00-EIDOSPS4FASE0005
V=$(cat "$HERE/version.txt")
SFOV=$(echo "$V" | awk -F. '{printf "%02d.%02d", $1, $2 * 10 + $3}')   # (a PS4's versions are XX.YY: 0.5.10 is 00.60)
export OO_PS4_TOOLCHAIN DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
pkgtool() { LD_LIBRARY_PATH=${PS4_LIBSSL:-} "$T/PkgTool.Core" "$@"; }

rm -rf "$OUT/pkg"
mkdir -p "$OUT/pkg/sce_sys/about" "$OUT/pkg/sce_module"
cd "$OUT/pkg"
cp "$HERE"/sce_sys/*.png sce_sys/
cp "$MODULES/right.sprx" sce_sys/about/
for doc in LICENSE LICENSE-MIT LEGAL.md GAMESPY-LICENSE.txt; do cp "$HERE/../../$doc" .; done
cp "$MODULES/libSceFios2.prx" "$MODULES/libc.prx" sce_module/
"$T/create-fself" -in="$ELF" -out=eidos.oelf --eboot eboot.bin --paid 0x3800000000000011

pkgtool sfo_new sce_sys/param.sfo
text() { pkgtool sfo_setentry sce_sys/param.sfo "$1" --type Utf8 --maxsize "$2" --value "$3"; }
number() { pkgtool sfo_setentry sce_sys/param.sfo "$1" --type Integer --maxsize 4 --value "$2"; }
number APP_TYPE 1
text APP_VER 8 "$SFOV"
number ATTRIBUTE 0
text CATEGORY 4 gd
text CONTENT_ID 48 "$CONTENT"
number DOWNLOAD_DATA_SIZE 0
number SYSTEM_VER 0
text TITLE 128 "$TITLE"
text TITLE_ID 12 "$ID"
text VERSION 8 "$SFOV"

"$T/create-gp4" -out pkg.gp4 --content-id="$CONTENT" --files "eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo \
sce_sys/icon0.png sce_sys/pic1.png sce_module/libSceFios2.prx sce_module/libc.prx LICENSE LICENSE-MIT LEGAL.md GAMESPY-LICENSE.txt"
python3 "$HERE/gp4_dirs.py" pkg.gp4
pkgtool pkg_build pkg.gp4 .
mv "$CONTENT.pkg" "$OUT/$FILE-v$V.pkg"
cd "$OUT"
rm -rf pkg
ls -l "$OUT/$FILE-v$V.pkg"

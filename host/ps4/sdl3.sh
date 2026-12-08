#!/bin/bash
# host/ps4/sdl3.sh <SDL3 source> <out dir> -- SDL3 for the PS4 (libSDL3.a), from the pinned release's own sources.
# host/ps4/env.sh says which environment it needs.
set -euo pipefail
SDL=$1
OUT=$2
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/env.sh"
S=$SDL/src
SRC=
for d in . atomic audio audio/dummy camera camera/dummy cpuinfo dialog dynapi events filesystem \
         filesystem/posix gpu gpu/vulkan haptic haptic/dummy hidapi io io/generic joystick joystick/virtual libm loadso/dummy locale \
         locale/dummy main main/generic misc misc/dummy power process process/dummy render render/software sensor \
         sensor/dummy stdlib storage storage/generic thread time time/unix timer timer/unix tray tray/dummy video \
         video/dummy video/yuv2rgb; do
    for f in $S/$d/*.c; do SRC="$SRC $f"; done
done
for f in thread/pthread/SDL_systhread thread/pthread/SDL_sysmutex thread/pthread/SDL_syscond \
         thread/pthread/SDL_sysrwlock thread/pthread/SDL_systls thread/generic/SDL_syssem dialog/dummy/SDL_dummydialog; do
    SRC="$SRC $S/$f.c"
done
SRC="$SRC $HERE/sdl_fs.c $HERE/sdl_ps4.c"
mkdir -p "$OUT/o"
export OUT SDL HERE PS4_CFLAGS PS4_CC
printf '%s\n' $SRC | xargs -P "${JOBS:-8}" -I{} sh -c '
  o="$OUT/o/$(printf %s "{}" | sed "s#.*/src/##; s#.*/host/##; s#[/.]#_#g").o"
  [ "$o" -nt "{}" ] || $PS4_CC $PS4_CFLAGS -w -DUSING_GENERATED_CONFIG_H -DDYNAPI_NEEDS_DLOPEN=1 -Dpthread_setschedparam=ps4_setschedparam -I"$HERE/include" -I"$SDL/include" -I"$SDL/src" -I"$SDL/src/video/khronos" -c "{}" -o "$o"'
rm -f "$OUT/libSDL3.a"
$PS4_AR rcs "$OUT/libSDL3.a" "$OUT"/o/*.o
ls -l "$OUT/libSDL3.a"

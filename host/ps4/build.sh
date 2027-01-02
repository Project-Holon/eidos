#!/bin/bash
# host/ps4/build.sh -- the PS4 program (eidos.elf) from the 64-bit route's generated C (docs/lp64.md):
#
#   bash host/ps4/build.sh <host build dir> <wabt source> <SDL3 source> <out dir> <Mesa build dir>
#
# <host build dir> is tools/build64.py's stage two (its game_*.c, game.h and gl_imports.c are the game; bw2_*.c and bw2.h
# too when the program has Black 2 and White 2 in it).
# host/ps4/env.sh says which environment it needs; host/ps4/sdl3.sh, run first, makes <out dir>/sdl3/libSDL3.a.
set -euo pipefail
SRC=$(cd "$1" && pwd)
WABT=$2/wasm2c
SDL3=$3
OUT=$4
MESA=$5                 # Mesa's RADV for the PS4, static libraries
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
. "$HERE/env.sh"
TC=$OO_PS4_TOOLCHAIN
mkdir -p "$OUT/game" "$OUT/host"
COMMON="$PS4_CFLAGS -w -ffunction-sections -DWASM_RT_MEMCHECK_GUARD_PAGES=1 -DWASM_RT_USE_MMAP=1
 -DWASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION=1 -DWASM_RT_SKIP_SIGNAL_RECOVERY=1
 -DWASM_RT_TRAP_HANDLER=host_trap -I$SRC -I$WABT"
COMMON=$(echo $COMMON)
HOSTF="$COMMON -I$ROOT/host -I$ROOT/install -I$ROOT/sdk -I$ROOT/engine/platform -I$SDL3/include"
MODULES=game
if [ -f "$SRC/bw2.h" ]; then
    MODULES="game bw2"
    HOSTF="$HOSTF -DHOST_TWO_MODULES=1"
fi
export PS4_CC COMMON HOSTF OUT

# 1. the game (what changed; all of it when the flags did)
if [ "$(cat "$OUT/game/flags.txt" 2>/dev/null)" != "$COMMON" ]; then
    rm -f "$OUT"/game/*.o
    printf '%s' "$COMMON" > "$OUT/game/flags.txt"
fi
for m in $MODULES; do ls "$SRC/$m"_*.c; done | xargs -P "${JOBS:-5}" -I{} sh -c '
  o=$OUT/game/$(basename {} .c).o
  [ "$o" -nt {} ] || $PS4_CC $COMMON -c {} -o "$o.tmp" && { [ ! -f "$o.tmp" ] || mv "$o.tmp" "$o"; } || { echo "FAIL {}"; exit 1; }'

# 2. the runtime and the host
cc() { $PS4_CC $HOSTF "${@:2}" -c "$1" -o "$OUT/host/$(echo "${1#$ROOT/}" | sed 's#^/##; s#[/.]#_#g').o"; }
rm -f "$OUT"/host/*.o
cc "$WABT/wasm-rt-mem-impl.c" -Dmmap=ps4_mmap -Dmprotect=ps4_mprotect -Dmunmap=ps4_munmap
cc "$ROOT/host/main.c" -Dmain=eidos_main
# (the numbers for the light on the battle's Pokemon, as host/CMakeLists.txt makes them)
python3 "$ROOT/tools/sun_data.py" "$ROOT/assets/battle-sun.dat" "$OUT/sun_words.c"
for f in "$OUT/sun_words.c" "$SRC/gl_imports.c" "$WABT/wasm-rt-impl.c" "$WABT/wasm-rt-exceptions-impl.c" \
         "$ROOT"/host/{fiber,par,net,wasi,sdl,sdl_gpu,speech,preview,preview_calls}.c "$ROOT"/install/{picker,location}.c \
         "$ROOT"/sdk/{plat_save,plat_dir,crash_log,discord_ipc}.c "$ROOT/engine/platform/font.c" "$HERE"/{main,screen,vmem,malloc,usb,cxx}.c; do
    cc "$f" "-DEIDOS_PS4_VERSION=\"$(cat "$HERE/version.txt")\""
done

for m in $MODULES; do
    $PS4_CC $HOSTF -DHOST_MODULE=$m "-DHOST_MODULE_HEADER=\"$m.h\"" -c "$ROOT/host/module.c" -o "$OUT/host/module_$m.o"
done

# 3. the program
WRAP=
for f in exit abort malloc calloc realloc free memalign _writev _write pthread_once; do WRAP="$WRAP --wrap=$f"; done
# Mesa's tables name their functions weakly, which alone takes none out of a library: this one whole (it has Mesa's Vulkan runtime too)
WHOLE="--whole-archive $MESA/src/amd/vulkan/libvulkan_radeon.a --no-whole-archive"
# (the toolchain's script knows thread-local data by its short names only)
sed 's/\*(\.tdata);/*(.tdata .tdata.*);/; s/\*(\.tbss);/*(.tbss .tbss.*);/' "$TC/link.x" > "$OUT/link.x"
$PS4_LD "$OUT"/host/*.o "$OUT"/game/*.o "$OUT/sdl3/libSDL3.a" $WHOLE --start-group $(find "$MESA/src" -name "*.a" ! -path "*/vulkan/libvulkan_radeon.a" ! -path "*/vulkan/runtime/*" ! -path "*/vulkan/wsi/*") --end-group -o "$OUT/eidos.elf" -m elf_x86_64 -pie \
    --script "$OUT/link.x" --eh-frame-hdr --gc-sections $WRAP -L"$TC/lib" -lc++ -lc++abi -lunwind -lc -lm -lclang_rt.builtins-x86_64 -lkernel -lSceVideoOut -lSceAudioOut -lScePad \
    -lSceUserService -lSceSystemService -lSceNet "$TC/lib/crt1.o"
ls -l "$OUT/eidos.elf"

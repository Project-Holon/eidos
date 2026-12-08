#!/bin/bash
# host/ps4/mesa.sh <Mesa source> <libdrm source> <out dir> -- RADV, Mesa's Vulkan driver, as static libraries for the
# PS4, in <out dir>/build.  The sources are tools/fetch_ps4.py's (Mesa with the PS4 changes; libdrm for its headers).
# host/ps4/env.sh says which environment it needs; besides that: ninja, pkg-config, bison, flex and
# glslangValidator.  Meson and the Python packages Mesa's build uses go in a venv of its own, <out dir>/venv.
set -euo pipefail
MESA=$(cd "$1" && pwd)
DRM=$(cd "$2" && pwd)
mkdir -p "$3"
OUT=$(cd "$3" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/env.sh"
TC=$OO_PS4_TOOLCHAIN
PS4_CC=$(command -v "$PS4_CC")
PS4_LD=$(command -v "$PS4_LD")

if [ ! -x "$OUT/venv/bin/meson" ]; then
    rm -rf "$OUT/venv"
    python3 -m venv "$OUT/venv"
    "$OUT/venv/bin/pip" -q install 'meson>=1.4' mako pyyaml packaging
fi
export PATH=$OUT/venv/bin:$PATH

mkdir -p "$OUT/pc"
cat > "$OUT/pc/libdrm_amdgpu.pc" <<END
Name: libdrm_amdgpu
Description: headers only
Version: 2.4.125
Cflags: -I$DRM -I$DRM/include/drm -I$DRM/amdgpu
Libs:
END

# a meson list of the words
list() { local s=; for w in "$@"; do s="$s,'$w'"; done; echo "[${s#,}]"; }
# (Mesa takes the PS4 for the FreeBSD it comes from: __FreeBSD__ stays, unlike in env.sh's flags)
C=(--target=x86_64-pc-freebsd12-elf -D_GNU_SOURCE -D__PS4__=1 -D__ORBIS__=1 -D__OPENORBIS__ -D__BSD_VISIBLE -D_BSD_SOURCE
   -fPIC -fshort-wchar -funwind-tables -march=btver2 -DPS4_WINSYS_DIAG=0 -isysroot "$TC"
   -include "$HERE/include/ps4_compat.h" "-I$HERE/include" -isystem "$HERE/mesa"
   "-I$DRM" "-I$DRM/include/drm" -isystem "$TC/include")
LD=("-fuse-ld=$PS4_LD" -nostdlib -Wl,-m,elf_x86_64 -Wl,-pie -Wl,--eh-frame-hdr "-Wl,--script,$TC/link.x" "-L$TC/lib"
    "$TC/lib/crt1.o" "-Wl,--sysroot=$TC" -lkernel -lc -lclang_rt.builtins-x86_64)
cat > "$OUT/cross.ini.new" <<END
[binaries]
c = '$PS4_CC'
cpp = '${PS4_CC%clang}clang++'
ar = 'ar'
strip = 'strip'
pkg-config = 'pkg-config'
[properties]
needs_exe_wrapper = true
pkg_config_libdir = '$OUT/pc'
[built-in options]
c_args = $(list "${C[@]}")
cpp_args = $(list -nostdinc++ -isystem "$TC/include/c++/v1" "${C[@]}")
c_link_args = $(list "${LD[@]}")
cpp_link_args = $(list "${LD[@]}" -lc++ -lc++abi -lunwind)
[host_machine]
system = 'freebsd'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
END
# configured again only when what it is configured with changed
if ! cmp -s "$OUT/cross.ini.new" "$OUT/cross.ini" || [ ! -f "$OUT/build/build.ninja" ]; then
    rm -rf "$OUT/build"
    mv "$OUT/cross.ini.new" "$OUT/cross.ini"        # (ninja reads it again)
    OFF=
    for o in llvm gles1 gles2 glx egl gbm zstd zlib expat xmlconfig valgrind libunwind lmsensors shader-cache spirv-tools; do
        OFF="$OFF -D$o=disabled"
    done
    # (radv-build-id: any 20 bytes; the driver would read its own from the program file)
    meson setup "$OUT/build" "$MESA" --cross-file "$OUT/cross.ini" -Dbuildtype=release -Db_ndebug=true \
        -Ddefault_library=static -Dvulkan-drivers=amd -Dgallium-drivers= -Dplatforms= -Damd-use-llvm=false -Dopengl=false \
        $OFF -Dbuild-tests=false -Dvulkan-layers= -Dtools= -Dvideo-codecs= -Dperfetto=false -Dselinux=false \
        -Dradv-build-id=26088000000000000000000000000000000000e1
fi
rm -f "$OUT/cross.ini.new"
S=src
ninja -C "$OUT/build" $S/amd/vulkan/libvulkan_radeon.a $S/amd/addrlib/libaddrlib.a $S/amd/common/libamd_common.a \
    $S/amd/compiler/libaco.a $S/c11/impl/libmesa_util_c11.a $S/compiler/libcompiler.a $S/compiler/nir/libnir.a \
    $S/compiler/spirv/libvtn.a $S/util/blake3/libblake3.a $S/util/libmesa_util.a $S/util/libmesa_util_clflush.a \
    $S/util/libmesa_util_clflushopt.a $S/util/libmesa_util_simd.a $S/util/libparson.a $S/util/libxmlconfig.a \
    $S/vulkan/runtime/libvulkan_instance.a $S/vulkan/runtime/libvulkan_runtime.a $S/vulkan/util/libvulkan_util.a \
    $S/vulkan/wsi/libvulkan_wsi.a

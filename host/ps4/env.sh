# The PS4 build's tools, for the scripts beside this file.
#   OO_PS4_TOOLCHAIN   OpenOrbis's PS4Toolchain folder
#   PS4_LLVM           a folder with clang and ld.lld (default: Ubuntu's clang 18, else the PATH's)
PS4_HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
: "${OO_PS4_TOOLCHAIN:?OO_PS4_TOOLCHAIN: the folder of the OpenOrbis toolchain}"
if [ -z "${PS4_LLVM:-}" ] && [ -x /usr/lib/llvm-18/bin/clang ]; then PS4_LLVM=/usr/lib/llvm-18/bin; fi
PS4_CC=${PS4_LLVM:+$PS4_LLVM/}clang
PS4_LD=${PS4_LLVM:+$PS4_LLVM/}ld.lld
PS4_AR=${PS4_AR:-ar}
# __FreeBSD__ undefined: the C library is musl, and what SDL and the rest take from a FreeBSD's is not there.
PS4_CFLAGS="--target=x86_64-pc-freebsd12-elf -U__FreeBSD__ -D__PS4__=1 -D__ORBIS__=1 -fshort-wchar -march=btver2 -O2 -fPIC
 -funwind-tables -isysroot $OO_PS4_TOOLCHAIN -I$PS4_HERE/include -isystem $OO_PS4_TOOLCHAIN/include
 -include $PS4_HERE/include/ps4_compat.h"
PS4_CFLAGS=$(echo $PS4_CFLAGS)

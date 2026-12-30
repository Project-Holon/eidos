#!/usr/bin/env python3
"""
tools/build64.py -- the 64-bit game program, both stages (docs/lp64.md,
"The wasm32 configuration's architecture").

    python tools/build64.py --build-dir build64 [--release]
        [--aletheia-root DIR] [--data-root DIR] [--sdl3-prefix DIR]
        [--cc HOST-CC] [--relay URL] [--fetch] [--fast] [--parts N]
        [--host-jobs N] [--generate] [--define NAME=VALUE]
        [--game black2|white2 --black-root DIR --black-extract DIR]

--game builds Black 2 or White 2 (games/bw2, docs/bw2.md): --aletheia-root and
--data-root are then that game's, --black-root is Black's source tree and
--black-extract the folder of Black's extracted programs; a release needs
neither --data-root nor --black-extract.  The module is
BUILD/module/eidos_bw2.wasm and the program eidos_black2 or eidos_white2.

--fast is for testing: the generated C at -O1, in 96 smaller files, 8
compiled at once.  Releases keep the default (-O2, 32 files, 4 at once).

Stage one configures this project for wasm32 with wasi-sdk and builds the
module (BUILD/module/eidos_boot.wasm).  Stage two configures host/ with the
host's C compiler and builds the program (BUILD/host/eidos[.exe]) from the
module: wasm-opt, wasm2c, the generated C, wasm2c's runtime, host/ and SDL3.
--generate stops at the generated C, for a console's own build of it
(tools/build_ps4.py); SDL3 is then only its headers.

The toolchain comes from tools/fetch_wasm.py's cache (--fetch fetches it
first); SDL3 from --sdl3-prefix, else tools/fetch_sdl.py's cache (MinGW on
Windows), else the system's (pkg-config's prefix).  Standard library only.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# The game's C relies on wrapping arithmetic and loose aliasing, as the DS
# compiler gave it (the native build's flags, docs/building.md).
MODULE_FLAGS = "-O2 -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -D_GNU_SOURCE"


def run(args, **kw):
    print("+ " + " ".join(args), flush=True)
    subprocess.check_call(args, **kw)


def patch_mismatches(text):
    """The functions wasm-ld reports with another signature in an overlay
    patch (stubs/ov/patch_*.c) than in the game's code, both with their
    parameters spelled out, differing in them.  Through the overlay slots
    (fpcast-emu) such a call is adapted, not trapped: an aggregate passed or
    returned by value on one side and through a hidden pointer on the other
    shifts every argument (the Sand Tomb Bad Egg: a patch's one-member union
    SickCont made BTL_POKEPARAM_GetSickContRaw write over the Pokemon's
    battle data).  A side with no parameters is a declaration without a
    prototype, and a difference in the return only is not counted."""
    out, cur = [], None
    for line in text.splitlines():
        m = re.search(r"function signature mismatch: (\S+)", line)
        if m:
            cur = [m.group(1)]
            out.append(cur)
            continue
        m = re.search(r">>> defined as \(([^)]*)\) -> \S+ in (.*)", line)
        if m and cur is not None:
            cur.append((m.group(1).replace(" ", ""), m.group(2).strip()))
    bad = []
    for f in out:
        defs = f[1:]
        if not any("patch_" in o for _, o in defs):
            continue
        params = {p for p, _ in defs if p}
        if len(params) > 1:
            bad.append(f)
    return bad


def run_module_build(args):
    """The module's build, its output shown as it comes and read for
    patch_mismatches() afterwards: one found fails the build."""
    print("+ " + " ".join(args), flush=True)
    p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                         encoding="utf-8", errors="replace")
    seen = []
    for line in p.stdout:
        sys.stdout.write(line)
        seen.append(line)
    if p.wait() != 0:
        raise subprocess.CalledProcessError(p.returncode, args)
    bad = patch_mismatches("".join(seen))
    if bad:
        for f in bad:
            print("build64: %s has another signature in a patch:" % f[0], file=sys.stderr)
            for params, obj in f[1:]:
                print("    (%s) in %s" % (params, obj), file=sys.stderr)
        sys.exit("build64: an overlay patch's prototype or type differs from the game's "
                 "(a struct or union must be declared whole: its shape decides how it is passed)")


def tool_paths(fetch):
    cmd = [sys.executable, os.path.join(ROOT, "tools", "fetch_wasm.py")]
    if not fetch:
        cmd.append("--locate")
    p = subprocess.run(cmd, capture_output=True, text=True)
    if fetch:
        sys.stdout.write(p.stdout)
        sys.stderr.write(p.stderr)
    paths = dict(line.split("=", 1) for line in p.stdout.splitlines() if "=" in line)
    need = ("WASI_SDK_PREFIX", "WASM_OPT", "WABT_ROOT", "WASM2C")
    missing = [k for k in need if k not in paths]
    if missing:
        sys.exit("build64: no %s; run python tools/fetch_wasm.py (or pass --fetch)"
                 % ", ".join(missing))
    return paths


def sdl3_prefix(arg):
    if arg:
        return arg
    if sys.platform.startswith("win"):
        p = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "fetch_sdl.py"),
                            "--locate", "mingw", "--arch", "x64"],
                           capture_output=True, text=True)
        if p.returncode == 0 and p.stdout.strip():
            return p.stdout.strip().splitlines()[-1]
        sys.exit("build64: no SDL3 for MinGW x64; run python tools/fetch_sdl.py --flavor mingw")
    p = subprocess.run(["pkg-config", "--variable=prefix", "sdl3"], capture_output=True, text=True)
    if p.returncode == 0 and p.stdout.strip():
        return p.stdout.strip()
    sys.exit("build64: no SDL3 found; pass --sdl3-prefix")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--release", action="store_true", help="EIDOS_RELEASE=ON in stage one")
    ap.add_argument("--aletheia-root")
    ap.add_argument("--data-root")
    ap.add_argument("--sdl3-prefix")
    ap.add_argument("--cc", help="the host's C compiler for stage two")
    ap.add_argument("--relay", default=None, help="EIDOS_DEFAULT_RELAY")
    ap.add_argument("--discord-app-id", default=None, help="EIDOS_DISCORD_APP_ID")
    ap.add_argument("--host-opt", default="-O2", help="wasm-opt's level (EIDOS_HOST_OPT)")
    ap.add_argument("--fetch", action="store_true", help="fetch the toolchain first")
    ap.add_argument("--fast", action="store_true",
                    help="a quick build for testing: the generated C at -O1, in "
                         "more, smaller files, more of them at once (releases "
                         "keep -O2)")
    ap.add_argument("--parts", type=int, default=None,
                    help="how many C files wasm2c writes (EIDOS_HOST_PARTS); "
                         "smaller files need less memory each")
    ap.add_argument("--host-jobs", type=int, default=None,
                    help="stage two's parallel compiles: each generated file takes "
                         "1-2 GB to compile")
    ap.add_argument("--module-jobs", type=int, default=None,
                    help="stage one's parallel compiles (the build tool's own number without it)")
    ap.add_argument("--generate", action="store_true",
                    help="stage two writes the generated C and compiles none of it")
    ap.add_argument("--access-tests", action="store_true",
                    help="build the test tools of the speech in (EIDOS_ACCESS_TESTS, docs/test-switches.md)")
    ap.add_argument("--define", action="append", default=[], metavar="NAME=VALUE",
                    help="a macro for the module's C")
    ap.add_argument("--game", choices=("black2", "white2"), help="Black 2 or White 2 in the place of Black and White")
    ap.add_argument("--black-root", help="--game: Black's source tree (EIDOS_BLACK_ROOT)")
    ap.add_argument("--black-extract", help="--game: Black's extracted programs (EIDOS_BLACK_EXTRACT); "
                    "without them the shared patches are not compared")
    a = ap.parse_args()
    if a.game:
        # (a release has no game data in it and is built without any)
        lacks = [o for o, v in (("--aletheia-root", a.aletheia_root), ("--data-root", a.data_root or a.release),
                                ("--black-root", a.black_root)) if not v]
        if lacks:
            ap.error("--game needs %s" % ", ".join(lacks))
    target = "eidos_bw2" if a.game else "eidos_boot"
    # the release build: 32 files of 1-2 GB each to compile, 4 at a time;
    # the quick one: 96 smaller files at -O1, which need much less memory
    # each, so 8 at a time
    parts = a.parts if a.parts is not None else (96 if a.fast else 32)
    jobs = a.host_jobs if a.host_jobs is not None else (8 if a.fast else 4)

    module_jobs = ["--parallel", str(a.module_jobs)] if a.module_jobs else []

    t = tool_paths(a.fetch)
    sdl = sdl3_prefix(a.sdl3_prefix)
    build = os.path.abspath(a.build_dir)
    mod, host = os.path.join(build, "module"), os.path.join(build, "host")
    gen = ["-G", "Ninja"] if shutil.which("ninja") else []

    # stage one: the module
    sdk = t["WASI_SDK_PREFIX"]
    args = ["cmake", "-S", ROOT, "-B", mod] + gen + [
        "-DCMAKE_TOOLCHAIN_FILE=%s/share/cmake/wasi-sdk-p1.cmake" % sdk,
        "-DWASI_SDK_PREFIX=%s" % sdk,
        "-DCMAKE_C_FLAGS=%s" % " ".join([MODULE_FLAGS] + ["-D" + d for d in a.define]),
        "-DEIDOS_OVERLAYS=ALL",
        # the code mods' runtime (cmake/wamr/wasi) is in the module
        "-DEIDOS_WASM=ON",
        "-DEIDOS_RELEASE=%s" % ("ON" if a.release else "OFF"),
        # SDL3's headers (the module's SDL calls are the host's imports):
        # cmake/sdl3.cmake takes them from fetch_sdl.py's MinGW package
        "-DEIDOS_SDL_FETCH=ON"]
    if a.game:
        args += ["-DEIDOS_GAME=bw2", "-DEIDOS_BW2_VERSION=%s" % a.game,
                 "-DEIDOS_BLACK_ROOT=%s" % a.black_root, "-DEIDOS_BLACK_EXTRACT=%s" % (a.black_extract or "")]
    else:
        args += ["-DEIDOS_BOOT=ON", "-DEIDOS_BOOT_ALL_GAME=ON",
                 # the relay's TLS (cmake/mbedtls_wasm.h)
                 "-DEIDOS_TLS=ON",
                 "-DEIDOS_ACCESS_TESTS=%s" % ("ON" if a.access_tests else "OFF")]
    # Mbed TLS's and WAMR's sources, where their fetch scripts keep them
    # (the module's defaults would look under $HOME, which a Windows host
    # lacks); each script's last line is the folder
    for script, var in (("fetch_mbedtls.py", "EIDOS_MBEDTLS_ROOT"),
                        ("fetch_wamr.py", "EIDOS_WAMR_ROOT")):
        p = subprocess.run([sys.executable, os.path.join(ROOT, "tools", script)],
                           capture_output=True, text=True)
        if p.returncode == 0 and p.stdout.strip():
            args.append("-D%s=%s" % (var, p.stdout.strip().splitlines()[-1]))
    if a.aletheia_root:
        args.append("-DALETHEIA_ROOT=%s" % a.aletheia_root)
    if a.data_root:
        args.append("-DBW_DATA_ROOT=%s" % a.data_root)
    if a.relay is not None:
        args.append("-DEIDOS_DEFAULT_RELAY=%s" % a.relay)
    run(args)
    run_module_build(["cmake", "--build", mod, "--target", target] + module_jobs)
    # a weak function called with another type than the game's counts as
    # absent in the module, without an error
    run([sys.executable, os.path.join(ROOT, "tools", "wasm_weakcheck.py"),
         os.path.join(mod, target + ".wasm"), os.path.join(mod, "CMakeFiles")])

    # stage two: the program
    args = ["cmake", "-S", os.path.join(ROOT, "host"), "-B", host] + gen + [
        "-DEIDOS_WASM_MODULE=%s" % os.path.join(mod, target + ".wasm"),
        "-DWABT_ROOT=%s" % t["WABT_ROOT"], "-DWASM2C=%s" % t["WASM2C"],
        "-DWASM_OPT=%s" % t["WASM_OPT"], "-DSDL3_PREFIX=%s" % sdl,
        "-DEIDOS_HOST_OPT=%s" % a.host_opt,
        "-DCMAKE_C_FLAGS=%s" % ("-O1" if a.fast else "-O2"),
        "-DEIDOS_HOST_PARTS=%d" % parts,
        "-DEIDOS_HOST_WINDOWED=%s" % ("ON" if a.release else "OFF")]
    if a.game:
        args.append("-DEIDOS_HOST_PROGRAM=eidos_%s" % a.game)
    if a.discord_app_id is not None:
        args.append("-DEIDOS_DISCORD_APP_ID=%s" % a.discord_app_id)
    if a.cc:
        args.append("-DCMAKE_C_COMPILER=%s" % a.cc)
    run(args)
    if a.generate:
        run(["cmake", "--build", host, "--target", "game_0.c", "gl_imports.c"])
        return 0
    run(["cmake", "--build", host, "--parallel", str(jobs)])
    return 0


if __name__ == "__main__":
    sys.exit(main())

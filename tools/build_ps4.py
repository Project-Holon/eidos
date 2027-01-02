#!/usr/bin/env python3
"""
tools/build_ps4.py -- the PS4 package, from nothing (docs/consoles.md,
"The PS4 build").  On Linux:

    python3 tools/build_ps4.py --build-dir build-ps4
        [--aletheia-root DIR] [--epigonoi-root DIR] [--jobs N] [--release]

--epigonoi-root: Black 2 and White 2's source tree; the program then plays the
four games.

--release: on a machine with no ROM (docs/release.md), as for tools/build64.py.

What the build takes from other projects is downloaded the first time, into
caches outside the repository (tools/fetch_wasm.py, fetch_mbedtls.py,
fetch_wamr.py, fetch_sdl.py and fetch_ps4.py; the last says what the PS4's
are and under which licences).  Then:

  1. the game as C: build64.py --generate                 BUILD/game64
  2. the Vulkan driver: host/ps4/mesa.sh                  BUILD/mesa
  3. SDL3: host/ps4/sdl3.sh                               BUILD/ps4/sdl3
  4. the program: host/ps4/build.sh                       BUILD/ps4/eidos.elf
  5. the package: host/ps4/package.sh                     BUILD/Eidos-PS4-v*.pkg

A second run repeats only what changed.  PS4_LLVM is the folder of clang 18
and lld 18 (Ubuntu's /usr/lib/llvm-18/bin, unless it says another).
"""

import argparse
import glob
import hashlib
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PS4 = os.path.join(ROOT, 'host', 'ps4')


def run(args, **kw):
    print('+ ' + ' '.join(args), flush=True)
    subprocess.check_call(args, **kw)


def lines(script, *args):
    """What tools/script prints, for its folders; its downloads are said as they come."""
    cmd = [sys.executable, os.path.join(ROOT, 'tools', script)] + list(args)
    print('+ ' + ' '.join(cmd), flush=True)
    p = subprocess.run(cmd, stdout=subprocess.PIPE, text=True)
    if p.returncode != 0 or not p.stdout.strip():
        sys.exit('build_ps4: %s failed' % script)
    return p.stdout.strip().splitlines()


def folders(text):
    return dict(line.split('=', 1) for line in text if '=' in line)


def generated(folder):
    """The game's generated C: {file: (its contents' hash, its time)}."""
    files = {}
    for path in glob.glob(os.path.join(folder, 'game*.[ch]')) + glob.glob(os.path.join(folder, 'bw2*.[ch]')):
        with open(path, 'rb') as f:
            files[path] = (hashlib.sha256(f.read()).digest(), os.stat(path).st_mtime_ns)
    return files


def keep_times(before, after):
    """wasm2c writes every file again: those that came out the same get their time back, so
    host/ps4/build.sh compiles only the others (all of them when a header changed)."""
    def same(path):
        return path in before and before[path][0] == after[path][0]
    if all(same(p) for p in after if p.endswith('.h')):
        for p in after:
            if same(p):
                os.utime(p, ns=(before[p][1], before[p][1]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--build-dir', required=True)
    ap.add_argument('--aletheia-root')
    ap.add_argument('--epigonoi-root', help='Black 2 and White 2 in the program too (tools/build64.py)')
    ap.add_argument('--release', action='store_true', help='build with no game data (tools/build64.py)')
    ap.add_argument('--black-extract')
    ap.add_argument('--bw2-data-root')
    ap.add_argument('--relay', help='EIDOS_DEFAULT_RELAY (tools/build64.py)')
    ap.add_argument('--jobs', type=int, default=5,
                    help="parallel compiles of the game's C, which take 1 GB or so each")
    a = ap.parse_args()
    build = os.path.abspath(a.build_dir)
    out = os.path.join(build, 'ps4')
    os.makedirs(out, exist_ok=True)

    wasm = folders(lines('fetch_wasm.py'))
    lines('fetch_mbedtls.py')
    lines('fetch_wamr.py')
    sdl = lines('fetch_sdl.py', '--flavor', 'source')[-1].split(' ready in ')[-1]
    ps4 = folders(lines('fetch_ps4.py'))
    env = dict(os.environ, JOBS=str(a.jobs), **ps4)

    game = os.path.join(build, 'game64')
    args = [sys.executable, os.path.join(ROOT, 'tools', 'build64.py'), '--build-dir', game,
            '--generate', '--define', 'EIDOS_PS4=1', '--parts', '96', '--sdl3-prefix', sdl]
    if a.release:
        args.append('--release')
    if a.aletheia_root:
        args += ['--aletheia-root', os.path.abspath(a.aletheia_root)]
    for option in ('epigonoi_root', 'black_extract', 'bw2_data_root'):
        if getattr(a, option):
            args += ['--' + option.replace('_', '-'), os.path.abspath(getattr(a, option))]
    if a.relay:
        args += ['--relay', a.relay]
    before = generated(os.path.join(game, 'host'))
    run(args)
    keep_times(before, generated(os.path.join(game, 'host')))

    def sh(script, *args):
        run(['bash', os.path.join(PS4, script)] + list(args), env=env)

    mesa = os.path.join(build, 'mesa')
    sh('mesa.sh', ps4['MESA_SOURCE'], ps4['LIBDRM_SOURCE'], mesa)
    sh('sdl3.sh', sdl, os.path.join(out, 'sdl3'))
    sh('build.sh', os.path.join(game, 'host'), wasm['WABT_ROOT'], sdl, out, os.path.join(mesa, 'build'))
    sh('package.sh', os.path.join(out, 'eidos.elf'), build)
    return 0


if __name__ == '__main__':
    sys.exit(main())

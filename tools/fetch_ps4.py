#!/usr/bin/env python3
"""
tools/fetch_ps4.py -- what the PS4 build needs of other projects, from
those projects, into a cache outside the repository (docs/consoles.md,
"The PS4 build").  None of it is part of eidos, and each has its own
licence:

  OpenOrbis toolchain 0.5.4   the PS4's C library, headers, linker script and
                              package tools (GPL-3.0)
  Mesa 26.0.8                 RADV, the Vulkan driver (MIT, for the most part)
  the PS4 changes to Mesa     a patch and one file, from TriAevumPS4 at a
                              pinned commit (a GPL-3.0 project)
  libdrm 2.4.125              headers only (MIT)
  OpenSSL 1.1.1f              Ubuntu 20.04's library, which OpenOrbis's
                              PkgTool loads (OpenSSL licence)

Each download is verified against a SHA-256 below.  Mesa's tree is the
release's with the PS4 changes applied, and the driver's log files put
under /data/eidos.  It needs `patch` and `dpkg-deb`, and runs on Linux.

The cache is --cache, else the EIDOS_PS4_CACHE environment variable, else
$XDG_CACHE_HOME/eidos/ps4 or ~/.cache/eidos/ps4.

The last lines it prints are the folders, as NAME=folder:
OO_PS4_TOOLCHAIN, MESA_SOURCE, LIBDRM_SOURCE, PS4_LIBSSL.

usage: fetch_ps4.py [--cache DIR]
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import time
import urllib.request

TRIAEVUM = ('https://raw.githubusercontent.com/dsxmello/TriAevumPS4/'
            'b13a05e8e5fbf51f30500be8e2c4a379b4f235b5/ps4/')
# name in downloads/: (URL, SHA-256)
FILES = {
    'openorbis-0.5.4-llvm-18.tar.gz': (
        'https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/download/'
        'v0.5.4/toolchain-llvm-18.tar.gz',
        '3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526'),
    'mesa-26.0.8.tar.xz': (
        'https://archive.mesa3d.org/mesa-26.0.8.tar.xz',
        'caf1c0061a68e88dfa74967a7e780c0e85d65b6c4e334cd69095a5dc54ad78bc'),
    'mesa-26.0.8-ps4.patch': (
        TRIAEVUM + 'patches/mesa-26.0.8-ps4.patch',
        'e467629f1abed675a1a3eae6c3df62441501101f62181f2c9fcefae74c4ee556'),
    'ac_ps4_drm.c': (
        TRIAEVUM + 'tools/ac_ps4_drm.c',
        '513ef9f8d82118a0bd457675186927745cae6206d10d6a3bea7528597ab49385'),
    'libdrm-2.4.125.tar.xz': (
        'https://dri.freedesktop.org/libdrm/libdrm-2.4.125.tar.xz',
        'd4bae92797a50f81a93524762e0410a49cd84cfa0f997795bc0172ac8fb1d96a'),
    'libssl1.1_1.1.1f-1ubuntu2_amd64.deb': (
        'https://launchpad.net/ubuntu/+archive/primary/+files/'
        'libssl1.1_1.1.1f-1ubuntu2_amd64.deb',
        '09ee28588a1fb5613ddc6c26a992d5a76931b3cf22c022930da413a5e580599e'),
}
# Other official addresses of the same files, for when the first refuses.
# (archive.ubuntu.com and security.ubuntu.com answer Python's downloader with
# 403: Launchpad and the snapshots have the same packages.)
MIRRORS = {
    'mesa-26.0.8.tar.xz': ('https://mesa.freedesktop.org/archive/mesa-26.0.8.tar.xz',),
    'libdrm-2.4.125.tar.xz': (
        'https://launchpad.net/ubuntu/+archive/primary/+files/libdrm_2.4.125.orig.tar.xz',),
    'libssl1.1_1.1.1f-1ubuntu2_amd64.deb': (
        'https://snapshot.ubuntu.com/ubuntu/20260101T000000Z/pool/main/o/openssl/'
        'libssl1.1_1.1.1f-1ubuntu2_amd64.deb',),
}


def cache_dir():
    env = os.environ.get('EIDOS_PS4_CACHE')
    if env:
        return env
    base = os.environ.get('XDG_CACHE_HOME') or os.path.expanduser('~/.cache')
    return os.path.join(base, 'eidos', 'ps4')


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def download(cache, name):
    url, want = FILES[name]
    path = os.path.join(cache, 'downloads', name)
    if os.path.exists(path) and sha256(path) == want:
        return path
    tmp = path + '.part'
    urls = [url, *MIRRORS.get(name, ())]
    tries = [u for _ in range(3) for u in urls]
    for n, u in enumerate(tries):
        print('fetch_ps4: downloading', u, file=sys.stderr, flush=True)
        try:
            urllib.request.urlretrieve(u, tmp)
            break
        except OSError as e:
            print('fetch_ps4: %s: %s' % (u, e), file=sys.stderr, flush=True)
            if n + 1 == len(tries):
                sys.exit('fetch_ps4: %s could not be downloaded' % name)
            time.sleep(10)
    got = sha256(tmp)
    if got != want:
        os.remove(tmp)
        sys.exit('fetch_ps4: %s has SHA-256 %s, expected %s' % (name, got, want))
    os.replace(tmp, path)
    return path


def untar(archive, to):
    with tarfile.open(archive) as t:
        t.extractall(to, filter='data')


def tree(cache, name, stamp, make):
    """The folder cache/name, which make(scratch) fills; only a whole one gets the name."""
    root = os.path.join(cache, name)
    mark = os.path.join(root, '.eidos-sha256')
    if os.path.exists(mark):
        with open(mark) as f:
            if f.read() == stamp:
                return root
    print('fetch_ps4: unpacking', name, flush=True)
    scratch = root + '.part'
    for d in (scratch, root):
        shutil.rmtree(d, ignore_errors=True)
    os.makedirs(scratch)
    made = make(scratch)
    with open(os.path.join(made, '.eidos-sha256'), 'w') as f:
        f.write(stamp)
    os.rename(made, root)
    shutil.rmtree(scratch, ignore_errors=True)
    return root


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--cache')
    cache = os.path.abspath(ap.parse_args().cache or cache_dir())
    for tool in ('patch', 'dpkg-deb'):
        if not shutil.which(tool):
            sys.exit('fetch_ps4: no %s on the PATH' % tool)
    os.makedirs(os.path.join(cache, 'downloads'), exist_ok=True)
    f = {name: download(cache, name) for name in FILES}

    def stamp(*names):
        return '\n'.join(FILES[n][1] for n in names) + '\n'

    def openorbis(d):
        untar(f['openorbis-0.5.4-llvm-18.tar.gz'], d)
        return os.path.join(d, 'OpenOrbis')

    def mesa(d):
        untar(f['mesa-26.0.8.tar.xz'], d)
        src = os.path.join(d, 'mesa-26.0.8')
        subprocess.check_call(['patch', '-s', '-p1', '-d', src,
                               '-i', f['mesa-26.0.8-ps4.patch']])
        with open(f['ac_ps4_drm.c'], encoding='utf-8') as i:
            text = i.read()
        with open(os.path.join(src, 'src', 'amd', 'common', 'ac_ps4_drm.c'), 'w',
                  encoding='utf-8') as o:
            o.write(text.replace('/data/DolphinPS4', '/data/eidos'))
        return src

    def libdrm(d):
        untar(f['libdrm-2.4.125.tar.xz'], d)
        return os.path.join(d, 'libdrm-2.4.125')

    def libssl(d):
        subprocess.check_call(['dpkg-deb', '-x', f['libssl1.1_1.1.1f-1ubuntu2_amd64.deb'], d])
        return os.path.join(d, 'usr', 'lib', 'x86_64-linux-gnu')

    oo = tree(cache, 'openorbis-0.5.4', stamp('openorbis-0.5.4-llvm-18.tar.gz'), openorbis)
    ms = tree(cache, 'mesa-26.0.8-ps4',
              stamp('mesa-26.0.8.tar.xz', 'mesa-26.0.8-ps4.patch', 'ac_ps4_drm.c'), mesa)
    dr = tree(cache, 'libdrm-2.4.125', stamp('libdrm-2.4.125.tar.xz'), libdrm)
    ss = tree(cache, 'libssl-1.1.1f', stamp('libssl1.1_1.1.1f-1ubuntu2_amd64.deb'), libssl)
    print('OO_PS4_TOOLCHAIN=' + os.path.join(oo, 'PS4Toolchain'))
    print('MESA_SOURCE=' + ms)
    print('LIBDRM_SOURCE=' + dr)
    print('PS4_LIBSSL=' + ss)
    return 0


if __name__ == '__main__':
    sys.exit(main())

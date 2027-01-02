#!/usr/bin/env python3
"""
tools/fetch_prism.py -- Prism, the library the speech goes through
(host/speech.c, docs/accessibility.md), for a release package.

It takes the official release from https://github.com/ethindp/prism, checks it
against the SHA-256 recorded below, and keeps what a package needs: the one
library file, Prism's notice, and the licence texts of Prism and of the parts
inside it.  A build does not need any of it; eidos loads the file at run time.

    python tools/fetch_prism.py windows      # prints the folder; so does linux
    python tools/fetch_prism.py --self-test  # no network

The folder is <cache>/prism-<version>-<system>: the library, and `licenses`.
The cache is --cache, EIDOS_PRISM_CACHE, or `prism` beside the SDL cache
(tools/fetch_sdl.py).  A newer version: change VERSION and put the hashes that
GitHub shows for its files into PACKAGES; Prism's own licence asks that the
notice in the package names the version shipped (SOURCE below).
Standard library only.
"""

import argparse
import os
import shutil
import sys
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fetch_sdl                                                    # noqa: E402

VERSION = "0.18.4"
RELEASE = "https://github.com/ethindp/prism/releases/download/v%s/" % VERSION

# system -> (archive, SHA-256, the library in it)
PACKAGES = {
    "windows": ("prism-windows-x64.zip",
                "623ab4d0efb00d0cd278ed9e6c79c96b60951d285bf2ba8524ce4b718d003520",
                "dynamic/release/bin/prism.dll"),
    "linux": ("prism-linux-x64.zip",
              "a779b010d291f6148a2b99d4459fb92547a1715922296b4b86ee135318d1356d",
              "dynamic/release/lib/libprism.so"),
}

SOURCE = """Prism %(v)s, https://github.com/ethindp/prism
Mozilla Public License 2.0 (prism/mpl-2.0.txt). Unchanged: the file of the official release.
Source code of this version: https://github.com/ethindp/prism/tree/v%(v)s
NOTICE names the parts of other projects inside it. Their licences are in the folders here.
""" % {"v": VERSION}


def unpack(archive, system, target):
    """The library and its licences out of the release, complete or not at all."""
    library = PACKAGES[system][2]
    scratch = tempfile.mkdtemp(prefix=".unpack-", dir=os.path.dirname(target))
    try:
        with zipfile.ZipFile(archive) as z:
            names = z.namelist()
            fetch_sdl.check_paths(names)
            texts = [n for n in names if n.startswith("LICENSES/") and not n.endswith("/")]
            if library not in names or "NOTICE" not in names or "LICENSES/prism/mpl-2.0.txt" not in texts:
                raise SystemExit("fetch_prism: %s does not hold what it should" % os.path.basename(archive))
            for name, at in [(library, os.path.basename(library)), ("NOTICE", "licenses/NOTICE.txt")] + \
                            [(n, "licenses/" + n[len("LICENSES/"):]) for n in texts]:
                out = os.path.join(scratch, *at.split("/"))
                os.makedirs(os.path.dirname(out), exist_ok=True)
                with z.open(name) as src, open(out, "wb") as dst:
                    shutil.copyfileobj(src, dst)
        with open(os.path.join(scratch, "licenses", "SOURCE.txt"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(SOURCE)
        if os.path.isdir(target):
            shutil.rmtree(target)
        os.replace(scratch, target)
        with open(os.path.join(target, fetch_sdl.STAMP), "w") as fh:
            fh.write(PACKAGES[system][1] + "\n")
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def fetch(cache, system):
    name, digest, _ = PACKAGES[system]
    target = os.path.join(cache, "prism-%s-%s" % (VERSION, system))
    if fetch_sdl.stamped(target, digest):
        return target
    os.makedirs(os.path.join(cache, "downloads"), exist_ok=True)
    archive = os.path.join(cache, "downloads", "%s-%s" % (VERSION, name))
    if not os.path.isfile(archive):
        fetch_sdl.download(RELEASE + name, archive)
    if fetch_sdl.sha256_file(archive) != digest:
        os.remove(archive)
        raise SystemExit("fetch_prism: SHA-256 mismatch for %s; the download was deleted" % name)
    unpack(archive, system, target)
    return target


def self_test():
    with tempfile.TemporaryDirectory() as tmp:
        archive, target = os.path.join(tmp, "a.zip"), os.path.join(tmp, "out")
        members = [PACKAGES["windows"][2], "NOTICE", "LICENSES/prism/mpl-2.0.txt", "LICENSES/fmt/LICENSE", "static/x.lib"]
        with zipfile.ZipFile(archive, "w") as z:
            for m in members:
                z.writestr(m, m)
        unpack(archive, "windows", target)
        got = sorted(os.path.relpath(os.path.join(d, f), target).replace("\\", "/")
                     for d, _, files in os.walk(target) for f in files)
        want = sorted([fetch_sdl.STAMP, "prism.dll", "licenses/NOTICE.txt", "licenses/SOURCE.txt",
                       "licenses/prism/mpl-2.0.txt", "licenses/fmt/LICENSE"])
        if got != want:
            raise SystemExit("self-test: %s" % got)
        with zipfile.ZipFile(archive, "w") as z:
            z.writestr(members[0], "")
        try:
            unpack(archive, "windows", target)
        except SystemExit:
            pass
        else:
            raise SystemExit("self-test: a release without its licences was taken")
    print("fetch_prism: self-test ok")


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("system", nargs="?", choices=sorted(PACKAGES))
    ap.add_argument("--cache", default=os.environ.get("EIDOS_PRISM_CACHE")
                    or os.path.join(os.path.dirname(fetch_sdl.default_cache()), "prism"))
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args(argv)
    if args.self_test:
        self_test()
        return 0
    if not args.system:
        ap.error("which system?")
    # (the download's own lines go to stderr: stdout is the folder alone)
    out, sys.stdout = sys.stdout, sys.stderr
    try:
        folder = fetch(os.path.abspath(args.cache), args.system)
    finally:
        sys.stdout = out
    # (no carriage return on Windows: a shell reads this line)
    sys.stdout.reconfigure(newline="\n")
    print(folder)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

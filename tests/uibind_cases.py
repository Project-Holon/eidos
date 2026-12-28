#!/usr/bin/env python3
"""uibind_cases.py -- tools/uibind.py stops on what it must stop on.

    uibind_cases.py --black-root DIR --root DIR --tables DIR --cc GCC --tmp DIR

Runs the tool on a copy of the interface with one fault at a time: a number of
Black's nobody looked at, a wrong row for this game, a wrong overlay, a name
only Black has.  Each must end the build and name the place; the copy without
a fault must pass.  Needs both games' trees, so it is run by hand.
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# title, file (below the port, or tables/), text, its wrong form, what the message must hold
CASES = [
    ("nothing changed", None, None, None, None),
    ("an offset of Black's without a row", "engine/ui/field/menu.c", "rdp(f->gs, 0x1C)", "rdp(f->gs, 0x2C)", "0x2C"),
    ("a row for a read that is not there", "tables/bare.tsv", None,
     "engine/ui/field/menu.c\trdp(f->gs, 0x7777)\t=\tGameSystem\n", "0x7777"),
    ("an overlay that is not the functions'", "tables/overlays.tsv", None, "21\t37\ta wrong one\n", "said to be 37"),
    ("a macro that reads at Black's offset", "tables/bare.tsv",
     "sdk/field_time.c\tPTR(object, 8\tPTR(object, 4\t", "sdk/field_time.c\tPTR(object, 9\tPTR(object, 4\t",
     "PTR(object, 8"),
    ("a struct laid out as Black's", "tables/lines.tsv", "u32 cmd_count; const void *extra_cmds;", "u32 cmd_count;",
     "SceneVm is not ScriptVm"),
    ("a number in a sum in brackets", "engine/ui/field/menu.c", None,
     "\nint uibind_case(const unsigned char *in, int i);\nint uibind_case(const unsigned char *in, int i) { return in[0x25A + i]; }\n",
     "in[0x25A + i]"),
    ("a number behind a member of a struct", "engine/ui/field/menu.c", None,
     "\ntypedef struct { const char *aux; } UbCase;\nconst char *uibind_case(UbCase b);\n"
     "const char *uibind_case(UbCase b) { return b.aux + 0x7E1; }\n", "b.aux + 0x7E1"),
    ("a step from row to row", "engine/ui/field/menu.c", None,
     "\nconst char *uibind_case(const char *q, int i);\n"
     "const char *uibind_case(const char *q, int i) { return q + (u32)i * 0x7E0u; }\n", "q + (u32)i * 0x7E0u"),
    ("an overlay's number in a choice", "engine/ui/field/menu.c", None,
     "\nvoid *uibind_case(const void *p, int a);\n"
     "void *uibind_case(const void *p, int a) { return ui_proc_work(p, a ? 91 : 399); }\n", "overlay 399"),
    ("a function only Black has", "engine/ui/field/menu.c", None,
     "\nextern void INTRUDE_FIELD_Update(void *x);\nvoid uibind_case(void *x);\n"
     "void uibind_case(void *x) { INTRUDE_FIELD_Update(x); }\n", "INTRUDE_FIELD_Update"),
]


def main():
    ap = argparse.ArgumentParser()
    for name in ("black-root", "root", "tables", "cc", "tmp"):
        ap.add_argument("--" + name, required=True)
    a = ap.parse_args()
    port, tables = os.path.join(a.tmp, "port"), os.path.join(a.tmp, "tables")
    failed = 0
    for title, where, old, new, said in CASES:
        shutil.rmtree(a.tmp, ignore_errors=True)
        for d in ("engine", "sdk", "tools", "games"):
            shutil.copytree(os.path.join(HERE, d), os.path.join(port, d))
        shutil.copytree(a.tables, tables)
        if where:
            path = os.path.join(a.tmp, where) if where.startswith("tables/") else os.path.join(port, where)
            with open(path, encoding="utf-8", newline="") as f:
                text = f.read()
            if old is not None and old not in text:
                raise SystemExit("%s: no \"%s\" in %s any more" % (title, old, where))
            text = text.replace(old, new, 1) if old is not None else text + new
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write(text)
        r = subprocess.run([sys.executable, os.path.join(port, "tools", "uibind.py"), "--black-root", a.black_root,
                            "--root", a.root, "--tables", tables, "--out-dir", os.path.join(a.tmp, "out"),
                            "--cc", a.cc], capture_output=True, text=True)
        out = r.stdout + r.stderr
        good = r.returncode == 0 if said is None else r.returncode != 0 and said in out and "Traceback" not in out
        failed += not good
        line = next((x for x in out.splitlines() if said and said in x), out.strip().splitlines()[-1] if out else "")
        print("%s  %s\n      exit %d: %s" % ("ok  " if good else "FAIL", title, r.returncode, line.strip()[:200]), flush=True)
    shutil.rmtree(a.tmp, ignore_errors=True)
    return failed != 0


sys.exit(main())

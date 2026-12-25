"""tests/test_access_wall.py -- the wall round the speech (tools/access_wall.py):
the sources keep it, and the check sees each way through it.  No build, no
game data."""

import contextlib
import io
import os
import shutil
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import access_wall as wall  # noqa: E402


def check(root):
    """The check of the tree at `root`: its status and its words."""
    out, before = io.StringIO(), wall.ROOT
    wall.ROOT = root
    try:
        with contextlib.redirect_stdout(out):
            status = wall.check_source()
    finally:
        wall.ROOT = before
    return status, out.getvalue()


class Source(unittest.TestCase):
    def test_the_tree(self):
        status, words = check(ROOT)
        self.assertEqual(status, 0, words)


class Bites(unittest.TestCase):
    """One line more in a copy of the tree."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        for folder in ("engine/access", "engine/ui"):
            shutil.copytree(os.path.join(ROOT, folder), os.path.join(cls.tmp.name, folder))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def add(self, path, line, want):
        path = os.path.join(self.tmp.name, path)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        with open(path, "w", encoding="utf-8") as f:
            f.write(text + line + "\n")
        status, words = check(self.tmp.name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        self.assertEqual(status, 1)
        self.assertIn(want, words)

    def test_a_call_past_the_door(self):
        self.add("engine/ui/kit.c", "void f(void) { acc_hush(); }", "call it through ACC_HOOK")

    def test_a_hook_that_does_not_ask(self):
        self.add("engine/ui/kit.c", "void f(void) { ACC_ALWAYS(acc_drawn_quiet, 1); }", "runs with speech off")

    def test_a_function_that_is_no_hook(self):
        self.add("engine/ui/kit.c", "void f(void) { ACC_HOOK(acc_hush); }", "is not in engine/access/hooks.h")

    def test_another_header(self):
        self.add("engine/ui/kit.c", '#include "access.h"', "only hooks.h is for other folders")

    def test_a_wrap_that_does_not_ask(self):
        self.add("engine/access/heard.c", "void f(void) { acc_board_gone(); }", "call it through ACC_HOOK")

    def test_a_drawn_label_among_the_spoken(self):
        self.add("engine/ui/kit.c", 'const char *f(void) { return ui_tr("door"); }', "is drawn too")


if __name__ == "__main__":
    unittest.main()

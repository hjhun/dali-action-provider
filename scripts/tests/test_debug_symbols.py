#!/usr/bin/env python3
"""Unit tests for scripts/debug_symbols.py."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import debug_symbols  # noqa: E402

SOURCE = """
static int hidden_helper(int x) { return x * 3; }
int exported_entry(int x) { return hidden_helper(x) + 1; }
"""


def sections(path: Path) -> str:
    return subprocess.run(
        ["readelf", "-SW", str(path)], capture_output=True, text=True, check=True
    ).stdout


def exports(path: Path) -> str:
    return subprocess.run(
        ["nm", "-D", "--defined-only", str(path)],
        capture_output=True,
        text=True,
        check=True,
    ).stdout


@unittest.skipUnless(shutil.which("gcc"), "needs a host compiler")
class SplitDebugSymbolsTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)
        (self.dir / "x.c").write_text(SOURCE)
        self.lib = self.dir / "stage" / "lib" / "libx.so"
        self.lib.parent.mkdir(parents=True)
        subprocess.run(
            ["gcc", "-m64", "-g", "-O0", "-shared", "-fPIC", "-o"]
            + [str(self.lib), str(self.dir / "x.c")],
            check=True,
        )

    def tearDown(self):
        self._tmp.cleanup()

    def test_moves_symbols_to_the_debug_file_and_keeps_exports(self):
        before = exports(self.lib)
        size = self.lib.stat().st_size
        debug_symbols.split_stage(self.dir / "stage", self.dir / ".debug")

        debug = self.dir / ".debug" / "lib" / "libx.so.debug"
        self.assertIn(".debug_info", sections(debug))
        self.assertIn(".symtab", sections(debug))
        stripped = sections(self.lib)
        self.assertNotIn(".debug_info", stripped)
        self.assertNotIn(".symtab", stripped)
        self.assertIn(".gnu_debuglink", stripped)
        self.assertLess(self.lib.stat().st_size, size)
        self.assertEqual(exports(self.lib), before)
        self.assertIn("exported_entry", before)

    def test_ignores_files_that_are_not_elf(self):
        text = self.dir / "stage" / "lib" / "readme.txt"
        text.write_text("not an elf")
        debug_symbols.split_stage(self.dir / "stage", self.dir / ".debug")
        self.assertEqual(text.read_text(), "not an elf")
        self.assertFalse((self.dir / ".debug" / "lib" / "readme.txt.debug").exists())

    def test_drops_debug_files_of_an_earlier_package(self):
        stale = self.dir / ".debug" / "lib" / "libold.so.debug"
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b"old")
        debug_symbols.split_stage(self.dir / "stage", self.dir / ".debug")
        self.assertFalse(stale.exists())

    def test_rejects_links_below_the_debug_directory(self):
        library = self.lib.read_bytes()
        cases = {
            "directory outside": ("lib", "outside"),
            "directory inside": ("lib", ".debug/elsewhere"),
            "missing directory": ("lib", "missing"),
            "file outside": ("lib/libx.so.debug", "outside/libx.so.debug"),
        }
        for name, (link, target) in cases.items():
            with self.subTest(name):
                debug_dir = self.dir / ".debug"
                kept = [
                    self.dir / "outside" / "libx.so.debug",
                    debug_dir / "elsewhere" / "libx.so.debug",
                ]
                for path in kept:
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text("other symbols")
                (debug_dir / link).parent.mkdir(exist_ok=True)
                (debug_dir / link).symlink_to(self.dir / target)

                with self.assertRaisesRegex(ValueError, "symbolic link"):
                    debug_symbols.split_stage(self.dir / "stage", debug_dir)

                for path in kept:
                    self.assertEqual(path.read_text(), "other symbols")
                self.assertEqual(self.lib.read_bytes(), library)
                self.assertFalse((self.dir / "missing").exists())
            shutil.rmtree(self.dir / ".debug")


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""No script or toolchain file depends on one person's home directory."""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(REPO_ROOT / "scripts"))
import host_paths  # noqa: E402

# Split so that this file does not match itself.
HOME_PATH = "/home/" + "hjhun"


class HardcodedPathTest(unittest.TestCase):
    def test_build_files_name_no_home_directory(self):
        files = [
            REPO_ROOT / "CMakeLists.txt",
            REPO_ROOT / "catalog-rpk/README.md",
            *REPO_ROOT.glob("cmake/*.cmake"),
            *REPO_ROOT.glob("scripts/**/*.py"),
            *REPO_ROOT.glob("*/*/CMakeLists.txt"),
        ]
        self.assertGreater(len(files), 30)
        found = [
            str(f.relative_to(REPO_ROOT))
            for f in files
            if HOME_PATH in f.read_text(encoding="utf-8")
        ]
        self.assertEqual(found, [])


class CatalogDirTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        patch = mock.patch.dict(os.environ, {"HOME": str(self.home)}, clear=True)
        patch.start()
        self.addCleanup(patch.stop)

    def test_explicit_directory_wins_over_the_environment(self):
        (self.home / "a").mkdir()
        (self.home / "b").mkdir()
        os.environ["ACTION_CATALOG_DIR"] = str(self.home / "a")
        self.assertEqual(host_paths.catalog_dir(None), self.home / "a")
        self.assertEqual(host_paths.catalog_dir(self.home / "b"), self.home / "b")

    def test_default_is_the_workspace_of_the_current_user(self):
        path = self.home / "samba/agent/workspace/tizen-action/default-actions"
        path.mkdir(parents=True)
        self.assertEqual(host_paths.catalog_dir(None), path)

    def test_missing_catalog_names_the_way_to_set_it(self):
        with self.assertRaisesRegex(SystemExit, "--catalog-dir.*ACTION_CATALOG_DIR"):
            host_paths.catalog_dir(None)

    def test_missing_explicit_catalog_is_an_error(self):
        with self.assertRaisesRegex(SystemExit, "/nonexistent"):
            host_paths.catalog_dir(Path("/nonexistent"))


@unittest.skipUnless(shutil.which("cmake"), "needs cmake")
class ToolchainTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)

    def load(self, arch, *defines, **env):
        """Return (exit code, compiler, messages) of one toolchain file."""
        script = self.home / "print.cmake"
        script.write_text(
            f'include("{REPO_ROOT}/cmake/tizen_{arch}.cmake")\n'
            'message(STATUS "CXX=${CMAKE_CXX_COMPILER}")\n'
        )
        r = subprocess.run(
            ["cmake", *defines, "-P", str(script)],
            env={"PATH": os.environ["PATH"], "HOME": str(self.home), **env},
            capture_output=True,
            text=True,
        )
        compiler = [
            line.split("CXX=")[1] for line in r.stdout.splitlines() if "CXX=" in line
        ]
        messages = " ".join(r.stderr.split())
        return r.returncode, compiler[0] if compiler else None, messages

    def add_gcc(self, directory, prefix):
        directory.mkdir(parents=True)
        for tool in ("gcc", "g++"):
            (directory / f"{prefix}-{tool}").write_text("")
        return str(directory / f"{prefix}-g++")

    def test_studio_compiler_is_found_below_home(self):
        for arch, tool, prefix in (
            ("x86_64", "x86_64-linux-gnu-gcc-9.2", "x86_64-linux-gnu"),
            ("armv7l", "arm-linux-gnueabi-gcc-14.2", "arm-linux-gnueabi"),
        ):
            with self.subTest(arch=arch):
                gcc = self.add_gcc(
                    self.home / "tizen-studio/tools" / tool / "bin", prefix
                )
                self.assertEqual(self.load(arch), (0, gcc, ""))

    def test_studio_compiler_follows_tizen_studio_home(self):
        studio = self.home / "sdk"
        gcc = self.add_gcc(
            studio / "tools/arm-linux-gnueabi-gcc-14.2/bin", "arm-linux-gnueabi"
        )
        got = self.load("armv7l", TIZEN_STUDIO_HOME=str(studio))
        self.assertEqual(got, (0, gcc, ""))

    def test_compiler_directory_can_be_set(self):
        for arch, prefix in (
            ("x86_64", "x86_64-linux-gnu"),
            ("armv7l", "arm-linux-gnueabi"),
        ):
            with self.subTest(arch=arch):
                gcc = self.add_gcc(self.home / arch, prefix)
                where = str(self.home / arch)
                self.assertEqual(self.load(arch, TIZEN_GCC_BIN=where), (0, gcc, ""))
                got = self.load(arch, f"-DTIZEN_GCC_BIN={where}")
                self.assertEqual(got, (0, gcc, ""))

    def test_missing_compiler_that_was_asked_for_is_an_error(self):
        for arch in ("x86_64", "armv7l"):
            with self.subTest(arch=arch):
                code, _, messages = self.load(arch, TIZEN_GCC_BIN="/nonexistent")
                self.assertNotEqual(code, 0)
                self.assertIn("/nonexistent", messages)
                self.assertIn("TIZEN_GCC_BIN", messages)

    def test_x86_64_warns_before_it_uses_the_host_compiler(self):
        code, compiler, messages = self.load("x86_64")
        self.assertEqual((code, compiler), (0, "/usr/bin/g++"))
        self.assertIn("CMake Warning", messages)
        self.assertIn("TIZEN_GCC_BIN", messages)
        self.assertIn("TIZEN_USE_HOST_GCC", messages)

    def test_x86_64_host_compiler_can_be_chosen(self):
        got = self.load("x86_64", TIZEN_USE_HOST_GCC="1")
        self.assertEqual(got, (0, "/usr/bin/g++", ""))


class ScaffoldTest(unittest.TestCase):
    def test_deprecated_scaffold_does_not_overwrite_packages(self):
        # Runs a copy: the script writes to the tree it is in.
        with tempfile.TemporaryDirectory() as tmp:
            copy = Path(tmp) / "scripts"
            shutil.copytree(REPO_ROOT / "scripts", copy)
            r = subprocess.run(
                [sys.executable, str(copy / "scaffold_wave1.py")],
                env={"PATH": os.environ["PATH"], "HOME": tmp, "TMPDIR": tmp},
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("deprecated", r.stderr)
            self.assertFalse((Path(tmp) / "apps").exists())


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Symbol directories of the packagers: containment and tool selection."""

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock
from xml.sax.saxutils import quoteattr

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import debug_symbols  # noqa: E402
import package_all  # noqa: E402
import package_rpk  # noqa: E402
import package_tpk  # noqa: E402

PACKAGERS = {"tpk": package_tpk, "rpk": package_rpk}
# e_ident (ELFCLASS32, little-endian), e_type ET_DYN, e_machine EM_ARM.
ARM_ELF = b"\x7fELF\x01\x01\x01" + bytes(9) + b"\x03\x00\x28\x00" + bytes(32)


class PackagerTestCase(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.out = self.dir / "work" / "out"
        self.debug_root = self.out / ".debug"
        self.debug_root.mkdir(parents=True)
        env = mock.patch.dict(
            os.environ,
            {"HOME": str(self.dir / "home"), "PATH": os.environ["PATH"]},
            clear=True,
        )
        env.start()
        self.addCleanup(env.stop)

    def sentinel(self, path: Path) -> Path:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("unrelated data")
        return path

    def package(self, kind, package_attribute, *options):
        """Run the main() of one packager with signing replaced by a stub."""
        manifest = self.dir / "tizen-manifest.xml"
        manifest.write_text(
            f'<manifest xmlns="http://tizen.org/ns/packages" {package_attribute}/>\n'
        )

        def sign(stage, _profile):
            (stage / "author-signature.xml").write_text("a")
            (stage / "signature1.xml").write_text("d")

        module = PACKAGERS[kind]
        output = self.out / f"x.{kind}"
        argv = [kind, "--manifest", str(manifest), "--output", str(output)]
        argv += ["--profile", "none", "--scratch-dir", str(self.dir / "scratch")]
        with (
            mock.patch.object(module, "sign_directory", sign),
            mock.patch.object(sys, "argv", argv + [str(o) for o in options]),
        ):
            module.main()
        return output


class PackageIdTest(PackagerTestCase):
    def test_invalid_id_is_rejected_and_deletes_nothing(self):
        kept = [
            self.sentinel(self.dir / "victim" / "keep.txt"),
            self.sentinel(self.dir / "work" / "keep.txt"),
            self.sentinel(self.out / "keep.txt"),
            self.sentinel(self.debug_root / "org.tizen.other" / "keep.debug"),
        ]
        ids = [
            "",
            ".",
            "..",
            "../../../victim",
            str(self.dir / "victim"),
            "org.tizen.other/lib",
            "org.tizen.other/",
            "org\\tizen",
            "org.tizen\n",
            "org\ttizen",
            "org\x7ftizen",
            " ",
        ]
        attributes = [
            "package=" + quoteattr(i, {"\n": "&#10;", "\t": "&#9;"}) for i in ids
        ]
        for kind in PACKAGERS:
            for attribute in [*attributes, 'version="1.0.0"']:
                with self.subTest(kind=kind, attribute=attribute):
                    with self.assertRaisesRegex(ValueError, "package ID"):
                        self.package(kind, attribute)
                    self.assertEqual([p for p in kept if not p.is_file()], [])
                    self.assertFalse((self.out / f"x.{kind}").exists())

    def test_package_all_rejects_an_invalid_id_too(self):
        manifest = self.dir / "m.xml"
        manifest.write_text('<manifest package="../escape"/>')
        with self.assertRaisesRegex(ValueError, "package ID"):
            package_all.pkgid_of(manifest)

    def test_valid_id_replaces_only_the_symbols_of_that_package(self):
        own = self.debug_root / "org.tizen.my_app-1"
        stale = self.sentinel(own / "lib" / "libold.so.debug")
        note = self.sentinel(own / "notes.txt")
        other = self.sentinel(self.debug_root / "org.tizen.other" / "a.debug")
        for kind in PACKAGERS:
            with self.subTest(kind=kind):
                output = self.package(kind, 'package="org.tizen.my_app-1"')
                self.assertTrue(output.is_file())
                self.assertFalse(stale.exists())
                self.assertTrue(note.is_file())
                self.assertTrue(other.is_file())

    def test_link_out_of_the_debug_root_is_not_followed(self):
        kept = self.sentinel(self.dir / "victim" / "keep.debug")
        (self.debug_root / "org.tizen.x").symlink_to(kept.parent)
        for kind in PACKAGERS:
            with self.subTest(kind=kind):
                with self.assertRaises(ValueError):
                    self.package(kind, 'package="org.tizen.x"')
                self.assertTrue(kept.is_file())

    def test_link_below_the_package_directory_is_not_followed(self):
        lib = self.dir / "libx.so"
        lib.write_bytes(ARM_ELF)
        gcc_bin = self.dir / "gcc"
        for tool in ("objcopy", "strip"):
            self.sentinel(gcc_bin / f"arm-linux-gnueabi-{tool}")
        kept = self.sentinel(self.dir / "victim" / "libx.so.debug")
        own = self.debug_root / "org.tizen.x"
        own.mkdir()
        (own / "lib").symlink_to(kept.parent)
        for kind in PACKAGERS:
            with (
                self.subTest(kind=kind),
                mock.patch.object(debug_symbols.subprocess, "run") as run,
            ):
                with self.assertRaisesRegex(ValueError, "symbolic link"):
                    self.package(
                        kind,
                        'package="org.tizen.x"',
                        *("--lib", lib, "--gcc-bin", gcc_bin),
                    )
                run.assert_not_called()
                self.assertEqual(kept.read_text(), "unrelated data")
                self.assertFalse((self.out / f"x.{kind}").exists())


class ArmToolsTest(PackagerTestCase):
    STUDIO_BIN = "tools/arm-linux-gnueabi-gcc-14.2/bin"

    def setUp(self):
        super().setUp()
        self.lib = self.dir / "libx.so"
        self.lib.write_bytes(ARM_ELF)

    def add_tools(self, directory: Path) -> Path:
        directory.mkdir(parents=True)
        for tool in ("objcopy", "strip"):
            (directory / f"arm-linux-gnueabi-{tool}").write_text("")
        return directory

    def tools_used(self, *options):
        """Return the binutils that packaging an ARM library runs."""
        with mock.patch.object(debug_symbols.subprocess, "run") as run:
            self.package("rpk", 'package="org.tizen.x"', "--lib", self.lib, *options)
        return [call.args[0][0] for call in run.call_args_list]

    def expected(self, directory: Path):
        prefix = str(directory / "arm-linux-gnueabi-")
        return [prefix + "objcopy", prefix + "strip", prefix + "objcopy"]

    def test_default_is_the_studio_below_home(self):
        tools = self.add_tools(self.dir / "home/tizen-studio" / self.STUDIO_BIN)
        self.assertEqual(self.tools_used(), self.expected(tools))

    def test_follows_tizen_studio_home(self):
        tools = self.add_tools(self.dir / "sdk" / self.STUDIO_BIN)
        os.environ["TIZEN_STUDIO_HOME"] = str(self.dir / "sdk")
        self.assertEqual(self.tools_used(), self.expected(tools))

    def test_gcc_bin_wins_over_studio_home(self):
        self.add_tools(self.dir / "sdk" / self.STUDIO_BIN)
        tools = self.add_tools(self.dir / "gcc")
        os.environ["TIZEN_STUDIO_HOME"] = str(self.dir / "sdk")
        os.environ["TIZEN_GCC_BIN"] = str(self.dir / "gcc")
        self.assertEqual(self.tools_used(), self.expected(tools))

    def test_option_wins_over_the_environment(self):
        self.add_tools(self.dir / "gcc")
        tools = self.add_tools(self.dir / "explicit")
        os.environ["TIZEN_GCC_BIN"] = str(self.dir / "gcc")
        self.assertEqual(self.tools_used("--gcc-bin", tools), self.expected(tools))

    def test_missing_tools_name_the_way_to_set_them(self):
        os.environ["TIZEN_GCC_BIN"] = "/nonexistent"
        with self.assertRaisesRegex(SystemExit, "/nonexistent.*TIZEN_GCC_BIN"):
            self.tools_used()

    def test_package_all_passes_the_option_on(self):
        build = self.dir / "build"
        (build / "plugins" / "app").mkdir(parents=True)
        (build / "plugins" / "app" / "tizen-manifest.xml").write_text(
            '<manifest package="org.tizen.x"/>'
        )
        argv = ["all", "--build-dir", build, "--arch", "armv7l", "--only", "app"]
        argv += ["--out-dir", self.out, "--gcc-bin", "/opt/arm/bin"]
        with (
            mock.patch.object(package_all, "run") as run,
            mock.patch.object(sys, "argv", [str(a) for a in argv]),
        ):
            package_all.main()
        command = run.call_args.args[0]
        self.assertEqual(command[command.index("--gcc-bin") + 1], "/opt/arm/bin")


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Unit tests for the per-package signing level and package_all profiles."""

import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPTS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(SCRIPTS))
import package_all  # noqa: E402
import package_tpk  # noqa: E402

PRIVILEGE = "http://tizen.org/privilege/"
PROVIDER = "http://tizen.org/metadata/action/provider"
BACKGROUND = "http://tizen.org/metadata/action/allow-background-launch"


def manifest(privileges=(), metadata=()) -> bytes:
    privs = "".join(f"<privilege>{PRIVILEGE}{p}</privilege>" for p in privileges)
    metas = "".join(f'<metadata key="{k}" value="{v}"/>' for k, v in metadata)
    return (
        '<manifest xmlns="http://tizen.org/ns/packages" package="org.tizen.x">'
        f'<ui-application appid="org.tizen.x" exec="x">{metas}</ui-application>'
        f"<privileges>{privs}</privileges></manifest>"
    ).encode()


class SigningLevelTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.catalog = Path(self._tmp.name)
        (self.catalog / "actions").mkdir()
        self.add_action("Tv_Open", None)
        self.add_action("Tv_Public", "public")
        self.add_action("Tv_Restricted", "platform")

    def tearDown(self):
        self._tmp.cleanup()

    def add_action(self, name, level):
        action = {"name": name}
        if level:
            action["providerPrivilegeLevel"] = level
        path = self.catalog / "actions" / f"{name}.action"
        path.write_text(json.dumps(action))

    def level(self, **kwargs):
        return package_tpk.detect_privilege_level(manifest(**kwargs), self.catalog)

    def test_rpc_port_privileges_are_public(self):
        self.assertEqual(
            self.level(privileges=["appmanager.launch", "datasharing"]), "public"
        )

    def test_platform_privilege_needs_platform(self):
        self.assertEqual(self.level(privileges=["packagemanager.admin"]), "platform")

    def test_background_launch_needs_partner(self):
        self.assertEqual(self.level(metadata=[(BACKGROUND, "true")]), "partner")
        self.assertEqual(self.level(metadata=[(BACKGROUND, "false")]), "public")

    def test_provided_action_sets_the_level(self):
        self.assertEqual(
            self.level(metadata=[(PROVIDER, "Tv_Open"), (PROVIDER, "Tv_Public")]),
            "public",
        )
        self.assertEqual(
            self.level(metadata=[(BACKGROUND, "true"), (PROVIDER, "Tv_Restricted")]),
            "platform",
        )

    def test_unknown_action_is_an_error_instead_of_a_guess(self):
        with self.assertRaisesRegex(ValueError, "Tv_Missing.*--profile"):
            self.level(metadata=[(PROVIDER, "Tv_Missing")])


class PackageAllProfileTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.build = Path(self._tmp.name) / "build"
        for name in ("apps/art", "plugins/screen"):
            src = package_all.REPO_ROOT / name / "tizen-manifest.xml.in"
            dst = self.build / name / "tizen-manifest.xml"
            dst.parent.mkdir(parents=True)
            dst.write_bytes(src.read_bytes())

    def tearDown(self):
        self._tmp.cleanup()

    def commands(self, *extra):
        argv = ["package_all.py", "--build-dir", str(self.build)]
        argv += ["--arch", "x86_64", "--out-dir", str(self.build / "dist")]
        argv += ["--only", "art", "--only", "screen", *extra]
        with (
            mock.patch.object(sys, "argv", argv),
            mock.patch.object(package_all, "run") as run,
        ):
            self.assertEqual(package_all.main(), 0)
        return [call.args[0] for call in run.call_args_list]

    def test_each_package_is_signed_at_its_own_level_by_default(self):
        commands = self.commands()
        self.assertEqual(len(commands), 2)
        for cmd in commands:
            self.assertNotIn("--profile", cmd)

    def test_explicit_profile_overrides_every_package(self):
        for cmd in self.commands("--profile", "my-profile"):
            self.assertEqual(cmd[cmd.index("--profile") + 1], "my-profile")

    def test_catalog_directory_reaches_every_package(self):
        for cmd in self.commands("--catalog-dir", "/catalog"):
            self.assertEqual(cmd[cmd.index("--catalog-dir") + 1], "/catalog")


if __name__ == "__main__":
    unittest.main()

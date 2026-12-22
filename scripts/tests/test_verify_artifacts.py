#!/usr/bin/env python3
"""Unit tests for scripts/verify_artifacts.py."""

import json
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import verify_artifacts as va  # noqa: E402


def elf(cls: int, machine: int) -> bytes:
    ident = b"\x7fELF" + bytes([cls, 1, 1, 0]) + b"\x00" * 8
    return ident + struct.pack("<HH", 3, machine) + b"\x00" * 16


ARM = elf(1, 40)
X64 = elf(2, 62)


def make_pkg(path: Path, members: dict) -> Path:
    with ZipFile(path, "w") as zf:
        for n, d in members.items():
            zf.writestr(n, d)
    return path


GOOD = {
    "tizen-manifest.xml": "<manifest package='org.tizen.x'/>",
    "author-signature.xml": "<s/>",
    "signature1.xml": "<s/>",
}


class VerifyTest(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.d = Path(self._t.name)

    def tearDown(self):
        self._t.cleanup()

    def test_arm_package_passes(self):
        p = make_pkg(
            self.d / "org.tizen.x.tpk", {**GOOD, "bin/app": ARM, "lib/libx.so": ARM}
        )
        self.assertEqual(va.verify(p, "armv7l"), ([], 2))

    def test_wrong_arch_elf_fails(self):
        p = make_pkg(self.d / "org.tizen.x.tpk", {**GOOD, "bin/app": X64})
        problems, _ = va.verify(p, "armv7l")
        self.assertTrue(any("not an armv7l ELF" in x for x in problems))

    def test_missing_signature_fails(self):
        bad = {k: v for k, v in GOOD.items() if k != "signature1.xml"}
        problems, _ = va.verify(make_pkg(self.d / "org.tizen.x.rpk", bad), "x86_64")
        self.assertIn("missing signature1.xml", problems)

    def test_legacy_id_fails(self):
        legacy = va.LEGACY_ID_PREFIX
        m = dict(GOOD, **{"tizen-manifest.xml": f"<m package='{legacy}x'/>"})
        problems, _ = va.verify(make_pkg(self.d / "d.rpk", m), "x86_64")
        self.assertTrue(any(legacy in x for x in problems))

    def test_non_zip_fails(self):
        p = self.d / "e.tpk"
        p.write_bytes(b"nope")
        self.assertTrue(va.verify(p, "x86_64")[0])


MANIFEST = (
    "<manifest xmlns='http://tizen.org/ns/packages' package='org.tizen.x'>"
    "<ui-application appid='org.tizen.x'/>"
    "<service-application appid='org.tizen.x.service'/></manifest>"
)


ENTRY = "int TIZEN_ACTION_EXECUTE(const char* in, char** out) { return 0; }"


def build_so(directory: Path, name: str, source: str, *libs: str) -> Path:
    """Compile a host shared library whose SONAME is its file name."""
    out = directory / name
    subprocess.run(
        ["gcc", "-m64", "-shared", "-fPIC", "-nostdlib", "-x", "c", "-"]
        + ["-Wl,--no-as-needed", f"-Wl,-soname,{name}", "-o", str(out)]
        + ["-x", "none", *libs],
        input=source,
        text=True,
        check=True,
    )
    return out


def action(kind: str, **details) -> str:
    return json.dumps({"name": "A", "type": kind, "details": details})


class CrossCheckTest(unittest.TestCase):
    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.d = Path(self._t.name)

    def tearDown(self):
        self._t.cleanup()

    def problems(self, members: dict, name: str = "org.tizen.x.tpk") -> list:
        base = {**GOOD, "tizen-manifest.xml": MANIFEST}
        return va.verify(make_pkg(self.d / name, {**base, **members}), "x86_64")[0]

    @unittest.skipUnless(shutil.which("gcc"), "needs a host compiler")
    def test_consistent_actions_pass(self):
        plugin = build_so(self.d, "libp.so", ENTRY).read_bytes()
        self.assertEqual(
            self.problems(
                {
                    "lib/libp.so": plugin,
                    "res/a.action": action("appControl", appid="org.tizen.x"),
                    "res/b.action": action("appControl", appid="org.tizen.x.service"),
                    "res/c.action": action("plugin", pluginPath="libp.so"),
                    # A tidl action may target another package (action catalog).
                    "res/d.action": action("tidl", appid="org.tizen.other"),
                }
            ),
            [],
        )

    def test_foreign_app_control_appid_fails(self):
        got = self.problems(
            {"res/a.action": action("appControl", appid="com.samsung.tv.Other")}
        )
        self.assertEqual(len(got), 1)
        self.assertIn("res/a.action", got[0])
        self.assertIn("com.samsung.tv.Other", got[0])

    def test_missing_details_fail(self):
        for kind in ("appControl", "plugin"):
            body = json.dumps({"name": "A", "type": kind})
            self.assertEqual(len(self.problems({"res/a.action": body})), 1, kind)

    def test_missing_plugin_so_fails(self):
        got = self.problems(
            {
                "lib/libother.so": X64,
                "res/a.action": action("plugin", pluginPath="libp.so"),
            }
        )
        self.assertEqual(len(got), 1)
        self.assertIn("libp.so", got[0])

    def test_plugin_path_must_be_an_elf_so_inside_lib(self):
        for path, members in (
            ("libp.so", {"lib/libp.so": "not elf"}),
            ("../bin/app", {"bin/app": X64}),
            ("notes.txt", {"lib/notes.txt": X64}),
        ):
            got = self.problems(
                {**members, "res/a.action": action("plugin", pluginPath=path)}
            )
            self.assertEqual(len(got), 1, path)

    def test_malformed_action_fails(self):
        for body in ("{", "[]", b"\xff\xfe"):
            self.assertEqual(len(self.problems({"res/a.action": body})), 1, body)

    def test_file_name_must_match_package_id(self):
        got = self.problems({}, name="org.tizen.dali-x.tpk")
        self.assertEqual(len(got), 1)
        self.assertIn("org.tizen.x", got[0])

    def test_malformed_manifest_fails(self):
        self.assertTrue(self.problems({"tizen-manifest.xml": "<manifest"}))

    def test_repository_app_control_actions_target_their_package(self):
        repo = Path(__file__).resolve().parent.parent.parent
        checked = 0
        for manifest in sorted(repo.glob("apps/*/tizen-manifest.xml.in")):
            actions = {
                f"res/{p.name}": p.read_bytes()
                for p in manifest.parent.glob("res/*.action")
                if json.loads(p.read_bytes())["type"] == "appControl"
            }
            if not actions:
                continue
            xml = manifest.read_bytes()
            pkgid = ET.fromstring(xml).attrib["package"]
            got = self.problems({**actions, "tizen-manifest.xml": xml}, f"{pkgid}.tpk")
            self.assertEqual(got, [], pkgid)
            checked += len(actions)
        self.assertEqual(checked, 7)


@unittest.skipUnless(shutil.which("gcc"), "needs a host compiler")
class PluginLibraryTest(unittest.TestCase):
    """The launcher loads a plugin: it needs the entry point and no UI stack."""

    def setUp(self):
        self._t = tempfile.TemporaryDirectory()
        self.d = Path(self._t.name)

    def tearDown(self):
        self._t.cleanup()

    def problems(self, plugin: bytes, actions: int = 1) -> list:
        members = {**GOOD, "tizen-manifest.xml": MANIFEST, "lib/libp.so": plugin}
        for i in range(actions):
            members[f"res/{i}.action"] = action("plugin", pluginPath="libp.so")
        path = make_pkg(self.d / "org.tizen.x.tpk", members)
        return va.verify(path, "x86_64")[0]

    def linked_to(self, *needed: str) -> bytes:
        libs = [str(build_so(self.d, n, f"int s{i};")) for i, n in enumerate(needed)]
        return build_so(self.d, "libp.so", ENTRY, *libs).read_bytes()

    def test_plugin_with_the_entry_point_passes(self):
        self.assertEqual(self.problems(self.linked_to("librpc-port.so.1")), [])

    def test_ui_and_app_core_dependencies_fail(self):
        for lib in (
            "libdali2-core.so.2",
            "libdali-application.so.1",
            "libdali2-ui-foundation.so.3",
            "libappcore-common.so.1",
            "libapp-core-cpp.so.1",
            "libcapi-appfw-application.so.0",
            "libcapi-appfw-app-common.so.0",
            "libcapi-appfw-service-application.so.0",
        ):
            with self.subTest(lib=lib):
                got = self.problems(self.linked_to("librpc-port.so.1", lib))
                self.assertEqual(len(got), 1, got)
                self.assertIn("lib/libp.so", got[0])
                self.assertIn(lib, got[0])
                self.assertNotIn("librpc-port", got[0])

    def test_entry_point_must_be_exported(self):
        hidden = '__attribute__((visibility("hidden"))) ' + ENTRY
        undefined = (
            "int TIZEN_ACTION_EXECUTE(void);"
            "int f(void) { return TIZEN_ACTION_EXECUTE(); }"
        )
        for source in ("int other;", hidden, undefined):
            with self.subTest(source=source):
                got = self.problems(build_so(self.d, "libp.so", source).read_bytes())
                self.assertEqual(len(got), 1, got)
                self.assertIn("TIZEN_ACTION_EXECUTE", got[0])

    def test_library_of_several_actions_is_reported_once(self):
        plugin = build_so(self.d, "libp.so", "int other;").read_bytes()
        self.assertEqual(len(self.problems(plugin, actions=3)), 1)

    def test_unreadable_library_fails(self):
        got = self.problems(X64)
        self.assertEqual(len(got), 1, got)
        self.assertIn("lib/libp.so", got[0])


if __name__ == "__main__":
    unittest.main()

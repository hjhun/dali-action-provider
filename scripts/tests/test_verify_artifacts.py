#!/usr/bin/env python3
"""Unit tests for scripts/verify_artifacts.py."""

import struct
import sys
import tempfile
import unittest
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
        p = make_pkg(self.d / "a.tpk", {**GOOD, "bin/app": ARM, "lib/libx.so": ARM})
        self.assertEqual(va.verify(p, "armv7l"), ([], 2))

    def test_wrong_arch_elf_fails(self):
        p = make_pkg(self.d / "b.tpk", {**GOOD, "bin/app": X64})
        problems, _ = va.verify(p, "armv7l")
        self.assertTrue(any("not an armv7l ELF" in x for x in problems))

    def test_missing_signature_fails(self):
        bad = {k: v for k, v in GOOD.items() if k != "signature1.xml"}
        problems, _ = va.verify(make_pkg(self.d / "c.rpk", bad), "x86_64")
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


if __name__ == "__main__":
    unittest.main()

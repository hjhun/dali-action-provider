#!/usr/bin/env python3
"""Unit tests for the ELF architecture guard used by package_tpk/package_rpk."""

import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import package_tpk  # noqa: E402

EM_X86_64 = 62
EM_ARM = 40


def make_elf(path: Path, elf_class: int, machine: int) -> Path:
    # e_ident (16) + e_type(2) + e_machine(2): enough for the guard.
    ident = b"\x7fELF" + bytes([elf_class, 1, 1, 0]) + b"\x00" * 8
    path.write_bytes(ident + struct.pack("<HH", 3, machine) + b"\x00" * 32)
    return path


class ElfArchTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_accepts_matching_arch(self):
        package_tpk.verify_elf_arch(make_elf(self.dir / "a32", 1, EM_ARM), "armv7l")
        package_tpk.verify_elf_arch(make_elf(self.dir / "a64", 2, EM_X86_64), "x86_64")

    def test_rejects_wrong_machine(self):
        with self.assertRaises(ValueError):
            package_tpk.verify_elf_arch(
                make_elf(self.dir / "x", 2, EM_X86_64), "armv7l"
            )

    def test_rejects_wrong_class(self):
        with self.assertRaises(ValueError):
            package_tpk.verify_elf_arch(make_elf(self.dir / "y", 2, EM_ARM), "armv7l")

    def test_rejects_non_elf(self):
        bad = self.dir / "z"
        bad.write_bytes(b"not an elf at all, just text........")
        with self.assertRaises(ValueError):
            package_tpk.verify_elf_arch(bad, "x86_64")

    def test_unknown_arch(self):
        with self.assertRaises(ValueError):
            package_tpk.verify_elf_arch(make_elf(self.dir / "w", 1, EM_ARM), "mips")


if __name__ == "__main__":
    unittest.main()

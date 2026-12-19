#!/usr/bin/env python3
"""Unit tests for RPM selection in scripts/build_sysroot_overlay.py."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import build_sysroot_overlay as bso  # noqa: E402


def P(*names):
    return [Path("/r") / n for n in names]


class SelectRpmsTest(unittest.TestCase):
    def test_filters_foreign_arch_and_keeps_noarch(self):
        got = bso.select_rpms(
            P("a-1-0.armv7l.rpm", "a-1-0.x86_64.rpm", "d-1-0.noarch.rpm"),
            "armv7l",
            [],
        )
        self.assertEqual(
            [p.name for p in got], ["a-1-0.armv7l.rpm", "d-1-0.noarch.rpm"]
        )

    def test_skips_debug_and_test_packages(self):
        got = bso.select_rpms(
            P(
                "a-1-0.x86_64.rpm",
                "a-debuginfo-1-0.x86_64.rpm",
                "a-unittests-1-0.x86_64.rpm",
            ),
            "x86_64",
            [],
        )
        self.assertEqual([p.name for p in got], ["a-1-0.x86_64.rpm"])

    def test_orders_versions_naturally_so_newest_wins(self):
        got = bso.select_rpms(
            P("bundle-0.18.8-0.armv7l.rpm", "bundle-0.18.16-0.armv7l.rpm"),
            "armv7l",
            [],
        )
        self.assertEqual(
            [p.name for p in got],
            ["bundle-0.18.8-0.armv7l.rpm", "bundle-0.18.16-0.armv7l.rpm"],
        )

    def test_exclude_regex(self):
        got = bso.select_rpms(
            P(
                "glibc-2.30-0.armv7l.rpm",
                "rust-syn-1-0.armv7l.rpm",
                "dlog-1-0.armv7l.rpm",
            ),
            "armv7l",
            [r"^glibc-", r"^rust-"],
        )
        self.assertEqual([p.name for p in got], ["dlog-1-0.armv7l.rpm"])


if __name__ == "__main__":
    unittest.main()

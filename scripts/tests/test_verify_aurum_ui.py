#!/usr/bin/env python3
"""Tests for the guest commands built by verify_aurum_ui.py."""

import shlex
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import verify_aurum_ui  # noqa: E402


class EvdevKeysTest(unittest.TestCase):
    def test_guest_shell_receives_a_valid_script(self):
        with mock.patch.object(verify_aurum_ui, "sdb_shell", return_value="") as shell:
            verify_aurum_ui.inject_evdev_keys("serial", [15, 15])
        _, command = shell.call_args.args
        program, flag, script = shlex.split(command)
        self.assertEqual((program, flag), ("python3", "-c"))
        compile(script, "guest", "exec")
        self.assertIn("for c in [15,15]", script)

    def test_guest_error_is_not_hidden(self):
        with mock.patch.object(
            verify_aurum_ui, "sdb_shell", return_value="SyntaxError\n"
        ):
            with self.assertRaisesRegex(RuntimeError, "SyntaxError"):
                verify_aurum_ui.inject_evdev_keys("serial", [15])


if __name__ == "__main__":
    unittest.main()

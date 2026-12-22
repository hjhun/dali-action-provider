#!/usr/bin/env python3
"""Unit tests for scripts/signing.py: fake credentials and a fake Java."""

import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import signing  # noqa: E402

AUTHOR = "author secret"
DISTRIBUTOR = 'dis"tri\\butor'
PROFILE = "test-profile"

FAKE_JAVA = """#!{python}
import json, os, sys
from pathlib import Path
argfile = Path(sys.argv[-1].lstrip("@"))
Path({record!r}).write_text(json.dumps({{
    "argv": sys.argv,
    "environ": sorted(os.environ.values()),
    "umask": os.umask(0),
    "mode": argfile.stat().st_mode & 0o777,
    "dir_mode": argfile.parent.stat().st_mode & 0o777,
    "argfile": str(argfile),
    "lines": argfile.read_text().splitlines(),
}}))
for name in {signatures!r}:
    (Path({stage!r}) / name).write_text("<s/>")
sys.stderr.write({stderr!r})
"""


class SignDirectoryTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.stage = self.dir / "work" / "stage"
        self.stage.mkdir(parents=True)
        self.record = self.dir / "record.json"

        studio = self.dir / "studio"
        (studio / "tools/ide/lib/sub").mkdir(parents=True)
        (studio / "tools/ide/lib/a.jar").write_bytes(b"")
        (studio / "tools/ide/lib/sub/b.jar").write_bytes(b"")

        data = self.dir / "data"
        self.keystore = data / "keystore/action-provider-tests"
        self.keystore.mkdir(parents=True)
        (data / "profile").mkdir()
        (data / "profile/profiles.xml").write_text(
            f'<profiles><profile name="{PROFILE}">'
            '<profileitem distributor="0" key="/k/a.p12" ca="/k/a.cer"/>'
            '<profileitem distributor="1" key="/k/d.p12" ca="/k/d.cer"/>'
            "</profile></profiles>"
        )
        (self.keystore / "author-password.txt").write_text(AUTHOR + "\n")
        (self.keystore / "distributor-password.txt").write_text(DISTRIBUTOR + "\n")

        bin_dir = self.dir / "bin"
        bin_dir.mkdir()
        self.java = bin_dir / "java"
        self.install_java()
        env = {
            "PATH": f"{bin_dir}:{os.environ['PATH']}",
            "HOME": str(self.dir / "no-home"),
            "TIZEN_STUDIO_HOME": str(studio),
            "TIZEN_STUDIO_DATA": str(data),
        }
        patch = mock.patch.dict(os.environ, env, clear=True)
        patch.start()
        self.addCleanup(patch.stop)

    def install_java(self, signatures=signing.SIGNATURES, stderr=""):
        self.java.write_text(
            FAKE_JAVA.format(
                python=sys.executable,
                record=str(self.record),
                stage=str(self.stage),
                signatures=tuple(signatures),
                stderr=stderr,
            )
        )
        self.java.chmod(0o755)

    def sign(self):
        signing.sign_directory(self.stage, PROFILE)
        self.assertTrue(self.record.exists(), "the signer did not run")
        return json.loads(self.record.read_text())

    def test_passwords_are_not_visible_in_the_process_list(self):
        seen = self.sign()
        for value in [*seen["argv"], *seen["environ"]]:
            self.assertNotIn(AUTHOR, value)
            self.assertNotIn(DISTRIBUTOR, value)

    def test_signer_reads_its_arguments_from_a_private_temporary_file(self):
        seen = self.sign()
        self.assertEqual(seen["mode"], 0o600)
        self.assertEqual(seen["dir_mode"], 0o700)
        self.assertFalse(Path(seen["argfile"]).exists())
        self.assertFalse(Path(seen["argfile"]).is_relative_to(self.stage))
        self.assertEqual(list(self.stage.parent.iterdir()), [self.stage])

        main = seen["lines"].index('"org.tizen.common.sign.signer.TizenSigner"')
        self.assertEqual(
            seen["lines"][main + 1 :],
            [
                f'"{self.stage}"',
                '"/k/a.cer"',
                '"/k/a.p12"',
                '"author secret"',
                '"/k/d.p12"',
                '"dis\\"tri\\\\butor"',
                '"/k/d.cer"',
                '""',
                '""',
                '""',
                '""',
            ],
        )
        options = " ".join(seen["lines"][:main])
        self.assertIn("lib/a.jar", options)
        self.assertIn("lib/sub/b.jar", options)

    def test_restrictive_umask_applies_only_to_the_signer(self):
        before = os.umask(0o022)
        try:
            seen = self.sign()
            after = os.umask(0o022)
        finally:
            os.umask(before)
        self.assertEqual(after, 0o022)
        self.assertEqual(seen["umask"], 0o077)

    def test_password_files_can_be_chosen_by_the_environment(self):
        other = self.dir / "other.txt"
        other.write_text("replaced\n")
        for name in (signing.AUTHOR_PASSWORD_FILE, signing.DISTRIBUTOR_PASSWORD_FILE):
            with mock.patch.dict(os.environ, {name: str(other)}):
                self.assertEqual(self.sign()["lines"].count('"replaced"'), 1, name)

    def test_missing_or_empty_password_is_reported_before_signing(self):
        path = self.keystore / "distributor-password.txt"
        path.write_text("\n")
        for case in ("empty", "missing"):
            with self.subTest(case=case):
                with self.assertRaisesRegex(
                    RuntimeError, "distributor.*" + signing.DISTRIBUTOR_PASSWORD_FILE
                ):
                    self.sign()
                self.assertFalse(self.record.exists())
            path.unlink(missing_ok=True)

    def test_signer_errors_fail_without_showing_passwords(self):
        # The signer exits with 0 and reports its errors on stderr.
        self.install_java(stderr=f"bad password {AUTHOR} {DISTRIBUTOR}")
        with self.assertRaisesRegex(RuntimeError, "bad password") as caught:
            self.sign()
        self.assertNotIn(AUTHOR, str(caught.exception))
        self.assertNotIn(DISTRIBUTOR, str(caught.exception))

    def test_missing_signature_fails(self):
        self.install_java(signatures=signing.SIGNATURES[:1])
        with self.assertRaisesRegex(RuntimeError, signing.SIGNATURES[1]):
            self.sign()

    def test_missing_tizen_studio_is_reported(self):
        with mock.patch.dict(os.environ, {"TIZEN_STUDIO_HOME": "/nonexistent"}):
            with self.assertRaisesRegex(RuntimeError, "TIZEN_STUDIO_HOME"):
                self.sign()

    def test_unknown_profile_is_reported(self):
        with self.assertRaisesRegex(RuntimeError, "no-such-profile"):
            signing.sign_directory(self.stage, "no-such-profile")


if __name__ == "__main__":
    unittest.main()

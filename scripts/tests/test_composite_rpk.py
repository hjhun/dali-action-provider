#!/usr/bin/env python3
"""Unit tests for Composite Actions overlay schemas and RPK packaging."""

import json
import sys
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

SCRIPTS_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = SCRIPTS_DIR.parent
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

from package_composite_rpk import (  # noqa: E402
    DEFAULT_ACTIONS_DIR,
    TEMPLATE_PATH,
    build_manifest,
    package_composite_rpk,
    validate_composite_action,
)


class TestCompositeRpk(unittest.TestCase):
    def test_repo_composite_actions_are_valid_and_prefixed(self) -> None:
        files = sorted(DEFAULT_ACTIONS_DIR.glob("*.action"))
        self.assertEqual(len(files), 3)
        names = set()
        for f in files:
            data = validate_composite_action(f)
            self.assertTrue(
                data["name"].startswith("Tv_Tizen.Action.Composite_"),
                f"Unexpected composite name: {data['name']}",
            )
            names.add(data["name"])
        self.assertEqual(
            names,
            {
                "Tv_Tizen.Action.Composite_GetAudioAndZoomStatus",
                "Tv_Tizen.Action.Composite_OpenNamedPhonePhotos",
                "Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled",
            },
        )

    def test_referenced_child_actions_declare_operation(self) -> None:
        child_ops: dict[str, str] = {}
        for f in REPO_ROOT.glob("apps/*/res/*.action"):
            d = json.loads(f.read_text(encoding="utf-8"))
            if "name" in d and "operation" in d:
                child_ops[d["name"]] = d["operation"]
        for f in sorted(DEFAULT_ACTIONS_DIR.glob("*.action")):
            d = json.loads(f.read_text(encoding="utf-8"))
            for step in d["details"]["steps"]:
                if "action" in step:
                    child = step["action"]
                    self.assertIn(
                        child,
                        child_ops,
                        f"Child action {child} referenced by {f.name} must declare 'operation'",
                    )

    def test_reject_forbidden_fields_and_missing_confirmation(self) -> None:
        base = json.loads(
            (
                DEFAULT_ACTIONS_DIR
                / "Tv_Tizen.Action.Composite_GetAudioAndZoomStatus.action"
            ).read_text(encoding="utf-8")
        )
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "Bad.action"
            # Forbidden key
            bad_forbidden = dict(base, requiresVisible=False)
            p.write_text(json.dumps(bad_forbidden), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "forbidden key"):
                validate_composite_action(p)

            # Write op without requiresConfirmation
            bad_write = dict(base, operation="write", requiresConfirmation=False)
            p.write_text(json.dumps(bad_write), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "requiresConfirmation=true"):
                validate_composite_action(p)

            # requiresConfirmation=true without confirmationText
            bad_confirm = dict(base, requiresConfirmation=True)
            p.write_text(json.dumps(bad_confirm), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "confirmationText"):
                validate_composite_action(p)

    def test_manifest_and_unsigned_rpk_structure(self) -> None:
        files = sorted(DEFAULT_ACTIONS_DIR.glob("*.action"))
        manifest = build_manifest(
            TEMPLATE_PATH.read_text(encoding="utf-8"),
            "composite-actions",
            "1.0.0",
            "1.0.0",
            files,
        )
        self.assertIn('package="composite-actions"', manifest)
        self.assertIn('res-type="org.tizen.action.composite-overlay"', manifest)
        for f in files:
            self.assertIn(f'value="{f.name}"', manifest)

        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "composite-actions.rpk"
            names = package_composite_rpk(DEFAULT_ACTIONS_DIR, out, sign=False)
            self.assertEqual(len(names), 3)
            with ZipFile(out) as zf:
                entries = set(zf.namelist())
                self.assertIn("tizen-manifest.xml", entries)
                for f in files:
                    self.assertIn(f"res/{f.name}", entries)


if __name__ == "__main__":
    unittest.main()

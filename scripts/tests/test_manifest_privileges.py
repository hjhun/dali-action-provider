#!/usr/bin/env python3
"""The manifests request no privilege the simulated providers do not use."""

import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
NS = "{http://tizen.org/ns/packages}"

# Privileges of the rpc-port and app_control contracts, both public level.
APP_PRIVILEGES = {
    "http://tizen.org/privilege/appmanager.launch",
    "http://tizen.org/privilege/datasharing",
}


def privileges(manifest: Path) -> set[str]:
    return {el.text.strip() for el in ET.parse(manifest).iter(f"{NS}privilege")}


class ManifestPrivilegesTest(unittest.TestCase):
    def test_apps_request_only_the_ipc_privileges(self):
        manifests = sorted((REPO_ROOT / "apps").glob("*/tizen-manifest.xml.in"))
        self.assertEqual(len(manifests), 22)
        for path in manifests:
            with self.subTest(app=path.parent.name):
                self.assertEqual(privileges(path), APP_PRIVILEGES)

    def test_plugins_request_no_privileges(self):
        # A plugin runs in the launcher process with that process's privileges.
        manifests = sorted((REPO_ROOT / "plugins").glob("*/tizen-manifest.xml.in"))
        self.assertEqual(len(manifests), 3)
        for path in manifests:
            with self.subTest(plugin=path.parent.name):
                self.assertEqual(privileges(path), set())


if __name__ == "__main__":
    unittest.main()

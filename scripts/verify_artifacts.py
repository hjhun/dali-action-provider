#!/usr/bin/env python3
"""Verify signed TPK/RPK artifacts for one architecture.

Checks every *.tpk / *.rpk in --dist-dir:
  1. valid ZIP with tizen-manifest.xml, author-signature.xml, signature1.xml;
  2. every ELF member (bin/, lib/) is built for --arch (class + e_machine);
  3. tizen-manifest.xml has no legacy dali-namespaced package/app identifiers;
  4. the file name is <package>.tpk/.rpk for the manifest's package ID;
  5. every res/*.action is consistent with its own package: an appControl
     action targets an appid of the manifest, and a plugin action names an ELF
     .so that is present under lib/;
  6. every such plugin .so exports TIZEN_ACTION_EXECUTE and needs no DALi or
     application framework library, because the plugin launcher loads it.
Exit status is non-zero if any artifact fails.
"""

import argparse
import json
import os
import posixpath
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile, is_zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_tpk import ELF_ARCHES  # noqa: E402

# Split so a repo-wide grep for the retired ID prefix stays clean.
LEGACY_ID_PREFIX = "org.tizen." + "dali."

REQUIRED = {"tizen-manifest.xml", "author-signature.xml", "signature1.xml"}


PLUGIN_ENTRY = "TIZEN_ACTION_EXECUTE"
# DALi, app-core and the application lifecycle APIs belong to app processes.
APP_LIBRARY_RE = re.compile(
    r"libdali|libapp-?core"
    r"|libcapi-appfw-(app-common|(ui-|service-)?application)\b"
)
NEEDED_RE = re.compile(r"\(NEEDED\).*\[(.+)\]")


def check_elf_bytes(head: bytes, arch: str) -> bool:
    want_class, want_machine = ELF_ARCHES[arch]
    return (
        len(head) >= 20
        and head[:4] == b"\x7fELF"
        and head[4] == want_class
        and int.from_bytes(head[18:20], "little") == want_machine
    )


def check_plugin_library(name: str, raw: bytes) -> list[str]:
    """Return why the plugin launcher could not or should not load a .so."""
    with tempfile.NamedTemporaryFile(suffix=".so") as f:
        f.write(raw)
        f.flush()
        r = subprocess.run(
            ["readelf", "--wide", "--dynamic", "--dyn-syms", f.name],
            env={**os.environ, "LC_ALL": "C"},
            capture_output=True,
            text=True,
        )
    if r.returncode != 0 or r.stderr:
        return [f"{name}: readelf failed ({r.stderr.strip()})"]
    problems = []
    needed = NEEDED_RE.findall(r.stdout)
    app_libraries = [lib for lib in needed if APP_LIBRARY_RE.match(lib)]
    if app_libraries:
        problems.append(f"{name}: plugin needs {', '.join(app_libraries)}")
    # Num: Value Size Type Bind Vis Ndx Name
    symbols = [line.split() for line in r.stdout.splitlines()]
    exported = any(
        s[3:6] == ["FUNC", "GLOBAL", "DEFAULT"]
        and s[6] != "UND"
        and s[7].split("@")[0] == PLUGIN_ENTRY
        for s in symbols
        if len(s) >= 8
    )
    if not exported:
        problems.append(f"{name}: plugin does not export {PLUGIN_ENTRY}")
    return problems


def plugin_member(plugin: str) -> str:
    """Return the package path of a pluginPath, which is relative to lib/."""
    return posixpath.normpath(posixpath.join("lib", plugin))


def check_action(name: str, raw: bytes, appids: set[str], zf: ZipFile) -> str | None:
    """Return the inconsistency of one .action with its package, if any."""
    try:
        action = json.loads(raw)
    except ValueError as e:  # JSONDecodeError and UnicodeDecodeError
        return f"{name}: invalid JSON ({e})"
    if not isinstance(action, dict):
        return f"{name}: not a JSON object"
    details = action.get("details")
    if not isinstance(details, dict):
        details = {}

    kind = action.get("type")
    if kind == "appControl":
        appid = details.get("appid")
        if appid not in appids:
            return f"{name}: appid {appid!r} is not in the manifest {sorted(appids)}"
    elif kind == "plugin":
        plugin = details.get("pluginPath")
        if not isinstance(plugin, str) or not plugin.endswith(".so"):
            return f"{name}: pluginPath {plugin!r} is not a .so"
        member = plugin_member(plugin)
        if not member.startswith("lib/") or member not in zf.namelist():
            return f"{name}: pluginPath {plugin!r} is not in the package lib/"
        if zf.read(member)[:4] != b"\x7fELF":
            return f"{name}: pluginPath {plugin!r} is not an ELF file"
    return None


def check_consistency(path: Path, zf: ZipFile) -> list[str]:
    """Cross-check the manifest, the file name and res/*.action."""
    try:
        root = ET.fromstring(zf.read("tizen-manifest.xml"))
    except ET.ParseError as e:
        return [f"tizen-manifest.xml: invalid XML ({e})"]
    problems = []
    pkgid = root.get("package")
    if path.stem != pkgid:
        problems.append(f"file name does not match the manifest package {pkgid!r}")
    appids = {appid for el in root.iter() if (appid := el.get("appid"))}
    plugins = set()
    for n in sorted(zf.namelist()):
        if n.startswith("res/") and n.endswith(".action"):
            raw = zf.read(n)
            problem = check_action(n, raw, appids, zf)
            if problem:
                problems.append(problem)
                continue
            action = json.loads(raw)
            if action.get("type") == "plugin":
                plugins.add(plugin_member(action["details"]["pluginPath"]))
    for plugin in sorted(plugins):
        problems += check_plugin_library(plugin, zf.read(plugin))
    return problems


def verify(path: Path, arch: str) -> tuple[list[str], int]:
    """Return (problems, elf_count)."""
    problems: list[str] = []
    if not is_zipfile(path):
        return [f"{path.name}: not a zip"], 0
    elfs = 0
    with ZipFile(path) as zf:
        if zf.testzip() is not None:
            problems.append("zip integrity failed")
        names = set(zf.namelist())
        for need in sorted(REQUIRED - names):
            problems.append(f"missing {need}")
        for n in sorted(names):
            if not n.startswith(("bin/", "lib/")) or n.endswith("/"):
                continue
            head = zf.read(n)[:20]
            if head[:4] != b"\x7fELF":
                continue
            elfs += 1
            if not check_elf_bytes(head, arch):
                problems.append(f"{n}: not an {arch} ELF")
        if "tizen-manifest.xml" in names:
            if LEGACY_ID_PREFIX.encode() in zf.read("tizen-manifest.xml"):
                problems.append(f"manifest still contains {LEGACY_ID_PREFIX}")
            problems += check_consistency(path, zf)
    return problems, elfs


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dist-dir", required=True, type=Path)
    ap.add_argument("--arch", required=True, choices=sorted(ELF_ARCHES))
    args = ap.parse_args()
    pkgs = sorted([*args.dist_dir.glob("*.tpk"), *args.dist_dir.glob("*.rpk")])
    failed = 0
    total_elf = 0
    for p in pkgs:
        problems, elfs = verify(p, args.arch)
        total_elf += elfs
        status = "PASS" if not problems else "FAIL"
        print(
            f"[{status}] {p.name} elf={elfs}"
            + "".join(f"\n    - {x}" for x in problems)
        )
        failed += bool(problems)
    print(
        f"SUMMARY arch={args.arch}: {len(pkgs) - failed}/{len(pkgs)} PASS, "
        f"{total_elf} ELF files checked"
    )
    return 1 if failed or not pkgs else 0


if __name__ == "__main__":
    raise SystemExit(main())

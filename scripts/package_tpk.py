#!/usr/bin/env python3
"""Package and sign a Tizen C++ Dual-App / Single-App TPK cleanly.

Signs the staged bin/, lib/, res/, shared/res/, tizen-manifest.xml layout
directly, so native executables live strictly under bin/ and plugins under lib/
with zero duplication. See signing.py for the certificates and passwords.
"""

import argparse
import json
import os
import re
import shutil
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, is_zipfile

import host_paths
from debug_symbols import package_debug_dir, split_stage
from signing import sign_directory

TIZEN_NS = "{http://tizen.org/ns/packages}"
# One path component: the ID names files and directories of the output.
PACKAGE_ID = re.compile(r"[0-9A-Za-z_][0-9A-Za-z._-]*")


def package_id(manifest: ET.Element) -> str:
    """Return the package ID of a manifest, or raise ValueError."""
    value = manifest.get("package", "")
    if not PACKAGE_ID.fullmatch(value):
        raise ValueError(f"invalid package ID in the manifest: {value!r}")
    return value


# arch -> (ELF class, e_machine): ELFCLASS32/EM_ARM, ELFCLASS64/EM_X86_64.
ELF_ARCHES = {"armv7l": (1, 40), "x86_64": (2, 62)}


def verify_elf_arch(path: Path, arch: str) -> None:
    """Raise ValueError unless `path` is a little-endian ELF built for `arch`."""
    if arch not in ELF_ARCHES:
        raise ValueError(f"unsupported arch: {arch}")
    with open(path, "rb") as f:
        head = f.read(20)
    if len(head) < 20 or head[:4] != b"\x7fELF":
        raise ValueError(f"{path}: not an ELF file")
    want_class, want_machine = ELF_ARCHES[arch]
    elf_class = head[4]
    machine = int.from_bytes(head[18:20], "little")
    if elf_class != want_class or machine != want_machine:
        raise ValueError(
            f"{path}: ELF class={elf_class} machine={machine}, "
            f"expected class={want_class} machine={want_machine} ({arch})"
        )


PRIVILEGE_LEVELS = ("public", "partner", "platform")
PLATFORM_PRIVILEGES = {
    "http://tizen.org/privilege/appmanager.kill",
    "http://tizen.org/privilege/packagemanager.admin",
    "http://tizen.org/privilege/systemsettings.admin",
    "http://tizen.org/privilege/keymanager.admin",
    "http://tizen.org/privilege/volume.set",
    "http://tizen.org/privilege/display",
}
PARTNER_PRIVILEGES = {
    "http://tizen.org/privilege/bluetooth.admin",
}
ACTION_METADATA = "http://tizen.org/metadata/action"


def provider_level(action: str, catalog_dir: Path) -> str:
    """Return the level the catalog demands from a provider of `action`."""
    path = catalog_dir / "actions" / f"{action}.action"
    if not path.is_file():
        raise ValueError(
            f"{action} is not in the catalog {catalog_dir}: its signing level "
            "is unknown. Pass --catalog-dir (or set ACTION_CATALOG_DIR) or an "
            "explicit --profile"
        )
    schema = json.loads(path.read_text(encoding="utf-8"))
    level = schema.get("providerPrivilegeLevel", "public")
    if level not in PRIVILEGE_LEVELS:
        raise ValueError(f"{path}: unknown providerPrivilegeLevel {level!r}")
    return level


def detect_privilege_level(manifest_bytes: bytes, catalog_dir: Path) -> str:
    """Return the lowest signing level at which the package can be installed.

    tizen-action rejects a package signed below the level of an action it
    provides, or below partner when it asks for background launch.
    """
    root = ET.fromstring(manifest_bytes)
    levels = ["public"]
    for el in root.iter(f"{TIZEN_NS}privilege"):
        privilege = (el.text or "").strip()
        if privilege in PLATFORM_PRIVILEGES:
            levels.append("platform")
        elif privilege in PARTNER_PRIVILEGES:
            levels.append("partner")
    for el in root.iter(f"{TIZEN_NS}metadata"):
        key, value = el.get("key"), el.get("value", "")
        if key == f"{ACTION_METADATA}/allow-background-launch" and value == "true":
            levels.append("partner")
        elif key == f"{ACTION_METADATA}/provider":
            levels.append(provider_level(value, catalog_dir))
    return max(levels, key=PRIVILEGE_LEVELS.index)


def add_common_arguments(parser: argparse.ArgumentParser) -> None:
    """Options shared by package_tpk.py and package_rpk.py."""
    parser.add_argument(
        "--profile",
        default=None,
        help="Signing profile (default: the lowest level the package needs)",
    )
    parser.add_argument(
        "--catalog-dir",
        type=Path,
        default=host_paths.default_catalog_dir(),
        help="Action catalog that defines the level of each provided action "
        "(default: ACTION_CATALOG_DIR)",
    )
    parser.add_argument(
        "--debug-dir",
        type=Path,
        default=None,
        help="Where to keep the stripped symbols, in one directory per package "
        "(default: .debug next to --output)",
    )
    parser.add_argument(
        "--gcc-bin",
        type=Path,
        default=None,
        help="Directory of the ARM binutils that split the symbols, for a "
        "compiler chosen with -DTIZEN_GCC_BIN (default: TIZEN_GCC_BIN, then "
        "the Tizen Studio)",
    )


def signing_profile(args: argparse.Namespace, manifest_bytes: bytes) -> str:
    if args.profile:
        return args.profile
    level = detect_privilege_level(manifest_bytes, args.catalog_dir)
    return f"action-provider-test-{level}"


def strip_stage(args: argparse.Namespace, stage: Path, pkgid: str) -> None:
    debug_root = args.debug_dir or args.output.parent / ".debug"
    split_stage(stage, package_debug_dir(debug_root, pkgid), args.gcc_bin)


def zip_directory(stage: Path, output_path: Path) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output_path, "w", compression=ZIP_DEFLATED) as zf:
        for path in sorted(stage.rglob("*")):
            if path.is_file() and path.name != ".manifest.tmp":
                zf.write(path, path.relative_to(stage).as_posix())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--bin", action="append", default=[], type=Path)
    parser.add_argument("--lib", action="append", default=[], type=Path)
    parser.add_argument("--res-dir", type=Path, default=None)
    parser.add_argument("--shared-res-dir", type=Path, default=None)
    parser.add_argument("--output", required=True, type=Path)
    add_common_arguments(parser)
    parser.add_argument("--scratch-dir", type=Path, default=None)
    parser.add_argument(
        "--arch",
        choices=sorted(ELF_ARCHES),
        default=None,
        help="Reject any bin/lib that is not an ELF for this architecture",
    )
    args = parser.parse_args()
    if args.arch:
        for f in [*args.bin, *args.lib]:
            verify_elf_arch(f, args.arch)

    manifest_bytes = args.manifest.read_bytes()
    manifest_xml = ET.fromstring(manifest_bytes)
    pkgid = package_id(manifest_xml)
    profile_name = signing_profile(args, manifest_bytes)

    declared_execs = []
    for tag in ("ui-application", "service-application"):
        for app in manifest_xml.findall(f"{TIZEN_NS}{tag}"):
            ex = app.attrib.get("exec", "")
            if ex:
                declared_execs.append(ex)

    scratch_parent = args.scratch_dir
    if scratch_parent is not None:
        scratch_parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="tpk-stage-", dir=scratch_parent) as tmp:
        stage = Path(tmp) / "stage"
        (stage / "bin").mkdir(parents=True)
        (stage / "lib").mkdir(parents=True)
        (stage / "res").mkdir(parents=True)
        (stage / "shared" / "res").mkdir(parents=True)

        (stage / "tizen-manifest.xml").write_bytes(manifest_bytes)
        for b in args.bin:
            dst = stage / "bin" / b.name
            shutil.copy2(b, dst)
            os.chmod(dst, 0o755)
        for l in args.lib:
            dst = stage / "lib" / l.name
            shutil.copy2(l, dst)
            os.chmod(dst, 0o755)
        if args.res_dir and args.res_dir.is_dir():
            for item in args.res_dir.iterdir():
                dst = stage / "res" / item.name
                if item.is_dir():
                    shutil.copytree(item, dst, dirs_exist_ok=True)
                else:
                    shutil.copy2(item, dst)
        if args.shared_res_dir and args.shared_res_dir.is_dir():
            for item in args.shared_res_dir.iterdir():
                dst = stage / "shared" / "res" / item.name
                if item.is_dir():
                    shutil.copytree(item, dst, dirs_exist_ok=True)
                else:
                    shutil.copy2(item, dst)

        strip_stage(args, stage, pkgid)
        sign_directory(stage, profile_name)
        zip_directory(stage, args.output)

        assert is_zipfile(args.output), "Output is not a valid zip"
        with ZipFile(args.output) as zf:
            assert zf.testzip() is None, "TPK zip integrity failed"
            names = set(zf.namelist())
            assert {
                "tizen-manifest.xml",
                "author-signature.xml",
                "signature1.xml",
            } <= names
            for ex in declared_execs:
                assert f"bin/{ex}" in names, f"Missing bin/{ex}"
            for l in args.lib:
                assert f"lib/{l.name}" in names, f"Missing lib/{l.name}"
        print(
            f"Signed TPK ({pkgid}, profile={profile_name}): {args.output} ({args.output.stat().st_size} bytes)"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

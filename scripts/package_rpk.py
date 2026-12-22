#!/usr/bin/env python3
"""Package and sign a Tizen RPK (for Plugin-only action categories)."""

import argparse
import os
import shutil
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

from package_tpk import (
    ELF_ARCHES,
    add_common_arguments,
    package_id,
    sign_directory,
    signing_profile,
    strip_stage,
    verify_elf_arch,
    zip_directory,
)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--lib", action="append", default=[], type=Path)
    parser.add_argument("--res-dir", type=Path, default=None)
    parser.add_argument("--output", required=True, type=Path)
    add_common_arguments(parser)
    parser.add_argument("--scratch-dir", type=Path, default=None)
    parser.add_argument(
        "--arch",
        choices=sorted(ELF_ARCHES),
        default=None,
        help="Reject any lib that is not an ELF for this architecture",
    )
    args = parser.parse_args()
    if args.arch:
        for f in args.lib:
            verify_elf_arch(f, args.arch)

    manifest_bytes = args.manifest.read_bytes()
    manifest_xml = ET.fromstring(manifest_bytes)
    pkgid = package_id(manifest_xml)
    profile_name = signing_profile(args, manifest_bytes)

    scratch_parent = args.scratch_dir
    if scratch_parent is not None:
        scratch_parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="rpk-stage-", dir=scratch_parent) as tmp:
        stage = Path(tmp) / "stage"
        (stage / "lib").mkdir(parents=True)
        (stage / "res").mkdir(parents=True)
        (stage / "tizen-manifest.xml").write_bytes(manifest_bytes)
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

        strip_stage(args, stage, pkgid)
        sign_directory(stage, profile_name)
        zip_directory(stage, args.output)
        with ZipFile(args.output) as zf:
            assert zf.testzip() is None
            assert {
                "tizen-manifest.xml",
                "author-signature.xml",
                "signature1.xml",
            } <= set(zf.namelist())
        print(
            f"Signed RPK ({pkgid}, profile={profile_name}): {args.output} ({args.output.stat().st_size} bytes)"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

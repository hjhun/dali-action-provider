#!/usr/bin/env python3
"""Build and sign the #366301 default-actions catalog RPK repeatably.

Globs entities/*.entity, categories/*.category, actions/*.action, and
action.seq from the tizen-action default-actions directory (matching
default-actions/CMakeLists.txt; plugin-actions/ stays provider-owned).
"""

import argparse
import shutil
import tempfile
from pathlib import Path
from zipfile import ZipFile

from package_tpk import sign_directory, zip_directory

REPO_ROOT = Path(__file__).resolve().parent.parent
TEMPLATE_PATH = REPO_ROOT / "catalog-rpk" / "tizen-manifest.xml.in"


def build_manifest(
    template: str,
    pkgid: str,
    version: str,
    res_version: str,
    entity_files: list[Path],
    category_files: list[Path],
    action_files: list[Path],
) -> str:
    ent_meta = "".join(
        f'    <metadata key="http://tizen.org/metadata/action/entity" value="{p.name}"/>\n'
        for p in entity_files
    )
    cat_meta = "".join(
        f'    <metadata key="http://tizen.org/metadata/action/category" value="{p.name}"/>\n'
        for p in category_files
    )
    act_meta = "".join(
        f'    <metadata key="http://tizen.org/metadata/action" value="{p.name}"/>\n'
        for p in action_files
    )
    return (
        template.replace("@CATALOG_PKGID@", pkgid)
        .replace("@CATALOG_VERSION@", version)
        .replace("@CATALOG_RES_VERSION@", res_version)
        .replace("@ENTITY_METADATA@", ent_meta)
        .replace("@CATEGORY_METADATA@", cat_meta)
        .replace("@ACTION_METADATA@", act_meta)
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--catalog-dir",
        type=Path,
        default=Path("/home/hjhun/samba/agent/workspace/tizen-action/default-actions"),
    )
    parser.add_argument(
        "--pkgid", default="org.tizen.action-framework.default-actions.w0"
    )
    parser.add_argument("--version", default="1.13.2")
    parser.add_argument("--res-version", default="2.0.0")
    parser.add_argument("--profile", default="action-provider-test-platform")
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--scratch-dir", type=Path, default=None)
    args = parser.parse_args()

    entity_files = sorted((args.catalog_dir / "entities").glob("*.entity"))
    category_files = sorted((args.catalog_dir / "categories").glob("*.category"))
    action_files = sorted((args.catalog_dir / "actions").glob("*.action"))
    seq_file = args.catalog_dir / "action.seq"
    if not seq_file.is_file():
        raise FileNotFoundError(f"Missing action.seq: {seq_file}")
    if not entity_files or not category_files or not action_files:
        raise RuntimeError(f"Incomplete catalog dir: {args.catalog_dir}")

    template = TEMPLATE_PATH.read_text(encoding="utf-8")
    manifest_text = build_manifest(
        template,
        args.pkgid,
        args.version,
        args.res_version,
        entity_files,
        category_files,
        action_files,
    )

    scratch_parent = args.scratch_dir
    if scratch_parent is not None:
        scratch_parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="catalog-rpk-", dir=scratch_parent) as tmp:
        stage = Path(tmp) / "stage"
        res_dir = stage / "res"
        res_dir.mkdir(parents=True)
        (stage / "tizen-manifest.xml").write_text(manifest_text, encoding="utf-8")
        for src in [*entity_files, *category_files, *action_files, seq_file]:
            shutil.copy2(src, res_dir / src.name)

        sign_directory(stage, args.profile)
        zip_directory(stage, args.output)
        with ZipFile(args.output) as zf:
            assert zf.testzip() is None
            names = set(zf.namelist())
            assert {
                "tizen-manifest.xml",
                "author-signature.xml",
                "signature1.xml",
                "res/action.seq",
            } <= names
        total = len(entity_files) + len(category_files) + len(action_files) + 1
        print(
            f"Signed catalog RPK ({args.pkgid} v{args.version} res={args.res_version}, "
            f"{total} res files: {len(entity_files)}E/{len(category_files)}C/{len(action_files)}A+seq): "
            f"{args.output} ({args.output.stat().st_size} bytes)"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

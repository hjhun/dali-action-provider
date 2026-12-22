#!/usr/bin/env python3
"""Package and sign every app TPK, plugin RPK and the catalog RPK for one arch.

Usage:
  python3 scripts/package_all.py --build-dir <build> --arch armv7l \\
      --out-dir dist/armv7l --scratch-dir <scratch>

Each package is staged by package_tpk.py / package_rpk.py with an ELF
architecture guard (--arch), so a wrong-arch binary can never be signed.
"""

import argparse
import subprocess
import sys
from pathlib import Path

from package_tpk import package_id

REPO_ROOT = Path(__file__).resolve().parent.parent
SCRIPTS = REPO_ROOT / "scripts"


def pkgid_of(manifest: Path) -> str:
    import xml.etree.ElementTree as ET

    return package_id(ET.parse(manifest).getroot())


def exec_names(manifest: Path) -> list[str]:
    import xml.etree.ElementTree as ET

    ns = "{http://tizen.org/ns/packages}"
    root = ET.parse(manifest).getroot()
    out = []
    for tag in ("ui-application", "service-application"):
        out += [a.attrib["exec"] for a in root.findall(f"{ns}{tag}") if a.get("exec")]
    return out


def run(cmd: list[str]) -> None:
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit(f"FAILED: {' '.join(cmd[:3])} ...")
    print(r.stdout.strip())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build-dir", required=True, type=Path)
    ap.add_argument("--arch", required=True, choices=["x86_64", "armv7l"])
    ap.add_argument("--out-dir", required=True, type=Path)
    ap.add_argument("--scratch-dir", type=Path, default=None)
    ap.add_argument("--catalog-dir", type=Path, default=None)
    ap.add_argument(
        "--profile",
        default=None,
        help="Signing profile for every TPK and plugin RPK (default: each "
        "package is signed at the lowest level it needs)",
    )
    ap.add_argument(
        "--gcc-bin",
        type=Path,
        default=None,
        help="Directory of the ARM binutils (default: TIZEN_GCC_BIN, then the "
        "Tizen Studio)",
    )
    ap.add_argument("--only", action="append", default=[], help="app/plugin name")
    args = ap.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    scratch = ["--scratch-dir", str(args.scratch_dir)] if args.scratch_dir else []
    catalog = ["--catalog-dir", str(args.catalog_dir)] if args.catalog_dir else []
    signing = (["--profile", args.profile] if args.profile else []) + catalog
    tools = ["--gcc-bin", str(args.gcc_bin)] if args.gcc_bin else []
    n_tpk = n_rpk = 0

    for app in sorted(p for p in (REPO_ROOT / "apps").iterdir() if p.is_dir()):
        if args.only and app.name not in args.only:
            continue
        manifest = args.build_dir / "apps" / app.name / "tizen-manifest.xml"
        bdir = manifest.parent
        cmd = [
            sys.executable,
            str(SCRIPTS / "package_tpk.py"),
            "--manifest",
            str(manifest),
        ]
        for ex in exec_names(manifest):
            cmd += ["--bin", str(bdir / ex)]
        for so in sorted(bdir.glob("lib*.so")):
            cmd += ["--lib", str(so)]
        cmd += ["--res-dir", str(app / "res"), "--arch", args.arch]
        cmd += signing + tools
        cmd += ["--output", str(args.out_dir / f"{pkgid_of(manifest)}.tpk")] + scratch
        run(cmd)
        n_tpk += 1

    for plug in sorted(p for p in (REPO_ROOT / "plugins").iterdir() if p.is_dir()):
        if args.only and plug.name not in args.only:
            continue
        manifest = args.build_dir / "plugins" / plug.name / "tizen-manifest.xml"
        cmd = [
            sys.executable,
            str(SCRIPTS / "package_rpk.py"),
            "--manifest",
            str(manifest),
        ]
        for so in sorted(manifest.parent.glob("lib*.so")):
            cmd += ["--lib", str(so)]
        cmd += ["--res-dir", str(plug / "res"), "--arch", args.arch]
        cmd += signing + tools
        cmd += ["--output", str(args.out_dir / f"{pkgid_of(manifest)}.rpk")] + scratch
        run(cmd)
        n_rpk += 1

    if not args.only:
        cmd = [
            sys.executable,
            str(SCRIPTS / "package_catalog_rpk.py"),
            "--output",
            str(args.out_dir / "org.tizen.action-catalog.rpk"),
        ]
        run(cmd + scratch + catalog)

    print(
        f"DONE arch={args.arch}: {n_tpk} TPK + {n_rpk} RPK (+ catalog) -> {args.out_dir}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

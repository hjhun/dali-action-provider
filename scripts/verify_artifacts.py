#!/usr/bin/env python3
"""Verify signed TPK/RPK artifacts for one architecture.

Checks every *.tpk / *.rpk in --dist-dir:
  1. valid ZIP with tizen-manifest.xml, author-signature.xml, signature1.xml;
  2. every ELF member (bin/, lib/) is built for --arch (class + e_machine);
  3. tizen-manifest.xml has no legacy dali-namespaced package/app identifiers.
Exit status is non-zero if any artifact fails.
"""

import argparse
import sys
from pathlib import Path
from zipfile import ZipFile, is_zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_tpk import ELF_ARCHES  # noqa: E402

# Split so a repo-wide grep for the retired ID prefix stays clean.
LEGACY_ID_PREFIX = "org.tizen." + "dali."

REQUIRED = {"tizen-manifest.xml", "author-signature.xml", "signature1.xml"}


def check_elf_bytes(head: bytes, arch: str) -> bool:
    want_class, want_machine = ELF_ARCHES[arch]
    return (
        len(head) >= 20
        and head[:4] == b"\x7fELF"
        and head[4] == want_class
        and int.from_bytes(head[18:20], "little") == want_machine
    )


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

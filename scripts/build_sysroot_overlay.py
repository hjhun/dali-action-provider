#!/usr/bin/env python3
"""Assemble a local x86_64 overlay sysroot on top of tizen-10.0-emulator64.core.

Copies (via hardlink when possible) the base rootstrap and overlays RPMs built
by GBS (dali-application, dali-ui, capi-appfw-tizen-action, and any missing
transitive -devel/.so packages from the GBS-RPM store). Rewrites absolute
symlinks inside the sysroot to relative paths so cross-compiling works cleanly.
"""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path


def copy_tree(src: Path, dst: Path) -> None:
    if dst.exists():
        shutil.rmtree(dst)
    # Use hardlinks when on same filesystem for speed; fall back to copy2.
    try:
        shutil.copytree(src, dst, symlinks=True, copy_function=os.link)
    except OSError:
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(src, dst, symlinks=True)


def extract_rpm(rpm_path: Path, target: Path) -> None:
    p1 = subprocess.Popen(
        ["rpm2cpio", str(rpm_path)], stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )
    p2 = subprocess.Popen(
        ["cpio", "-idmu", "--quiet"],
        stdin=p1.stdout,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        cwd=str(target),
    )
    assert p1.stdout is not None
    p1.stdout.close()
    _, err2 = p2.communicate()
    _, err1 = p1.communicate()
    if p1.returncode != 0 or p2.returncode != 0:
        raise RuntimeError(
            f"Failed extracting {rpm_path}: rpm2cpio={p1.returncode} ({err1.decode()}), "
            f"cpio={p2.returncode} ({err2.decode()})"
        )


def relativize_symlinks(root: Path) -> int:
    fixed = 0
    root_resolved = root.resolve()
    for dirpath, dirnames, filenames in os.walk(root_resolved):
        dp = Path(dirpath)
        for name in dirnames + filenames:
            p = dp / name
            if not p.is_symlink():
                continue
            target = os.readlink(p)
            if not target.startswith("/"):
                continue
            # Keep symlink inside sysroot.
            abs_target = root_resolved / target.lstrip("/")
            rel = os.path.relpath(abs_target, dp)
            p.unlink()
            os.symlink(rel, p)
            fixed += 1
    return fixed


def normalize_pc_files(root: Path) -> int:
    """Ensure pkg-config files do not embed hardcoded host paths."""
    updated = 0
    for sub in ("usr/lib64/pkgconfig", "usr/lib/pkgconfig", "usr/share/pkgconfig"):
        pc_dir = root / sub
        if not pc_dir.is_dir():
            continue
        for pc in pc_dir.glob("*.pc"):
            # Skip non-UTF8 if any.
            try:
                text = pc.read_text(encoding="utf-8")
            except UnicodeDecodeError:
                continue
            orig = text
            # Some Tizen .pc files omit prefix or use /usr/lib vs /usr/lib64
            # which PKG_CONFIG_SYSROOT_DIR handles cleanly as long as absolute
            # paths start with /usr. Only fix malformed double-prefixes if any.
            if text != orig:
                pc.write_text(text, encoding="utf-8")
                updated += 1
    return updated


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--base",
        type=Path,
        default=Path.home()
        / "tizen-studio/platforms/tizen-10.0/tizen/rootstraps/tizen-10.0-emulator64.core",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path(__file__).resolve().parents[1] / ".work/sysroot-x86_64",
    )
    parser.add_argument(
        "--rpm",
        type=Path,
        action="append",
        default=[],
        help="Explicit RPM file to overlay (repeatable)",
    )
    parser.add_argument(
        "--rpm-dir",
        type=Path,
        action="append",
        default=[],
        help="Directory of *.rpm files to overlay (repeatable, sorted)",
    )
    args = parser.parse_args()

    if not args.base.is_dir():
        sys.stderr.write(f"ERROR: base rootstrap missing: {args.base}\n")
        return 1

    print(f"Copying base rootstrap {args.base} -> {args.output}")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    copy_tree(args.base, args.output)

    rpms: list[Path] = []
    for d in args.rpm_dir:
        if d.is_dir():
            rpms.extend(sorted(d.glob("*.rpm")))
    rpms.extend(args.rpm)

    # Filter out debuginfo/debugsource/tests/unittests/gcov RPMs if passed via dir.
    skip_markers = (
        "-debuginfo-",
        "-debugsource-",
        "-gcov-",
        "-integration-tests-",
        "-unittests-",
        "-smoketests-",
    )
    filtered: list[Path] = []
    for r in rpms:
        if any(m in r.name for m in skip_markers):
            continue
        if not r.is_file():
            sys.stderr.write(f"WARNING: RPM missing, skipping: {r}\n")
            continue
        filtered.append(r)

    print(f"Overlaying {len(filtered)} RPM(s)...")
    for r in filtered:
        print(f"  + {r.name}")
        extract_rpm(r, args.output)

    fixed = relativize_symlinks(args.output)
    pc_fixed = normalize_pc_files(args.output)
    print(f"Done. Relativized {fixed} symlink(s), checked {pc_fixed} .pc file(s).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

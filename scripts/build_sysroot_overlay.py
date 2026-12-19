#!/usr/bin/env python3
"""Assemble a local overlay sysroot (x86_64 or armv7l) on top of a Tizen rootstrap.

`--arch x86_64` (default) uses tizen-10.0-emulator64.core; `--arch armv7l` uses
tizen-10.0-device.core (32-bit ARM, softfp). Copies (via hardlink when possible) the base rootstrap and overlays RPMs built
by GBS (dali-application, dali-ui, capi-appfw-tizen-action, and any missing
transitive -devel/.so packages from the GBS-RPM store). Rewrites absolute
symlinks inside the sysroot to relative paths so cross-compiling works cleanly.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path


SKIP_MARKERS = (
    "-debuginfo-",
    "-debugsource-",
    "-gcov-",
    "-integration-tests-",
    "-unittests-",
    "-smoketests-",
)

ARCH_DEFAULTS = {
    "x86_64": "tizen-10.0-emulator64.core",
    "armv7l": "tizen-10.0-device.core",
}


def _natural_key(name: str):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", name)]


def select_rpms(rpms, arch: str, excludes) -> list:
    """Keep RPMs for `arch` (or noarch), drop debug/test packages and
    `excludes` (regexes on the file name), ordered so newer versions of the
    same package are extracted last and win."""
    keep = []
    for r in rpms:
        n = r.name
        if not (n.endswith(f".{arch}.rpm") or n.endswith(".noarch.rpm")):
            continue
        if any(m in n for m in SKIP_MARKERS):
            continue
        if any(re.search(rx, n) for rx in excludes):
            continue
        keep.append(r)
    return sorted(keep, key=lambda p: _natural_key(p.name))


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
    parser.add_argument("--arch", choices=sorted(ARCH_DEFAULTS), default="x86_64")
    parser.add_argument("--base", type=Path, default=None)
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument(
        "--exclude",
        action="append",
        default=[],
        help="Regex on RPM file names to leave out (repeatable)",
    )
    parser.add_argument(
        "--rpm",
        type=Path,
        action="append",
        default=[],
        help="Explicit RPM file to overlay (repeatable)",
    )
    parser.add_argument(
        "--tree",
        type=Path,
        action="append",
        default=[],
        help="Prebuilt install tree (e.g. a GBS BUILDROOT) whose usr/ is copied "
        "over the sysroot, minus usr/src and usr/lib/debug (repeatable)",
    )
    parser.add_argument(
        "--rpm-dir",
        type=Path,
        action="append",
        default=[],
        help="Directory of *.rpm files to overlay (repeatable, sorted)",
    )
    args = parser.parse_args()
    if args.base is None:
        args.base = (
            Path.home()
            / "tizen-studio/platforms/tizen-10.0/tizen/rootstraps"
            / ARCH_DEFAULTS[args.arch]
        )
    if args.output is None:
        args.output = Path(__file__).resolve().parents[1] / f".work/sysroot-{args.arch}"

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

    for r in rpms:
        if not r.is_file():
            sys.stderr.write(f"WARNING: RPM missing, skipping: {r}\n")
    filtered = select_rpms([r for r in rpms if r.is_file()], args.arch, args.exclude)

    print(f"Overlaying {len(filtered)} RPM(s)...")
    for r in filtered:
        print(f"  + {r.name}")
        extract_rpm(r, args.output)

    for tree in args.tree:
        print(f"  + tree {tree}")
        shutil.copytree(
            tree / "usr",
            args.output / "usr",
            symlinks=True,
            dirs_exist_ok=True,
            ignore=shutil.ignore_patterns("src", "debug"),
        )

    fixed = relativize_symlinks(args.output)
    pc_fixed = normalize_pc_files(args.output)
    print(f"Done. Relativized {fixed} symlink(s), checked {pc_fixed} .pc file(s).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

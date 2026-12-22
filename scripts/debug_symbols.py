"""Move debug symbols of a staged package into separate .debug files."""

import subprocess
from pathlib import Path

import host_paths

EM_ARM = 40


def package_debug_dir(debug_root: Path, package_id: str) -> Path:
    """Return the symbol directory of one package, a strict child of debug_root."""
    root = debug_root.resolve()
    path = (root / package_id).resolve()
    # Also rejects a link: its target is not the directory of this package.
    if path == root or path.relative_to(root) != Path(package_id):
        raise ValueError(f"{debug_root / package_id}: not a directory of {root}")
    return path


def _arm_tool_prefix(gcc_bin: Path | None) -> str:
    directory = host_paths.arm_gcc_bin(gcc_bin)
    prefix = f"{directory}/arm-linux-gnueabi-"
    for tool in ("objcopy", "strip"):
        if not Path(prefix + tool).is_file():
            raise SystemExit(
                f"ARM binutils not found: {prefix}{tool}. Set --gcc-bin or "
                "TIZEN_GCC_BIN to their directory, or TIZEN_STUDIO_HOME to the "
                "Tizen Studio that has them"
            )
    return prefix


def _debug_file(debug_dir: Path, relative: Path) -> Path:
    """Return where the symbols of the staged file go, strictly inside debug_dir."""
    path = debug_dir / relative.with_name(relative.name + ".debug")
    for parent in (path, *path.parents):
        if parent == debug_dir:
            break
        if parent.is_symlink():
            raise ValueError(f"{parent}: symbolic link in a debug directory")
    root = debug_dir.resolve()
    if root not in path.resolve().parents:
        raise ValueError(f"{path}: not inside {root}")
    return path


def _remove_old_symbols(debug_dir: Path) -> None:
    """Remove the .debug files; anything else in debug_dir is not ours."""
    for path in list(debug_dir.rglob("*.debug")):
        if path.is_symlink() or path.is_file():
            path.unlink()


def _machine(path: Path) -> int | None:
    """Return e_machine of an ELF file, or None for any other file."""
    with open(path, "rb") as f:
        head = f.read(20)
    if len(head) < 20 or head[:4] != b"\x7fELF":
        return None
    return int.from_bytes(head[18:20], "little")


def _split_file(elf: Path, debug: Path, tool_prefix: str) -> None:
    def run(tool: str, *args: str) -> None:
        subprocess.run([tool_prefix + tool, *args], check=True)

    debug.parent.mkdir(parents=True, exist_ok=True)
    run("objcopy", "--only-keep-debug", str(elf), str(debug))
    run("strip", "--strip-unneeded", str(elf))
    # Lets gdb and addr2line match the stripped file with its .debug file.
    run("objcopy", f"--add-gnu-debuglink={debug}", str(elf))


def split_stage(stage: Path, debug_dir: Path, gcc_bin: Path | None = None) -> None:
    """Strip every ELF under stage; its symbols go to the same path + .debug.

    debug_dir belongs to this one package: its earlier .debug files are removed.
    Raises ValueError, before anything is changed, if a link in debug_dir would
    take symbols elsewhere.
    gcc_bin overrides where the ARM binutils are (see host_paths.arm_gcc_bin).
    """
    elves = []
    for path in sorted(p for p in stage.rglob("*") if p.is_file()):
        machine = _machine(path)
        if machine is not None:
            debug = _debug_file(debug_dir, path.relative_to(stage))
            elves.append((path, debug, machine))
    _remove_old_symbols(debug_dir)
    for path, debug, machine in elves:
        prefix = _arm_tool_prefix(gcc_bin) if machine == EM_ARM else ""
        _split_file(path, debug, prefix)

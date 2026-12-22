"""Where the tools and inputs outside this repository are.

Every location is an environment variable with a default below the home
directory of the current user.
"""

import os
from pathlib import Path


def from_env(name: str, default: Path) -> Path:
    value = os.environ.get(name)
    return Path(value) if value else default


def default_catalog_dir() -> Path:
    """Return where the action catalog is expected; it may not exist."""
    return from_env(
        "ACTION_CATALOG_DIR",
        Path.home() / "samba/agent/workspace/tizen-action/default-actions",
    )


def catalog_dir(explicit: Path | None) -> Path:
    """Return the action catalog, or exit when there is none."""
    path = explicit or default_catalog_dir()
    if not path.is_dir():
        raise SystemExit(
            f"Action catalog not found: {path}. Set --catalog-dir or "
            "ACTION_CATALOG_DIR to the default-actions directory of tizen-action"
        )
    return path


def tizen_studio_home() -> Path:
    return from_env("TIZEN_STUDIO_HOME", Path.home() / "tizen-studio")


def arm_gcc_bin(explicit: Path | None = None) -> Path:
    """Return the directory of the ARM GCC and its binutils.

    cmake/tizen_armv7l.cmake resolves the compiler in the same order.
    """
    return explicit or from_env(
        "TIZEN_GCC_BIN",
        tizen_studio_home() / "tools/arm-linux-gnueabi-gcc-14.2/bin",
    )


def tizen_studio_data() -> Path:
    return from_env("TIZEN_STUDIO_DATA", Path.home() / "tizen-studio-data")

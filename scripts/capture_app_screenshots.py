#!/usr/bin/env python3
"""Capture main and detail UI screenshots for all 21 DALi UI apps via winfo -dump_screen.

Uses the calibrated 1024x768 interaction specs from verify_aurum_ui.py,
captures each app's initial view (`<app>.png`) and post-interaction detail
view (`<app>_detail.png`) directly on the Tizen target via `winfo -dump_screen`,
and pulls them into `docs/apps/images/`.
"""

import argparse
import hashlib
import json
import subprocess
import sys
import time
from pathlib import Path

SCRIPTS_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPTS_DIR.parent
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))

from verify_aurum_ui import APP_SPECS, inject_evdev_click, inject_evdev_move  # noqa: E402

GUEST_DIR = "/tmp/dali_doc_shots"
WIDTH = 1024
HEIGHT = 768


def sdb(serial: str, *args: str, timeout: int = 30, check: bool = True) -> str:
    proc = subprocess.run(
        ["sdb", "-s", serial, *args],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=timeout,
        check=check,
    )
    return proc.stdout


def dump_screen(serial: str, filename: str) -> None:
    out = sdb(
        serial,
        "shell",
        f"winfo -dump_screen -p {GUEST_DIR}/ -n {filename}",
        timeout=20,
    )
    if "make dump:" not in out:
        raise RuntimeError(f"winfo -dump_screen failed for {filename}: {out}")


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--serial", required=True, help="sdb device serial")
    ap.add_argument(
        "--out-dir",
        type=Path,
        default=REPO_ROOT / "docs" / "apps" / "images",
    )
    ap.add_argument("--only", nargs="*", default=None, help="Subset of app slugs")
    args = ap.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    sdb(args.serial, "shell", f"rm -rf {GUEST_DIR} && mkdir -p {GUEST_DIR}")

    specs = [s for s in APP_SPECS if not args.only or s.name in args.only]
    changed_count = 0
    same_apps = []

    try:
        for spec in specs:
            # Ensure clean start
            sdb(
                args.serial,
                "shell",
                f"app_launcher -t {spec.appid} >/dev/null 2>&1 || true",
            )
            time.sleep(0.3)

            if spec.pre_action:
                payload = json.dumps({"id": 1, "params": spec.pre_action})
                sdb(
                    args.serial,
                    "shell",
                    f"action-tool execute --json {json.dumps(payload)} >/dev/null 2>&1 || true",
                )
                time.sleep(0.8)

            sdb(args.serial, "shell", f"app_launcher -s {spec.appid} >/dev/null 2>&1")
            time.sleep(1.5)

            # Move cursor to corner so hover does not obscure controls
            inject_evdev_move(args.serial, WIDTH - 14, HEIGHT - 13, WIDTH, HEIGHT)
            time.sleep(0.2)

            main_name = f"{spec.name}.png"
            detail_name = f"{spec.name}_detail.png"

            dump_screen(args.serial, main_name)

            # Trigger detail / sub-view interaction
            x, y = spec.click_xy
            inject_evdev_click(args.serial, x, y, WIDTH, HEIGHT)
            time.sleep(1.0)
            inject_evdev_move(args.serial, WIDTH - 14, HEIGHT - 13, WIDTH, HEIGHT)
            time.sleep(0.2)

            dump_screen(args.serial, detail_name)

            # Terminate app before next
            sdb(
                args.serial,
                "shell",
                f"app_launcher -t {spec.appid} >/dev/null 2>&1 || true",
            )

            # Pull both images
            main_dst = args.out_dir / main_name
            detail_dst = args.out_dir / detail_name
            sdb(args.serial, "pull", f"{GUEST_DIR}/{main_name}", str(main_dst))
            sdb(args.serial, "pull", f"{GUEST_DIR}/{detail_name}", str(detail_dst))

            differs = sha256(main_dst) != sha256(detail_dst)
            if differs:
                changed_count += 1
            else:
                same_apps.append(spec.name)
            print(
                f"[{'DIFF' if differs else 'SAME'}] {spec.name:15s} "
                f"({spec.control_label}) "
                f"main={main_dst.stat().st_size // 1024}KB detail={detail_dst.stat().st_size // 1024}KB"
            )
    finally:
        sdb(args.serial, "shell", f"rm -rf {GUEST_DIR}", check=False)

    print(
        f"\nCaptured {len(specs)} apps ({len(specs) * 2} PNGs): {changed_count} changed, {len(same_apps)} identical ({same_apps})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

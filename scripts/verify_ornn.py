#!/usr/bin/env python3
"""Helper to install TPK/RPK on tizen-ornn, capture screenshot, and check dlog."""

import argparse
import subprocess
import sys
from pathlib import Path


def sdb(serial: str, *args: str, check: bool = True) -> subprocess.CompletedProcess:
    cmd = ["sdb", "-s", serial, *args]
    return subprocess.run(cmd, capture_output=True, text=True, check=check)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default="127.0.0.1:44097")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_inst = sub.add_parser("install")
    p_inst.add_argument("package", type=Path)

    p_shot = sub.add_parser("screenshot")
    p_shot.add_argument("output", type=Path)
    p_shot.add_argument("--name", default="ornn_capture.png")

    p_dlog = sub.add_parser("dlog-start")
    p_dlog_stop = sub.add_parser("dlog-fetch")
    p_dlog_stop.add_argument("output", type=Path)

    args = parser.parse_args()
    sdb(args.serial, "root", "on", check=False)

    if args.cmd == "install":
        remote = f"/tmp/{args.package.name}"
        sdb(args.serial, "push", str(args.package), remote)
        r = sdb(
            args.serial,
            "shell",
            f"pkgcmd -i -t {args.package.suffix.lstrip('.')} -p {remote} -q",
            check=False,
        )
        sys.stdout.write(r.stdout + r.stderr)
        sdb(args.serial, "shell", f"rm -f {remote}", check=False)
        return r.returncode

    if args.cmd == "screenshot":
        sdb(args.serial, "shell", f"winfo -dump_screen -p /tmp/ -n {args.name}")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        sdb(args.serial, "pull", f"/tmp/{args.name}", str(args.output))
        sdb(args.serial, "shell", f"rm -f /tmp/{args.name}", check=False)
        print(f"Captured {args.output}")
        return 0

    if args.cmd == "dlog-start":
        sdb(args.serial, "shell", "rm -f /tmp/dlog.txt && dlogutil -c", check=False)
        print("Cleared guest dlog buffer")
        return 0

    if args.cmd == "dlog-fetch":
        args.output.parent.mkdir(parents=True, exist_ok=True)
        sdb(
            args.serial,
            "shell",
            "dlogutil -d -v threadtime > /tmp/dlog.txt",
            check=False,
        )
        sdb(args.serial, "pull", "/tmp/dlog.txt", str(args.output))
        sdb(args.serial, "shell", "rm -f /tmp/dlog.txt", check=False)
        print(f"Fetched {args.output}")
        return 0

    return 1


if __name__ == "__main__":
    raise SystemExit(main())

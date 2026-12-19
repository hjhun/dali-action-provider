#!/usr/bin/env python3
"""Automated UI touch/click, keyboard focus, and DALI_TRACE verifier for 21 apps.

Uses `tizen-aurum-ui-automation` (`aurum-ui`) for session health, accessibility
tree inspection, and native-resolution screenshot capture. On input:
  - `--input-backend aurum` sends Aurum gRPC `click`/`key` RPCs only.
  - `--input-backend evdev` injects Linux evdev events into the guest Virtio
    Tablet (`/dev/input/event1`) and Keyboard (`/dev/input/event0`).
  - `--input-backend auto` (default) probes Aurum `click` once; if the target
    kernel lacks `/dev/uinput` (Aurum RspStatus::ERROR=2), it explicitly logs
    that capability gap and falls back to guest evdev input while continuing to
    use Aurum for health, tree, and screenshots.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_dlog  # noqa: E402

DEFAULT_AURUM_BIN = (
    "/home/hjhun/samba/workspace/tizen-action-examples/.agents/skills/"
    "tizen-aurum-ui-automation/scripts/aurum-ui"
)
DEFAULT_SERIAL = "127.0.0.1:44097"


@dataclass(frozen=True)
class AppSpec:
    name: str
    wave: int
    appid: str
    control_label: str
    click_xy: tuple[int, int]
    expect_seq: list[str]
    expect_state_change: bool = True
    pre_action: dict[str, Any] | None = None
    negative_probe: bool = False


# Native 1024x768 control coordinates calibrated from rendered captures.
APP_SPECS: list[AppSpec] = [
    # Wave 2 (5 apps)
    AppSpec(
        "settings",
        2,
        "org.tizen.dali.settings",
        "Nav: Sound Output",
        (135, 300),
        ["ui_created", "ui_nav_selected", "state_write_ok"],
        negative_probe=True,
    ),
    AppSpec(
        "calendar",
        2,
        "org.tizen.dali.calendar",
        "Button: Full Month Agenda",
        (168, 90),
        ["ui_created", "ui_click"],
        expect_state_change=False,
    ),
    AppSpec(
        "reminder",
        2,
        "org.tizen.dali.reminder",
        "Nav: Today (2)",
        (135, 148),
        ["ui_created", "ui_nav_selected"],
        expect_state_change=False,
    ),
    AppSpec(
        "photo",
        2,
        "org.tizen.dali.photo",
        "Tab: Albums",
        (141, 89),
        ["ui_created", "ui_click"],
        expect_state_change=False,
    ),
    AppSpec(
        "health",
        2,
        "org.tizen.dali.health",
        "Button: Start Morning Yoga",
        (936, 567),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    # Wave 3 (5 apps)
    AppSpec(
        "broadcast",
        3,
        "org.tizen.dali.broadcast",
        "Tab: Favorites",
        (185, 89),
        ["ui_created", "ui_click"],
        expect_state_change=False,
        negative_probe=True,
    ),
    AppSpec(
        "music",
        3,
        "org.tizen.dali.music",
        "Tab: Playlists",
        (133, 91),
        ["ui_created", "ui_click"],
        expect_state_change=False,
    ),
    AppSpec(
        "video",
        3,
        "org.tizen.dali.video",
        "Tab: Series",
        (137, 91),
        ["ui_created", "ui_click"],
        expect_state_change=False,
    ),
    AppSpec(
        "art",
        3,
        "org.tizen.dali.art",
        "Tab: Favorites",
        (144, 89),
        ["ui_created", "ui_click"],
        expect_state_change=False,
    ),
    AppSpec(
        "camera",
        3,
        "org.tizen.dali.camera",
        "Button: 2x Zoom",
        (404, 333),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    # Wave 4 (5 apps)
    AppSpec(
        "iot",
        4,
        "org.tizen.dali.iot",
        "Scene: Good Morning",
        (278, 108),
        ["ui_created", "ui_click", "state_write_ok"],
        negative_probe=True,
    ),
    AppSpec(
        "gaming",
        4,
        "org.tizen.dali.gaming",
        "Genre: fps",
        (127, 200),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    AppSpec(
        "multiview",
        4,
        "org.tizen.dali.multiview",
        "Layout: Split 2",
        (63, 98),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    AppSpec(
        "browser",
        4,
        "org.tizen.dali.browser",
        "Button: + Tab",
        (538, 98),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    AppSpec(
        "screenshare",
        4,
        "org.tizen.dali.screenshare",
        "Mode: Mirroring",
        (766, 150),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    # Wave 5 (6 UI apps)
    AppSpec(
        "system",
        5,
        "org.tizen.dali.system",
        "Master: Preset 50%",
        (266, 217),
        ["ui_created", "ui_click", "state_write_ok"],
        negative_probe=True,
    ),
    AppSpec(
        "appaccount",
        5,
        "org.tizen.dali.appaccount",
        "Profile: Switch (Kids)",
        (77, 505),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    AppSpec(
        "profile",
        5,
        "org.tizen.dali.profile",
        "Tab: Manage",
        (146, 90),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
    AppSpec(
        "home",
        5,
        "org.tizen.dali.home",
        "Tab: Live",
        (137, 90),
        ["ui_created", "ui_tab_selected", "state_write_ok"],
    ),
    AppSpec(
        "presentation",
        5,
        "org.tizen.dali.presentation",
        "History: Show again",
        (934, 463),
        ["ui_created", "ui_click", "state_write_ok"],
        pre_action={
            "name": "Tv_Tizen.Action.Presentation_ShowNudge",
            "appid": "org.tizen.dali.presentation",
            "arguments": {
                "nudge": {
                    "Title": "Aurum Touch Check",
                    "Contents": [
                        {
                            "Type": "Text",
                            "Value": "Verified via Aurum screenshot + evdev focus.",
                        },
                        {
                            "Type": "Image",
                            "Value": "https://cdn.samsung.local/nudges/cinema.png",
                        },
                    ],
                }
            },
        },
    ),
    AppSpec(
        "securitycenter",
        5,
        "org.tizen.dali.securitycenter",
        "Tab: EDP",
        (308, 91),
        ["ui_created", "ui_click", "state_write_ok"],
    ),
]


def run_cmd(
    cmd: list[str], *, check: bool = True, timeout: int = 30
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        cmd, capture_output=True, text=True, check=check, timeout=timeout
    )


def sdb(
    serial: str, *args: str, check: bool = True, timeout: int = 30
) -> subprocess.CompletedProcess[str]:
    return run_cmd(["sdb", "-s", serial, *args], check=check, timeout=timeout)


def sdb_shell(serial: str, cmd: str, *, check: bool = False, timeout: int = 30) -> str:
    r = sdb(serial, "shell", cmd, check=check, timeout=timeout)
    return r.stdout + r.stderr


def aurum_cmd(
    aurum_bin: str, *args: str, check: bool = True, timeout: int = 25
) -> dict[str, Any]:
    r = run_cmd([aurum_bin, *args], check=check, timeout=timeout)
    raw = (r.stdout or "").strip()
    if not raw:
        return {"raw": "", "rc": r.returncode}
    try:
        return json.loads(raw)
    except json.JSONDecodeError:
        brace = raw.find("{")
        if brace != -1:
            try:
                return json.loads(raw[brace:])
            except json.JSONDecodeError:
                pass
        return {"raw": raw, "stderr": r.stderr, "rc": r.returncode}


def aurum_screenshot(aurum_bin: str, serial: str, out_path: Path) -> None:
    last_err: Exception | None = None
    for attempt in range(3):
        try:
            aurum_cmd(aurum_bin, "screenshot", str(out_path), timeout=25)
            if out_path.exists() and out_path.stat().st_size > 0:
                return
        except Exception as exc:
            last_err = exc
        if attempt < 2:
            sdb_shell(
                serial,
                "pkill -9 -f aurum-bootstrap 2>/dev/null || true",
                timeout=10,
            )
            time.sleep(0.5)
            aurum_cmd(
                aurum_bin, "session-start", "--serial", serial, check=False, timeout=25
            )
            time.sleep(1.0)
    raise RuntimeError(f"Aurum screenshot failed for {out_path}: {last_err}")


def probe_input_backend(aurum_bin: str, serial: str, requested: str) -> tuple[str, str]:
    if requested in ("aurum", "evdev"):
        return requested, f"explicit:{requested}"
    # Check /dev/uinput before probing Aurum click so we record the exact cause
    # without destabilizing aurum-bootstrap's screenshot RPC stream.
    uinput = sdb_shell(serial, "test -e /dev/uinput && echo YES || echo NO").strip()
    if "NO" in uinput:
        return (
            "evdev",
            "guest lacks /dev/uinput (E20 ensureInputGenerator=-12, Aurum click status=2; using Virtio Tablet/Keyboard evdev)",
        )
    try:
        res = aurum_cmd(aurum_bin, "click", "1010", "755", check=False, timeout=8)
        if res.get("status") == 0:
            return "aurum", "aurum_click_ok"
        return (
            "evdev",
            f"aurum_click_status={res.get('status')} (fallback to evdev)",
        )
    except Exception as exc:
        return "evdev", f"aurum_click_exception={exc}"


def inject_evdev_click(serial: str, x: int, y: int, width: int, height: int) -> None:
    ax = max(0, min(32767, int(x * 32767 / max(1, width))))
    ay = max(0, min(32767, int(y * 32767 / max(1, height))))
    py = (
        "import struct,time;"
        "ev=lambda t,c,v:struct.pack('QQHHi',0,0,t,c,v);"
        "f=open('/dev/input/event1','wb',buffering=0);"
        f"f.write(ev(3,0,{ax})+ev(3,1,{ay})+ev(0,0,0));"
        "time.sleep(0.08);"
        "f.write(ev(1,0x110,1)+ev(0,0,0));"
        "time.sleep(0.08);"
        "f.write(ev(1,0x110,0)+ev(0,0,0));"
        "f.close()"
    )
    sdb_shell(serial, f'python3 -c "{py}"', check=True, timeout=15)


def inject_evdev_move(serial: str, x: int, y: int, width: int, height: int) -> None:
    ax = max(0, min(32767, int(x * 32767 / max(1, width))))
    ay = max(0, min(32767, int(y * 32767 / max(1, height))))
    py = (
        "import struct;"
        "ev=lambda t,c,v:struct.pack('QQHHi',0,0,t,c,v);"
        "f=open('/dev/input/event1','wb',buffering=0);"
        f"f.write(ev(3,0,{ax})+ev(3,1,{ay})+ev(0,0,0));"
        "f.close()"
    )
    sdb_shell(serial, f'python3 -c "{py}"', check=False, timeout=10)


def inject_evdev_keys(serial: str, key_codes: list[int]) -> None:
    codes_str = ",".join(str(c) for c in key_codes)
    py = (
        "import struct,time;"
        "ev=lambda t,c,v:struct.pack('QQHHi',0,0,t,c,v);"
        "f=open('/dev/input/event0','wb',buffering=0);"
        f"for c in [{codes_str}]:"
        "f.write(ev(1,c,1)+ev(0,0,0));time.sleep(0.06);"
        "f.write(ev(1,c,0)+ev(0,0,0));time.sleep(0.10)\n"
        "f.close()"
    )
    # Use a multiline script to keep syntax clean.
    script = (
        "import struct,time\n"
        "ev=lambda t,c,v:struct.pack('QQHHi',0,0,t,c,v)\n"
        "with open('/dev/input/event0','wb',buffering=0) as f:\n"
        f"  for c in [{codes_str}]:\n"
        "    f.write(ev(1,c,1)+ev(0,0,0)); time.sleep(0.06)\n"
        "    f.write(ev(1,c,0)+ev(0,0,0)); time.sleep(0.10)\n"
    )
    sdb_shell(serial, f"python3 -c {json.dumps(script)}", check=False, timeout=15)


def perform_click(
    aurum_bin: str, serial: str, backend: str, x: int, y: int, width: int, height: int
) -> None:
    if backend == "aurum":
        res = aurum_cmd(aurum_bin, "click", str(x), str(y), check=False)
        if res.get("status") != 0:
            raise RuntimeError(f"Aurum click failed: {res}")
    else:
        inject_evdev_click(serial, x, y, width, height)


def perform_move_away(
    aurum_bin: str, serial: str, backend: str, width: int, height: int
) -> None:
    tx, ty = max(0, width - 14), max(0, height - 13)
    if backend == "aurum":
        aurum_cmd(aurum_bin, "move", str(tx), str(ty), check=False)
    else:
        inject_evdev_move(serial, tx, ty, width, height)


def perform_focus_nav(aurum_bin: str, serial: str, backend: str) -> None:
    if backend == "aurum":
        aurum_cmd(aurum_bin, "key", "Tab", "--count", "2", check=False)
    else:
        # KEY_TAB = 15
        inject_evdev_keys(serial, [15, 15])


def invoke_action_tool(
    serial: str, name: str, appid: str, arguments: dict[str, Any]
) -> dict[str, Any]:
    payload = json.dumps(
        {
            "jsonrpc": "2.0",
            "id": 1,
            "params": {"name": name, "appid": appid, "arguments": arguments},
        },
        separators=(",", ":"),
    )
    out = sdb_shell(serial, f"action-tool invoke '{payload}'", timeout=20)
    for line in out.splitlines():
        if line.startswith("action result json"):
            _, _, body = line.partition(":")
            try:
                return json.loads(body.strip())
            except json.JSONDecodeError:
                return {"raw": body.strip()}
    return {"raw": out.strip()}


def read_state_generation(serial: str, pkgid: str) -> int | None:
    db = f"/opt/usr/home/owner/apps_rw/{pkgid}/data/state.db"
    out = sdb_shell(
        serial,
        f"python3 -c \"import sqlite3; c=sqlite3.connect('{db}'); "
        "r=c.execute(\\\"SELECT value FROM schema_meta WHERE key='generation'\\\").fetchone(); "
        'print(r[0] if r else -1)"',
        timeout=10,
    ).strip()
    for token in reversed(out.splitlines()):
        token = token.strip()
        if token.isdigit() or (token.startswith("-") and token[1:].isdigit()):
            return int(token)
    return None


def image_diff_percent(before_path: Path, after_path: Path) -> float:
    with Image.open(before_path) as a, Image.open(after_path) as b:
        diff = ImageChops.difference(a.convert("RGB"), b.convert("RGB"))
        bbox = diff.getbbox()
        if not bbox:
            return 0.0
        # Compute fraction of pixels with channel delta > 8.
        gray = diff.convert("L")
        hist = gray.histogram()
        changed = sum(hist[9:])
        total = a.size[0] * a.size[1]
        return round((changed / max(1, total)) * 100.0, 3)


def dlog_bookmark(serial: str) -> str:
    out = sdb_shell(
        serial, "dlogutil -d -v threadtime DALI_TRACE:V *:S | tail -n 1", timeout=10
    )
    for line in reversed(out.splitlines()):
        if "DALI_TRACE" in line:
            return line.strip()
    return ""


def dlog_fetch_since(serial: str, bookmark: str, out_path: Path) -> str:
    remote = "/tmp/dlog_aurum_check.txt"
    sdb_shell(serial, f"dlogutil -d -v threadtime > {remote}", timeout=20)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sdb(serial, "pull", remote, str(out_path), check=True, timeout=20)
    sdb_shell(serial, f"rm -f {remote}", check=False, timeout=10)
    text = out_path.read_text(encoding="utf-8", errors="replace")
    if bookmark:
        idx = text.rfind(bookmark)
        if idx != -1:
            end_nl = text.find("\n", idx)
            if end_nl != -1:
                text = text[end_nl + 1 :]
    return text


def dismiss_syspopup(serial: str) -> None:
    running = sdb_shell(
        serial, "app_launcher --is-running org.tizen.system-syspopup", timeout=10
    )
    if "is running" in running.lower():
        sdb_shell(serial, "app_launcher -k org.tizen.system-syspopup", timeout=10)


def verify_one_app(
    spec: AppSpec,
    *,
    serial: str,
    aurum_bin: str,
    backend: str,
    width: int,
    height: int,
    out_dir: Path,
    logs_dir: Path,
    skip_trace_sequence: bool = False,
) -> dict[str, Any]:
    dismiss_syspopup(serial)
    sdb_shell(serial, f"app_launcher -k {spec.appid}", timeout=10)
    time.sleep(0.4)
    bookmark = dlog_bookmark(serial)

    # Launch fresh UI instance.
    sdb_shell(serial, f"app_launcher -s {spec.appid}", timeout=15)
    time.sleep(1.5)

    # Optional pre-action (e.g., show nudge with action chip for presentation).
    if spec.pre_action:
        invoke_action_tool(
            serial,
            spec.pre_action["name"],
            spec.pre_action["appid"],
            spec.pre_action["arguments"],
        )
        time.sleep(1.2)

    # Query Common_View + Aurum tree (capability probe).
    views_before = invoke_action_tool(
        serial, "Common_Tizen.Action.View_GetAnnotatedViews", spec.appid, {}
    )
    view_count = len(
        views_before.get("result", {}).get("structuredContent", {}).get("views", [])
    )
    gen_before = read_state_generation(serial, spec.appid)

    before_png = out_dir / f"{spec.name}_before.png"
    after_png = out_dir / f"{spec.name}_after.png"
    perform_move_away(aurum_bin, serial, backend, width, height)
    time.sleep(0.15)
    aurum_screenshot(aurum_bin, serial, before_png)

    # Perform real click/touch + keyboard Tab focus navigation.
    perform_click(
        aurum_bin, serial, backend, spec.click_xy[0], spec.click_xy[1], width, height
    )
    time.sleep(0.9)
    perform_focus_nav(aurum_bin, serial, backend)
    time.sleep(0.5)

    perform_move_away(aurum_bin, serial, backend, width, height)
    time.sleep(0.15)
    aurum_screenshot(aurum_bin, serial, after_png)

    diff_pct = image_diff_percent(before_png, after_png)
    gen_after = read_state_generation(serial, spec.appid)
    views_after = invoke_action_tool(
        serial, "Common_Tizen.Action.View_GetAnnotatedViews", spec.appid, {}
    )
    state_changed = (
        gen_before is not None and gen_after is not None and gen_after > gen_before
    )
    views_changed = views_before.get("result", {}).get("structuredContent", {}).get(
        "views"
    ) != views_after.get("result", {}).get("structuredContent", {}).get("views")

    log_path = logs_dir / f"{spec.name}_dlog.txt"
    log_text = dlog_fetch_since(serial, bookmark, log_path)
    dlog_res = verify_dlog.verify_dlog_text(
        log_text,
        app_filter=spec.appid,
        expected=() if skip_trace_sequence else spec.expect_seq,
        mode="happy",
    )

    # Optional negative/fault-injection proof (1 per wave).
    neg_result: dict[str, Any] | None = None
    if spec.negative_probe:
        neg_bm = dlog_bookmark(serial)
        neg_resp = invoke_action_tool(
            serial,
            "Common_Tizen.Action.View_FindById",
            spec.appid,
            {"id": "__nonexistent_fault_probe__"},
        )
        time.sleep(0.4)
        neg_log_path = logs_dir / f"{spec.name}_neg_dlog.txt"
        neg_log_text = dlog_fetch_since(serial, neg_bm, neg_log_path)
        neg_chk = verify_dlog.verify_dlog_text(
            neg_log_text,
            app_filter=spec.appid,
            expected=() if skip_trace_sequence else ["action_err:err"],
            mode="negative",
        )
        neg_result = {
            "ok": neg_chk.ok,
            "rpc_success": neg_resp.get("result", {})
            .get("structuredContent", {})
            .get("return", {})
            .get("Success"),
            "failures": neg_chk.failures,
            "matched": [e["evt"] for e in neg_chk.matched_events],
        }

    visual_ok = diff_pct > 0.01
    state_ok = (not spec.expect_state_change) or state_changed or views_changed
    ok = (
        visual_ok
        and state_ok
        and dlog_res.ok
        and (neg_result is None or neg_result["ok"])
    )

    return {
        "name": spec.name,
        "wave": spec.wave,
        "appid": spec.appid,
        "control": spec.control_label,
        "click_xy": list(spec.click_xy),
        "input_backend": backend,
        "view_count": view_count,
        "diff_pct": diff_pct,
        "visual_ok": visual_ok,
        "gen_before": gen_before,
        "gen_after": gen_after,
        "state_changed": state_changed,
        "views_changed": views_changed,
        "state_ok": state_ok,
        "dlog_ok": dlog_res.ok,
        "dlog_trace_count": dlog_res.trace_count,
        "dlog_matched": [e["evt"] for e in dlog_res.matched_events],
        "dlog_failures": dlog_res.failures,
        "negative_probe": neg_result,
        "before_png": str(before_png),
        "after_png": str(after_png),
        "ok": ok,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", default=DEFAULT_SERIAL)
    parser.add_argument("--aurum-bin", default=DEFAULT_AURUM_BIN)
    parser.add_argument(
        "--input-backend", choices=("auto", "aurum", "evdev"), default="auto"
    )
    parser.add_argument(
        "--apps", default="all", help="Comma-separated app names or 'all'"
    )
    parser.add_argument("--out-dir", type=Path, required=True)
    parser.add_argument("--logs-dir", type=Path, required=True)
    parser.add_argument(
        "--skip-trace-sequence",
        action="store_true",
        help="Check crashes/EF logs without requiring DALI_TRACE sequence (pre-reinstall mode)",
    )
    parser.add_argument("--report-json", type=Path, required=True)
    args = parser.parse_args(argv)

    args.out_dir.mkdir(parents=True, exist_ok=True)
    args.logs_dir.mkdir(parents=True, exist_ok=True)
    sdb(args.serial, "root", "on", check=False)

    session = aurum_cmd(args.aurum_bin, "session-start", "--serial", args.serial)
    width = int(session["width"])
    height = int(session["height"])
    tree = aurum_cmd(args.aurum_bin, "tree", "--max-depth", "2", check=False)
    backend, backend_reason = probe_input_backend(
        args.aurum_bin, args.serial, args.input_backend
    )
    print(
        f"Aurum ready: {width}x{height} | tree_roots={tree.get('root_count', -1)} | input_backend={backend} ({backend_reason})"
    )

    wanted = (
        {x.strip() for x in args.apps.split(",") if x.strip()}
        if args.apps != "all"
        else None
    )
    specs = [s for s in APP_SPECS if wanted is None or s.name in wanted]

    results: list[dict[str, Any]] = []
    try:
        for spec in specs:
            res = verify_one_app(
                spec,
                serial=args.serial,
                aurum_bin=args.aurum_bin,
                backend=backend,
                width=width,
                height=height,
                out_dir=args.out_dir,
                logs_dir=args.logs_dir,
                skip_trace_sequence=args.skip_trace_sequence,
            )
            results.append(res)
            status = "PASS" if res["ok"] else "FAIL"
            neg_str = ""
            if res["negative_probe"] is not None:
                neg_str = f" neg={'PASS' if res['negative_probe']['ok'] else 'FAIL'}"
            print(
                f"[{status}] W{res['wave']} {res['name']:15s} "
                f"diff={res['diff_pct']:6.3f}% gen={res['gen_before']}->{res['gen_after']} "
                f"views={res['view_count']} dlog={res['dlog_matched']}{neg_str}"
            )
            if not res["ok"]:
                print(
                    f"       failures={res['dlog_failures']} visual_ok={res['visual_ok']} state_ok={res['state_ok']}"
                )
    finally:
        # Clean target temp artifacts and stop only our scoped SDB forward.
        sdb_shell(
            args.serial,
            "rm -f /tmp/dlog_aurum_check.txt /tmp/dlog.txt /tmp/*.png",
            check=False,
        )
        aurum_cmd(args.aurum_bin, "session-stop", "--serial", args.serial, check=False)

    passed = sum(1 for r in results if r["ok"])
    report = {
        "serial": args.serial,
        "resolution": f"{width}x{height}",
        "tree_root_count": tree.get("root_count", -1),
        "input_backend": backend,
        "input_backend_reason": backend_reason,
        "total": len(results),
        "passed": passed,
        "failed": len(results) - passed,
        "results": results,
    }
    args.report_json.parent.mkdir(parents=True, exist_ok=True)
    args.report_json.write_text(
        json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8"
    )
    print(f"SUMMARY: {passed}/{len(results)} PASS -> {args.report_json}")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())

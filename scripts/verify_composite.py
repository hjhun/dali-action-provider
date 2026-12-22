#!/usr/bin/env python3
"""Live emulator verification for the 3 DALi Composite Action samples.

Verifies on a running Tizen target via `sdb shell action-tool`:
  1. All 3 plans are registered and returned by `get-action --json`.
  2. `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus` (`execute` + `invoke`)
     matches the 3 individual native Plugin calls.
  3. `Tv_Tizen.Action.Composite_OpenNamedPhonePhotos` matches paired device
     case-insensitively (`select.mode="casefold"`), and fails with
     `reason="no_match"` for an unknown device name.
  4. `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled` updates zoom when
     magnification is enabled (`when` true), skips updating when disabled
     (`when` false), and restores the original zoom state afterward.
  5. Negative admission check: passing `params.appid` to a Composite Action
     is rejected.
"""

import argparse
import json
import shlex
import subprocess
import sys

EXIT_MARKER = "__dali_composite_exit__="

PLAN_AUDIO_ZOOM = "Tv_Tizen.Action.Composite_GetAudioAndZoomStatus"
ALIAS_AUDIO_ZOOM = "tv_composite_get_audio_and_zoom_status"

PLAN_PHONE_PHOTOS = "Tv_Tizen.Action.Composite_OpenNamedPhonePhotos"
ALIAS_PHONE_PHOTOS = "tv_composite_open_named_phone_photos"

PLAN_APPLY_ZOOM = "Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled"
ALIAS_APPLY_ZOOM = "tv_composite_apply_zoom_when_enabled"

NATIVE_BT = "Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume"
NATIVE_WIFI = "Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume"
NATIVE_GET_ZOOM = "Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom"
NATIVE_SET_ZOOM = "Tv_Tizen.Action.AppControl.Settings_SetMagnificationZoom"


def run_tool(serial: str, *args: str) -> tuple[int, str]:
    cmd = " ".join(shlex.quote(a) for a in ("action-tool", *args))
    cmd += f"; printf '\\n{EXIT_MARKER}%d\\n' \"$?\""
    proc = subprocess.run(
        ["sdb", "-s", serial, "shell", cmd],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=45,
        check=True,
    )
    text, sep, status = proc.stdout.rpartition(EXIT_MARKER)
    assert sep, f"Missing exit marker in output:\n{proc.stdout}"
    return int(status.strip()), text


def parse_json_lines(text: str) -> list[dict]:
    docs = []
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("{"):
            docs.append(json.loads(line))
    return docs


def call_action(
    serial: str,
    command: str,
    req_id: int,
    name: str,
    arguments: dict,
    **extra_params: object,
) -> tuple[int, str, list[dict]]:
    payload = {
        "id": req_id,
        "params": {"name": name, "arguments": arguments, **extra_params},
    }
    status, out = run_tool(serial, command, "--json", json.dumps(payload))
    return status, out, parse_json_lines(out)


def expect_success(
    serial: str, command: str, req_id: int, name: str, arguments: dict
) -> dict:
    status, out, docs = call_action(serial, command, req_id, name, arguments)
    assert status == 0, f"{command} {name} failed (exit={status}):\n{out}"
    assert len(docs) == 1, f"Expected 1 JSON reply for {name}:\n{out}"
    msg = docs[0]
    assert msg["id"] == req_id, msg
    assert msg["result"]["isError"] is False, f"Unexpected error reply:\n{msg}"
    return msg["result"]["structuredContent"]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--serial", required=True, help="sdb device serial")
    args = ap.parse_args()
    serial = args.serial

    # 1. Verify get-action for all 3 registered composite plans
    for plan in (PLAN_AUDIO_ZOOM, PLAN_PHONE_PHOTOS, PLAN_APPLY_ZOOM):
        status, out = run_tool(serial, "get-action", "--json", plan)
        assert status == 0, f"get-action {plan} failed:\n{out}"
        definition = json.loads(out)
        assert definition["type"] == "composite", definition
        assert definition["name"] == plan, definition
        print(
            f"PASS [get-action]: {plan} (steps={len(definition['details']['steps'])})"
        )

    # 2. Sample 1: Cross-domain read chaining (execute + invoke)
    bt = expect_success(serial, "execute", 10, NATIVE_BT, {})
    wifi = expect_success(serial, "execute", 11, NATIVE_WIFI, {})
    zoom = expect_success(serial, "execute", 12, NATIVE_GET_ZOOM, {})
    expected_summary = {
        "btLevel": bt["result"]["Level"],
        "btMuted": bt["result"]["Muted"],
        "wifiLevel": wifi["result"]["Level"],
        "wifiMuted": wifi["result"]["Muted"],
        "zoomLevel": zoom["CurrentZoomLevel"],
        "zoomEnabled": zoom["Enabled"],
    }
    for req_id, cmd, target in (
        (20, "execute", PLAN_AUDIO_ZOOM),
        (21, "invoke", ALIAS_AUDIO_ZOOM),
    ):
        actual = expect_success(serial, cmd, req_id, target, {})
        assert actual == expected_summary, (
            f"Mismatch ({cmd}): {actual} != {expected_summary}"
        )
        print(f"PASS [Sample 1 {cmd}]: {actual}")

    # 3. Sample 2: Search -> select(casefold) -> execute + no_match negative
    phone_res = expect_success(
        serial,
        "execute",
        30,
        PLAN_PHONE_PHOTOS,
        {"deviceName": "galaxy s25 ultra"},
    )
    assert phone_res["deviceName"] == "Galaxy S25 Ultra", phone_res
    assert phone_res["deviceMac"] == "11:22:33:44:55:01", phone_res
    assert phone_res["status"] in ("connected", "already_connected"), phone_res
    print(f"PASS [Sample 2 casefold match]: {phone_res}")

    status, out, docs = call_action(
        serial,
        "execute",
        31,
        PLAN_PHONE_PHOTOS,
        {"deviceName": "NonExistent Phone 999"},
    )
    assert len(docs) == 1, f"Expected structured error reply for no_match:\n{out}"
    err_res = docs[0]["result"]
    assert err_res["isError"] is True, err_res
    assert err_res["structuredContent"]["reason"] == "no_match", err_res
    print(f"PASS [Sample 2 no_match]: {err_res['structuredContent']}")

    # 4. Sample 3: Conditional write (`when`) — enabled vs disabled + restore
    orig_zoom = zoom["CurrentZoomLevel"]
    try:
        # Ensure enabled first (set to 130)
        expect_success(serial, "execute", 40, NATIVE_SET_ZOOM, {"percentage": "130"})
        res_enabled = expect_success(
            serial,
            "execute",
            41,
            PLAN_APPLY_ZOOM,
            {"percentage": "160"},
        )
        assert res_enabled == {
            "previousZoomLevel": "130",
            "wasEnabled": True,
            "requestedPercentage": "160",
        }, res_enabled
        after_enabled = expect_success(serial, "execute", 42, NATIVE_GET_ZOOM, {})
        assert after_enabled["CurrentZoomLevel"] == "160", after_enabled
        print(f"PASS [Sample 3 when=true]: {res_enabled} -> CurrentZoomLevel=160")

        # Disable magnification (set to 100) and verify `when` skips the write
        expect_success(serial, "execute", 43, NATIVE_SET_ZOOM, {"percentage": "100"})
        res_disabled = expect_success(
            serial,
            "invoke",
            44,
            ALIAS_APPLY_ZOOM,
            {"percentage": "180"},
        )
        assert res_disabled == {
            "previousZoomLevel": "100",
            "wasEnabled": False,
            "requestedPercentage": "180",
        }, res_disabled
        after_disabled = expect_success(serial, "execute", 45, NATIVE_GET_ZOOM, {})
        assert after_disabled["CurrentZoomLevel"] == "100", after_disabled
        assert after_disabled["Enabled"] is False, after_disabled
        print(
            f"PASS [Sample 3 when=false skip]: {res_disabled} -> CurrentZoomLevel=100 (unchanged)"
        )
    finally:
        # Restore original magnification zoom state
        expect_success(
            serial, "execute", 49, NATIVE_SET_ZOOM, {"percentage": orig_zoom}
        )

    # 5. Negative admission check: provider selector rejected
    status, out, docs = call_action(
        serial, "execute", 50, PLAN_AUDIO_ZOOM, {}, appid="org.tizen.settings"
    )
    assert status != 0 and not docs, f"Expected selector rejection:\n{out}"
    assert "provider selectors" in out, out
    print(f"PASS [negative appid selector]: {out.strip()}")

    print("\nALL COMPOSITE ACTION CHECKS PASSED (3 plans, happy + negative paths)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Parse and verify structured DALI_TRACE events from `dlogutil -v threadtime`.

Expected trace payload format (emitted under tag DALI_TRACE):
  evt=<event> app=<pkgid> target=<widget_or_action> status=<ok|err> detail=<kv>

Modes:
  - happy (default): verifies expected ordered event subsequence and fails on
    crashes, unhandled exceptions, unexpected E/F logs under DALI_*/ONEUI_*,
    and error trace events (state_write_err, state_reload_err, plugin_ipc_err,
    action_err unless --allow-action-err is passed).
  - negative: verifies expected fault event(s) (typically `action_err` with
    `status=err`) were emitted cleanly without crashes or unexpected E/F logs.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Sequence

THREADTIME_RE = re.compile(
    r"^(?P<ts>\d{2}-\d{2}\s+\d{2}:\d{2}:\d{2}\.\d+(?:[+-]\d{4})?)\s+"
    r"(?P<level>[VDIWEF])/(?P<tag>[^\s(]+)\s*"
    r"\(P\s*(?P<pid>\d+),\s*T\s*(?P<tid>\d+)\):\s?(?P<msg>.*)$"
)

TRACE_MSG_RE = re.compile(
    r"^evt=(?P<evt>\S+)\s+app=(?P<app>\S+)\s+target=(?P<target>\S+)\s+"
    r"status=(?P<status>\S+)(?:\s+detail=(?P<detail>\S*))?$"
)

WATCHED_TAG_PREFIXES = ("DALI_", "ONEUI_")
IGNORED_TAGS = ("SDBD_TRACE_",)

CRASH_PATTERNS = (
    re.compile(r"\bSIGSEGV\b"),
    re.compile(r"\bSIGABRT\b"),
    re.compile(r"\bSIGBUS\b"),
    re.compile(r"\bSIGFPE\b"),
    re.compile(r"\bbacktrace\s*:"),
    re.compile(r"terminate called after throwing"),
    re.compile(r"Unhandled exception"),
    re.compile(r"\*\*\* Error in "),
)

HAPPY_FORBIDDEN_EVENTS = frozenset(
    {"state_write_err", "state_reload_err", "plugin_ipc_err", "action_err"}
)
NEGATIVE_FORBIDDEN_EVENTS = frozenset(
    {"state_write_err", "state_reload_err", "plugin_ipc_err"}
)


@dataclass(frozen=True)
class LogRecord:
    line_no: int
    timestamp: str
    level: str
    tag: str
    pid: int
    tid: int
    message: str


@dataclass(frozen=True)
class TraceEvent:
    line_no: int
    timestamp: str
    level: str
    pid: int
    tid: int
    evt: str
    app: str
    target: str
    status: str
    detail: str


@dataclass
class VerificationResult:
    ok: bool
    mode: str
    app_filter: str | None
    expected_sequence: list[str]
    matched_events: list[dict[str, object]]
    trace_count: int
    failures: list[str]


def parse_dlog_lines(text: str) -> list[LogRecord]:
    records: list[LogRecord] = []
    for idx, raw in enumerate(text.splitlines(), 1):
        line = raw.rstrip("\r")
        m = THREADTIME_RE.match(line)
        if not m:
            continue
        records.append(
            LogRecord(
                line_no=idx,
                timestamp=m.group("ts"),
                level=m.group("level"),
                tag=m.group("tag"),
                pid=int(m.group("pid")),
                tid=int(m.group("tid")),
                message=m.group("msg"),
            )
        )
    return records


def extract_trace_events(
    records: Sequence[LogRecord],
    *,
    tag: str = "DALI_TRACE",
    app_filter: str | None = None,
) -> list[TraceEvent]:
    events: list[TraceEvent] = []
    for rec in records:
        if rec.tag != tag:
            continue
        m = TRACE_MSG_RE.match(rec.message.strip())
        if not m:
            continue
        evt = TraceEvent(
            line_no=rec.line_no,
            timestamp=rec.timestamp,
            level=rec.level,
            pid=rec.pid,
            tid=rec.tid,
            evt=m.group("evt"),
            app=m.group("app"),
            target=m.group("target"),
            status=m.group("status"),
            detail=m.group("detail") or "",
        )
        if app_filter and evt.app != app_filter:
            continue
        events.append(evt)
    return events


def _matches_spec(evt: TraceEvent, spec: str) -> bool:
    """Match an event spec like `ui_click`, `a|b`, or `action_err:err`."""
    if ":" in spec:
        evt_part, status_part = spec.split(":", 1)
        if evt.status != status_part:
            return False
    else:
        evt_part = spec
    choices = [c.strip() for c in evt_part.split("|") if c.strip()]
    return evt.evt in choices


def match_subsequence(
    events: Sequence[TraceEvent], expected: Sequence[str]
) -> tuple[bool, list[TraceEvent], str | None]:
    if not expected:
        return True, [], None
    pos = 0
    matched: list[TraceEvent] = []
    for evt in events:
        if _matches_spec(evt, expected[pos]):
            matched.append(evt)
            pos += 1
            if pos == len(expected):
                return True, matched, None
    return False, matched, expected[pos]


def verify_dlog_text(
    text: str,
    *,
    expected: Sequence[str] = (),
    app_filter: str | None = None,
    mode: str = "happy",
    allow_action_err: bool = False,
    allow_ef_tags: Sequence[str] = (),
) -> VerificationResult:
    records = parse_dlog_lines(text)
    events = extract_trace_events(records, app_filter=app_filter)
    failures: list[str] = []

    # 1. Crash / unhandled exception scan (skip SDBD command echo lines).
    for rec in records:
        if rec.tag.startswith(IGNORED_TAGS):
            continue
        if (
            rec.level in ("E", "F")
            or rec.tag.startswith(WATCHED_TAG_PREFIXES)
            or "crash" in rec.tag.lower()
            or "sig" in rec.message.lower()
            or "backtrace" in rec.message.lower()
            or "terminate" in rec.message.lower()
        ):
            for pat in CRASH_PATTERNS:
                if pat.search(rec.message):
                    failures.append(
                        f"L{rec.line_no} crash/fault pattern '{pat.pattern}' in "
                        f"{rec.level}/{rec.tag}: {rec.message}"
                    )
                    break

    # 2. Unexpected E/F logs under DALI_* / ONEUI_* tags.
    allowed_ef = set(allow_ef_tags)
    for rec in records:
        if rec.tag.startswith(IGNORED_TAGS):
            continue
        if not rec.tag.startswith(WATCHED_TAG_PREFIXES):
            continue
        if rec.level in ("E", "F") and rec.tag not in allowed_ef:
            failures.append(
                f"L{rec.line_no} unexpected {rec.level}/{rec.tag}: {rec.message}"
            )

    # 3. Forbidden DALI_TRACE events.
    if mode == "negative":
        forbidden = set(NEGATIVE_FORBIDDEN_EVENTS)
    else:
        forbidden = set(HAPPY_FORBIDDEN_EVENTS)
        if allow_action_err:
            forbidden.discard("action_err")

    for evt in events:
        if evt.evt in forbidden:
            failures.append(
                f"L{evt.line_no} forbidden trace event {evt.evt} "
                f"(app={evt.app}, target={evt.target}, status={evt.status}, "
                f"detail={evt.detail})"
            )

    # 4. Expected ordered event subsequence.
    seq_ok, matched, missing = match_subsequence(events, expected)
    if not seq_ok:
        seen = [f"{e.evt}:{e.status}" for e in events[:30]]
        failures.append(
            f"Missing expected event '{missing}' in sequence {list(expected)} "
            f"(app={app_filter or '*'}, seen={seen})"
        )

    return VerificationResult(
        ok=(len(failures) == 0),
        mode=mode,
        app_filter=app_filter,
        expected_sequence=list(expected),
        matched_events=[asdict(e) for e in matched],
        trace_count=len(events),
        failures=failures,
    )


def _split_expect(raw: str | None) -> list[str]:
    if not raw:
        return []
    return [part.strip() for part in raw.split(",") if part.strip()]


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log_file", type=Path, help="dlogutil -v threadtime file")
    parser.add_argument("--app", default=None, help="Filter DALI_TRACE by app=<pkgid>")
    parser.add_argument(
        "--expect",
        default="",
        help="Comma-separated ordered event sequence (supports a|b and evt:status)",
    )
    parser.add_argument(
        "--mode",
        choices=("happy", "negative"),
        default="happy",
        help="Verification mode (happy forbids action_err; negative allows it)",
    )
    parser.add_argument(
        "--allow-action-err",
        action="store_true",
        help="Allow evt=action_err in happy mode",
    )
    parser.add_argument(
        "--allow-ef-tag",
        action="append",
        default=[],
        help="Allow E/F level on a specific tag (repeatable)",
    )
    parser.add_argument("--json", action="store_true", help="Emit JSON result")
    args = parser.parse_args(argv)

    text = args.log_file.read_text(encoding="utf-8", errors="replace")
    result = verify_dlog_text(
        text,
        expected=_split_expect(args.expect),
        app_filter=args.app,
        mode=args.mode,
        allow_action_err=args.allow_action_err,
        allow_ef_tags=args.allow_ef_tag,
    )

    if args.json:
        print(json.dumps(asdict(result), indent=2, ensure_ascii=False))
    else:
        status = "PASS" if result.ok else "FAIL"
        print(
            f"[{status}] mode={result.mode} app={result.app_filter or '*'} "
            f"traces={result.trace_count} matched={len(result.matched_events)}/"
            f"{len(result.expected_sequence)}"
        )
        for fail in result.failures:
            print(f"  - {fail}")
    return 0 if result.ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

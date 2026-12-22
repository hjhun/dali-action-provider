#!/usr/bin/env python3
"""Generate C++ TIDL action service stubs with actionc using transitive entity closure.

Avoids passing unrelated entities (e.g. MemoryFeed/ContentPane) that older
action2tidl builds reject when scanning the entire catalog at once.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Set

import host_paths

ENTITY_REF_RE = re.compile(r"&?(Tizen\.Entity(?:\.[A-Za-z0-9_]+)*)")


def collect_entity_refs(obj, refs: Set[str]) -> None:
    if isinstance(obj, dict):
        for k in ("base", "type"):
            val = obj.get(k)
            if isinstance(val, str):
                for m in ENTITY_REF_RE.finditer(val):
                    refs.add(m.group(1))
        for v in obj.values():
            collect_entity_refs(v, refs)
    elif isinstance(obj, list):
        for item in obj:
            collect_entity_refs(item, refs)
    elif isinstance(obj, str):
        for m in ENTITY_REF_RE.finditer(obj):
            if "&" in m.group(0):
                refs.add(m.group(1))


def load_category_actions_from_seq(seq_path: Path, category: str) -> list[str]:
    in_section = False
    actions: list[str] = []
    target = f"[{category}]"
    for raw in seq_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            in_section = line == target
            continue
        if in_section:
            actions.append(line.split()[0])
    return actions


def stage_category(
    catalog_dir: Path, category: str, stage_dir: Path, excludes: Set[str]
) -> list[str]:
    actions_src = catalog_dir / "actions"
    entities_src = catalog_dir / "entities"
    seq_src = catalog_dir / "action.seq"

    actions_dst = stage_dir / "actions"
    entities_dst = stage_dir / "entities"
    actions_dst.mkdir(parents=True, exist_ok=True)
    entities_dst.mkdir(parents=True, exist_ok=True)

    seq_actions = load_category_actions_from_seq(seq_src, category)
    if not seq_actions:
        raise RuntimeError(f"Category '{category}' not found in {seq_src}")

    # Copy all actions listed in action.seq for this category so actionc keeps
    # canonical TIDL method IDs. We also track excluded actions (e.g.
    # agentVisible=false or GetScreenSummary) for reporting, while keeping them
    # in the staged catalog so method IDs match action.seq byte-for-byte.
    pending_entities: Set[str] = {"Tizen.Entity"}
    for name in seq_actions:
        src = actions_src / f"{name}.action"
        if not src.is_file():
            raise FileNotFoundError(f"Missing action schema: {src}")
        shutil.copy2(src, actions_dst / src.name)
        data = json.loads(src.read_text(encoding="utf-8"))
        collect_entity_refs(data, pending_entities)
        # Always include Tizen.Entity.Status if actions return status objects.
        pending_entities.add("Tizen.Entity.Status")

    copied_entities: Set[str] = set()
    while pending_entities:
        ent = pending_entities.pop()
        if ent in copied_entities:
            continue
        src = entities_src / f"{ent}.entity"
        if not src.is_file():
            raise FileNotFoundError(f"Missing entity schema: {src}")
        shutil.copy2(src, entities_dst / src.name)
        copied_entities.add(ent)
        data = json.loads(src.read_text(encoding="utf-8"))
        collect_entity_refs(data, pending_entities)

    shutil.copy2(seq_src, stage_dir / "action.seq")
    return [a for a in seq_actions if a not in excludes]


def find_actionc(explicit: str | None) -> str:
    if explicit:
        return explicit
    found = shutil.which("actionc")
    if not found:
        raise RuntimeError("actionc not found in PATH")
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--catalog-dir",
        type=Path,
        default=None,
        help="Action catalog (default: ACTION_CATALOG_DIR)",
    )
    parser.add_argument("--category", required=True)
    parser.add_argument(
        "--output",
        required=True,
        type=Path,
        help="Output prefix (e.g. apps/settings/gen/ImplSettings)",
    )
    parser.add_argument("--actionc", default=None)
    parser.add_argument("--language", default="C++")
    parser.add_argument(
        "--scratch-dir",
        type=Path,
        default=None,
        help="Parent dir for temporary staged catalog",
    )
    parser.add_argument("--exclude-action", action="append", default=[])
    args = parser.parse_args()

    catalog = host_paths.catalog_dir(args.catalog_dir)
    actionc = find_actionc(args.actionc)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    scratch_parent = args.scratch_dir
    if scratch_parent is not None:
        scratch_parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(
        prefix=f"actionc-{args.category}-", dir=scratch_parent
    ) as tmp:
        stage_dir = Path(tmp)
        active = stage_category(
            catalog, args.category, stage_dir, set(args.exclude_action)
        )
        cmd = [
            actionc,
            "-d",
            str(stage_dir),
            "-a",
            args.category,
            "-l",
            args.language,
            "-o",
            str(args.output.resolve()),
        ]
        # Avoid leaking actionc intermediate tidl files into /tmp when caller
        # passed --scratch-dir.
        env = os.environ.copy()
        if scratch_parent is not None:
            env["TMPDIR"] = str(scratch_parent.resolve())
        proc = subprocess.run(cmd, env=env, capture_output=True, text=True)
        if proc.returncode != 0:
            sys.stderr.write(proc.stdout)
            sys.stderr.write(proc.stderr)
            return proc.returncode

        # Normalize the self-include inside the generated .cc file to a relative
        # header basename so generated code is repo-path independent.
        cc_path = Path(f"{args.output}.cc")
        h_name = f"{args.output.name}.h"
        if cc_path.is_file():
            text = cc_path.read_text(encoding="utf-8")
            abs_inc = f'#include "{args.output.resolve()}.h"'
            if abs_inc in text:
                cc_path.write_text(
                    text.replace(abs_inc, f'#include "{h_name}"'),
                    encoding="utf-8",
                )

        print(f"Generated {args.output}.{{h,cc}} ({len(active)} active action(s))")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

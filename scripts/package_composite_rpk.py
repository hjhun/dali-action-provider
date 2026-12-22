#!/usr/bin/env python3
"""Build and sign the Composite Actions overlay RPK (package="composite-actions").

Packages composite-rpk/actions/*.action into a resource-only RPK with
res-type="org.tizen.action.composite-overlay" and signs it with the
platform profile so tizen-action accepts it as a trusted composite overlay.
"""

import argparse
import json
import re
import shutil
import tempfile
from pathlib import Path
from zipfile import ZipFile

from package_tpk import sign_directory, zip_directory

REPO_ROOT = Path(__file__).resolve().parent.parent
COMPOSITE_DIR = REPO_ROOT / "composite-rpk"
TEMPLATE_PATH = COMPOSITE_DIR / "tizen-manifest.xml.in"
DEFAULT_ACTIONS_DIR = COMPOSITE_DIR / "actions"

SAFE_FILENAME_RE = re.compile(r"^[A-Za-z0-9._-]+\.action$")
FORBIDDEN_TOP_KEYS = (
    "allowedFanout",
    "requiresVisible",
    "requiresRunning",
    "eventSchema",
)
REQUIRED_TOP_KEYS = (
    "version",
    "type",
    "name",
    "category",
    "description",
    "operation",
    "inputSchema",
    "outputSchema",
    "providerPrivilegeLevel",
    "requiredPrivileges",
    "requiresConfirmation",
    "details",
)
WRITE_OPS = {"execute", "write", "delete"}
READ_OPS = {"read", "search"}


def validate_composite_action(path: Path) -> dict:
    """Validate basic Composite Action schema rules before packaging."""
    if not SAFE_FILENAME_RE.match(path.name):
        raise ValueError(f"Unsafe composite filename: {path.name}")
    raw = path.read_text(encoding="utf-8")

    def reject_duplicate_keys(pairs: list[tuple[str, object]]) -> dict:
        out: dict = {}
        for k, v in pairs:
            if k in out:
                raise ValueError(f"{path.name}: duplicate JSON key {k!r}")
            out[k] = v
        return out

    data = json.loads(raw, object_pairs_hook=reject_duplicate_keys)
    if not isinstance(data, dict):
        raise ValueError(f"{path.name}: root must be an object")
    for key in REQUIRED_TOP_KEYS:
        if key not in data:
            raise ValueError(f"{path.name}: missing required key {key!r}")
    for key in FORBIDDEN_TOP_KEYS:
        if key in data:
            raise ValueError(f"{path.name}: forbidden key {key!r}")
    if data["version"] != "v2" or data["type"] != "composite":
        raise ValueError(
            f"{path.name}: version must be 'v2' and type must be 'composite'"
        )
    op = data["operation"]
    if op not in (READ_OPS | WRITE_OPS):
        raise ValueError(f"{path.name}: invalid operation {op!r}")
    if not isinstance(data["requiresConfirmation"], bool):
        raise ValueError(f"{path.name}: requiresConfirmation must be bool")
    if op in WRITE_OPS and not data["requiresConfirmation"]:
        raise ValueError(
            f"{path.name}: write/execute/delete operation requires requiresConfirmation=true"
        )
    if (
        data["requiresConfirmation"]
        and not str(data.get("confirmationText", "")).strip()
    ):
        raise ValueError(
            f"{path.name}: requiresConfirmation=true requires non-empty confirmationText"
        )

    details = data["details"]
    if not isinstance(details, dict) or set(details.keys()) != {"steps", "output"}:
        raise ValueError(f"{path.name}: details must contain only 'steps' and 'output'")
    steps = details["steps"]
    if not isinstance(steps, list) or not (1 <= len(steps) <= 8):
        raise ValueError(f"{path.name}: details.steps must have 1..8 items")
    if not isinstance(details["output"], dict):
        raise ValueError(f"{path.name}: details.output must be an object")

    seen_ids = {"input"}
    for idx, step in enumerate(steps):
        if not isinstance(step, dict):
            raise ValueError(f"{path.name}: step[{idx}] must be an object")
        step_id = step.get("id")
        if not isinstance(step_id, str) or not step_id or step_id in seen_ids:
            raise ValueError(f"{path.name}: invalid or duplicate step id {step_id!r}")
        seen_ids.add(step_id)
        has_action = "action" in step
        has_select = "select" in step
        if has_action == has_select:
            raise ValueError(
                f"{path.name}: step {step_id!r} must have exactly one of 'action' or 'select'"
            )
        if has_action and not isinstance(step.get("arguments"), dict):
            raise ValueError(
                f"{path.name}: step {step_id!r} requires object 'arguments'"
            )
        if has_select:
            sel = step["select"]
            if (
                not isinstance(sel, dict)
                or "from" not in sel
                or not isinstance(sel.get("match"), dict)
                or not sel["match"]
            ):
                raise ValueError(f"{path.name}: step {step_id!r} has invalid 'select'")
            if str(sel["from"]).startswith("{{input."):
                raise ValueError(
                    f"{path.name}: step {step_id!r} select.from cannot reference input directly"
                )
    if op in WRITE_OPS and "action" not in steps[-1]:
        raise ValueError(
            f"{path.name}: write/execute/delete operation must end with an action step"
        )
    return data


def build_manifest(
    template: str,
    pkgid: str,
    version: str,
    res_version: str,
    action_files: list[Path],
) -> str:
    act_meta = "".join(
        f'    <metadata key="http://tizen.org/metadata/action" value="{p.name}"/>\n'
        for p in action_files
    )
    return (
        template.replace("@COMPOSITE_PKGID@", pkgid)
        .replace("@COMPOSITE_VERSION@", version)
        .replace("@COMPOSITE_RES_VERSION@", res_version)
        .replace("@ACTION_METADATA@", act_meta)
    )


def package_composite_rpk(
    actions_dir: Path,
    output: Path,
    *,
    pkgid: str = "composite-actions",
    version: str = "1.0.0",
    res_version: str = "1.0.0",
    profile: str = "action-provider-test-platform",
    scratch_dir: Path | None = None,
    sign: bool = True,
) -> list[str]:
    action_files = sorted(actions_dir.glob("*.action"))
    if not action_files:
        raise RuntimeError(f"No .action files found in {actions_dir}")

    names = []
    for af in action_files:
        data = validate_composite_action(af)
        names.append(data["name"])

    template = TEMPLATE_PATH.read_text(encoding="utf-8")
    manifest_text = build_manifest(template, pkgid, version, res_version, action_files)

    if scratch_dir is not None:
        scratch_dir.mkdir(parents=True, exist_ok=True)
    output.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="composite-rpk-", dir=scratch_dir) as tmp:
        stage = Path(tmp) / "stage"
        res_dir = stage / "res"
        res_dir.mkdir(parents=True)
        (stage / "tizen-manifest.xml").write_text(manifest_text, encoding="utf-8")
        for src in action_files:
            shutil.copy2(src, res_dir / src.name)

        if sign:
            sign_directory(stage, profile)
        zip_directory(stage, output)
        with ZipFile(output) as zf:
            assert zf.testzip() is None
            entry_names = set(zf.namelist())
            required = {"tizen-manifest.xml"} | {f"res/{p.name}" for p in action_files}
            if sign:
                required |= {"author-signature.xml", "signature1.xml"}
            missing = required - entry_names
            if missing:
                raise RuntimeError(f"Missing RPK entries: {sorted(missing)}")
    return names


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--actions-dir", type=Path, default=DEFAULT_ACTIONS_DIR)
    parser.add_argument("--pkgid", default="composite-actions")
    parser.add_argument("--version", default="1.0.0")
    parser.add_argument("--res-version", default="1.0.0")
    parser.add_argument("--profile", default="action-provider-test-platform")
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--scratch-dir", type=Path, default=None)
    args = parser.parse_args()

    names = package_composite_rpk(
        args.actions_dir,
        args.output,
        pkgid=args.pkgid,
        version=args.version,
        res_version=args.res_version,
        profile=args.profile,
        scratch_dir=args.scratch_dir,
        sign=True,
    )
    print(
        f"Signed composite RPK ({args.pkgid} v{args.version} res={args.res_version}, "
        f"{len(names)} plans): {args.output} ({args.output.stat().st_size} bytes)"
    )
    for n in names:
        print(f"  - {n}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

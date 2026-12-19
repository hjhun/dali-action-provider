#!/usr/bin/env python3
"""Package and sign a Tizen C++ Dual-App / Single-App TPK cleanly.

Uses Tizen Studio's native-signing tool (Java TizenSigner wrapper) directly on
the staged bin/, lib/, res/, shared/res/, tizen-manifest.xml layout so native
executables live strictly under bin/ and plugins under lib/ with zero
duplication. Credentials are read from existing profiles.xml + isolated
Secret Service/keystore without ever printing secrets.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, is_zipfile

TIZEN_NS = "{http://tizen.org/ns/packages}"
KEYSTORE_DIR = Path.home() / "tizen-studio-data/keystore/action-provider-tests"
PROFILES_XML = Path.home() / "tizen-studio-data/profile/profiles.xml"
NATIVE_SIGNER = Path.home() / "tizen-studio/tools/ide/bin/native-signing"
CERT_JS = Path(
    "/home/hjhun/.codex/plugins/cache/tizen-platform/tizen-sdk-skills/1.4.3/lib/core/certificate.js"
)


# arch -> (ELF class, e_machine): ELFCLASS32/EM_ARM, ELFCLASS64/EM_X86_64.
ELF_ARCHES = {"armv7l": (1, 40), "x86_64": (2, 62)}


def verify_elf_arch(path: Path, arch: str) -> None:
    """Raise ValueError unless `path` is a little-endian ELF built for `arch`."""
    if arch not in ELF_ARCHES:
        raise ValueError(f"unsupported arch: {arch}")
    with open(path, "rb") as f:
        head = f.read(20)
    if len(head) < 20 or head[:4] != b"\x7fELF":
        raise ValueError(f"{path}: not an ELF file")
    want_class, want_machine = ELF_ARCHES[arch]
    elf_class = head[4]
    machine = int.from_bytes(head[18:20], "little")
    if elf_class != want_class or machine != want_machine:
        raise ValueError(
            f"{path}: ELF class={elf_class} machine={machine}, "
            f"expected class={want_class} machine={want_machine} ({arch})"
        )


def detect_privilege_level(manifest_bytes: bytes) -> str:
    root = ET.fromstring(manifest_bytes)
    privs = [
        el.text.strip() for el in root.findall(f".//{TIZEN_NS}privilege") if el.text
    ]
    platform_privs = {
        "http://tizen.org/privilege/appmanager.kill",
        "http://tizen.org/privilege/packagemanager.admin",
        "http://tizen.org/privilege/systemsettings.admin",
        "http://tizen.org/privilege/keymanager.admin",
        "http://tizen.org/privilege/volume.set",
        "http://tizen.org/privilege/display",
    }
    partner_privs = {
        "http://tizen.org/privilege/datasharing",
        "http://tizen.org/privilege/appmanager.launch",
        "http://tizen.org/privilege/bluetooth.admin",
    }
    if any(p in platform_privs for p in privs):
        return "platform"
    if any(p in partner_privs for p in privs):
        return "partner"
    return "public"


def resolve_distributor_password() -> str:
    if CERT_JS.is_file():
        src = CERT_JS.read_text(encoding="utf-8")
        m = re.search(r'const DEFAULT_DISTRIBUTOR_PASSWORD\s*=\s*["\']([^"\']+)', src)
        if m:
            return m.group(1)
    raise RuntimeError("Could not resolve default distributor password reference")


def load_profile_entries(profile_name: str):
    tree = ET.parse(PROFILES_XML)
    for prof in tree.getroot().iter("profile"):
        if prof.get("name") == profile_name:
            entries = {}
            for item in prof:
                dist = item.get("distributor")
                if dist in ("0", "1", "2"):
                    entries[dist] = {
                        "ca": item.get("ca", ""),
                        "key": item.get("key", ""),
                        "rootca": item.get("rootca", ""),
                    }
            return entries
    raise RuntimeError(f"Signing profile not found in {PROFILES_XML}: {profile_name}")


def sign_directory(stage: Path, profile_name: str) -> None:
    os.umask(0o077)
    author_pw = (
        (KEYSTORE_DIR / "author-password.txt").read_text(encoding="utf-8").strip()
    )
    dist_pw = resolve_distributor_password()
    entries = load_profile_entries(profile_name)
    author = entries.get("0", {})
    dist1 = entries.get("1", {})
    if not author.get("key") or not dist1.get("key"):
        raise RuntimeError(f"Incomplete certificates for profile: {profile_name}")

    # Pass empty strings for optional dist2 and CA when unused.
    cmd = [
        str(NATIVE_SIGNER),
        str(stage),
        author.get("ca", ""),
        author["key"],
        author_pw,
        dist1["key"],
        dist_pw,
        dist1.get("ca", ""),
        "",
        "",
        "",
        "",
    ]
    r = subprocess.run(cmd, capture_output=True, text=True)
    out = (
        (r.stdout + r.stderr)
        .replace(author_pw, "[REDACTED]")
        .replace(dist_pw, "[REDACTED]")
    )
    if r.returncode != 0:
        sys.stderr.write(out)
        raise RuntimeError(f"native-signing failed with exit code {r.returncode}")
    for sig in ("author-signature.xml", "signature1.xml"):
        if not (stage / sig).is_file():
            sys.stderr.write(out)
            raise RuntimeError(f"Missing {sig} after signing")


def zip_directory(stage: Path, output_path: Path) -> None:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(output_path, "w", compression=ZIP_DEFLATED) as zf:
        for path in sorted(stage.rglob("*")):
            if path.is_file() and path.name != ".manifest.tmp":
                zf.write(path, path.relative_to(stage).as_posix())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--bin", action="append", default=[], type=Path)
    parser.add_argument("--lib", action="append", default=[], type=Path)
    parser.add_argument("--res-dir", type=Path, default=None)
    parser.add_argument("--shared-res-dir", type=Path, default=None)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--profile", default=None)
    parser.add_argument("--scratch-dir", type=Path, default=None)
    parser.add_argument(
        "--arch",
        choices=sorted(ELF_ARCHES),
        default=None,
        help="Reject any bin/lib that is not an ELF for this architecture",
    )
    args = parser.parse_args()
    if args.arch:
        for f in [*args.bin, *args.lib]:
            verify_elf_arch(f, args.arch)

    manifest_bytes = args.manifest.read_bytes()
    manifest_xml = ET.fromstring(manifest_bytes)
    pkgid = manifest_xml.attrib["package"]
    profile_name = (
        args.profile or f"action-provider-test-{detect_privilege_level(manifest_bytes)}"
    )

    declared_execs = []
    for tag in ("ui-application", "service-application"):
        for app in manifest_xml.findall(f"{TIZEN_NS}{tag}"):
            ex = app.attrib.get("exec", "")
            if ex:
                declared_execs.append(ex)

    scratch_parent = args.scratch_dir
    if scratch_parent is not None:
        scratch_parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="tpk-stage-", dir=scratch_parent) as tmp:
        stage = Path(tmp) / "stage"
        (stage / "bin").mkdir(parents=True)
        (stage / "lib").mkdir(parents=True)
        (stage / "res").mkdir(parents=True)
        (stage / "shared" / "res").mkdir(parents=True)

        (stage / "tizen-manifest.xml").write_bytes(manifest_bytes)
        for b in args.bin:
            dst = stage / "bin" / b.name
            shutil.copy2(b, dst)
            os.chmod(dst, 0o755)
        for l in args.lib:
            dst = stage / "lib" / l.name
            shutil.copy2(l, dst)
            os.chmod(dst, 0o755)
        if args.res_dir and args.res_dir.is_dir():
            for item in args.res_dir.iterdir():
                dst = stage / "res" / item.name
                if item.is_dir():
                    shutil.copytree(item, dst, dirs_exist_ok=True)
                else:
                    shutil.copy2(item, dst)
        if args.shared_res_dir and args.shared_res_dir.is_dir():
            for item in args.shared_res_dir.iterdir():
                dst = stage / "shared" / "res" / item.name
                if item.is_dir():
                    shutil.copytree(item, dst, dirs_exist_ok=True)
                else:
                    shutil.copy2(item, dst)

        sign_directory(stage, profile_name)
        zip_directory(stage, args.output)

        assert is_zipfile(args.output), "Output is not a valid zip"
        with ZipFile(args.output) as zf:
            assert zf.testzip() is None, "TPK zip integrity failed"
            names = set(zf.namelist())
            assert {
                "tizen-manifest.xml",
                "author-signature.xml",
                "signature1.xml",
            } <= names
            for ex in declared_execs:
                assert f"bin/{ex}" in names, f"Missing bin/{ex}"
            for l in args.lib:
                assert f"lib/{l.name}" in names, f"Missing lib/{l.name}"
        print(
            f"Signed TPK ({pkgid}, profile={profile_name}): {args.output} ({args.output.stat().st_size} bytes)"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

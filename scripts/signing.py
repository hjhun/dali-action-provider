"""Sign a package directory with the TizenSigner of Tizen Studio.

The certificates come from a profile of profiles.xml. The passwords come from
files that only the user can read; they are never printed:

  what                  environment variable              default
  profiles              TIZEN_PROFILES_XML                profile/profiles.xml
  key store directory   ACTION_KEYSTORE_DIR               keystore/action-provider-tests
  author password       ACTION_AUTHOR_PASSWORD_FILE       author-password.txt
  distributor password  ACTION_DISTRIBUTOR_PASSWORD_FILE  distributor-password.txt

The first two defaults are below TIZEN_STUDIO_DATA (~/tizen-studio-data), the
password files are in the key store directory.

Tizen Studio's native-signing command takes the passwords as arguments, which
every user of the host can see in the process list. This module runs the Java
class behind it with an argument file (Java 9 or later) instead.
"""

import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import host_paths

SIGNATURES = ("author-signature.xml", "signature1.xml")
AUTHOR_PASSWORD_FILE = "ACTION_AUTHOR_PASSWORD_FILE"
DISTRIBUTOR_PASSWORD_FILE = "ACTION_DISTRIBUTOR_PASSWORD_FILE"
SIGNER_CLASS = "org.tizen.common.sign.signer.TizenSigner"


def read_password(owner: str, variable: str) -> str:
    keystore = host_paths.from_env(
        "ACTION_KEYSTORE_DIR",
        host_paths.tizen_studio_data() / "keystore/action-provider-tests",
    )
    path = host_paths.from_env(variable, keystore / f"{owner}-password.txt")
    password = path.read_text(encoding="utf-8").strip() if path.is_file() else ""
    if not password:
        raise RuntimeError(
            f"No {owner} certificate password in {path}. Write it to that file "
            f"(mode 0600) or set {variable} to the file that has it"
        )
    return password


def load_certificates(profile_name: str) -> dict[str, dict[str, str]]:
    """Return the author ("0") and distributor ("1") items of a profile."""
    profiles = host_paths.from_env(
        "TIZEN_PROFILES_XML", host_paths.tizen_studio_data() / "profile/profiles.xml"
    )
    if not profiles.is_file():
        raise RuntimeError(f"No signing profiles in {profiles}. Set TIZEN_PROFILES_XML")
    for profile in ET.parse(profiles).getroot().iter("profile"):
        if profile.get("name") == profile_name:
            items = {i.get("distributor"): i.attrib for i in profile}
            if any(not items.get(i, {}).get("key") for i in ("0", "1")):
                raise RuntimeError(f"Incomplete certificates for {profile_name}")
            return items
    raise RuntimeError(f"Signing profile not found in {profiles}: {profile_name}")


def signer_options() -> list[str]:
    """Return the Java options native-signing would use."""
    ide = host_paths.tizen_studio_home() / "tools/ide"
    jars = sorted((ide / "lib").rglob("*.jar"))
    if not jars:
        raise RuntimeError(
            f"No signer in {ide / 'lib'}. Set TIZEN_STUDIO_HOME to a Tizen Studio"
        )
    return [
        "-cp",
        ":".join(map(str, [ide / "conf", *jars])),
        "-Dlog4j.configuration=log4j.xml",
        f"-Dcli.name={ide / 'bin/native-signing'}",
    ]


def quote_argument(argument: str) -> str:
    """Quote one line of a Java argument file."""
    if "\n" in argument or "\r" in argument:
        raise ValueError("a signer argument has a line break")
    escaped = argument.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'


def sign_directory(stage: Path, profile_name: str) -> None:
    """Write the author and distributor signatures into the package directory."""
    java = shutil.which("java")
    if not java:
        raise RuntimeError("java (9 or later) is not in PATH")
    certificates = load_certificates(profile_name)
    author, distributor = certificates["0"], certificates["1"]
    options = signer_options()
    author_password = read_password("author", AUTHOR_PASSWORD_FILE)
    distributor_password = read_password("distributor", DISTRIBUTOR_PASSWORD_FILE)
    arguments = [
        *options,
        SIGNER_CLASS,
        str(stage),
        author.get("ca", ""),
        author["key"],
        author_password,
        distributor["key"],
        distributor_password,
        distributor.get("ca", ""),
        # The second distributor is not used.
        *[""] * 4,
    ]

    # The directory has mode 0700 and the file 0600.
    with tempfile.TemporaryDirectory(prefix="sign-", dir=stage.parent) as tmp:
        with tempfile.NamedTemporaryFile(
            "w", encoding="utf-8", dir=tmp, delete=False
        ) as argfile:
            argfile.write("\n".join(map(quote_argument, arguments)) + "\n")
        r = subprocess.run(
            [java, f"@{argfile.name}"], capture_output=True, text=True, umask=0o077
        )

    output = r.stdout + r.stderr
    for password in (author_password, distributor_password):
        output = output.replace(password, "[REDACTED]")
    # The signer exits with 0 after an error and reports it on stderr.
    if r.returncode != 0 or r.stderr:
        raise RuntimeError(f"Signing failed with exit code {r.returncode}: {output}")
    for name in SIGNATURES:
        if not (stage / name).is_file():
            raise RuntimeError(f"Missing {name} after signing: {output}")

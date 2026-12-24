#!/usr/bin/env python3
"""Make a release: a draft and its tag, then its packages checked, signed and published.

    LF2_ANDROID_VERSION_NAME=0.7.0 uv run --frozen python tools/build/android.py --release
    uv run --frozen python tools/release.py apk 0.7.0 --signing FOLDER
    uv run --frozen python tools/release.py cut 0.7.0 --notes-file NOTES.md
    uv run --frozen python tools/release.py check 0.7.0

The Android package is built here, and `apk` signs it with the key in FOLDER, which only the maintainer has:
release.keystore, alias, store-password and key-password. `cut` makes the draft with its notes and pushes the tag; the workflow the tag starts adds the other
packages. `check` waits for it, adds the Android package, plays a match with the Linux and the Windows package, signs
the list the updater asks for, publishes, and updates the packages of the release before it from the public page, on
Linux and under Wine.

The release is made and published from here, by the user: GitHub mails every watcher about one its workflow account
makes, and the signing key is on no other computer.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "tools" / folder) for folder in ("build", "routes", "")]
from android import android_sdk, apksigner, certificates, unsigned_apk  # noqa: E402
from product_version import verify_product, version_argument  # noqa: E402
from release_manifest import apk_name, expected_names  # noqa: E402
from smoke_test import KEY_SCRIPT  # noqa: E402
from update_check import environment, install  # noqa: E402
from windows import PROGRAM  # noqa: E402

REPOSITORY = "SomeoneIsWorking/lf2-port"
WORKFLOW = "release.yml"
GAME = ROOT / "game"
SIGNING = ROOT / "third_party" / "self-update" / "tools" / "release_signing.py"
# Android installs an update only when it has the certificate of the installed version.
ANDROID_CERTIFICATE = "34db88707c35dba45cb073772cfbd5ffe08e0d44c13bebc36e589d01f9a38768"
SUMS = "SHA256SUMS.txt"
SIGNED_LIST = ("self-update.json", "self-update.json.minisig")
UPDATED_BY_THE_PORT = {
    "linux-x86_64": "LF2-Port-x86_64.AppImage",
    "windows-x86_64": "LF2-Port-windows-x86_64.zip",
    "macos-arm64": "LF2-Port-macos-arm64.zip",
}


def refuse(message: str) -> None:
    raise SystemExit(f"release: {message}")


def run(*command: str) -> None:
    print("release:", " ".join(command), flush=True)
    subprocess.run(command, cwd=ROOT, check=True)


def output(*command: str) -> str:
    return subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()


def releases() -> dict[str, bool]:
    """Every release's tag, newest first, and whether it is a draft."""
    listed = json.loads(output("gh", "release", "list", "--repo", REPOSITORY, "--json", "tagName,isDraft"))
    return {release["tagName"]: release["isDraft"] for release in listed}


def signed_apk(commit: str, version: str) -> Path:
    return ROOT / "build" / "release" / "signed" / commit / apk_name(version)


def check_apk(apk: Path) -> None:
    if not apk.is_file():
        refuse(f"{apk} is missing; build it with tools/build/android.py --release and sign it with the apk step")
    if (found := certificates(android_sdk(), apk)) != {ANDROID_CERTIFICATE}:
        refuse(f"{apk.name} has the certificate {sorted(found)}, and players' copies have {ANDROID_CERTIFICATE}")


def sign_apk(version: str, signing: Path) -> None:
    """apksigner reads the passwords from their files, so no command line or log holds them."""
    parts = {name: signing / name for name in ("release.keystore", "alias", "store-password", "key-password")}
    if missing := [name for name, file in parts.items() if not file.is_file()]:
        refuse(f"{signing} has no " + ", ".join(missing))
    commit = output("git", "rev-parse", "HEAD")
    unsigned = unsigned_apk(commit, version)
    if not unsigned.is_file():
        refuse(f"{unsigned} is missing; build it with tools/build/android.py --release")
    signed = signed_apk(commit, version)
    signed.parent.mkdir(parents=True, exist_ok=True)
    trial = signed.with_suffix(".unchecked")
    schemes = [word for scheme in ("v1", "v2", "v3") for word in (f"--{scheme}-signing-enabled", "true")]
    subprocess.run([str(apksigner(android_sdk())), "sign", "--ks", str(parts["release.keystore"]),
                    "--ks-key-alias", parts["alias"].read_text(encoding="utf-8").strip(),
                    "--ks-pass", f"file:{parts['store-password']}", "--key-pass", f"file:{parts['key-password']}",
                    *schemes, "--out", str(trial), str(unsigned)], check=True)
    check_apk(trial)
    trial.replace(signed)
    print(f"release: {signed} has the certificate of the published versions")


def add_apk(version: str, packages: Path) -> None:
    """The workflow's files get the Android package of the same commit."""
    name = apk_name(version)
    if (packages / name).is_file():
        return
    apk = signed_apk(output("git", "rev-list", "-n1", f"v{version}"), version)
    check_apk(apk)
    shutil.copyfile(apk, packages / name)
    with apk.open("rb") as content:
        digest = hashlib.file_digest(content, "sha256").hexdigest()
    with (packages / SUMS).open("a", encoding="utf-8") as sums:
        sums.write(f"{digest}  {name}\n")
    run("gh", "release", "upload", f"v{version}", str(packages / name), str(packages / SUMS), "--repo", REPOSITORY,
        "--clobber")


def cut(version: str, notes: Path) -> None:
    tag = f"v{version}"
    if not notes.is_file() or not notes.read_text(encoding="utf-8").strip():
        refuse(f"{notes} holds no release notes")
    if tag in releases():
        refuse(f"GitHub already has a release for {tag}")
    run("git", "fetch", "--quiet", "origin", "main")
    if output("git", "status", "--porcelain") or output("git", "branch", "--show-current") != "main":
        refuse("releases are cut from a clean main")
    if output("git", "rev-parse", "HEAD") != output("git", "rev-parse", "origin/main"):
        refuse("push main first")
    check_apk(signed_apk(output("git", "rev-parse", "HEAD"), version))
    # The workflow the tag starts fails without the draft.
    run("gh", "release", "create", tag, "--repo", REPOSITORY, "--draft", "--title", f"Little Fighter 2 {tag}",
        "--notes-file", str(notes.resolve()))
    run("git", "tag", tag)
    run("git", "push", "--quiet", "origin", tag)


def wait_for_packages(tag: str) -> None:
    while True:
        listed = json.loads(output("gh", "run", "list", "--repo", REPOSITORY, "--workflow", WORKFLOW, "--branch", tag,
                                   "--limit", "1", "--json", "databaseId,status,conclusion"))
        if listed and listed[0]["status"] == "completed":
            if listed[0]["conclusion"] != "success":
                refuse(f"run {listed[0]['databaseId']} ended: {listed[0]['conclusion']}")
            return
        time.sleep(30)


def check_sums(folder: Path, version: str) -> None:
    listed = {}
    for line in (folder / SUMS).read_text(encoding="utf-8").splitlines():
        digest, name = line.split("  ", 1)
        listed[name] = digest
    present = {path.name for path in folder.iterdir()} - {SUMS, *SIGNED_LIST}
    if set(listed) != present or present != expected_names() | {apk_name(version)}:
        refuse(f"{SUMS} lists {sorted(listed)}, and the release has {sorted(present)}")
    for name, digest in listed.items():
        with (folder / name).open("rb") as content:
            if hashlib.file_digest(content, "sha256").hexdigest() != digest:
                refuse(f"{name} does not match {SUMS}")


def check_programs(folder: Path, packages: Path, version: str) -> None:
    """Every package the port replaces takes the release keys and knows its version."""
    wanted = argparse.Namespace(version=version, release=True, test_key="")
    appimage = packages / UPDATED_BY_THE_PORT["linux-x86_64"]
    appimage.chmod(0o755)
    subprocess.run([str(appimage), "--appimage-extract"], cwd=folder, check=True,
                   stdout=subprocess.DEVNULL)
    verify_product(folder / "squashfs-root/usr/bin/lf2", wanted)
    for system, inside in (("windows-x86_64", PROGRAM), ("macos-arm64", "LF2-Port.app/Contents/MacOS/lf2")):
        with zipfile.ZipFile(packages / UPDATED_BY_THE_PORT[system]) as archive:
            verify_product(Path(archive.extract(inside, folder / system)), wanted)


def play(folder: Path, packages: Path) -> None:
    """A match with exactly the files players get; the Windows ones under Wine."""
    variables = {**os.environ, "BUILD": str(folder / "squashfs-root/usr/bin"), "GAME": str(GAME), "LF2_CONFIG": ""}
    subprocess.run([sys.executable, str(ROOT / "tools/routes/smoke_test.py")], cwd=ROOT, env=variables, check=True)
    wine = folder / "wine-match"
    wine.mkdir()
    program = install("windows", packages / UPDATED_BY_THE_PORT["windows-x86_64"], wine / "Spiele ż")
    variables = environment("windows", wine, "")
    for name in ("LF2_VIRTUAL_PAD", "LF2_FRAME_DUMP"):
        del variables[name]
    variables |= {"LF2_KEY_SCRIPT": KEY_SCRIPT, "LF2_QUIT_AFTER": "2160"}
    with (wine / "output.log").open("w") as output_log:
        ended = subprocess.run(["wine", str(program), f"Z:{GAME / 'lf2.exe'}"], cwd=GAME, env=variables,
                               stdout=output_log, stderr=output_log, timeout=400, check=False).returncode
    log = (wine / "game.log").read_text(encoding="utf-8", errors="replace")
    if ended or "screen match first up" not in log or "17 of 17 items fired" not in log:
        refuse(f"the Windows package ended with {ended} and did not play its match; see {wine}")
    print("release: the Windows package played a match under Wine")


def sign(version: str, packages: Path) -> None:
    """Only packages this tag's run built, says GitHub's attestation, get the signature."""
    commit = output("git", "rev-list", "-n1", f"v{version}")
    run(sys.executable, str(SIGNING), "sign", str(packages), "--repository", REPOSITORY, "--product", "LF2-Port",
        "--version", version, "--commit", commit, "--workflow", f".github/workflows/{WORKFLOW}",
        *(f"{system}={name}" for system, name in UPDATED_BY_THE_PORT.items()))
    run("gh", "release", "upload", f"v{version}", *(str(packages / name) for name in SIGNED_LIST), "--repo", REPOSITORY,
        "--clobber")


def update_the_previous(version: str, folder: Path) -> None:
    """Players' copies of the release before update themselves to this one."""
    previous = next((tag for tag, draft in releases().items() if not draft and tag != f"v{version}"), None)
    if previous is None:
        return
    old = folder / "previous"
    run("gh", "release", "download", previous, "--repo", REPOSITORY, "--dir", str(old))
    if not (old / SIGNED_LIST[0]).is_file():
        print(f"release: {previous} cannot update itself with a signed list; try the update with a package of this "
              "source built with --release and a lower --version (tools/update_check.py --live)")
        return
    for system in ("linux", "windows"):
        package = old / UPDATED_BY_THE_PORT[f"{system}-x86_64"]
        run(sys.executable, str(ROOT / "tools/update_check.py"), system, "--old",
            f"{previous.removeprefix('v')}={package}", "--live", version)


def check(version: str) -> None:
    tag = f"v{version}"
    wait_for_packages(tag)
    folder = ROOT / "build" / "release-check"
    if folder.exists():
        shutil.rmtree(folder)
    packages = folder / "packages"
    packages.mkdir(parents=True)
    run("gh", "release", "download", tag, "--repo", REPOSITORY, "--dir", str(packages))
    add_apk(version, packages)
    check_sums(packages, version)
    check_apk(packages / apk_name(version))
    check_programs(folder, packages, version)
    play(folder, packages)
    sign(version, packages)
    if releases()[tag]:
        run("gh", "release", "edit", tag, "--repo", REPOSITORY, "--draft=false", "--latest")
    print(f"release: {tag} is public; its packages match their sums and are signed")
    update_the_previous(version, folder)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("step", choices=("apk", "cut", "check"))
    parser.add_argument("version", type=version_argument)
    parser.add_argument("--notes-file", type=Path, help="what players read; cut needs it")
    parser.add_argument("--signing", type=Path, metavar="FOLDER", help="holds the Android release key; apk needs it")
    options = parser.parse_args()
    if options.step == "check":
        check(options.version)
    elif options.step == "apk":
        if options.signing is None:
            parser.error("apk needs --signing FOLDER")
        sign_apk(options.version, options.signing.resolve())
    elif options.notes_file is None:
        parser.error("cut needs --notes-file")
    else:
        cut(options.version, options.notes_file)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

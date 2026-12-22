#!/usr/bin/env python3
"""Pack the cross-built Windows program into the portable ZIP players download.

    tools/build/windows_package.py [--build-dir build/windows] [--output build/release/LF2-Port-windows-x86_64.zip]
    tools/build/windows_package.py --publish v0.6.0

`--publish` adds the ZIP already packed to that GitHub release, which the hosted jobs made, and to its checksums.

The ZIP holds the program, its stage geometry, the launcher description and the licences. It refuses a program
that imports a DLL Windows does not ship, and holds no game file: the player's own copy is asked for.
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

from target_libraries import cached, target_platform, write_licences
from windows import DEFAULT_BUILD, PROGRAM, ROOT

OUTPUT = ROOT / "build" / "release" / "LF2-Port-windows-x86_64.zip"
REPOSITORY = "SomeoneIsWorking/lf2-port"
CHECKSUMS = "SHA256SUMS.txt"
FORBIDDEN = {"lf2.exe", "lf2_v2.0a.exe", "data.txt"}
# No older date fits a ZIP; one fixed date makes the same input give the same file.
ENTRY_DATE = (1980, 1, 1, 0, 0, 0)


def stage(build: Path, folder: Path) -> None:
    program = build / PROGRAM
    if not program.is_file():
        raise SystemExit(f"windows_package: {program} is missing; run tools/build/windows.py")
    target_platform("audit-windows", str(program))
    strip = Path(cached(build, "LLVM_MINGW_ROOT")) / "bin" / "llvm-strip"
    subprocess.run([str(strip), "-o", str(folder / PROGRAM), str(program)], check=True)
    shutil.copytree(ROOT / "stages", folder / "stages")
    shutil.copyfile(ROOT / "recomplauncher.json", folder / "recomplauncher.json")
    shutil.copyfile(ROOT / "LICENSE", folder / "LICENSE.txt")
    write_licences(build, folder / "licenses", newline="\r\n")


def pack(folder: Path, output: Path) -> None:
    files = sorted(path for path in folder.rglob("*") if path.is_file())
    held = [path.name for path in files if path.name.casefold() in FORBIDDEN]
    if held:
        raise SystemExit("windows_package: original game files in the package: " + ", ".join(held))
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in files:
            entry = zipfile.ZipInfo(path.relative_to(folder).as_posix(), ENTRY_DATE)
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.external_attr = 0o644 << 16
            archive.writestr(entry, path.read_bytes())


def git(*arguments: str) -> str:
    return subprocess.run(["git", "-C", str(ROOT), *arguments], check=True, text=True,
                          stdout=subprocess.PIPE).stdout.strip()


def with_checksum(listing: str, name: str, digest: str) -> str:
    """The checksum file with one line for `name`, which replaces an older one."""
    kept = [line for line in listing.splitlines() if line.split("  ", 1)[-1] != name]
    return "\n".join(sorted([*kept, f"{digest}  {name}"], key=lambda line: line.split("  ", 1)[-1])) + "\n"


def publish(package: Path, tag: str) -> None:
    # Players on other systems meet this build only when it holds the release's own sources.
    if git("status", "--porcelain") or git("rev-parse", "HEAD") != git("rev-parse", f"{tag}^{{commit}}"):
        raise SystemExit(f"windows_package: the checkout is not exactly {tag}; build and pack that first")
    if package.stat().st_mtime < int(git("log", "-1", "--format=%ct", tag)):
        raise SystemExit(f"windows_package: {package} is older than {tag}; build and pack again")
    with tempfile.TemporaryDirectory(prefix="windows-publish-", dir=package.parent) as scratch:
        checksums = Path(scratch) / CHECKSUMS
        subprocess.run(["gh", "release", "download", tag, "-R", REPOSITORY, "-p", CHECKSUMS, "-D", scratch], check=True)
        digest = hashlib.sha256(package.read_bytes()).hexdigest()
        checksums.write_text(with_checksum(checksums.read_text(encoding="utf-8"), package.name, digest),
                             encoding="utf-8")
        subprocess.run(["gh", "release", "upload", tag, "-R", REPOSITORY, "--clobber", str(package), str(checksums)],
                       check=True)
    print(f"windows_package: {package.name} is in {tag}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD)
    parser.add_argument("--output", type=Path, default=OUTPUT)
    parser.add_argument("--publish", metavar="TAG", help="add the packed ZIP to this GitHub release")
    args = parser.parse_args()
    if args.publish:
        publish(args.output, args.publish)
        return 0
    with tempfile.TemporaryDirectory(prefix="windows-package-", dir=args.build_dir) as staging:
        stage(args.build_dir.resolve(), Path(staging))
        pack(Path(staging), args.output)
    print(f"windows_package: {args.output} ({args.output.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

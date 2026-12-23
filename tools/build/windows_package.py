#!/usr/bin/env python3
"""Pack the cross-built Windows program into the portable ZIP players download.

    tools/build/windows_package.py [--build-dir build/windows] [--output build/release/LF2-Port-windows-x86_64.zip]

The ZIP holds the program, its stage geometry, the launcher description and the licences. It refuses a program
that imports a DLL Windows does not ship, and holds no game file: the player's own copy is asked for.
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

from product_version import add_product_options, verify_product
from target_libraries import cached, target_platform, write_licences
from windows import DEFAULT_BUILD, PROGRAM, ROOT

OUTPUT = ROOT / "build" / "release" / "LF2-Port-windows-x86_64.zip"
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


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD)
    parser.add_argument("--output", type=Path, default=OUTPUT)
    add_product_options(parser)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="windows-package-", dir=args.build_dir) as staging:
        stage(args.build_dir.resolve(), Path(staging))
        verify_product(Path(staging) / PROGRAM, args)
        pack(Path(staging), args.output)
    print(f"windows_package: {args.output} ({args.output.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

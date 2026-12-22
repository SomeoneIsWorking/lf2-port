#!/usr/bin/env python3
"""Cross-build LF2 for Windows x86-64 on Linux with the pinned llvm-mingw.

    tools/build/windows.py [--jobs N] [--target NAME ...] [--test]

`--test` then runs the port's own tests under Wine, in a Wine folder of the build tree.

shared/target-platform supplies the compiler and every library, linked statically, so the program
needs nothing beside it but Windows.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
from pathlib import Path

from source_dependencies import (DependencyError, resolve_runtime_dependencies,
                                 resolve_target_platform)

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUILD = ROOT / "build" / "windows"
PROGRAM = "LF2-Port.exe"
LIBRARIES = ("zlib", "SDL3", "SDL3_image", "freetype", "SDL3_ttf", "openssl", "bzip2", "ffmpeg")
# The tests that judge the repository rather than the program; the Linux tree runs them.
REPOSITORY_TESTS = ("source_policy", "structure", "clang_format", "clang_tidy", "bootstrap", "appimage_tool",
                    "android_tool", "game_identity", "release_packages", "shaders")
PREFIX_DEFINITION = "-DCMAKE_PREFIX_PATH="


def target_platform(checkout: Path, *arguments: str, **environment: str) -> str:
    """Run the pinned target-platform and return what it printed."""
    uv = shutil.which("uv")
    if uv is None:
        raise SystemExit("uv is required for the pinned Windows toolchain")
    result = subprocess.run([uv, "run", "--frozen", "python", "-m", "target_platform", *arguments], text=True,
                            stdout=subprocess.PIPE, check=False, cwd=checkout, env={**os.environ, **environment})
    if result.returncode:
        raise SystemExit(f"target-platform {arguments[0]} failed")
    return result.stdout


def cached(build: Path, name: str) -> str:
    """A value the configured tree holds."""
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith(f"{name}:"):
            return line.partition("=")[2]
    raise SystemExit(f"{build} was configured without {name}")


def provision(checkout: Path, jobs: int) -> list[str]:
    """The CMake definitions of the toolchain and library prefix, built first when missing."""
    libraries = [argument for library in LIBRARIES for argument in ("--library", library)]
    return target_platform(checkout, "provision", "windows", *libraries,
                           CMAKE_BUILD_PARALLEL_LEVEL=str(jobs)).splitlines()


def library_prefix(definitions: list[str]) -> Path:
    for definition in definitions:
        if definition.startswith(PREFIX_DEFINITION):
            return Path(definition.removeprefix(PREFIX_DEFINITION))
    raise SystemExit("target-platform named no library prefix")


def configure(build: Path, jobs: int) -> Path:
    """Configure the tree and return the library prefix it links."""
    try:
        runtime = resolve_runtime_dependencies(ROOT)
        checkout = resolve_target_platform(ROOT)
    except DependencyError as error:
        raise SystemExit(f"dependencies: {error}") from error
    definitions = provision(checkout, jobs)
    prefix = library_prefix(definitions)
    launcher = shutil.which("ccache")
    caching = [f"-DCMAKE_{language}_COMPILER_LAUNCHER={launcher}" for language in ("C", "CXX")] if launcher else []
    subprocess.run(["cmake", "-S", str(ROOT), "-B", str(build), "-G", "Ninja", *definitions, *caching,
                    "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                    "-DCMAKE_CROSSCOMPILING_EMULATOR=wine",
                    f"-DLF2_FFMPEG_ROOT={prefix}",
                    f"-DOPENSSL_ROOT_DIR={prefix}",
                    f"-DX86PORT_DIR={runtime['x86port']}",
                    f"-DX86PORT_JITCOMMON_DIR={runtime['jit-common']}"],
                   cwd=ROOT, check=True)
    return prefix


def wine_environment(folder: Path, within: list[str] | None = None) -> dict[str, str]:
    """Wine set up in `folder`, so a run touches neither the user's nor another agent's.

    `within` is the command its server starts through, such as one that enters a network namespace.
    """
    if shutil.which("wine") is None:
        raise SystemExit("wine is required to run the Windows tests")
    environment = {**os.environ, "WINEPREFIX": str(folder / "wine"), "WINEDEBUG": "-all",
                   # Nothing to install, and no menu entries on this desktop.
                   "WINEDLLOVERRIDES": "mscoree,mshtml,winemenubuilder.exe="}
    subprocess.run([*(within or []), "wineboot", "--init"], env=environment, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return environment


def test(build: Path, jobs: int) -> int:
    excluded = f"^({'|'.join(REPOSITORY_TESTS)})$"
    return subprocess.run(["ctest", "--test-dir", str(build), "--output-on-failure", "--timeout", "120",
                           "-j", str(jobs), "-E", excluded], env=wine_environment(build), check=False).returncode


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--target", action="append", default=[], help="build only this target (repeatable)")
    parser.add_argument("--test", action="store_true", help="run the port's tests under Wine")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    configure(build, args.jobs)
    command = ["cmake", "--build", str(build), "--parallel", str(args.jobs)]
    if args.target:
        command += ["--target", *args.target]
    subprocess.run(command, cwd=ROOT, check=True)
    if not args.target:
        print(f"built {build / PROGRAM}")
    return test(build, args.jobs) if args.test else 0


if __name__ == "__main__":
    raise SystemExit(main())

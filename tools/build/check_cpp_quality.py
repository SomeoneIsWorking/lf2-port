#!/usr/bin/env python3
"""Run clang-format and clang-tidy over every tracked source, against real compile commands."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE_SUFFIXES = (".c", ".cpp", ".h", ".hpp", ".inl")
UNIT_SUFFIXES = (".c", ".cpp")

# Every tracked source is checked; one left out is named here with its reason.
NOT_FORMATTED = {
    "runtime/shaders/gen/": "byte arrays written by tools/build/build_shaders.py",
}
NOT_IN_THIS_BUILD = {
    "runtime/audio/music_decode_libav.c": "the Android and browser decoder; desktop builds use music_decode_process.c",
    "runtime/app/update_elsewhere.c": "for Android and the browser; desktop builds use update.cpp",
    "runtime/platform/android_bridge.c": "needs the Android NDK's jni.h",
    "src/web/web_main.cpp": "needs the Emscripten SDK",
}


def require(tool: str) -> str:
    path = shutil.which(tool)
    if path is None:
        raise SystemExit(
            f"{tool} is required; on Fedora run: sudo dnf install clang-tools-extra"
        )
    return path


def tracked(suffixes: tuple[str, ...]) -> list[Path]:
    listed = subprocess.run(["git", "-C", str(ROOT), "ls-files", "runtime", "tests", "src"],
                            capture_output=True, text=True, check=True).stdout
    return [ROOT / name for name in listed.splitlines() if name.endswith(suffixes) and (ROOT / name).is_file()]


def check_format() -> int:
    clang_format = require("clang-format")
    sources = [source for source in tracked(SOURCE_SUFFIXES)
               if not source.relative_to(ROOT).as_posix().startswith(tuple(NOT_FORMATTED))]
    print(f"clang-format: {len(sources)} source(s)", flush=True)
    result = subprocess.run(
        [clang_format, "--dry-run", "--Werror", *map(str, sources)], cwd=ROOT, check=False
    )
    return result.returncode


def changed_files() -> set[Path]:
    """Everything that differs from origin/main, committed or not."""
    def git(*arguments: str) -> str:
        return subprocess.run(["git", "-C", str(ROOT), *arguments], capture_output=True, text=True, check=True).stdout

    base = git("merge-base", "HEAD", "origin/main").strip()
    names = git("diff", "--name-only", base) + git("ls-files", "--others", "--exclude-standard")
    return {ROOT / name for name in names.splitlines()}


def tidy_sources(compile_commands: Path) -> list[Path]:
    """The changed units, and one that includes each changed header; hosted CI, which has no change
    of its own to compare, checks them all."""
    built = {(Path(entry["directory"]) / entry["file"]).resolve() for entry in json.loads(compile_commands.read_text())}
    units = []
    for unit in tracked(UNIT_SUFFIXES):
        name = unit.relative_to(ROOT).as_posix()
        if unit in built:
            units.append(unit)
        elif name in NOT_IN_THIS_BUILD:
            print(f"clang-tidy: not checked, {name}: {NOT_IN_THIS_BUILD[name]}")
        else:
            raise SystemExit(f"{name} is in no target of {compile_commands.parent}; build it, or give NOT_IN_THIS_BUILD its reason")
    if os.environ.get("CI"):
        return units
    changed = changed_files()
    if ROOT / ".clang-tidy" in changed:
        return units
    chosen = [unit for unit in units if unit in changed]
    texts = {unit: unit.read_text(errors="replace") for unit in units}
    for header in sorted(path for path in changed if path.suffix in (".h", ".hpp", ".inl")):
        users = [unit for unit in units if header.name in texts[unit]]
        if users and not set(users) & set(chosen):
            chosen.append(users[0])
    return chosen


def check_tidy(build: Path) -> int:
    clang_tidy = require("clang-tidy")
    compile_commands = build / "compile_commands.json"
    if not compile_commands.is_file():
        raise SystemExit(f"missing {compile_commands}; configure with CMAKE_EXPORT_COMPILE_COMMANDS=ON")
    extra_args: list[str] = []
    if sys.platform == "darwin":
        sdk = subprocess.run(
            ["xcrun", "--sdk", "macosx", "--show-sdk-path"],
            capture_output=True,
            text=True,
            check=True,
        ).stdout.strip()
        if not sdk:
            raise SystemExit("xcrun returned an empty macOS SDK path for clang-tidy")
        extra_args = ["--extra-arg=-isysroot", f"--extra-arg={sdk}"]
    sources = tidy_sources(compile_commands)
    print(f"clang-tidy: {len(sources)} source(s)", flush=True)

    def check(source: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run([clang_tidy, "-p", str(build), "--quiet", *extra_args, str(source)],
                              cwd=ROOT, capture_output=True, text=True, errors="replace", check=False)

    # A machine shared with other work gets two at once; a hosted runner is this check's alone.
    jobs = os.cpu_count() or 2 if os.environ.get("CI") else 2
    failed = False
    with ThreadPoolExecutor(jobs) as pool:
        for source, done in zip(sources, pool.map(check, sources), strict=True):
            if done.returncode != 0:
                failed = True
                print(f"FAILED {source.relative_to(ROOT)}\n{done.stdout or done.stderr}", flush=True)
    return int(failed)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=("format", "tidy"))
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "clang")
    args = parser.parse_args()
    return check_format() if args.mode == "format" else check_tidy(args.build_dir.resolve())


if __name__ == "__main__":
    raise SystemExit(main())

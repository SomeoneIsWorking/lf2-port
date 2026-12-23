"""What a build says it is: its version, whether it is one of the project's packages, and whose updates it takes."""

from __future__ import annotations

import argparse
import re
from pathlib import Path

VERSION = re.compile(r"\d{1,3}\.\d{1,3}\.\d{1,3}")
KEYS = ("RWS9IahuJdQqEJiAVfZfeBJ288p/2Kl+WLvYAkmyciH7UmO0+1jgGh+k",
        "RWRUMmTkVqeU/RO1kexGEzp9Y6kOMaMnF3NPM4CuSrw4d+wXVCQYAXEk")
"""The working key and the spare one, as in CMakeLists.txt."""
RELEASE_MARK = b"release package"


def version_argument(text: str) -> str:
    if VERSION.fullmatch(text) is None:
        raise argparse.ArgumentTypeError("the version is MAJOR.MINOR.PATCH")
    return text


def add_product_options(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--version", type=version_argument, default="0.0.0", help="the version the program says it is")
    parser.add_argument("--release", action="store_true",
                        help="a package of the release page, which looks for newer ones and replaces itself")
    parser.add_argument("--test-key", default="", help="the only key whose updates it takes")


def product_arguments(options: argparse.Namespace) -> list[str]:
    """The same choice for another of these tools."""
    return ["--version", options.version, *(["--release"] if options.release else []),
            *(["--test-key", options.test_key] if options.test_key else [])]


def product_definitions(options: argparse.Namespace) -> list[str]:
    # Unset by name: a kept build folder remembers an earlier test's key.
    return [f"-DLF2_VERSION={options.version}", f"-DLF2_RELEASE_BUILD={'ON' if options.release else 'OFF'}",
            f"-DLF2_UPDATE_KEYS={options.test_key}" if options.test_key else "-ULF2_UPDATE_KEYS"]


def verify_product(program: Path, options: argparse.Namespace) -> None:
    """The finished program holds this choice, not one its build folder remembered."""
    content = program.read_bytes()
    wanted = {options.test_key} if options.test_key else set(KEYS)
    problems = [f"lacks the key {key}" for key in sorted(wanted) if key.encode() not in content]
    problems += [f"holds the key {key}" for key in KEYS if key not in wanted and key.encode() in content]
    if options.version.encode() + b"\0" not in content:
        problems.append(f"is not version {options.version}")
    if (RELEASE_MARK in content) != options.release:
        problems.append("is no release package" if options.release else "is a release package")
    if problems:
        raise SystemExit(f"product: {program} " + ", ".join(problems))
    print(f"product: {program.name} is version {options.version}, "
          f"{'a release package' if options.release else 'a developer build'}, with "
          f"{'a test key' if options.test_key else 'the release keys'}")

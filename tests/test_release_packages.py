#!/usr/bin/env python3
"""Exercise the real release context and package collector with both outcomes."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load(name: str, path: Path):
    specification = importlib.util.spec_from_file_location(name, path)
    assert specification and specification.loader
    module = importlib.util.module_from_spec(specification)
    specification.loader.exec_module(module)
    return module


sys.path.insert(0, str(ROOT / "tools/build"))
CONTEXT = load("lf2_release_context", ROOT / "tools/build/release_context.py")
MANIFEST = load("lf2_release_manifest", ROOT / "tools/build/release_manifest.py")
MACOS = load("lf2_macos", ROOT / "tools/build/macos.py")
PRODUCT = load("lf2_product", ROOT / "tools/build/product_version.py")


def refused(operation, expected: str) -> None:
    try:
        operation()
    except ValueError as error:
        assert expected in str(error), (expected, str(error))
    else:
        raise AssertionError(f"accepted release input that should be refused: {expected}")


def test_macos_code_folders(work: Path) -> None:
    contents = work / "Contents"
    for name in ("MacOS/lf2", "Frameworks/libSDL3.0.dylib"):
        (contents / name).parent.mkdir(parents=True)
        (contents / name).write_bytes(b"\xcf\xfa\xed\xfe\x0c\x00\x00\x01")
    MACOS.verify_code_folders(contents)
    (contents / "MacOS/stages").mkdir()
    (contents / "MacOS/stages/README.md").write_text("text", encoding="utf-8")
    try:
        MACOS.verify_code_folders(contents)
    except SystemExit as error:
        assert "MacOS/stages/README.md" in str(error)
    else:
        raise AssertionError("accepted a text file among the app's programs")


def test_macos_minimum() -> None:
    current = "      cmd LC_BUILD_VERSION\n  cmdsize 32\n platform 1\n    minos 15.0\n      sdk 15.5\n"
    older = "      cmd LC_VERSION_MIN_MACOSX\n  cmdsize 16\n  version 10.13\n      sdk 10.15\n"
    assert MACOS.needed_system(current) == "15.0"
    assert MACOS.needed_system(older) == "10.13"
    assert MACOS.needed_system("cmd LC_RPATH\n") is None
    assert MACOS.version("15.0") > MACOS.version(MACOS.MINIMUM_SYSTEM) > MACOS.version("10.13")


def test_product(folder: Path) -> None:
    """A build folder that remembers a test's key or version makes a package that is refused."""
    assert all(key in (ROOT / "CMakeLists.txt").read_text(encoding="utf-8") for key in PRODUCT.KEYS)
    release = argparse.Namespace(version="0.7.0", release=True, test_key="")
    assert "-ULF2_UPDATE_KEYS" in PRODUCT.product_definitions(release)
    good = b"\0".join([b"0.7.0", *(key.encode() for key in PRODUCT.KEYS), PRODUCT.RELEASE_MARK, b""])
    program = folder / "program"
    program.write_bytes(good)
    PRODUCT.verify_product(program, release)
    for damaged in (good.replace(b"0.7.0", b"1.0.0"), good.replace(PRODUCT.KEYS[1].encode(), b"RWtest"),
                    good.replace(PRODUCT.RELEASE_MARK, b"developer build")):
        program.write_bytes(damaged)
        try:
            PRODUCT.verify_product(program, release)
        except SystemExit:
            continue
        raise AssertionError("a package of another version, key or kind was accepted")


def main() -> int:
    test_macos_minimum()
    assert CONTEXT.release_context(
        event="push", ref_type="tag", ref_name="v0.1.10", input_tag="", publish=False
    ) == ("v0.1.10", "0.1.10", True)
    assert CONTEXT.release_context(
        event="workflow_dispatch",
        ref_type="branch",
        ref_name="main",
        input_tag="",
        publish=False,
    ) == ("", "0.0.0", False)
    assert CONTEXT.release_context(
        event="workflow_dispatch",
        ref_type="tag",
        ref_name="v0.1.10",
        input_tag="v0.1.10",
        publish=True,
    ) == ("v0.1.10", "0.1.10", True)
    refused(
        lambda: CONTEXT.release_context(
            event="workflow_dispatch",
            ref_type="branch",
            ref_name="main",
            input_tag="v0.1.9",
            publish=True,
        ),
        "tag ref",
    )
    refused(
        lambda: CONTEXT.release_context(
            event="workflow_dispatch", ref_type="tag", ref_name="v0.1.10", input_tag="v0.1.9", publish=True
        ),
        "differs",
    )

    build = ROOT / "build" / "test-release-packages"
    if build.exists():
        shutil.rmtree(build)
    dist = build / "dist"
    output = build / "release_assets"
    dist.mkdir(parents=True)
    try:
        test_product(build)
        test_macos_code_folders(build)
        expected = MANIFEST.expected_names("0.1.10")
        for name in expected:
            (dist / name).write_bytes(name.encode("ascii"))
        MANIFEST.collect(dist, output, "0.1.10")
        lines = (output / "SHA256SUMS.txt").read_text(encoding="utf-8").splitlines()
        assert len(lines) == len(expected)
        for name in expected:
            assert (output / name).is_file()
            digest = hashlib.sha256(name.encode("ascii")).hexdigest()
            assert f"{digest}  {name}" in lines
        (dist / "LF2-Port-macos-arm64.zip").unlink()
        refused(lambda: MANIFEST.collect(dist, output, "0.1.10"), "macos-arm64.zip")
        (dist / "LF2-Port-macos-arm64.zip").write_bytes(b"zip")
        (dist / "LF2-Port-0.1.10-android-arm64-debug.apk").write_bytes(b"debug")
        refused(lambda: MANIFEST.collect(dist, output, "0.1.10"), "debug.apk")
    finally:
        shutil.rmtree(build)
    print("release packages: ref, artifact set, and checksum discriminators passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

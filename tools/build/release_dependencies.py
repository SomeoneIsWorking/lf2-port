#!/usr/bin/env python3
"""Build the pinned SDL and FreeType release stack into a project-local prefix.

The Linux AppImage is built on Ubuntu 22.04 for its glibc floor, which has no SDL3 packages.
This tool owns the exact revisions and CMake feature set; appimage_container.py runs it inside
the build image. An unchanged stack is kept: the prefix records the pins it was built from.
"""

from __future__ import annotations

import argparse
import os
import platform
import shutil
import subprocess
from dataclasses import dataclass, field
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_WORK = ROOT / "build" / "release-deps"


@dataclass(frozen=True)
class Dependency:
    name: str
    repository: str
    revision: str
    cmake_options: tuple[str, ...]
    submodules: tuple[str, ...] = field(default=())


DEPENDENCIES = (
    Dependency(
        "SDL",
        # release-3.4.14 plus the ICCCM WM_NAME the catalog's xdotool search matches,
        # fork branch lf2/release-3.4.14
        "https://github.com/SomeoneIsWorking/SDL.git",
        "1ef2bf9cf8b3c786013b3def57ded9b53a6e6539",
        (
            "-DSDL_SHARED=ON",
            "-DSDL_STATIC=OFF",
            "-DSDL_TEST_LIBRARY=OFF",
            "-DSDL_TESTS=OFF",
            "-DSDL_EXAMPLES=OFF",
        ),
    ),
    Dependency(
        "SDL_image",
        "https://github.com/libsdl-org/SDL_image.git",
        "bec9134a26c7d0f31b36d6083c25296e04cabff5",
        (
            "-DBUILD_SHARED_LIBS=ON",
            "-DSDLIMAGE_INSTALL=ON",
            "-DSDLIMAGE_STRICT=ON",
            "-DSDLIMAGE_VENDORED=OFF",
            "-DSDLIMAGE_SAMPLES=OFF",
            "-DSDLIMAGE_TESTS=OFF",
            "-DSDLIMAGE_ANI=OFF",
            "-DSDLIMAGE_AVIF=OFF",
            "-DSDLIMAGE_BMP=OFF",
            "-DSDLIMAGE_GIF=OFF",
            "-DSDLIMAGE_JPG=OFF",
            "-DSDLIMAGE_LBM=OFF",
            "-DSDLIMAGE_PCX=OFF",
            "-DSDLIMAGE_PNG=OFF",
            "-DSDLIMAGE_PNM=OFF",
            "-DSDLIMAGE_QOI=OFF",
            "-DSDLIMAGE_SVG=ON",
            "-DSDLIMAGE_TGA=OFF",
            "-DSDLIMAGE_TIF=OFF",
            "-DSDLIMAGE_WEBP=OFF",
            "-DSDLIMAGE_XCF=OFF",
            "-DSDLIMAGE_XPM=OFF",
            "-DSDLIMAGE_XV=OFF",
        ),
    ),
    Dependency(
        "SDL_ttf",
        "https://github.com/libsdl-org/SDL_ttf.git",
        "a1ce3670aec736ecbf0936c43f2f0cc53aa61e5b",
        (
            "-DBUILD_SHARED_LIBS=ON",
            "-DSDLTTF_INSTALL=ON",
            "-DSDLTTF_STRICT=ON",
            # FreeType and HarfBuzz built into SDL3_ttf; its export list keeps them private.
            "-DSDLTTF_VENDORED=ON",
            "-DSDLTTF_SAMPLES=OFF",
            "-DSDLTTF_HARFBUZZ=ON",
            "-DSDLTTF_PLUTOSVG=OFF",
        ),
        ("external/freetype", "external/harfbuzz"),
    ),
    # Static for RmlUi: linuxdeploy excludes libfreetype, so a shared one would be the host's.
    Dependency(
        "freetype",
        "https://github.com/freetype/freetype.git",
        "526ec5c47b9ebccc4754c85ac0c0cdf7c85a5e9b",
        (
            "-DBUILD_SHARED_LIBS=OFF",
            "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
            "-DFT_DISABLE_ZLIB=ON",
            "-DFT_DISABLE_BZIP2=ON",
            "-DFT_DISABLE_PNG=ON",
            "-DFT_DISABLE_HARFBUZZ=ON",
            "-DFT_DISABLE_BROTLI=ON",
        ),
    ),
    # Lucent's log messages: Ubuntu 22.04's C++ library has no std::format.
    Dependency(
        "fmt",
        "https://github.com/fmtlib/fmt.git",
        "208219daff58f2a7438f6931cc2ddc358acf33ef",
        ("-DBUILD_SHARED_LIBS=OFF", "-DFMT_DOC=OFF", "-DFMT_TEST=OFF"),
    ),
)


def refuse(message: str) -> None:
    raise SystemExit(f"release dependencies: {message}")


def scoped_clean(path: Path) -> None:
    resolved = path.resolve()
    build = (ROOT / "build").resolve()
    if resolved == build or build not in resolved.parents:
        refuse(f"refusing to clean non-scoped path {resolved}; expected a child of {build}")
    if resolved.exists():
        shutil.rmtree(resolved)


def require_tools() -> None:
    missing = [name for name in ("cmake", "git", "ninja") if not shutil.which(name)]
    if missing:
        refuse("missing required tool(s): " + ", ".join(missing))


def checkout(dependency: Dependency, sources: Path) -> Path:
    target = sources / dependency.name
    target.mkdir()
    subprocess.run(["git", "init", "--quiet"], cwd=target, check=True)
    subprocess.run(["git", "remote", "add", "origin", dependency.repository], cwd=target, check=True)
    subprocess.run(["git", "fetch", "--depth", "1", "origin", dependency.revision], cwd=target, check=True)
    subprocess.run(["git", "checkout", "--detach", "FETCH_HEAD"], cwd=target, check=True)
    measured = subprocess.run(
        ["git", "rev-parse", "HEAD"], cwd=target, check=True, text=True, capture_output=True
    ).stdout.strip()
    if measured != dependency.revision:
        refuse(f"{dependency.name} checkout is {measured}, expected {dependency.revision}")
    if dependency.submodules:
        subprocess.run(["git", "submodule", "update", "--init", "--depth", "1", *dependency.submodules],
                       cwd=target, check=True)
    return target


def build(dependency: Dependency, source: Path, builds: Path, prefix: Path, environment: dict[str, str],
          jobs: int) -> None:
    build_directory = builds / dependency.name
    subprocess.run(
        [
            "cmake",
            "-S",
            str(source),
            "-B",
            str(build_directory),
            "-G",
            "Ninja",
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_INSTALL_PREFIX={prefix}",
            "-DCMAKE_INSTALL_LIBDIR=lib",
            *dependency.cmake_options,
        ],
        cwd=ROOT,
        env=environment,
        check=True,
    )
    subprocess.run(
        ["cmake", "--build", str(build_directory), "--parallel", str(jobs)],
        cwd=ROOT,
        env=environment,
        check=True,
    )
    subprocess.run(["cmake", "--install", str(build_directory)], cwd=ROOT, env=environment, check=True)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--work-dir", type=Path, default=DEFAULT_WORK)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = parser.parse_args()
    if platform.system() != "Linux" or platform.machine() not in {"x86_64", "AMD64"}:
        refuse("the AppImage dependency stack currently supports Linux x86_64 only")
    require_tools()

    work = args.work_dir.resolve()
    prefix = work / "prefix"
    pins = "".join(f"{dependency.name} {dependency.revision} {' '.join(dependency.cmake_options)}\n"
                   for dependency in DEPENDENCIES)
    stamp = prefix / "pins.txt"
    if stamp.is_file() and stamp.read_text() == pins:
        print(f"release dependencies: {prefix} already holds these pins")
        return 0
    scoped_clean(work)
    sources = work / "sources"
    builds = work / "builds"
    sources.mkdir(parents=True)
    builds.mkdir()
    prefix.mkdir()

    environment = dict(os.environ)
    environment.update(
        {
            "CC": os.environ.get("CC", "clang"),
            "CXX": os.environ.get("CXX", "clang++"),
            "CMAKE_PREFIX_PATH": str(prefix),
            "PKG_CONFIG_PATH": str(prefix / "lib/pkgconfig"),
        }
    )
    for dependency in DEPENDENCIES:
        source = checkout(dependency, sources)
        build(dependency, source, builds, prefix, environment, args.jobs)
    stamp.write_text(pins)
    print(f"release dependencies: installed pinned SDL and FreeType stack in {prefix}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

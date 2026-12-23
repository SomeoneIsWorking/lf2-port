#!/usr/bin/env python3
"""Build the release AppImage inside the Ubuntu 22.04 build image.

The image is the shared one of the pinned `third_party/ubuntu-build-image`. The checkout and
the port-assets checkout are mounted at their host paths. The dependency stack, the native build,
the container's uv environment and home stay under `build/`, apart from the host's own build trees
and `.venv`. Locally this runs under podman; CI passes `--engine docker`.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "third_party" / "ubuntu-build-image"))
import ubuntu_build_image  # noqa: E402
from product_version import add_product_options, product_arguments  # noqa: E402

DEPENDENCIES = ROOT / "build" / "release-deps"
NATIVE = ROOT / "build" / "appimage-native"
WORK = ROOT / "build" / "appimage"
OUTPUT = ROOT / "build" / "release" / "LF2-Port-x86_64.AppImage"


def refuse(message: str) -> None:
    raise SystemExit(f"appimage_container: {message}")


def port_assets() -> Path:
    configured = os.environ.get("PORT_ASSETS_DIR")
    path = Path(configured) if configured else ROOT.parent.parent / "shared" / "port-assets"
    path = path.resolve()
    if not (path / "sets" / "devices").is_dir():
        refuse(f"port-assets checkout not found at {path}; set PORT_ASSETS_DIR")
    return path


def in_container(engine: str, tag: str, assets: Path, command: list[str]) -> None:
    home = ROOT / "build" / "appimage-home"
    home.mkdir(parents=True, exist_ok=True)
    mounts = ["-v", f"{ROOT}:{ROOT}"]
    if ROOT not in assets.parents:
        mounts += ["-v", f"{assets}:{assets}:ro"]
    subprocess.run([engine, "run", "--rm", *ubuntu_build_image.run_options(engine), *mounts, "-w", str(ROOT),
                    "-e", f"HOME={home}",
                    "-e", f"UV_PROJECT_ENVIRONMENT={ROOT / 'build' / 'appimage-venv'}",
                    "-e", f"PORT_ASSETS_DIR={assets}",
                    "-e", f"CMAKE_PREFIX_PATH={DEPENDENCIES / 'prefix'}",
                    "-e", f"PKG_CONFIG_PATH={DEPENDENCIES / 'prefix' / 'lib' / 'pkgconfig'}",
                    # linuxdeploy finds the prefix's shared libraries the way the loader would.
                    "-e", f"LD_LIBRARY_PATH={DEPENDENCIES / 'prefix' / 'lib'}",
                    tag, *command], check=True)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", choices=("podman", "docker"), default="podman")
    parser.add_argument("--output", type=Path, default=OUTPUT)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    add_product_options(parser)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if not shutil.which(args.engine):
        refuse(f"{args.engine} is required to build the AppImage")
    output = args.output.resolve()
    if ROOT not in output.parents:
        refuse(f"--output must be inside the checkout the container mounts: {output}")
    assets = port_assets()
    try:
        tag = ubuntu_build_image.ensure(args.engine)
    except ubuntu_build_image.BuildImageError as error:
        refuse(str(error))
    uv = ["uv", "run", "--frozen", "python"]
    in_container(args.engine, tag, assets, [*uv, "tools/build/release_dependencies.py",
                                            "--work-dir", str(DEPENDENCIES), "--jobs", str(args.jobs)])
    in_container(args.engine, tag, assets, [*uv, "tools/build/build.py", "--build-dir", str(NATIVE),
                                            "--jobs", str(args.jobs), "--appimage", *product_arguments(args)])
    in_container(args.engine, tag, assets, [*uv, "tools/build/appimage.py", "--build-dir", str(NATIVE),
                                            "--work-dir", str(WORK), "--output", str(output),
                                            *product_arguments(args), "--fetch-tools"])
    print(f"appimage_container: {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

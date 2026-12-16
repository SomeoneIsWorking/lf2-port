#!/usr/bin/env python3
"""Build the release AppImage inside the Ubuntu 22.04 build image.

The image is `packaging/appimage-build.Containerfile`, tagged by its own hash. The checkout and
the port-assets checkout are mounted at their host paths. The dependency stack, the native build,
the container's uv environment and home stay under `build/`, apart from the host's own build trees
and `.venv`. Locally this runs under podman; CI passes `--engine docker`.
"""

from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
CONTAINERFILE = ROOT / "packaging" / "appimage-build.Containerfile"
IMAGE = "localhost/lf2-appimage-build"
DEPENDENCIES = ROOT / "build" / "release-deps"
NATIVE = ROOT / "build" / "appimage-native"
WORK = ROOT / "build" / "appimage"
OUTPUT = ROOT / "build" / "release" / "LF2-Port-x86_64.AppImage"


def refuse(message: str) -> None:
    raise SystemExit(f"appimage_container: {message}")


def image_tag() -> str:
    digest = hashlib.sha256(CONTAINERFILE.read_bytes()).hexdigest()[:12]
    return f"{IMAGE}:{digest}"


def engine_options(engine: str) -> list[str]:
    if engine == "podman":
        # Keep host ownership; SELinux labels are left alone instead of relabelling the checkout.
        return ["--userns=keep-id", "--security-opt", "label=disable"]
    return ["--user", f"{os.getuid()}:{os.getgid()}"]


def build_image(engine: str, tag: str) -> None:
    present = subprocess.run([engine, "image", "inspect", tag], capture_output=True, check=False)
    if present.returncode:
        subprocess.run([engine, "build", "-t", tag, "-f", str(CONTAINERFILE), str(CONTAINERFILE.parent)],
                       check=True)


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
    subprocess.run([engine, "run", "--rm", *engine_options(engine), *mounts, "-w", str(ROOT),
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
    parser.add_argument("--version", default="dev")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if not shutil.which(args.engine):
        refuse(f"{args.engine} is required to build the AppImage")
    output = args.output.resolve()
    if ROOT not in output.parents:
        refuse(f"--output must be inside the checkout the container mounts: {output}")
    assets = port_assets()
    tag = image_tag()
    build_image(args.engine, tag)
    uv = ["uv", "run", "--frozen", "python"]
    in_container(args.engine, tag, assets, [*uv, "tools/build/release_dependencies.py",
                                            "--work-dir", str(DEPENDENCIES)])
    in_container(args.engine, tag, assets, [*uv, "tools/build/build.py", "--build-dir", str(NATIVE)])
    in_container(args.engine, tag, assets, [*uv, "tools/build/appimage.py", "--build-dir", str(NATIVE),
                                            "--work-dir", str(WORK), "--output", str(output),
                                            "--version", args.version, "--fetch-tools"])
    print(f"appimage_container: {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

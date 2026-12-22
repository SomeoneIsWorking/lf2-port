#!/usr/bin/env python3
"""Stage LF2's CMake install tree and build a game-file-free AppImage."""

from __future__ import annotations

import argparse
import hashlib
import os
import platform
import re
import shutil
import subprocess
import tarfile
import urllib.request
from pathlib import Path

from target_libraries import write_licences

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_BUILD = ROOT / "build" / "clang"
DEFAULT_WORK = ROOT / "build" / "appimage"
LINUXDEPLOY_SHA256 = "c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"
APPIMAGETOOL_SHA256 = "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
APPIMAGE_RUNTIME_SHA256 = "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"
APPIMAGE_UPDATE_SHA256 = "52a58d7edf49eecf62b9d04e574406509cf58f204f0616b72724df03b1f3d37e"
# Older patchelf (linuxdeploy's own 0.15, distribution packages) writes libraries the loader crashes on.
PATCHELF_SHA256 = "a6818fef80128fb354423234ecacdcca3e993913d774e5d8346bc63f70fed4cf"
PATCHELF_URL = "https://github.com/NixOS/patchelf/releases/download/0.19.1/patchelf-0.19.1-x86_64.tar.gz"
# Ubuntu 22.04, the oldest release the AppImage catalog tests on.
GLIBC_FLOOR = (2, 35)
LINUXDEPLOY_URL = (
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/"
    "linuxdeploy-x86_64.AppImage"
)
APPIMAGETOOL_URL = (
    "https://github.com/AppImage/appimagetool/releases/download/1.9.1/"
    "appimagetool-x86_64.AppImage"
)
APPIMAGE_RUNTIME_URL = (
    "https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
)
APPIMAGE_UPDATE_URL = (
    "https://github.com/AppImageCommunity/AppImageUpdate/releases/download/"
    "2.0.0-alpha-1-20251018/AppImageUpdate-x86_64.AppImage"
)
LAUNCHER_MANIFEST = ROOT / "recomplauncher.json"
APP_ID = "io.github.SomeoneIsWorking.lf2-port"
UPDATE_INFORMATION = (
    "gh-releases-zsync|SomeoneIsWorking|lf2-port|latest|"
    "LF2-Port*x86_64.AppImage.zsync"
)
UPDATER_RELATIVE_PATH = Path("usr/libexec/lf2/AppImageUpdate-x86_64.AppImage")


def refuse(message: str) -> None:
    raise SystemExit(f"appimage: {message}")


def require_host_tools(*, packaging: bool = True) -> None:
    missing = [name for name in ("file", "zsyncmake") if shutil.which(name) is None]
    if not packaging:
        missing = [name for name in missing if name == "file"]
    if missing:
        refuse(
            "missing required host tool(s): " + ", ".join(missing) + "\n"
            "  Ubuntu/Debian: sudo apt install file zsync\n"
            "  Fedora: sudo dnf install file zsync"
        )


def scoped_clean(path: Path) -> None:
    resolved = path.resolve()
    build = (ROOT / "build").resolve()
    if resolved == build or build not in resolved.parents:
        refuse(f"refusing to clean non-scoped path {resolved}; expected a child of {build}")
    if resolved.exists():
        shutil.rmtree(resolved)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def verify_no_game_content(appdir: Path) -> None:
    forbidden_paths = {
        "lf2_v2.0a.exe",
        "data/data.txt",
    }
    forbidden_directories = {"game", "data", "sprite", "bg", "music", "sound"}
    failures: list[str] = []
    scanned = 0
    for path in sorted(appdir.rglob("*")):
        if not path.is_file() or path.is_symlink():
            continue
        scanned += 1
        relative = path.relative_to(appdir).as_posix()
        lowered = relative.lower()
        parts = {part.lower() for part in path.relative_to(appdir).parts}
        if any(lowered.endswith(candidate) for candidate in forbidden_paths):
            failures.append(f"forbidden game-derived path: {relative}")
        if parts & forbidden_directories:
            failures.append(f"forbidden game-data directory: {relative}")
        with path.open("rb") as source:
            if source.read(2) == b"MZ":
                failures.append(f"Windows executable/game payload: {relative}")
    if failures:
        refuse("AppDir contains material that may not ship:\n  " + "\n  ".join(failures))
    if scanned == 0:
        refuse(f"AppDir verification scanned 0 files in {appdir}")
    print(f"appimage: content gate scanned {scanned} files; no original game payloads found")


def verify_install_tree(appdir: Path) -> None:
    required = (
        appdir / "usr/bin/lf2",
        appdir / f"usr/share/applications/{APP_ID}.desktop",
        appdir / f"usr/share/icons/hicolor/scalable/apps/{APP_ID}.svg",
        appdir / f"usr/share/metainfo/{APP_ID}.appdata.xml",
    )
    missing = [str(path.relative_to(appdir)) for path in required if not path.is_file()]
    if missing:
        refuse("CMake install tree is missing: " + ", ".join(missing))
    if not (appdir / "usr/bin/stages").is_dir():
        refuse("CMake install tree is missing the port-owned stages/ resource directory")
    verify_no_game_content(appdir)


def stage(build_dir: Path, appdir: Path) -> None:
    if not (build_dir / "lf2").is_file():
        refuse(f"{build_dir}/lf2 is missing; build the release target first")
    scoped_clean(appdir)
    appdir.mkdir(parents=True)
    environment = dict(os.environ)
    environment["DESTDIR"] = str(appdir)
    subprocess.run(
        ["cmake", "--install", str(build_dir), "--prefix", "/usr"],
        cwd=ROOT,
        env=environment,
        check=True,
    )
    write_licences(build_dir, appdir / "usr/share/doc/lf2-port/licenses")
    verify_install_tree(appdir)


def verified_tool(path: Path, expected: str, name: str) -> Path:
    if not path.is_file():
        refuse(f"{name} is missing: {path}")
    measured = sha256(path)
    if measured != expected:
        refuse(
            f"{name} SHA256 is {measured}, expected {expected}; "
            "the release toolchain is pinned and will not run unverified code"
        )
    path.chmod(path.stat().st_mode | 0o111)
    return path.resolve()


def bundle_updater(appdir: Path, source: Path) -> Path:
    source = verified_tool(source, APPIMAGE_UPDATE_SHA256, "AppImageUpdate")
    destination = appdir / UPDATER_RELATIVE_PATH
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)
    destination.chmod(destination.stat().st_mode | 0o111)
    return destination


def sidecar_path(appimage: Path) -> Path:
    return appimage.with_name(appimage.name + ".zsync")


def verify_update_payload(root: Path) -> None:
    updater = root / UPDATER_RELATIVE_PATH
    if not updater.is_file() or not os.access(updater, os.X_OK):
        refuse(f"packaged AppImage updater is missing or not executable: {updater}")


def fetch_tool(path: Path, url: str, expected: str, name: str) -> None:
    if path.is_file() and sha256(path) == expected:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_suffix(path.suffix + ".download")
    partial.unlink(missing_ok=True)
    print(f"appimage: downloading pinned {name} -> {path}")
    try:
        urllib.request.urlretrieve(url, partial)
    except OSError as error:
        partial.unlink(missing_ok=True)
        refuse(f"could not download {name} from {url}: {error}")
    measured = sha256(partial)
    if measured != expected:
        partial.unlink(missing_ok=True)
        refuse(f"downloaded {name} SHA256 is {measured}, expected {expected}")
    partial.replace(path)


def glibc_needed(path: Path) -> tuple[int, int] | None:
    """The newest GLIBC_x.y version an ELF file needs, or None for a file that is not ELF."""
    with path.open("rb") as source:
        if source.read(4) != b"\x7fELF":
            return None
    listing = subprocess.run(["readelf", "-V", "--wide", str(path)], check=True, capture_output=True,
                             text=True).stdout
    versions = [(int(major), int(minor)) for major, minor in re.findall(r"Name: GLIBC_(\d+)\.(\d+)", listing)]
    return max(versions, default=(0, 0))


def verify_glibc_floor(appdir: Path) -> None:
    newest = (0, 0)
    failures: list[str] = []
    for path in sorted(appdir.rglob("*")):
        if not path.is_file() or path.is_symlink():
            continue
        needed = glibc_needed(path)
        if needed is None:
            continue
        newest = max(newest, needed)
        if needed > GLIBC_FLOOR:
            failures.append(f"{path.relative_to(appdir)} needs GLIBC_{needed[0]}.{needed[1]}")
    if failures:
        refuse(f"bundled code needs a glibc newer than {GLIBC_FLOOR[0]}.{GLIBC_FLOOR[1]}; build it in "
               "the Ubuntu 22.04 image (tools/build/appimage_container.py):\n  " + "\n  ".join(failures))
    print(f"appimage: every bundled ELF runs on glibc {GLIBC_FLOOR[0]}.{GLIBC_FLOOR[1]} "
          f"(newest needed: {newest[0]}.{newest[1]})")


def patchelf_binary(archive: Path) -> Path:
    archive = verified_tool(archive, PATCHELF_SHA256, "patchelf archive")
    destination = archive.with_name("patchelf-0.19.1")
    with tarfile.open(archive) as bundle:
        bundle.extract(bundle.getmember("./bin/patchelf"), destination, filter="data")
    binary = destination / "bin" / "patchelf"
    binary.chmod(0o755)
    return binary


def verify_artifact(appimage: Path, extraction_root: Path) -> None:
    scoped_clean(extraction_root)
    extraction_root.mkdir(parents=True)
    environment = dict(os.environ)
    environment["APPIMAGE_EXTRACT_AND_RUN"] = "1"
    subprocess.run(
        [str(appimage.resolve()), "--appimage-extract"],
        cwd=extraction_root,
        env=environment,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    extracted = extraction_root / "squashfs-root"
    if not extracted.is_dir():
        refuse(f"{appimage} did not extract a squashfs-root for final artifact verification")
    verify_no_game_content(extracted)
    verify_glibc_floor(extracted)
    verify_update_payload(extracted)
    if (extracted / LAUNCHER_MANIFEST.name).read_bytes() != LAUNCHER_MANIFEST.read_bytes():
        refuse(f"the AppImage does not carry {LAUNCHER_MANIFEST.name}")


def build_appimage(appdir: Path, linuxdeploy: Path, appimagetool: Path, runtime: Path,
                   updater: Path, patchelf: Path, output: Path, version: str,
                   extraction_root: Path) -> None:
    if platform.system() != "Linux":
        refuse("AppImage packaging is supported only on Linux")
    if platform.machine() not in {"x86_64", "AMD64"}:
        refuse(f"the AppImage release builder currently supports x86_64, not {platform.machine()}")
    linuxdeploy = verified_tool(linuxdeploy, LINUXDEPLOY_SHA256, "linuxdeploy")
    appimagetool = verified_tool(appimagetool, APPIMAGETOOL_SHA256, "appimagetool")
    runtime = verified_tool(runtime, APPIMAGE_RUNTIME_SHA256, "AppImage runtime")
    bundle_updater(appdir, updater)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        output.unlink()
    sidecar = sidecar_path(output)
    if sidecar.exists():
        sidecar.unlink()

    environment = dict(os.environ)
    environment.update(
        {
            "APPIMAGE_EXTRACT_AND_RUN": "1",
            "ARCH": "x86_64",
            "VERSION": version,
            "PATCHELF": str(patchelf_binary(patchelf)),
        }
    )
    subprocess.run(
        [
            str(linuxdeploy),
            "--appdir",
            str(appdir.resolve()),
            "--desktop-file",
            str(appdir / f"usr/share/applications/{APP_ID}.desktop"),
            "--icon-file",
            str(appdir / f"usr/share/icons/hicolor/scalable/apps/{APP_ID}.svg"),
        ],
        cwd=output.parent,
        env=environment,
        check=True,
    )
    shutil.copy2(LAUNCHER_MANIFEST, appdir / LAUNCHER_MANIFEST.name)
    verify_no_game_content(appdir)
    verify_glibc_floor(appdir)
    subprocess.run(
        [str(appimagetool), "--runtime-file", str(runtime), "-u", UPDATE_INFORMATION,
         str(appdir.resolve()), str(output.resolve())],
        cwd=output.parent,
        env=environment,
        check=True,
    )
    if not output.is_file():
        refuse(f"appimagetool reported success but did not create {output}")
    if not sidecar.is_file() or sidecar.stat().st_size == 0:
        refuse(f"appimagetool did not create the required update sidecar {sidecar}")
    verify_artifact(output, extraction_root)
    print(
        f"appimage: wrote {output} ({output.stat().st_size} bytes)\n"
        f"appimage: wrote {sidecar} ({sidecar.stat().st_size} bytes)"
    )


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD)
    parser.add_argument("--work-dir", type=Path, default=DEFAULT_WORK)
    parser.add_argument("--linuxdeploy", type=Path,
                        default=ROOT / "build/tools/linuxdeploy-x86_64.AppImage")
    parser.add_argument("--appimagetool", type=Path,
                        default=ROOT / "build/tools/appimagetool-x86_64.AppImage")
    parser.add_argument("--runtime", type=Path,
                        default=ROOT / "build/tools/runtime-x86_64")
    parser.add_argument("--updater", type=Path,
                        default=ROOT / "build/tools/AppImageUpdate-x86_64.AppImage")
    parser.add_argument("--patchelf", type=Path,
                        default=ROOT / "build/tools/patchelf-0.19.1-x86_64.tar.gz")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "build/release/LF2-Port-x86_64.AppImage")
    parser.add_argument("--version", default="dev")
    parser.add_argument("--fetch-tools", action="store_true")
    parser.add_argument("--stage-only", action="store_true")
    args = parser.parse_args()

    require_host_tools(packaging=not args.stage_only)
    appdir = args.work_dir.resolve() / "LF2.AppDir"
    stage(args.build_dir.resolve(), appdir)
    if not args.stage_only:
        if args.fetch_tools:
            fetch_tool(args.linuxdeploy.resolve(), LINUXDEPLOY_URL, LINUXDEPLOY_SHA256, "linuxdeploy")
            fetch_tool(args.appimagetool.resolve(), APPIMAGETOOL_URL, APPIMAGETOOL_SHA256, "appimagetool")
            fetch_tool(args.runtime.resolve(), APPIMAGE_RUNTIME_URL, APPIMAGE_RUNTIME_SHA256, "AppImage runtime")
            fetch_tool(args.updater.resolve(), APPIMAGE_UPDATE_URL, APPIMAGE_UPDATE_SHA256, "AppImageUpdate")
            fetch_tool(args.patchelf.resolve(), PATCHELF_URL, PATCHELF_SHA256, "patchelf")
        build_appimage(appdir, args.linuxdeploy.resolve(), args.appimagetool.resolve(),
                       args.runtime.resolve(), args.updater.resolve(), args.patchelf.resolve(),
                       args.output.resolve(), args.version,
                       args.work_dir.resolve() / "extracted-artifact")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

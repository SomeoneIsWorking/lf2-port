"""The libraries LF2 takes from the pinned shared/target-platform, and the licences a package owes for them.

Windows and macOS take every library from it, linked statically, so a package runs on the oldest system it names.
Linux takes only FFmpeg, which decodes the game's music.
"""

from __future__ import annotations

import os
import shutil
import subprocess
from pathlib import Path

from source_dependencies import DependencyError, resolve_target_platform

ROOT = Path(__file__).resolve().parents[2]
LIBRARIES = {
    "windows": ("zlib", "SDL3", "SDL3_image", "freetype", "SDL3_ttf", "openssl", "bzip2", "ffmpeg"),
    "macos": ("SDL3", "SDL3_image", "freetype", "SDL3_ttf", "openssl", "ffmpeg"),
    "linux": ("ffmpeg",),
}
PREFIX_DEFINITION = "-DCMAKE_PREFIX_PATH="
NOTICE = """Licences of the software inside the port

The port itself is under the MIT licence. Each file here is the licence of one library the program holds.

FFmpeg decodes the music. It is used under the GNU Lesser General Public License, version 2.1 or later, and is
linked into the program. Its unmodified source is release n7.1.1:
    https://github.com/FFmpeg/FFmpeg/archive/refs/tags/n7.1.1.tar.gz
The options it is built with are in https://github.com/SomeoneIsWorking/target-platform, and the port's own
source is https://github.com/SomeoneIsWorking/lf2-port, so you can change FFmpeg and build the program again
with the tools in tools/build.
"""


def target_platform(*arguments: str, **environment: str) -> str:
    """Run the pinned target-platform and return what it printed."""
    try:
        checkout = resolve_target_platform(ROOT)
    except DependencyError as error:
        raise SystemExit(f"dependencies: {error}") from error
    uv = shutil.which("uv")
    if uv is None:
        raise SystemExit("uv is required for the pinned libraries")
    # Its own environment, not the one this tool runs in.
    outer = {name: value for name, value in os.environ.items() if name not in ("VIRTUAL_ENV", "UV_PROJECT_ENVIRONMENT")}
    result = subprocess.run([uv, "run", "--frozen", "python", "-m", "target_platform", *arguments], text=True,
                            stdout=subprocess.PIPE, check=False, cwd=checkout, env={**outer, **environment})
    if result.returncode:
        raise SystemExit(f"target-platform {arguments[0]} failed")
    return result.stdout


def provision(platform: str, jobs: int) -> tuple[list[str], Path]:
    """The CMake definitions `platform` builds with and the libraries' prefix, built first when missing."""
    libraries = [argument for library in LIBRARIES[platform] for argument in ("--library", library)]
    definitions = target_platform("provision", platform, *libraries,
                                  CMAKE_BUILD_PARALLEL_LEVEL=str(jobs)).splitlines()
    for definition in definitions:
        if definition.startswith(PREFIX_DEFINITION):
            return definitions, Path(definition.removeprefix(PREFIX_DEFINITION))
    raise SystemExit("target-platform named no library prefix")


def cached(build: Path, name: str) -> str:
    """A value the configured tree holds."""
    for line in (build / "CMakeCache.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith(f"{name}:"):
            return line.partition("=")[2]
    raise SystemExit(f"{build} was configured without {name}")


def write_licences(build: Path, folder: Path, newline: str = "\n") -> None:
    """The notice and the licence of every library linked into the program of `build`."""
    prefix = Path(cached(build, "LF2_FFMPEG_ROOT"))
    root = prefix / "share" / "licenses"
    folder.mkdir(parents=True)
    (folder / "README.txt").write_text(NOTICE, encoding="utf-8", newline=newline)
    for path in sorted(root.rglob("*")):
        if path.is_file():
            name = "-".join(path.relative_to(root).parts)
            shutil.copyfile(path, folder / (name if path.suffix == ".txt" else f"{name}.txt"))
    if not list(folder.glob("ffmpeg*")):
        raise SystemExit(f"{prefix} holds no FFmpeg licence")
    shutil.copyfile(ROOT / "third_party" / "RmlUi" / "LICENSE.txt", folder / "RmlUi-LICENSE.txt")
    shutil.copyfile(ROOT / "third_party" / "self-update" / "third_party" / "monocypher" / "LICENCE.md",
                    folder / "Monocypher-LICENSE.txt")
    for path in sorted((ROOT / "assets" / "fonts").glob("*LICENSE*")):
        shutil.copyfile(path, folder / f"font-{path.stem}.txt")

#!/usr/bin/env python3
"""Update a finished package to another one, the way a player does from the port's menu.

    tools/update_check.py linux --old 1.0.0=OLD.AppImage --new 1.1.0=NEW.AppImage --keys FOLDER
    tools/update_check.py windows --old 0.7.0=LF2-Port-windows-x86_64.zip --live 0.7.1

It installs the older package in a folder of its own, opens Updates with a controller, chooses Update, and waits
for the newer version to run in its place, find itself the newest and close. With --new the release comes from this
computer, signed with the test key `working` of FOLDER (third_party/self-update/tools/local_release.py makes it);
both packages must be built with --release and that --test-key. With --live it is the public release. The Windows
package runs under Wine as a user whose name is outside the Western code page. Pictures and logs stay in
scratch/update-check.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "build"))
from product_version import version_argument  # noqa: E402
from windows import PROGRAM, wine_environment  # noqa: E402

LOCAL_RELEASE = ROOT / "third_party" / "self-update" / "tools" / "local_release.py"
REPOSITORY = "SomeoneIsWorking/lf2-port"
PRODUCT = "LF2-Port"
PLATFORMS = {"linux": "linux-x86_64", "windows": "windows-x86_64"}
NOTES = """**A version to try the updater with.**

- The port can now update itself: Updates, in its menu.
- The previous version is kept until the new one has started.

| System | File |
"""
# The page is open when the first picture is taken; the quiet check has long been answered.
PAD = ("start@modemenu+60", *(f"down@modemenu+{at}" for at in (100, 130, 160, 190)), "south@modemenu+230",
       "south@modemenu+420")
PICTURES = "@modemenu+215,@modemenu+400,@modemenu+520"
FRAMES = 6000
SECONDS = 420


def refuse(message: str) -> None:
    raise SystemExit(f"update_check: {message}")


def wait_for_github() -> None:
    """GitHub answers 60 requests an hour from one network; the port says so and stops, which is no fault of it."""
    while True:
        with urllib.request.urlopen("https://api.github.com/rate_limit", timeout=30) as answer:
            limit = json.load(answer)["resources"]["core"]
        if limit["remaining"] >= 10:
            return
        seconds = max(5, int(limit["reset"] - time.time()) + 5)
        print(f"update_check: GitHub answers this network again in {seconds} s", flush=True)
        time.sleep(seconds)


def named_package(text: str) -> tuple[str, Path]:
    version, _, file = text.partition("=")
    if not Path(file).is_file():
        raise argparse.ArgumentTypeError(f"VERSION=FILE, and {file or 'the file'} has to exist")
    return version_argument(version), Path(file).resolve()


def install(system: str, package: Path, folder: Path) -> Path:
    """The program a player would start."""
    folder.mkdir()
    if system == "linux":
        program = folder / "LF2 Port.AppImage"
        shutil.copyfile(package, program)
        program.chmod(0o750)
        return program
    with zipfile.ZipFile(package) as archive:
        archive.extractall(folder)
    return folder / PROGRAM


def environment(system: str, folder: Path, api: str) -> dict[str, str]:
    kept = {name: value for name, value in os.environ.items()
            if not name.startswith(("LF2_", "XDG_", "RECOMPLAUNCHER")) and name not in ("APPIMAGE", "APPDIR")}
    if system == "windows":
        kept["USER"] = "Łukasz"
        kept = {**kept, **{name: value for name, value in wine_environment(folder).items()
                           if name in ("HOME", "WINEPREFIX", "WINEDEBUG", "WINEDLLOVERRIDES")}}
    else:
        (folder / "home").mkdir()
        kept |= {"HOME": str(folder / "home"), "SDL_VIDEODRIVER": "offscreen"}
    drive = "Z:" if system == "windows" else ""
    kept |= {"SDL_AUDIODRIVER": "dummy", "LF2_VIRTUAL_PAD": ",".join(PAD), "LF2_RMLUI_DEBUG": "1",
             "LF2_WINDOW": "hidden",
             "LF2_WINDOW_SIZE": "1280x720", "LF2_FRAME_DUMP": PICTURES, "LF2_DUMP_DIR": f"{drive}{folder / 'pictures'}",
             "LF2_LOG_FILE": f"{drive}{folder / 'game.log'}", "LF2_QUIT_AFTER": str(FRAMES)}
    return kept | ({"LF2_UPDATE_API": api} if api else {})


def lines(log: Path, mark: str) -> list[str]:
    """What followed `mark` in each line that has it."""
    if not log.is_file():
        return []
    text = log.read_text(encoding="utf-8", errors="replace")
    return [line.split(mark, 1)[1].strip() for line in text.splitlines() if mark in line]


def versions(log: Path) -> list[str]:
    return [line.split(",")[0] for line in lines(log, "Little Fighter 2 port ")]


def play(folder: Path, command: list[str], game: Path, old: str, new: str, variables: dict[str, str]) -> None:
    log = folder / "game.log"
    pictures = folder / "pictures"
    pictures.mkdir()
    with (folder / "output.log").open("w") as output:
        started = subprocess.Popen(command, cwd=game, env=variables, stdout=output, stderr=output)
    deadline = time.monotonic() + SECONDS
    kept = False
    while time.monotonic() < deadline:
        seen = versions(log)
        if seen == [old, new] and not kept:
            pictures.rename(folder / f"pictures-{old}")
            pictures.mkdir()
            kept = True
        if kept and any(f"Version {new} is the newest" in line for line in lines(log, "rmlui updates: ")):
            return
        if not kept and started.poll() is not None and seen != [old, new]:
            time.sleep(5)
            if versions(log) != [old, new]:
                refuse(f"the older version ended with {started.returncode}, and no newer one started; see {log}")
        time.sleep(0.2)
    refuse(f"{new} did not run within {SECONDS} s: versions {versions(log)}, "
           f"menu {lines(log, 'rmlui updates: ')[-3:]}; see {log}")


def same_files(system: str, package: Path, program: Path) -> bool:
    if system == "linux":
        return program.read_bytes() == package.read_bytes()
    with zipfile.ZipFile(package) as archive:
        return all((program.parent / name).read_bytes() == archive.read(name) for name in archive.namelist())


def left_over(program: Path) -> list[str]:
    """What the updater keeps while the new version has not proven itself."""
    return [str(path) for name in ("previous", "record.json") for path in program.parent.glob(f".*/{name}")]


def end(system: str, folder: Path, variables: dict[str, str]) -> None:
    """The games of this run, which are in a Wine folder or a process group of their own."""
    if system == "windows":
        subprocess.run(["wineserver", "-k"], env=variables, check=False)
        return
    marked = f"HOME={folder / 'home'}".encode()
    for process in Path("/proc").iterdir():
        try:
            if process.name.isdigit() and marked in (process / "environ").read_bytes().split(b"\0"):
                os.kill(int(process.name), 15)
        except OSError:
            continue


def check(system: str, old: tuple[str, Path], new: str, new_package: Path | None, api: str, game: Path) -> None:
    folder = ROOT / "scratch" / "update-check" / system
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    program = install(system, old[1], folder / "Spiele ż")
    variables = environment(system, folder, api)
    executable = str(game / "lf2.exe")
    command = ["wine", str(program), f"Z:{executable}"] if system == "windows" else [str(program), executable]
    try:
        play(folder, command, game, old[0], new, variables)
        time.sleep(3)
        if left := left_over(program):
            refuse("the update was not finished: " + ", ".join(left))
    finally:
        end(system, folder, variables)
    if new_package is not None and not same_files(system, new_package, program):
        refuse(f"{program} is not the newer package's")
    if system == "linux" and program.stat().st_mode & 0o777 != 0o750:
        refuse("the file's mode changed")
    print(f"update_check: the {system} package replaced its {old[0]} with {new} and started it")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("system", choices=tuple(PLATFORMS))
    parser.add_argument("--old", type=named_package, required=True, metavar="VERSION=PACKAGE")
    parser.add_argument("--new", type=named_package, metavar="VERSION=PACKAGE")
    parser.add_argument("--keys", type=Path, help="the folder with the test key both packages take")
    parser.add_argument("--live", type=version_argument, metavar="VERSION")
    parser.add_argument("--game", type=Path, default=ROOT / "game")
    options = parser.parse_args()
    game = options.game.resolve()
    if not (game / "lf2.exe").is_file():
        parser.error(f"no game files at {game}")
    if options.live:
        wait_for_github()
        check(options.system, options.old, options.live, None, "", game)
        return 0
    if options.new is None or options.keys is None:
        parser.error("either --live, or --new with --keys")
    notes = options.keys / "notes.md"
    notes.write_text(NOTES, encoding="utf-8")
    version, package = options.new
    asset = "LF2-Port-x86_64.AppImage" if options.system == "linux" else "LF2-Port-windows-x86_64.zip"
    if package.name != asset:
        parser.error(f"the newer package is served by its name, which has to be {asset}")
    server = subprocess.Popen([sys.executable, str(LOCAL_RELEASE), "serve", str(options.keys), "--key", "working",
                               "--repository", REPOSITORY, "--product", PRODUCT, "--version", version,
                               "--notes", str(notes), f"{PLATFORMS[options.system]}={package}"],
                              stdout=subprocess.PIPE, text=True)
    try:
        assert server.stdout is not None
        check(options.system, options.old, version, package, server.stdout.readline().strip(), game)
    finally:
        server.terminate()
        server.wait(timeout=10)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

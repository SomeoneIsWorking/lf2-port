#!/usr/bin/env python3
"""Film the trailer's shots (docs/plans/0156): the published game, played by scripted input.

    tools/trailer.py OUT [TAKE ...]     film every take, or these
    tools/trailer.py OUT --cut          make the trailers from the takes

OUT/pkg/squashfs-root is the published AppImage, unpacked. re-harness `film_sdl3.py` films it: the same
script gives the same film, so takes of one match with other settings show the same moment. The online
take is two copies playing each other, each in its own network namespace (routes/online_meeting_test.py),
which dump their own frames. `trailer_shots.json` says how re-harness `trailer_cut.py` puts them together.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass, field
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
SHARED = Path(os.environ.get("SHARED_DIR") or ROOT.parents[1] / "shared") / "re-harness" / "tools"
sys.path.insert(0, str(SHARED))
sys.path.insert(0, str(ROOT / "tools" / "routes"))
from film_sdl3 import film, grow, key, touch  # noqa: E402
import online_meeting_test as meeting  # noqa: E402

SHOTS = Path(__file__).with_name("trailer_shots.json")
SCREENS = {"modemenu": 1, "charselect": 24, "overlay": 946}
"""The game frame each screen of `fight` is first up at."""
SETUP = SCREENS["overlay"] + 4
"""The match is up this long after the press on Fight!, counted from the Fight panel."""
KEYS = {"south": "Z", "right": "Right", "up": "Up"}


def fight(at: int, *more: str) -> list[str]:
    """A VS match against six computer players. The game picks the arena by the frame Fight! is pressed on."""
    return ["south@modemenu+20", "south@charselect+58", "south@charselect+118", "south@charselect+178",
            *(f"right@charselect+{400 + i * 20}" for i in range(5)),
            *(f"south@charselect+{560 + i * 30}" for i in range(13)),
            "up@overlay+99", "up@overlay+159", f"south@overlay+{at}", *more]


def keyboard(pad: list[str]) -> str:
    """The same presses on the keyboard: touch buttons hide while a controller is connected."""
    lines = []
    for item in pad:
        button, when = item.split("@")
        screen, after = when.split("+")
        frame = 2 * (SCREENS[screen] + int(after))
        lines.append(key(frame, frame + 8, KEYS[button]))
    return "".join(lines)


def match_frame(at: int, frame: int) -> int:
    """The film's frame for a frame of the match; the game runs at 30 a second, the film at 60."""
    return 2 * (SETUP + at + frame)


@dataclass(frozen=True)
class Take:
    first: int
    last: int
    pad: list[str] = field(default_factory=list)
    environment: dict[str, str] = field(default_factory=dict)
    events: str = ""
    size: str = "1920x1080"
    alone: bool = False
    """In a network of its own, whose one address leads nowhere."""


CAMPUS, PALACE, VILLAGE = 290, 226, 223
MENU = ["start@match+60", "down@match+80", "down@match+95", "south@match+110"]


def in_match(at: int, first: int, last: int, *more: str, **rest: object) -> Take:
    return Take(match_frame(at, first), match_frame(at, last), fight(at, *more), **rest)  # type: ignore[arg-type]


W = match_frame(VILLAGE, 0)
T = match_frame(PALACE, 0)
TAKES = {
    "wide": in_match(VILLAGE, 60, 460, events=f"1 window 1440 1080\n"
                     + grow(W + 260, W + 320, (1440, 1080), (1920, 1080)) + grow(W + 440, W + 500, (1920, 1080), (1920, 810))),
    "touch": Take(match_frame(PALACE, 60), match_frame(PALACE, 420), events=keyboard(fight(PALACE)) + touch(T + 130, T + 230, 0.235, 0.73) + touch(T + 250, T + 262, 0.923, 0.741, 2)
                  + touch(T + 280, T + 292, 0.923, 0.741, 2) + touch(T + 310, T + 400, 0.235, 0.73)
                  + touch(T + 350, T + 362, 0.836, 0.874, 2) + touch(T + 374, T + 386, 0.923, 0.741, 2)
                  + touch(T + 420, T + 520, 0.068, 0.73) + touch(T + 540, T + 552, 0.923, 0.741, 2)),
    # Shown close up, so filmed at twice the size.
    **{name: in_match(CAMPUS, 100, 270, environment=changes, size="3840x2160")
       for name, changes in {"light-off": {"LF2_HD2D": "off"}, "light-on": {}}.items()},
    **{f"look-{name}": in_match(CAMPUS, 270, 460, environment={"LF2_SPRITE_PASSES": passes}, size="3840x2160")
       for name, passes in {"original": "", "smooth": "aa", "outlined": "nearest:2,aa,outline:1", "chunky": "nearest:1/2"}.items()},
    "controls": in_match(CAMPUS, 100, 460, *MENU, "down@match+125", "down@match+140", "down@match+155", "south@match+170",
                         *(f"down@match+{195 + i * 14}" for i in range(4)), "right@match+260", "south@match+280",
                         "north@match+310", "down@match+340"),
    "code": Take(1100, 1500, ["start@modemenu+40", "up@modemenu+60", "up@modemenu+80", "south@modemenu+100",
                          "south@modemenu+180", "down@modemenu+230", "south@modemenu+640"], alone=True),
    "title": Take(0, 120),
}


def clean_environment() -> dict[str, str]:
    return {name: value for name, value in os.environ.items() if not name.startswith(("LF2_", "RECOMPLAUNCHER"))}


def program(out: Path) -> Path:
    return out / "pkg/squashfs-root/usr/bin/lf2"


def game_copy(out: Path) -> Path:
    """The player's game without its music, which the trailer lays over the shots itself."""
    copy = out / "data/game"
    if not copy.is_dir():
        shutil.copytree(ROOT / "game", copy, ignore=shutil.ignore_patterns("*.wma", "scratch"))
    return copy


def film_take(name: str, take: Take, out: Path) -> None:
    game_copy(out)
    settings, events = out / f"{name}.cfg", out / f"{name}.events"
    settings.write_text("# LF2 port settings\n")
    events.write_text(take.events)
    environment = clean_environment() | take.environment | {
        "RECOMPLAUNCHER": "1", "RECOMPLAUNCHER_DATA": str(out / "data"), "LF2_CONFIG": str(settings), "LF2_MODE": "vs",
        "LF2_WALL_EPOCH": "1700000000"}  # the fight follows the calendar; takes shown side by side need the same one
    if take.pad:
        environment["LF2_VIRTUAL_PAD"] = ",".join(take.pad)
    command = [str(program(out))]
    if take.alone:
        network = "ip link set lo up; ip link add lan0 type dummy; ip addr add 10.88.0.1/24 dev lan0; ip link set lan0 up; "
        command = ["unshare", "--user", "--map-root-user", "--net", "sh", "-c", network + 'exec "$0"', *command]
    film(out / f"{name}.mov", take.first, take.last, take.size, events if take.events else None, command, "finger" in take.events,
         environment=environment, keep_log=out / f"{name}.log")
    print(f"trailer: {name}: film frames {take.first} to {take.last}", flush=True)


ONLINE_FRAMES = range(60, 300)


def film_online(out: Path) -> None:
    """Both screens of one online match, player 1's and player 2's, each as its own copy drew it."""
    if not meeting.in_user_namespace():
        subprocess.run(["unshare", "--user", "--map-current-user", "--keep-caps", "--", sys.executable, __file__, str(out),
                        "online"], check=True)
        return
    meeting.NETEM = "delay 20ms"
    host, friend = meeting.Machine(), meeting.Machine()
    running: list[subprocess.Popen[bytes]] = []
    fighting = ("right", "right", "south", "west", "right", "south", "left", "south", "south")
    against = ["south@online+60", *(f"south@charselect+{frame}" for frame in (58, 118, 178)),
               *(f"right@charselect+{400 + i * 20}" for i in range(4)), *(f"south@charselect+{560 + i * 30}" for i in range(9)),
               "up@overlay+99", "up@overlay+159", "south@overlay+219"]
    pads = {"host": meeting.HOST_MENU + against + meeting.pad_script(fighting, "match", 60, 12, 40).split(","),
            "friend": meeting.FRIEND_MENU + meeting.FRIEND_MATCH + meeting.pad_script(fighting[::-1], "match", 66, 12, 40).split(",")}
    game = game_copy(out)
    folders = {"host": game, "friend": meeting.friends_copy(game, out / "friend-game")}
    address = meeting.HOST_ADDRESS.split("/")[0]
    try:
        meeting.wire(host, friend)
        running.append(meeting.start_server(host, ROOT / "build/agent", out, "lucent_lobby_server", "--port",
                                            str(meeting.LOBBY_PORT)))
        for name, machine in (("host", host), ("friend", friend)):
            frames = out / f"online-{name}"
            shutil.rmtree(frames, ignore_errors=True)
            frames.mkdir()
            (out / f"{name}-home").mkdir(exist_ok=True)
            settings = out / f"online-{name}.cfg"
            settings.write_text(f"lobby_server http://{address}:{meeting.LOBBY_PORT}\nnostr_lobbies off\n")
            environment = clean_environment() | {
                "SDL_AUDIODRIVER": "dummy", "LF2_WINDOW": "hidden", "LF2_WINDOW_SIZE": "956x662", "LF2_CONFIG": str(settings),
                "XDG_CONFIG_HOME": str(out / f"{name}-home"), "LF2_VIRTUAL_PAD": ",".join(pads[name]), "LF2_DUMP_DIR": str(frames),
                "LF2_FRAME_DUMP": ",".join(f"@match+{frame}" for frame in ONLINE_FRAMES)}
            log = out / f"online-{name}.log"
            running.append(machine.start([str(program(out)), "lf2.exe"], folders[name], environment, log))
            if name == "host":
                wait_for(lambda log=log: meeting.INVITE in meeting.online_lines(log), "the host's invite")
        for name in ("host", "friend"):
            wait_for(lambda name=name: len(list((out / f"online-{name}").glob("*.ppm"))) >= len(ONLINE_FRAMES), f"{name}'s frames")
    finally:
        for process in reversed(running):
            meeting.stop(process)
        host.close()
        friend.close()
    for name in ("host", "friend"):
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-framerate", "30", "-pattern_type", "glob", "-i",
                        str(out / f"online-{name}" / "*.ppm"), "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-shortest",
                        "-r", "60", "-c:v", "libx264", "-crf", "8", "-pix_fmt", "yuv444p", "-c:a", "pcm_s16le",
                        str(out / f"online-{name}.mov")], check=True)
        shutil.rmtree(out / f"online-{name}")
    print("trailer: online: both screens", flush=True)


FONT = "Adwaita-Sans-Black"
CREDITS = (("#ffffff", 44, "Windows, Linux, macOS, Android"), ("#8fb0ff", 38, "github.com/SomeoneIsWorking/lf2-port"),
           ("#c8d4ff", 32, "Bring your own free copy of the game, from lf2.net"),
           ("#c8d4ff", 32, "Little Fighter 2 is by Marti Wong and Starsky Wong"))


def cards(out: Path) -> None:
    """The end card in both shapes: the face and the name of the game's own title screen, on its blue."""
    title = out / "title.png"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(out / "title.mov"), "-vf", "select=eq(n\\,100)",
                    "-frames:v", "1", str(title)], check=True)
    blue = subprocess.run(["magick", str(title), "-format", "%[pixel:p{1800,500}]", "info:"], check=True, capture_output=True,
                          text=True).stdout
    for shape, size, middle, name_top, lines in (
        ("landscape", (1920, 1080), 1240, 220, 560),
        ("portrait", (1080, 1920), 540, 1080, 1420)):
        # The face runs out into the blue to its right, and below it where the card goes on.
        wide, high = (575, 1080) if shape == "landscape" else (805, 1064)
        clear = blue.replace("srgb(", "srgba(").replace(")", ",0)")
        command = ["magick", "-size", f"{size[0]}x{size[1]}", f"xc:{blue}", "(", str(title), "-crop", f"575x{high * 575 // wide}+0+0",
                   "+repage", "-resize", f"{wide}x{high}!", ")", "-geometry", "+0+0", "-composite",
                   "(", "-size", f"{high}x260", f"gradient:{blue}-{clear}", "-rotate", "90", ")", "-geometry", f"+{wide - 259}+0", "-composite"]
        if shape == "portrait":
            command += ["(", "-size", f"{wide}x260", f"gradient:{clear}-{blue}", ")", "-geometry", f"+0+{high - 259}", "-composite"]
        command += [
                   # The name alone: white where the title is bright, clear elsewhere.
                   "(", str(title), "-crop", "890x175+560+175", "+repage", "-colorspace", "gray", "-level", "45%,95%",
                   "-background", "white", "-alpha", "shape", "-resize", "960x", ")",
                   "-geometry", f"+{middle - 480}+{name_top}", "-composite", "-font", FONT, "-gravity", "north"]
        for i, (colour, points, text) in enumerate(CREDITS):
            command += ["-pointsize", str(points), "-fill", colour, "-annotate",
                        f"{middle - size[0] // 2:+d}+{lines + i * 84}", text]
        picture = out / f"card-{shape}.png"
        subprocess.run([*command, str(picture)], check=True)
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-loop", "1", "-framerate", "60", "-i", str(picture), "-f", "lavfi",
                        "-i", "anullsrc=r=48000:cl=stereo", "-t", "6", "-c:v", "libx264", "-crf", "10", "-pix_fmt", "yuv444p",
                        "-c:a", "pcm_s16le", str(out / f"card-{shape}.mov")], check=True)


def cut(out: Path) -> None:
    cards(out)
    spec = json.loads(SHOTS.read_text())
    spec["music"] = str(ROOT / "game/bgm" / spec["music"])
    for shot in spec["shots"]:
        for part in (shot, shot.get("wipe", {}), *shot.get("panels", [])):
            if "src" in part:
                part["src"] = str(out / part["src"])
    for shape in ("landscape", "portrait"):
        spec["card"][shape] = str(out / f"card-{shape}.mov")
    (out / "shots.json").write_text(json.dumps(spec, indent=1))
    subprocess.run([sys.executable, str(SHARED / "trailer_cut.py"), str(out / "shots.json"), str(out / "cut")], check=True)


def wait_for(ready, what: str) -> None:  # noqa: ANN001
    deadline = time.monotonic() + 300
    while not ready():
        if time.monotonic() > deadline:
            raise SystemExit(f"trailer: {what} never came")
        time.sleep(0.2)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path)
    parser.add_argument("takes", nargs="*", help="every take by default")
    parser.add_argument("--cut", action="store_true", help="make the trailers from the takes")
    options = parser.parse_args()
    out = options.out.resolve()
    if unknown := set(options.takes) - set(TAKES) - {"online"}:
        parser.error(f"no take called {', '.join(sorted(unknown))}")
    for name in options.takes or ([] if options.cut else [*TAKES, "online"]):
        if name == "online":
            film_online(out)
        else:
            film_take(name, TAKES[name], out)
    if options.cut:
        cut(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())

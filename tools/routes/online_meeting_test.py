#!/usr/bin/env python3
"""Two LF2s meet through the Online menu, directly or past a firewall.

Both players work the port menu with a pad. The host hosts a game and lists it; the friend finds
it in the open games, served by a lobby server on the lab, and joins it. The friend has its own copy of
the game with its own keys, names, window size and time zone. Both games go back to their start and
must agree on it; the host starts a VS match and the friend's pad claims player 2, then the
friend walks player 2 while the host walks player 1. Each logs player 2's position and a final
state hash every sixty frames: player 2 must move on both screens and the hashes agree on every
frame both reached.
Each is in its own network namespace joined by one cable that delays and drops packets, so late
inputs must rewind and resimulate frames. `--walled`: the host's firewall drops every datagram it did
not ask for, as a home router does, so the friend gets through only once a lab Nostr relay has carried
its reply to the host. `--windows host|friend|both` runs that player as the Windows program under Wine,
each with a Wine folder of its own, since Wine's sockets belong to the namespace its server started in.
The namespaces belong to a user namespace of this user's, so nothing needs root.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
from runtime_log import payload_line
from windows import DEFAULT_BUILD, PROGRAM, wine_environment


HOST_ADDRESS = "10.88.0.1/24"
FRIEND_ADDRESS = "10.88.0.2/24"
RELAY_PORT = 7447
INVITE = "the invite code is ready"
# A line that holds a code, which no log may: base32 after the port's prefix.
CODE = re.compile(r"\bLF[2R][0-9A-HJKMNP-TV-Z]{20,}", re.IGNORECASE)
FINAL = re.compile(r"^frame (\d+) final hash ([0-9a-f]{16}), (\d+) frames resimulated$")
# Final hashes both peers must log before the run counts as played: past the friend's last press.
REPORTS = 32
DEADLINE_S = 480
# The cable's impairment, both ways: inputs arrive frames late, so a changed one rewinds.
NETEM = "delay 60ms 20ms loss 10%"


def pad_script(buttons: tuple[str, ...], anchor: str, first: int, every: int, count: int) -> str:
    return ",".join(f"{buttons[i % len(buttons)]}@{anchor}+{first + i * every}" for i in range(count))


# The port menu: open it, up past Quit game to Play online, and open that page.
MENU = ["start@modemenu+40", "up@modemenu+60", "up@modemenu+80", "south@modemenu+100"]
# Host: Host a game, then down past Your code and Join by code to List my game, turned on.
HOST_MENU = MENU + ["south@modemenu+180", "down@modemenu+210", "down@modemenu+240",
                    "down@modemenu+270", "south@modemenu+300"]
# Friend: up from Host a game to Open games at the page's end, opened once the list has had time to
# arrive. It then opens on the first listed game, and the friend joins it.
OPEN_GAMES = MENU + ["up@modemenu+125", "south@modemenu+300"]
FRIEND_MENU = OPEN_GAMES + ["south@lobbies+230"]
# --held-listing: nothing is listed yet, so the page opens on Refresh, its only row; once the game is
# listed above it, down wraps to the game.
HELD_MENU = OPEN_GAMES + ["down@lobbies+30", "south@lobbies+230"]
# --leaving-game: a decoy is listed ahead of the host's game and leaves once the friend has
# focused a row. `other`: one down, to the host's game, which must keep focus as it moves up.
# `focused`: the decoy itself, whose row the host's game then takes. Either way the friend joins
# the host's game once the list has shrunk.
LEAVING_MENU = {
    "other": OPEN_GAMES + ["down@lobbies+60", "south@lobbyleft+60"],
    "focused": OPEN_GAMES + ["south@lobbyleft+60"],
}
# Once both play, the host starts a VS match as player 1: VS mode, its fighter and team, then the
# computer players, the stage and the start, as leave_match_test.py does for one player.
HOST_MATCH = ["south@online+60"] + [f"south@charselect+{t}" for t in (58, 118, 178, 238)] + \
    ["up@charselect+298", "up@charselect+358"] + [f"south@charselect+{t}" for t in (418, 618, 838)] + \
    ["up@overlay+99", "up@overlay+159", "south@overlay+219"]
# The friend's pad claims player 2 between the host's presses: join, fighter, team.
FRIEND_MATCH = [f"south@charselect+{t}" for t in (88, 148, 208)]
# --host-in-match: the host is in a match of its own when it hosts, from the menu opened over it, so
# going back to the start undoes a whole match load. Neither presses anything once both play.
HOST_IN_MATCH = ["south@modemenu+40"] + HOST_MATCH[1:] + \
    ["start@match+60", "up@match+80", "up@match+100", "south@match+120", "south@match+200",
     "down@match+230", "down@match+260", "down@match+290", "south@match+320"]
IDLE_REPORTS = 10
# In the match: the host walks player 1 up and down, the friend walks player 2 right, then left.
HOST_MOVES = pad_script(("up", "down"), "match", 60, 23, 40)
FRIEND_MOVES = pad_script(("right",), "match", 60, 7, 30) + "," + pad_script(("left",), "match", 300, 7, 15)
PADS = {"host": ",".join(HOST_MENU + HOST_MATCH) + "," + HOST_MOVES,
        "friend": ",".join(FRIEND_MENU + FRIEND_MATCH) + "," + FRIEND_MOVES}
# The friend's page as it opens and after the time its moves used to end, then as it joins, then
# player 2 running right while both fighters are in view.
FRAME_DUMP = "@modemenu+130,@modemenu+460,@lobbies+225,@match+90,@match+110,@match+130"
# --leaving-game: as the page opens, on the focused row with the decoy listed, after it left.
LEAVING_FRAME_DUMP = "@modemenu+130,@lobbies+240,@lobbyleft+30,@match+90,@match+110,@match+130"
# Player 2's fighter, as LF2_COOP_TRACK logs it.
TRACK = re.compile(r"^coop track: frame (\d+) entry 1 x=(-?\d+) y=-?\d+ z=(-?\d+)")
LOBBY_PORT = 8077
# The friend's data/control.txt: four players' keys, their names, then the options and network lines.
FRIEND_CONTROLS = """0 38 40 37 39 13 16 17 0 1 2 
0 104 98 100 102 101 96 107 0 1 3 
0 73 188 74 76 75 32 190 0 1 3 
0 87 88 65 68 83 9 192 0 1 3 
Ada Ben Cem Dora
0
1
Dora
<No email>
<No info>"""
MACHINES = {"host": {"LF2_WINDOW_SIZE": "640x360", "TZ": "Asia/Tokyo"},
            "friend": {"LF2_WINDOW_SIZE": "860x360", "TZ": "America/New_York"}}
# --held-listing and --leaving-game: the friend lists through held_lobby_proxy.py, which holds back
# the host's game, or lists the decoy, until the friend has dumped its second frame.
HELD_PORT = 8078
HELD_FRAMES = 2


def in_user_namespace() -> bool:
    return Path("/proc/self/uid_map").read_text().split()[:3] != ["0", "0", "4294967295"]


class Machine:
    """A network namespace held open by a `sleep`, entered through its /proc entry."""

    def __init__(self) -> None:
        self.holder = subprocess.Popen(["unshare", "--net", "sleep", "infinity"])
        own = os.readlink("/proc/self/ns/net")
        for _ in range(200):
            if os.readlink(f"/proc/{self.holder.pid}/ns/net") != own:
                break
            time.sleep(0.01)
        else:
            raise RuntimeError("the namespace never appeared")
        self.prefix = ["nsenter", f"--net=/proc/{self.holder.pid}/ns/net", "--"]
        self.ip("link set lo up")

    def ip(self, line: str) -> None:
        subprocess.run([*self.prefix, "ip", *line.split()], check=True)

    def start(self, command: list[str], cwd: Path, env: dict[str, str], log: Path) -> subprocess.Popen[bytes]:
        return subprocess.Popen([*self.prefix, *command], cwd=cwd, env=env, stdout=log.open("wb"),
                                stderr=subprocess.STDOUT)

    def close(self) -> None:
        self.holder.kill()
        self.holder.wait()


def wire(host: Machine, friend: Machine) -> None:
    host.ip(f"link add lab0 type veth peer name lab1 netns {friend.holder.pid}")
    host.ip(f"addr add {HOST_ADDRESS} dev lab0")
    friend.ip(f"addr add {FRIEND_ADDRESS} dev lab1")
    host.ip("link set lab0 up")
    friend.ip("link set lab1 up")
    for machine, device in ((host, "lab0"), (friend, "lab1")):
        subprocess.run([*machine.prefix, "tc", "qdisc", "add", "dev", device, "root", "netem", *NETEM.split()],
                       check=True)


def friends_copy(game: Path, copy: Path) -> Path:
    """The game as another player has it: the same files, other keys and names in data/control.txt."""
    (copy / "data").mkdir(parents=True, exist_ok=True)
    for source, target in ((game, copy), (game / "data", copy / "data")):
        for entry in source.iterdir():
            link = target / entry.name
            if entry.name.lower() == "lf2.exe":
                link.unlink(missing_ok=True)
                shutil.copyfile(entry, link)  # a link would lead the port back to the host's folder
            elif entry.name.lower() not in ("data", "control.txt") and not link.is_symlink():
                link.symlink_to(entry)
    (copy / "data" / "control.txt").write_text(FRIEND_CONTROLS, newline="\r\n")
    return copy


def wall(machine: Machine) -> None:
    """Drops UDP nobody on `machine` asked for, as a home router's NAT does."""
    rules = ("table inet wall { chain input { type filter hook input priority 0; policy accept; "
             "ct state established,related accept; meta l4proto udp drop; }; }")
    subprocess.run([*machine.prefix, "nft", "-f", "-"], input=rules, text=True, check=True)


def start_server(machine: Machine, build: Path, out: Path, name: str, *arguments: str) -> subprocess.Popen[bytes]:
    subprocess.run(["cmake", "--build", str(build), "--target", name], check=True, stdout=subprocess.DEVNULL)
    return machine.start([str(build / "third_party" / "lucent" / name), *arguments], out, os.environ.copy(),
                         out / f"{name}.log")


def tagged_lines(log: Path, tag: str) -> list[str]:
    if not log.is_file():
        return []
    return [payload_line(line) for line in log.read_text(errors="replace").splitlines()
            if f"] [{tag}] " in line or f"] [{tag}:" in line]


def online_lines(log: Path) -> list[str]:
    return tagged_lines(log, "online")


def final_hashes(log: Path) -> dict[int, tuple[str, int]]:
    hashes = {}
    for line in online_lines(log):
        match = FINAL.match(line)
        if match:
            hashes[int(match.group(1))] = (match.group(2), int(match.group(3)))
    return hashes


def player_two_x(log: Path) -> list[int]:
    xs = []
    for line in tagged_lines(log, "coop-debug"):
        match = TRACK.match(line)
        if match:
            xs.append(int(match.group(2)))
    return xs


def played(log: Path, reports: int) -> bool:
    return len(final_hashes(log)) >= reports


def windows_player(machine: Machine, folder: Path, env: dict[str, str]) -> dict[str, str]:
    """`env` for the Windows program on `machine`, its Wine set up in `folder`."""
    wine = {name: value for name, value in wine_environment(folder, machine.prefix).items()
            if name == "HOME" or name.startswith("WINE")}
    return {**env, **wine, **{name: f"Z:{env[name]}" for name in ("LF2_CONFIG", "LF2_DUMP_DIR")}}


def stop(process: subprocess.Popen[bytes]) -> None:
    if process.poll() is None:
        process.kill()
    process.wait()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--walled", action="store_true",
                        help="the host's firewall lets the friend in only by a reply a relay carries")
    parser.add_argument("--held-listing", action="store_true",
                        help="the host's game reaches the friend's list only after the friend's last move")
    parser.add_argument("--leaving-game", choices=sorted(LEAVING_MENU),
                        help="a decoy listed ahead of the host's game leaves while the friend is on a row")
    parser.add_argument("--host-in-match", action="store_true", help="the host hosts from a match of its own")
    parser.add_argument("--windows", choices=("host", "friend", "both"),
                        help="this player runs the Windows program under Wine")
    options = parser.parse_args()
    reports = IDLE_REPORTS if options.host_in_match else REPORTS
    if not in_user_namespace():
        os.execvp("unshare", ["unshare", "--user", "--map-current-user", "--keep-caps", "--",
                              sys.executable, *sys.argv])

    root = Path(__file__).resolve().parents[2]
    build = Path(os.environ.get("BUILD") or root / "build" / "clang").resolve()
    game = Path(os.environ.get("GAME") or root / "game").resolve()
    out = root / "scratch" / ("online-meeting-walled" if options.walled else "online-meeting")
    out.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.update(SDL_AUDIODRIVER="dummy", LF2_WINDOW="hidden", LF2_QUIT_AFTER="100000", LF2_COOP_TRACK="1")
    windows = {"both": ("host", "friend"), None: ()}.get(options.windows, (options.windows,))
    windows_program = Path(os.environ.get("WINDOWS_PROGRAM") or DEFAULT_BUILD / PROGRAM).resolve()
    commands = {name: ["wine", str(windows_program), "lf2.exe"] if name in windows else [str(build / "lf2"), "lf2.exe"]
                for name in ("host", "friend")}

    processes: list[subprocess.Popen[bytes]] = []
    helpers: list[subprocess.Popen[bytes]] = []
    # Each machine its own user data.
    homes = {name: out / f"{name}-home" for name in ("host", "friend")}
    host, friend = Machine(), Machine()
    machines = [host, friend]
    expected_path = "connected directly"
    try:
        wire(host, friend)
        lobby_address = HOST_ADDRESS.split("/")[0]
        relays = "nostr_lobbies off"
        if options.walled:
            wall(host)
            helpers.append(start_server(host, build, out, "lucent_nostr_relay", "--port", str(RELAY_PORT), "--lan"))
            relays = f"nostr_relays ws://{lobby_address}:{RELAY_PORT}"
        helpers.append(start_server(host, build, out, "lucent_lobby_server", "--port", str(LOBBY_PORT)))
        host_log, friend_log = out / "host.log", out / "friend.log"
        friend_log.unlink(missing_ok=True)
        friend_port = LOBBY_PORT
        if options.held_listing or options.leaving_game:
            helpers.append(host.start([sys.executable, str(Path(__file__).with_name("held_lobby_proxy.py")),
                                       "--port", str(HELD_PORT), "--upstream", f"http://{lobby_address}:{LOBBY_PORT}",
                                       "--log", str(friend_log), "--frames", str(HELD_FRAMES),
                                       "--decoy" if options.leaving_game else "--hold"],
                                      out, os.environ.copy(), out / "held.log"))
            friend_port = HELD_PORT
        for home in homes.values():
            home.mkdir(exist_ok=True)
        settings = {}

        def frames(name: str) -> dict[str, str]:
            """Each player's frames in <out>/<name>-frames, FRAMES=<LF2_FRAME_DUMP spec> or FRAME_DUMP."""
            (out / f"{name}-frames").mkdir(exist_ok=True)
            spec = LEAVING_FRAME_DUMP if options.leaving_game else FRAME_DUMP
            return {"LF2_FRAME_DUMP": os.environ.get("FRAMES", spec), "LF2_DUMP_DIR": str(out / f"{name}-frames")}

        for name in ("host", "friend"):
            settings[name] = out / f"{name}.cfg"
            port = friend_port if name == "friend" else LOBBY_PORT
            settings[name].write_text(f"lobby_server http://{lobby_address}:{port}\n{relays}\n")
        friend_pad = PADS["friend"]
        host_pad = PADS["host"]
        if options.host_in_match:
            host_pad, friend_pad = ",".join(HOST_IN_MATCH), ",".join(FRIEND_MENU)
        if options.leaving_game or options.held_listing:
            menu = LEAVING_MENU[options.leaving_game] if options.leaving_game else HELD_MENU
            friend_pad = ",".join(menu + FRIEND_MATCH) + "," + FRIEND_MOVES
        pads = {"host": host_pad, "friend": friend_pad}
        environments = {name: {**env, **frames(name), **MACHINES[name], "LF2_VIRTUAL_PAD": pads[name],
                               "LF2_CONFIG": str(settings[name]), "XDG_CONFIG_HOME": str(homes[name])}
                        for name in ("host", "friend")}
        for name, machine in (("host", host), ("friend", friend)):
            if name in windows:
                environments[name] = windows_player(machine, homes[name], environments[name])
        processes.append(host.start(commands["host"], game, environments["host"], host_log))
        deadline = time.monotonic() + DEADLINE_S
        while INVITE not in online_lines(host_log):
            if time.monotonic() >= deadline or processes[0].poll() is not None:
                print(f"  FAIL  the host made no invite code; see {host_log}")
                return 1
            time.sleep(0.2)
        print("  ok    the host made an invite code")
        processes.append(friend.start(commands["friend"], friends_copy(game, out / "friend-game"),
                                      environments["friend"], friend_log))
        while time.monotonic() < deadline and not (played(host_log, reports) and played(friend_log, reports)):
            if any(process.poll() is not None for process in processes):
                break
            time.sleep(0.2)
        asks = tagged_lines(friend_log, "lobby").count("asked a listed game for a seat")
        asked = asks == 1
        answered = "answered a player who asked for a seat" in tagged_lines(host_log, "lobby")
        joined = asked and answered and "joining the invite" in online_lines(friend_log)
        print(f"  {'ok  ' if joined else 'FAIL'}  the friend asked a listed game for a seat once ({asks}) "
              "and joined by its answer")
        carried = "punching toward the friend's reply" in tagged_lines(host_log, "p2p")
        print(f"  {'ok  ' if carried == options.walled else 'FAIL'}  a relay carried the friend's reply: {carried}")
        logged = [log.name for log in (host_log, friend_log) if CODE.search(log.read_text(errors="replace"))]
        print(f"  {'FAIL' if logged else 'ok  '}  no log holds a code {logged or ''}")
        passed = joined and carried == options.walled and not logged
        for name, log in (("host", host_log), ("friend", friend_log)):
            lines = online_lines(log)
            same = "the peer runs the same lf2.exe" in lines
            path = expected_path in tagged_lines(log, "p2p")
            desync = any(line.startswith("desync") for line in lines)
            print(f"  {'ok  ' if path else 'FAIL'}  {name}: {expected_path}")
            print(f"  {'ok  ' if same else 'FAIL'}  {name}: the peer runs the same lf2.exe")
            print(f"  {'ok  ' if not desync else 'FAIL'}  {name}: no desync")
            for line in lines:
                if line.startswith("connected"):
                    print(f"          {line}")
            passed = passed and same and path and not desync
        for name, log in () if options.host_in_match else (("host", host_log), ("friend", friend_log)):
            xs = player_two_x(log)
            moved = len(xs) >= 4 and max(xs) - min(xs) >= 40 and max(xs) > xs[0]
            print(f"  {'ok  ' if moved else 'FAIL'}  {name}: the friend's presses walked player 2"
                  f" (x {xs[0] if xs else '-'} to {max(xs) if xs else '-'} and back to {xs[-1] if xs else '-'},"
                  f" {len(xs)} samples)")
            passed = passed and moved
        host_hashes, friend_hashes = final_hashes(host_log), final_hashes(friend_log)
        common = sorted(set(host_hashes) & set(friend_hashes))
        agree = len(common) >= reports and all(host_hashes[f][0] == friend_hashes[f][0] for f in common)
        print(f"  {'ok  ' if agree else 'FAIL'}  both reached {len(common)} reports with equal final hashes")
        resimulated = {name: max((r for _, r in hashes.values()), default=0)
                       for name, hashes in (("host", host_hashes), ("friend", friend_hashes))}
        rewound = options.host_in_match or all(resimulated.values())
        print(f"  {'ok  ' if rewound else 'FAIL'}  frames resimulated: host {resimulated['host']},"
              f" friend {resimulated['friend']}")
        agree = agree and rewound
        for frame in common[:3] + common[-2:]:
            print(f"          frame {frame}: host {host_hashes[frame][0]} friend {friend_hashes[frame][0]}"
                  f" (resimulated {host_hashes[frame][1]}/{friend_hashes[frame][1]})")
        return 0 if passed and agree else 1
    finally:
        for process in processes:
            stop(process)
        for name in windows:
            subprocess.run(["wineserver", "-k"], env={**os.environ, "WINEPREFIX": str(homes[name] / "wine")},
                           check=False)
        for helper in helpers:
            helper.terminate()
            helper.wait()
        for machine in machines:
            machine.close()


if __name__ == "__main__":
    sys.exit(main())

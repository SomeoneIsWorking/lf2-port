#!/usr/bin/env python3
"""Play each reachable game state through the JIT and through x86port's reference interpreter, and
require the same guest state at every tenth logic frame (`--every 1` narrows a difference).

`lf2_oracle` is the product's own object files with the interpreter in the JIT engine's place
(tests/oracle/interpreter_engine.c), so a difference is an instruction the JIT executes
differently. The first differing frame of a state names where to start. `--fault N` makes the
interpreter get instruction N wrong, to show that this comparison notices.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from determinism_test import first_difference, frame_states
from jit_scan import STATES
from runtime_log import payload_text


ROOT = Path(__file__).resolve().parents[2]
OUTPUT = ROOT / "scratch" / "oracle"
WORK = re.compile(r"^oracle: (.*)$", re.MULTILINE)
SCREENS = re.compile(r"scripted input: screen (\w+) first up at frame (\d+)")


def run(executable: Path, game: Path, state: str, frames: int, every: int,
        fault: int | None) -> tuple[int, Path]:
    env = {key: value for key, value in os.environ.items() if not key.startswith("LF2_")}
    env.update(SDL_AUDIODRIVER="dummy", LF2_WINDOW="hidden", LF2_UNPACED="1", LF2_CONFIG="",
               LF2_STATE_HASH=str(every), LF2_WALL_EPOCH="1000000000", LF2_QUIT_AFTER=str(frames))
    env.update(STATES[state])
    if fault is not None:
        env["ORACLE_FAULT_AT"] = str(fault)
    log = OUTPUT / f"{state}.{executable.name}.log"
    with log.open("w") as output:
        result = subprocess.run([str(executable), "lf2.exe"], cwd=game, env=env, stdout=output,
                                stderr=subprocess.STDOUT, timeout=3600, check=False)
    return result.returncode, log


def compare(build: Path, game: Path, state: str, frames: int, every: int,
            fault: int | None) -> tuple[bool, str]:
    jit_code, jit_log = run(build / "lf2", game, state, frames, every, None)
    oracle_code, oracle_log = run(build / "lf2_oracle", game, state, frames, every, fault)
    jit, oracle = frame_states(jit_log), frame_states(oracle_log)
    text = payload_text(jit_log.read_text(errors="replace"))
    screens = " ".join(f"{name}@{frame}" for name, frame in SCREENS.findall(text))
    work = WORK.search(oracle_log.read_text(errors="replace"))
    code_kept = work is not None and work.group(1).endswith("; 0 outside the code section; code section unchanged")
    logic, media = first_difference(jit, oracle, 1), first_difference(jit, oracle, 2)
    same = (jit_code == oracle_code == 0 and len(jit) == len(oracle) > 0
            and logic is None and media is None and code_kept)
    verdict = "same" if same else f"DIFFERENT: logic from frame {logic}, media from frame {media}"
    return same, (f"{state}: {verdict}; frames jit {len(jit)} oracle {len(oracle)}; "
                  f"exit {jit_code}/{oracle_code}; "
                  f"{work.group(1) if work else 'no oracle report'}; screens {screens or 'none'}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "clang")
    parser.add_argument("--game", type=Path, default=ROOT / "game")
    parser.add_argument("--frames", type=int, default=3600)
    parser.add_argument("--every", type=int, default=10, help="compare every nth logic frame")
    parser.add_argument("--fault", type=int)
    parser.add_argument("states", nargs="*", default=list(STATES))
    args = parser.parse_args()
    build = args.build_dir.resolve()
    for name in ("lf2", "lf2_oracle"):
        if not (build / name).is_file():
            raise SystemExit(f"{build / name} is not built")
    OUTPUT.mkdir(parents=True, exist_ok=True)
    passed = True
    for state in args.states:
        same, line = compare(build, args.game.resolve(), state, args.frames, args.every, args.fault)
        passed = passed and same
        print(line, flush=True)
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())

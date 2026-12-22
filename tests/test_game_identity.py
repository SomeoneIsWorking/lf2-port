#!/usr/bin/env python3
"""The README and recomplauncher.json list the same game files as runtime/app/game_identity.h."""

from __future__ import annotations

import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def defined(header: str, name: str) -> int:
    match = re.search(rf"^#define {name} (0x[0-9a-f]+|[0-9]+)u$", header, re.MULTILINE)
    assert match, f"game_identity.h has no {name}"
    return int(match.group(1), 0)


def main() -> None:
    header = (ROOT / "runtime/app/game_identity.h").read_text(encoding="utf-8")
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    installer = (defined(header, "LF2_INSTALLER_SIZE"), f"{defined(header, 'LF2_INSTALLER_CRC32'):08x}")
    program = (defined(header, "LF2_EXPECTED_EXE_SIZE"), f"{defined(header, 'LF2_EXPECTED_EXE_CRC32'):08x}")

    listed = {(int(size.replace(",", "")), crc) for size, crc in
              re.findall(r"^\s*\| `[^|]*\| ([0-9,]+) bytes \| `([0-9a-f]{8})` \|$", readme, re.MULTILINE)}
    assert listed == {installer, program}, f"README.md lists {listed}"

    dumps = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))["inputs"][0]["dumps"]
    assert [(dump["size"], dump["crc32"]) for dump in dumps] == [installer], f"recomplauncher.json lists {dumps}"
    print("game identity: the README and recomplauncher.json agree with the port")


if __name__ == "__main__":
    main()

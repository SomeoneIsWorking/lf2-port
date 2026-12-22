---
id: 151
title: List the CRC32 of each game file the port accepts
status: done
created: 2026-12-22
---

Decided 2026-12-22 for every port: a player can check a copy before trying it. The README and the setup
screen list the installer and `lf2.exe` with their CRC32s.

- `runtime/app/game_identity.h` is the one table. The check of `lf2.exe` and the setup screen are built from
  it; `tests/test_game_identity.py` refuses a README or `recomplauncher.json` that differs.
- The installer is judged by the `lf2.exe` inside it, so another installer holding the same program works too.
- The list needed `third_party/setup-ui` `f6d3e6d`, whose hint holds several lines. It also shows why a file
  was refused and takes files dropped on the window.

Seen at phone and desktop sizes.

---
id: 143
title: RecompLauncher installs, sets up and starts the port
status: in-progress
created: 2026-12-22
---

Asked for 2026-12-22: the port is listed on RecompLauncher (id `lf2-port`) and should fit it
properly, in the next release. The launcher's guide owns the format: `docs/ADD-SUPPORT.md`,
`docs/DEVELOPERS.md` and `docs/SETUP-INPUTS.md` in `elripalda/RecompLauncher`.

## Design

- `recomplauncher.json` is at the top of the repository, where Quiver Launcher reads it, and ships at the AppImage root and beside the `.app` in the macOS ZIP.
  The player's copy is one required input: the original installer, a ZIP or the game's folder. The
  known-good installer is the `LF2_v2.0a.exe` that `bootstrap.py` downloads from lf2.net (29,586,263
  bytes, CRC32 `49034b12`, computed from that file).
- `runtime/app/launcher.*` owns the contract. With `RECOMPLAUNCHER=1` nothing checks for or installs
  updates; `RECOMPLAUNCHER_DATA` replaces the user-data directory for everything the port writes;
  `RECOMPLAUNCHER_MODE=bigpicture` starts full screen.
- `--game <path>` takes the same choices as the setup screen and prepares them once. Under the
  launcher the game plays from a copy in `{data}/game`, because it writes beside itself
  (`data/adinfo.txt` on every run, recordings, `data/control.txt`). Choosing another copy keeps the
  player's recordings and controls. Without the launcher a folder is still played in place.
- `lf2.cfg` is written as `name=value`, which the launcher can edit; older files still load.
- The online identity (`{data}/zerotier`) is not in `saves`: it holds a private key, and two PCs
  sharing it would clash. Losing it only changes the player's code.
- `RECOMPLAUNCHER_PAD` changes nothing: the port has one set of button pictures (Xbox).

## Progress

Released in v0.4.0; the published AppImage was unpacked and started the way the launcher does it. Left:
an install through the launcher itself.
The macOS ZIP has not been run on a Mac.

---
id: 147
title: Started by a launcher, the port does not see the player's settings and recordings
status: resolved
symptom: Under RECOMPLAUNCHER_DATA the port starts with default settings, and with only the recordings of the folder chosen in the launcher.
state_items: [S025]
tags: launcher, settings, saves
created: 2026-12-22
updated: 2026-12-22
---

## Root cause

Everything the port writes goes to the launcher's folder, and nothing looked at what the player already
had in the platform's own directory. The originals were never touched.

## Fix

- When the launcher's folder holds neither `lf2.cfg` nor `game`, the player's `lf2.cfg` is copied there, whole or
  not at all (`user_paths_bring_settings`).
- The first copy of the game takes recordings and `data/control.txt` from the folder the player has
  played from, which those settings name (`game_selection_copy`). It is prepared beside its place and renamed.
- A folder already in use is left as it is, and so are the originals.

`tests/test_game_selection.py` covers each case, and the program started as the launcher starts it shows
the player's settings and recording.

## Found on the way

Lucent now puts an application's files in a folder of its own under a root that a shell supplies. For LF2 that
would have moved every launcher and Android player's files to `lf2-port/` below the old place.
`user_paths.cpp` now owns the supplied folder and keeps the old layout.

## Limit

A game folder found only beside the AppImage is not named in the settings, so its recordings come along only
when that folder is chosen in the launcher.

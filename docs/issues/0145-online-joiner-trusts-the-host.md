---
id: 145
title: A malicious host can write files on the machine of a player who joins it
status: resolved
symptom: Joining an online game takes the host's memory into this game unchecked, and the game's file calls reach any path, so a hostile host can run its own guest code and write any file the player can.
state_items: S014, S022, S023
tags: security,online
created: 2026-12-22
updated: 2026-12-22
---

Found by reading `runtime/netplay/online_session.cpp` (2026-12-22), after the user asked that nobody
can get hacked through online play. Shipped in v0.3.0, v0.3.1 and v0.4.0. No attack is known.

## What a hostile host can do

- `take_pages` writes 4 KiB at whatever address the host names, wanted or not, code pages included,
  and past the end of guest memory for an address in the last page.
- `adopt` loads counts and indices of host-side tables (GDI handles, message ring, device claims)
  without a range check.
- The adopted memory decides what the guest runs, and `fopen` and `CreateFileA` open any host path
  the guest names, absolute or through `..`.

A friend can also ask a host for pages outside the game's state (`take_want`).

## Fix

No game memory crosses the network any more (`runtime/netplay/start_state.cpp`). Both players put
their own game back to the state it loaded with, seed its random numbers from the session's keys,
clear their own keys and names, hold the narrower of the two views, and compare one hash. After
that only buttons and hashes are sent. Each player's keys and names come back when the session ends.

Behind that, in every mode and not only online:

- The game's file calls stay in the game folder and write only its scratch file, `data\control.txt`
  and recordings, and only the scratch file during a session (`runtime/win32/paths.c`, `test_paths`).
  Its own `data\adinfo.txt` and debug log are no longer written.
- The executor runs guest code only from the program's own code section (`jit_executor.c`).
- A listed game shows its host's key, never the title that host wrote.

Checked with `tools/routes/online_meeting_test.py`: a friend with other keys, names, window shape and
time zone plays a match with equal hashes; `--host-in-match` hosts from a running match.

The wire version is 4, so a fixed game refuses an older one. Versions before v0.4.1 stay exposed
when they join a stranger's game; updating is the only cure.

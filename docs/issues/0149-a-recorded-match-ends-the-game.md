---
id: 149
title: With recording on, the game closes when a match finishes
status: resolved
symptom: With recording turned on in data/control.txt, the port aborts as a match ends and saves no recording
state_items: S001
tags: recording,crash,imports
created: 2026-12-22
updated: 2026-12-22
---

Found while checking the Windows package. LF2 records every match when the second option line of
`data/control.txt` is 1. At the end it saves `recording\<date>_<mode>.lfr` through a C++ `ofstream`
(`0x0043dd60`), whose four MSVCP80 imports had no handler, so the port aborted on "unimplemented import".
Leaving a match early cancels the recording, as in the original, and never reached it.

Fixed: `runtime/win32/recording_stream.c` provides the stream, through the same write rule as the game's
other files (`runtime/win32/paths.c`). The table of imports (`runtime/cpu/guest.c`) also cut names at 63
characters, so `ostream::write` could match no handler; it holds them whole now and refuses one it cannot. `startup_frontend.c` called the option "playback"; it is recording.

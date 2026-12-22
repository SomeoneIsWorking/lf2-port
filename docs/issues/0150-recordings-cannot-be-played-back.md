---
id: 150
title: Playback Recording opens nothing
status: open
symptom: Choosing Playback Recording in the mode menu does nothing, so a saved recording cannot be watched
state_items: S001
tags: recording,playback,file-dialog
created: 2026-12-22
updated: 2026-12-22
---

The game asks Windows for a file (`GetOpenFileNameA`, `runtime/win32/win32.c`), and the port answers that
the player cancelled. The reader behind it (`0x0043e650`) also needs the MSVCP80 `ifstream` imports, which
have no handler. A fix needs a chooser over the `recording` folder and those imports.

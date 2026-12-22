---
id: 152
title: A hidden run without game files opens the setup window
status: resolved
symptom: Started with LF2_WINDOW=hidden and no game chosen, the port shows the setup screen and waits
state_items: S004
tags: setup,tools,hidden-window
created: 2026-12-23
updated: 2026-12-23
---

Reported 2026-12-23 from v0.6.0 on a Mac; the same on every desktop system. `setup_screen_run` opened its own
window without looking at `LF2_WINDOW`.

Fixed: in a hidden run it opens nothing, logs what is missing and how to name it, and the port ends with an error.

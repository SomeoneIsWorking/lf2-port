---
id: 136
title: A fullscreen setting and tab stepping in the options menu
status: done
created: 2026-12-19
---

# A fullscreen setting and tab stepping in the options menu

Asked 2026-12-19 (Fedora, about the Ally): the port needs a fullscreen option, and moving between
the options menu's tabs should be easier.

## Design

- `opt_fullscreen` (runtime/app/options.c) owns whether the window fills the screen. `LF2_WINDOW`
  pins it at startup (`fullscreen` on, any other mode off); otherwise config key `fullscreen`,
  default off.
- GRAPHICS has a Fullscreen row; Alt+Enter flips the same option and saves it. The window follows
  the option once per pump (`follow_fullscreen`, runtime/win32/win32.c).
- LB/RB on a pad and Page Up/Page Down on a keyboard step to the previous/next visible tab,
  wrapping, and focus that tab's button (`step_page`, runtime/ui/settings_ui.cpp); a game action
  bound to those buttons keeps them.

## Check

Open the menu, step GAME → GRAPHICS → CONTROLS with RB and back with LB; toggle Fullscreen and
restart: the window starts fullscreen.

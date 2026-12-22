---
id: 142
title: The controller icon is ugly
status: resolved
symptom: "The controller badge on a joined player's box in character select looks like a bean with dots, not a controller"
state_items: [S024]
tags: [ui, art, controller]
created: 2026-12-22
updated: 2026-12-22
---

Reported by the user from a character select picture, 2026-12-22.

The label icon in `shared/port-assets` was drawn before the set had a properly traced pad. It is
redrawn there (`tools/draw_devices.py`) on the level pad's outline, with two sticks, a D-pad and the
four buttons in their colours, and still reads at 18 pixels. Every port gets it with its next build.
LF2's badge is 22 composition pixels instead of 18, and sits in the corner of the fight bar's cell so
it stays off the fighter.

The build embedded such art only when CMake configured, so a changed icon kept its old picture until
then. Every embedded file is now a configure dependency.

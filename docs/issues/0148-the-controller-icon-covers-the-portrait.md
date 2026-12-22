---
id: 148
title: The controller icon in a match covers the fighter's portrait and team marker
status: resolved
symptom: In a match, the keyboard or controller icon lies over the fighter's portrait and team marker and sticks out of the panel's corner
state_items: S014
tags: reported,ui,hud,device-icons
created: 2026-12-22
updated: 2026-12-22
---

Reported 2026-12-22 from v0.5.1's screenshots (desktop, 1280x720).

`hud_device_labels` (`runtime/video/ddraw.c`) put the icon one pixel outside the panel's corner, where the
game draws the team marker and the portrait begins.

Fixed: the icon stands above the left end of the health bar, the one free part of the panel, at 20 pixels
instead of 22 so that its drawing clears the bar's frame. Every slot uses the same place in its own panel. Seen in
Stage mode at 1280x720 with eight fighters, one of them on a controller; no run had a controller in every slot.

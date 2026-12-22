---
id: 141
title: "On Android the menu lets touches through and cannot open the player's pictures"
status: resolved
symptom: "After closing the menu by touch the game starts VS mode or joins a player; the Sprites page has no preview; the Controls page pushes the Back button off a phone screen"
state_items: [S013, S024]
tags: [android, menu, touch, ui]
created: 2026-12-22
updated: 2026-12-22
---

Found by running the menu on a tablet (Android 12), on a hidden display of a phone's size
(2728x1264 at 476 dpi), before release 0.3.0.

**Touches reached the game.** `rmlui_event` listed the finger events beside `default: return 0`, so
the menu acted on a tap and the game's pointer got it too. The game is paused under the menu, so the
clicks waited in its message queue: a menu row that lies over "VS mode" started VS mode once the menu
closed. It has been so since the first Android build. An open menu now keeps every pointer event.
Shown on the desktop with the mouse turned into a finger: the same taps reach Character Selection
before the fix and stay on the title after it.

**No pictures from the player's files.** `SDL_LoadBMP` reads a relative path from the app's storage
folder on Android, not from the working directory. `runtime/ui/game_bitmap.cpp` opens the file itself
and logs a file it cannot read.

**The Controls page was too tall.** At 425 menu units of height the sheet took its size from its rows
instead of the screen. In `menu.rcss` the short layout now takes the height that is left, its rows
are closer together, and a page that is still too tall scrolls.

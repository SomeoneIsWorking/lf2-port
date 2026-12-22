---
id: 137
title: Little Fighter 2: a custom UI replacing the Dusklight-derived menus
status: done
created: 2026-12-21
---

# Little Fighter 2: a custom UI replacing the Dusklight-derived menus

Asked for 2026-12-21 (Fedora PC): the game ports' UIs are poor. Their menus were modelled on
Dusklight's RmlUi layout; Dusklight's own UI is good, but the copies came out badly. Every game
gets a new custom UI instead. The same request covers the PSX titles (psxport plan 0237),
X-Men Legends II, Little Fighter 2 and zelda3d-revamped.

## Design

- The toolkit is not the problem: RmlUi can stay where it is used. What each game needs is a
  menu tailored to it and properly organized: settings grouped into submenus that open into their
  own pages, rather than long flat rows on a few tabs.
- Replaces the RmlUi overlay screens (`runtime/ui/`): the options and pause menus and the online screens.
- A fresh design that fits this game's look (its fonts, colours, frames and layout), not copied
  from Dusklight or another project.
- Behaviour and data (settings, bindings, rows) stay with their owners; only how they are
  presented is replaced.
- Generic art (button prompts, device icons) still comes from `port-assets`.
- Shown as frames from the running game, one option at a time; after two rejected options, a
  numbered sheet of choices.

## The design, 2026-12-22

- Over a match, the first page is LF2's own pre-fight popup: a double blue frame with one centred
  column of choices, with the fight visible around it.
- Every other page, and the first page outside a match, is LF2's Character Selection sheet: navy panel, label bands and black value
  wells, a fighter's portrait read at run time from the player's own files, and the help text of the
  selected row under it.
- Pages: Settings opens Display, Lighting, Sprites and Controls; Cheats and Play online open from
  the first page, and Open games from Play online. Back returns to the row that opened the page.
- The Sprites page previews a fighter's sprite with the settings as they are now, so a change is seen
  while it is made (asked for 2026-12-22). It is drawn by the game's own sprite passes.
- The Sprites page starts with a Preset row (asked for 2026-12-22): Original, Smooth, Contour, Outlined,
  Comic, Soft and Chunky. Changing a row below it makes a Custom look, kept while presets are tried.
- Lettering follows the game: labels, choices and titles in pixel type made at the game's label sizes
  (`tools/build/pixel_font.py`), values and help text in the face the game draws its values in.
- Button hints use the `port-assets` glyphs of the device last used. The menu scales with the window
  and the display, and the touch buttons hide while it is open.
- Owners: `runtime/ui/menu_document` (pages and rows), `menu_navigation` (page tree and focus),
  `menu.rcss` (look), `settings_ui` and `online_ui` (data),
  `sprite_preview` over `runtime/video/engine_preview` (the preview), `runtime/video/sprite_presets.h`.

## Shown

- Every page at 1600x900; the first page over a match at 1920x1080; 794x550, 780x360 and 390x844.
- Mouse and keyboard through a real X11 window, touch through finger events, and a controller
  through the routes in `tools/routes`.
- The Sprites preview and every preset at 1920x1080, 780x360 and 390x844.
- Use on an Android phone is not shown yet; state item S024 stays partial for it.

## Done when

The game shows its new menu in the running product and the old layout is gone from what players
see.

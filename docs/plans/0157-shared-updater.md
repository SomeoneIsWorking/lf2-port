---
id: 157
title: The port updates itself through the shared, signed updater
status: in-progress
created: 2026-12-23
---

Asked for on 2026-12-23: every port looks for a new version and can install it itself, through one shared module. Here
`shared/self-update` replaces the bundled AppImageUpdate of issue 0123, and Windows and macOS get an updater for the
first time.

## Design

- `third_party/self-update` checks, downloads, verifies the signature, tries the new version out, replaces the old one
  and goes back if the new one does not start. Its plan 0001 says how.
- `runtime/app/update.{h,cpp}` gives it LF2's names. `main` starts with `update_startup` and ends with `update_finish`,
  after everything is closed. A version has proven itself after 50 frames of the main loop, once the setup screen was
  answered, or when the player closes the window.
- The menu's first page says "Updates", or "Version X is out"; not over a match and not in an online game. The page has
  the state, one row that checks, updates or restarts, the daily check on or off, and the notes in short. The port
  restarts by itself only when the player is still on that page.
- Android keeps its own updater (`UpdateManager.java`) until the module's Android part has run.
- The AppImage links OpenSSL statically. A bundled `libssl.so.3` would be used by the system's libcurl too, which on a
  newer distribution can need a newer one.
- `tools/build/product_version.py` holds a package's version, kind and keys, unsets what a kept build folder remembers,
  and refuses a finished package that holds anything else.
- The Windows package is built by the release workflow, because only what the workflow attests can be signed.
- Android is built and signed on the maintainer's computer, not on GitHub (decided 2026-12-24): `tools/release.py apk`.
- `tools/release.py` makes the draft and the tag, then checks, signs and publishes. `tools/update_check.py` updates a
  package to another from the port's own menu.

## Copies already out

| Copy | How it gets the new release |
| --- | --- |
| AppImage 0.1.5 to 0.6.1 | its bundled AppImageUpdate, which needs the `.zsync` file and the package's name to stay |
| Android | its own updater, which needs the APK's name to stay |
| Windows 0.6.0 and 0.6.1, macOS up to 0.6.1, anything up to 0.1.4 | they have no updater: once by hand, from the release page |

## Progress

- 2026-12-24: a 1.0.0 trial package replaced itself with 1.1.0 from the port's menu on Linux and under Wine, from a
  release on this computer signed with a test key (`tools/update_check.py`).
- 2026-12-24: v0.7.0 is the first signed release. A 0.6.9 package with the release keys replaced itself with 0.7.0 from
  the public page, on Linux and under Wine. The published 0.6.1 AppImage's own updater replaced it with 0.7.0 too.
- 2026-12-24: on a Mac the update to 0.7.0 was refused for how the app was packed (issue 0158).
  With the packing fixed, a 1.0.0 trial package there replaced itself with 1.1.0.
- 2026-12-24: v0.7.1 has the Mac fix. The published 0.7.0 packages replaced themselves with it from the public page, on
  Linux and under Wine. On a Mac a 0.6.9 package with the release keys did the same.
- Left: an update on a real Windows computer, and an installed Android copy updating itself.
- With the next release: move `third_party/self-update` to 9bb7015 or later, where a check that finds nothing newer uses
  none of GitHub's 60 requests an hour. It had not run on macOS yet, so the update is tried there again.

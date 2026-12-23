---
id: 154
title: The Mac app says macOS 13 but needs macOS 15
status: resolved
symptom: README and Info.plist promise macOS 13; the program and its libraries are built for 15.0
state_items: S012
tags: macos,packaging,deployment-target
created: 2026-12-23
updated: 2026-12-23
---

Reported 2026-12-23 from v0.6.0 on an M2 Mac with macOS 26 (`vtool`, minos). The hosted job sets no deployment
target and bundles Homebrew's libraries, which are built for the system they were made on. To be built with the shared
`target-platform`'s macOS libraries, whose target is 13.3, and refused by `tools/build/macos.py` when any file in
the app needs more than the app says.

Fixed: `build.py` takes every macOS library from `target-platform` and builds for its 13.3 target; `macos.py` refuses a
file that needs more, and README, Info.plist and `recomplauncher.json` say 13.3. The app from hosted run `51201823963`
is one file with `minos 13.3` and no bundled library. The released v0.6.1 starts on macOS 26.7.3; it has not been started
on macOS 13.

---
id: 158
title: A Mac refuses the updated app's signature
status: investigating
symptom: On macOS the update downloads and then says "macOS refuses the new version's own signature"; the old version stays.
state_items: S027
tags: macos,updater,release,codesign
created: 2026-12-24
updated: 2026-12-24
---

Seen on 2026-12-24 on a Mac: a 0.6.9 package with the release keys downloaded the public 0.7.0 and refused it. The 0.6.9
app stayed whole.

**Cause.** `macos.py` put `stages/README.md` in `Contents/MacOS`. `codesign` takes every file there for code, and keeps
the signature of one that is not a program in extended attributes. The zip carried those apart (`ditto
--sequesterRsrc`), and an unpacker that does not put them back, plain `unzip` or the updater, leaves the app without a
valid signature. `ditto` puts them back, so a check on the staged app passes.

SDL's base path inside an app is `Contents/Resources`, so the port did not find the folder there either.

**Fix.** `stages/` is in `Contents/Resources`. `macos.py` refuses a file under `Contents/MacOS` or `Contents/Frameworks`
that is not a program. The zip is made without extended attributes, and the release workflow verifies the app after a
plain `unzip`.

**Left.** An update on a Mac with packages made this way. The updater refuses the downloaded package, not something of
its own, so a Mac on 0.7.0 is expected to take a release with this fix.

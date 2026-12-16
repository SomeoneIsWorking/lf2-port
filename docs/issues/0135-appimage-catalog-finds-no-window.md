---
id: 135
title: The AppImage catalog finds no window when the AppImage starts with no arguments
status: resolved
symptom: appimage.github.io's test of LF2-Port (Ubuntu 22.04 runner, Xvfb, no game files, no arguments) reported "Could not find a single window on screen" for v0.1.2.
state_items: S004
tags: release,appimage,linux
created: 2026-12-16
updated: 2026-12-16
---

Reproduce: start the release AppImage with no arguments, a fresh `HOME` and no game files
under Xvfb in an Ubuntu 22.04 container with `LANG=C.UTF-8`, then run
`xdotool search --onlyvisible --name .` as the catalog does.

The catalog tests the newest release that is not a prerelease. That was v0.1.2: every later
release was published as a prerelease.

v0.1.2 does map a window, "Little Fighter 2 game files required" (`xwininfo -root -tree`
lists it). Upstream SDL3 writes X11 `WM_NAME` as `UTF8_STRING`, which the catalog's
`xdotool --name` search does not match, and the message box sets no `WM_CLASS` for its
fallback search, so the catalog counts no window.

The newer releases cannot start on that runner at all: v0.2.0 was built on Ubuntu 26.04.
`lf2`, `libSDL3` and the bundled X11, D-Bus and OpenSSL libraries need glibc 2.36 to 2.43,
and Ubuntu 22.04 has 2.35.

Fix: the AppImage is built in the Ubuntu 22.04 image (`packaging/appimage-build.Containerfile`,
driven by `tools/build/appimage_container.py`). `tools/build/release_dependencies.py` builds SDL
from the `lf2/release-3.4.14` fork branch (`1ef2bf9`, release-3.4.14 plus the ICCCM `WM_NAME`
commit), SDL3_ttf with its vendored FreeType and HarfBuzz, and a static FreeType for RmlUi.
`appimage.py` runs linuxdeploy with patchelf 0.19.1 and refuses any bundled ELF that needs a
glibc newer than 2.35; on the extracted v0.2.0 it lists `lf2` and `libSDL3` at 2.43. Releases
are published as the latest full release, and the update information follows `latest`.

Proof: the container-built AppImage, started with no arguments, a fresh `HOME` and no game
files under Xvfb in a plain Ubuntu 22.04 container, shows "Little Fighter 2 setup" (960x540)
to `xdotool search --onlyvisible --name .` after 1 s, drawn in full on software GL. On this
host, with game files, the same AppImage reaches Stage 1-1 through the JIT with zero refusals.

---
id: 140
title: The file loaders trusted sizes and allocations they had not checked
status: resolved
symptom: Found by the static check before a release, not by a player. A damaged bitmap or program image, a full disk, or no memory could crash the game or leak a file; `light_intensity nan` in the settings file reached the renderer.
state_items: S005,S007
tags: robustness,static-analysis,loading
created: 2026-12-22
updated: 2026-12-22
---

Root cause: clang-tidy covered a chosen list of sources, and these files were not on it.

- `overrides/assets.c`: when the decrypt buffer could not be allocated, the opened output file and
  the source text leaked. The output is now opened only once the buffer exists.
- `cpu/guest.c`, `win32/paths.c`: a failed size query became a buffer size of -1. Both now check the
  seek and the size, and the image loader refuses a file shorter than its DOS header.
- `win32/gdi_bitmap.c`: a bitmap of zero rows, or whose data starts past its end, was read anyway,
  and neither loader checked its allocations. Both now build the picture through `bitmap_create`.
- `app/options.c`: the range check let NaN through; it is now written so that NaN falls back.

`tools/build/check_cpp_quality.py` now covers every tracked source; a file left out needs a reason
there, and a check left out needs one in `.clang-tidy`.
